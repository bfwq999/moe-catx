import os
import asyncio
import threading

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase

TAG = __name__
logger = setup_logging()


class TTSProvider(TTSProviderBase):
    """
    MeloTTS 本地中文 TTS（CPU 实时推理，中英混读，无 GPU 需求）。

    架构为 VITS2 + BERT 条件（清华 / MyShell MeloTTS，MIT 协议），中文自然度
    明显优于轻量模型（Kokoro-82M / VITS）；代价是模型较重（checkpoint + BERT
    约 1.7GB，首次运行自动从 HuggingFace 下载）。中文模型为单说话人（ZH），
    输出 44.1kHz wav，由 base 的重采样管线统一转 16kHz opus 下发设备。
    """

    # 同一 (language, device) 共享一个 TTS 实例，避免多连接重复加载模型
    _instances = {}
    _instances_lock = threading.Lock()
    # 保护推理调用（MeloTTS 实例非线程安全）
    _generate_lock = threading.Lock()

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.audio_file_type = "wav"
        self.language = config.get("language", "ZH")
        self.device = config.get("device", "cpu")
        # 说话人 key（MeloTTS 中文 spk2id 仅 'ZH'；多语言模型各语言一个默认音色）
        self.speaker = config.get("speaker", "ZH")
        self.speed = float(config.get("speed", 1.0))
        self.sdp_ratio = float(config.get("sdp_ratio", 0.2))
        self.noise_scale = float(config.get("noise_scale", 0.6))
        self.noise_scale_w = float(config.get("noise_scale_w", 0.8))
        # 后台预热：模型（checkpoint + BERT 约 1.7GB）冷加载约 20s，
        # 构造时即起后台线程加载，避免连接后第一句话等待
        threading.Thread(target=self._get_tts, daemon=True).start()

    def _get_tts(self):
        """懒加载并缓存 MeloTTS TTS 实例"""
        key = (self.language, self.device)
        with self._instances_lock:
            if key not in self._instances:
                # 模型已缓存到 HF 本地缓存；离线模式避免 from_pretrained 联网 HEAD
                # 检查更新失败时的多次重试等待（换机/清缓存后需先联网下载一次）
                os.environ.setdefault("HF_HUB_OFFLINE", "1")
                os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")
                from melo.api import TTS as MeloTTS

                self._instances[key] = MeloTTS(language=self.language, device=self.device)
                logger.bind(tag=TAG).info(
                    f"MeloTTS模型加载完成: language={self.language} device={self.device}"
                )
            return self._instances[key]

    def _synthesize(self, text):
        """同步推理，返回 wav 字节（内部临时文件用完即删）"""
        model = self._get_tts()
        speaker_id = model.hps.data.spk2id[self.speaker]
        tmp_file = self.generate_filename(".wav")
        os.makedirs(os.path.dirname(tmp_file), exist_ok=True)
        try:
            with self._generate_lock:
                model.tts_to_file(
                    text,
                    speaker_id,
                    output_path=tmp_file,
                    sdp_ratio=self.sdp_ratio,
                    noise_scale=self.noise_scale,
                    noise_scale_w=self.noise_scale_w,
                    speed=self.speed,
                    quiet=True,
                )
            with open(tmp_file, "rb") as f:
                return f.read()
        finally:
            if os.path.exists(tmp_file):
                os.remove(tmp_file)

    async def text_to_speak(self, text, output_file):
        # 推理是 CPU 阻塞操作，放到线程池避免卡住事件循环
        audio_bytes = await asyncio.to_thread(self._synthesize, text)
        if output_file:
            os.makedirs(os.path.dirname(output_file), exist_ok=True)
            with open(output_file, "wb") as f:
                f.write(audio_bytes)
        return audio_bytes
