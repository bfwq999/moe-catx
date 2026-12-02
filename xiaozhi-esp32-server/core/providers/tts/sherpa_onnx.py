import io
import os
import wave
import struct
import asyncio
import threading
import sherpa_onnx

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase

TAG = __name__
logger = setup_logging()


class TTSProvider(TTSProviderBase):
    """
    本地 sherpa-onnx 离线 TTS（CPU 推理，无需外网/GPU）。
    model_type=vits：VITS 模型（*.onnx + lexicon.txt + tokens.txt + 可选 dict/ 拼音分词目录）
    model_type=kokoro：Kokoro-82M 多语言模型（model.onnx + voices.bin + tokens.txt
                     + lexicon-zh.txt + lexicon-zh/ 分词目录 + espeak-ng-data），
                     中文音色更自然、有情感表现力。
    """

    # 同一 model_dir + 参数组合共享一个 OfflineTts 实例，避免多连接重复加载模型
    _instances = {}
    _instances_lock = threading.Lock()
    # 保护 OfflineTts.generate 调用（sherpa 实例非线程安全）
    _generate_lock = threading.Lock()

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.audio_file_type = "wav"
        self.model_type = config.get("model_type", "vits").lower()
        self.model_dir = config.get("model_dir", "models/vits-zh-hf-fanchen-C")
        self.voice = int(config.get("voice", 0))
        self.speed = float(config.get("speed", 1.0))
        self.num_threads = int(config.get("num_threads", 2))
        # 韵律参数：noise_scale/noise_scale_w 影响 VITS 语调起伏（调大更生动），
        # length_scale 影响音素时长（调大更慢更沉稳），默认取模型推荐值
        self.noise_scale = float(config.get("noise_scale", 0.667))
        self.noise_scale_w = float(config.get("noise_scale_w", 0.8))
        self.length_scale = float(config.get("length_scale", 1.0))
        # Kokoro 权重文件名与词典列表（默认保持 v1.0 口径，不影响既有配置）：
        # v1.1 int8 包的文件名是 model.int8.onnx，且中英混读需同时挂 us-en 词典。
        self.model_file = config.get("model_file", "model.onnx")
        self.lexicon_files = config.get("lexicon_files", "lexicon-zh.txt")

    def _build_tts_config(self):
        """按 model_type 构建 OfflineTtsConfig"""
        if self.model_type == "kokoro":
            # Kokoro 多语言模型：中文分词需 lexicon-zh 目录，音色 sid 见 voices.bin
            lexicons = self.lexicon_files
            if isinstance(lexicons, str):
                lexicons = [x.strip() for x in lexicons.split(",") if x.strip()]
            lexicon_arg = ",".join(
                os.path.join(self.model_dir, f) for f in lexicons
            )
            model_cfg = sherpa_onnx.OfflineTtsModelConfig(
                kokoro=sherpa_onnx.OfflineTtsKokoroModelConfig(
                    model=os.path.join(self.model_dir, self.model_file),
                    voices=os.path.join(self.model_dir, "voices.bin"),
                    tokens=os.path.join(self.model_dir, "tokens.txt"),
                    lexicon=lexicon_arg,
                    data_dir=os.path.join(self.model_dir, "espeak-ng-data"),
                    dict_dir=os.path.join(self.model_dir, "dict"),
                    length_scale=self.length_scale,
                ),
                num_threads=self.num_threads,
                debug=False,
                provider="cpu",
            )
        else:
            model_cfg = sherpa_onnx.OfflineTtsModelConfig(
                vits=sherpa_onnx.OfflineTtsVitsModelConfig(
                    model=os.path.join(self.model_dir, "vits-zh-hf-fanchen-C.onnx"),
                    lexicon=os.path.join(self.model_dir, "lexicon.txt"),
                    tokens=os.path.join(self.model_dir, "tokens.txt"),
                    dict_dir=os.path.join(self.model_dir, "dict"),
                    noise_scale=self.noise_scale,
                    noise_scale_w=self.noise_scale_w,
                    length_scale=self.length_scale,
                ),
                num_threads=self.num_threads,
                debug=False,
                provider="cpu",
            )
        return sherpa_onnx.OfflineTtsConfig(model=model_cfg, max_num_sentences=1)

    def _get_tts(self):
        """懒加载并缓存 OfflineTts 实例"""
        # 缓存键含韵律参数：参数变化需重建实例（韵律参数在模型配置里）
        key = (
            self.model_type,
            os.path.abspath(self.model_dir),
            self.noise_scale,
            self.noise_scale_w,
            self.length_scale,
            self.num_threads,
        )
        with self._instances_lock:
            if key not in self._instances:
                self._instances[key] = sherpa_onnx.OfflineTts(self._build_tts_config())
                logger.bind(tag=TAG).info(
                    f"本地{self.model_type.upper()}模型加载完成: {self.model_dir}"
                )
            return self._instances[key]

    @staticmethod
    def _to_wav_bytes(samples, sample_rate):
        """float 采样列表转 16bit 单声道 wav 字节"""
        buf = io.BytesIO()
        with wave.open(buf, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(sample_rate)
            # float 采样批量转 int16，并做溢出钳位
            pcm = [max(-32768, min(32767, int(s * 32767))) for s in samples]
            f.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))
        return buf.getvalue()

    def _synthesize(self, text):
        """同步合成，返回 (wav_bytes, sample_rate)"""
        tts = self._get_tts()
        with self._generate_lock:
            audio = tts.generate(text, sid=self.voice, speed=self.speed)
        return self._to_wav_bytes(audio.samples, audio.sample_rate), audio.sample_rate

    async def text_to_speak(self, text, output_file):
        # 合成是 CPU 阻塞操作，放到线程池避免卡住事件循环
        audio_bytes, _ = await asyncio.to_thread(self._synthesize, text)
        if output_file:
            # 与 EdgeTTS 一致：确保目录存在并落盘
            os.makedirs(os.path.dirname(output_file), exist_ok=True)
            with open(output_file, "wb") as f:
                f.write(audio_bytes)
        return audio_bytes
