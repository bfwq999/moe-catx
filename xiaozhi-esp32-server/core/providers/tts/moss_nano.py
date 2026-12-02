import os
import sys
import asyncio
import threading

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase

TAG = __name__
logger = setup_logging()


class TTSProvider(TTSProviderBase):
    """
    MOSS-TTS-Nano 本地中文 TTS（零样本语音克隆，CPU 推理）。

    架构：0.1B 语音 LLM（GPT2 自回归） + 独立 MOSS-Audio-Tokenizer-Nano
    编解码器（48kHz 立体声，RVQ）。通过一段参考音频克隆音色，合成就带
    该参考音的语气基调（"带感情" = 克隆一段带感情的参考音）。

    无 GPU 下自回归逐 token 生成，单句约 15s（实时率约 0.57×，慢于实时，
    仅适合离线 / preview 场景，实时对话会每句等待）。
    """

    # 同一组模型配置共享一个实例，避免重复加载（双模型约 320MB）
    _instances = {}
    _instances_lock = threading.Lock()
    # 保护推理调用（自回归生成非线程安全）
    _generate_lock = threading.Lock()

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.audio_file_type = "wav"
        self.device = config.get("device", "cpu")
        self.model_dir = config.get("model_dir", "models/moss_tts_nano")
        self.tokenizer_dir = config.get("tokenizer_dir", self.model_dir)
        self.audio_tokenizer_dir = config.get(
            "audio_tokenizer_dir", "models/moss_audio_tokenizer_nano"
        )
        # 克隆源（"漂亮姐姐"音色）。绝对路径或相对项目根
        self.reference_audio = config.get(
            "reference_audio", os.path.join(self.model_dir, "ref_zh.wav")
        )
        self.max_new_frames = int(config.get("max_new_frames", 110))
        # 后台预热：双模型冷加载约 5s，构造时即起线程，避免首句等待
        threading.Thread(target=self._get_tts, daemon=True).start()

    def _abs(self, p):
        if os.path.isabs(p):
            return p
        return os.path.join(os.getcwd(), p)

    def _get_tts(self):
        """懒加载并缓存 Nano LLM + Audio-Tokenizer 两个模型"""
        model_dir = self._abs(self.model_dir)
        at_dir = self._abs(self.audio_tokenizer_dir)
        key = (model_dir, at_dir)
        with self._instances_lock:
            if key not in self._instances:
                # trust_remote_code 需同目录 modeling_*.py，注入 sys.path
                if model_dir not in sys.path:
                    sys.path.insert(0, model_dir)
                if at_dir not in sys.path:
                    sys.path.insert(0, at_dir)
                import torch
                from transformers import AutoModelForCausalLM, AutoModel

                # 离线模式，避免 from_pretrained 联网 HEAD 检查超时
                os.environ.setdefault("HF_HUB_OFFLINE", "1")
                os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")

                nano = AutoModelForCausalLM.from_pretrained(
                    model_dir,
                    trust_remote_code=True,
                    attn_implementation="sdpa",
                    torch_dtype=torch.float32,
                )
                audio_tokenizer = AutoModel.from_pretrained(
                    at_dir,
                    trust_remote_code=True,
                )
                self._instances[key] = (nano, audio_tokenizer)
                logger.bind(tag=TAG).info(
                    f"MOSS-TTS-Nano 模型加载完成: model_dir={model_dir}"
                )
            return self._instances[key]

    def _synthesize(self, text):
        """同步推理，返回 wav 字节（48kHz 立体声）"""
        nano, audio_tokenizer = self._get_tts()
        tmp_file = self.generate_filename(".wav")
        os.makedirs(os.path.dirname(tmp_file), exist_ok=True)
        try:
            with self._generate_lock:
                nano.inference(
                    text=text,
                    output_audio_path=tmp_file,
                    reference_audio_path=self._abs(self.reference_audio),
                    text_tokenizer_path=self._abs(self.tokenizer_dir),
                    audio_tokenizer=audio_tokenizer,
                    audio_tokenizer_pretrained_name_or_path=self._abs(self.audio_tokenizer_dir),
                    mode="voice_clone",
                    max_new_frames=self.max_new_frames,
                    device=self.device,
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
