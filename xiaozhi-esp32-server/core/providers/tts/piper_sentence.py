"""Piper 中文母语声模型的【整句合成】版（非流式）。

背景：Kokoro v1.1-zh 经 sherpa-onnx 导出后，中文前端只做 jieba 分词 +
逐字查注音表，缺三声变调 /「一、不」变调 / 轻声等韵律规则，听感带腔；
且 piper_stream 的增量直送会造成语音断续。

本 provider 复用 piper_stream 的声模型装配，但：
  - 不重写 tts_text_priority_thread，沿用基类「按句聚合 → 整句合成」口径；
  - 声明 InterfaceType.NON_STREAM；
  - text_to_speak 返回 wav 字节（基类链路会转成 16k opus 下发）。

音色为 zh_CN-huayan（大陆普通话母语录音，标准但语调偏平、成年女声）。
"""

import asyncio
import io
import os
import wave

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase
from core.providers.tts.dto.dto import InterfaceType
from core.providers.tts.piper_stream import TTSProvider as PiperStreamTTS

TAG = __name__
logger = setup_logging()


class TTSProvider(PiperStreamTTS):
    """整句合成：与流式版共用声模型，仅改变消费与输出形态。"""

    # 去掉子类的「增量直送」重写，回到基类按句聚合实现
    tts_text_priority_thread = TTSProviderBase.tts_text_priority_thread

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.interface_type = InterfaceType.NON_STREAM
        self.audio_file_type = "wav"

    async def text_to_speak(self, text, output_file):
        voice = self._get_voice()
        if voice is None:
            return b""
        pcm = b"".join(
            c.audio_int16_bytes
            for c in voice.synthesize(text, syn_config=self._syn_config())
        )
        rate = getattr(getattr(voice, "config", None), "sample_rate", 22050)
        buf = io.BytesIO()
        with wave.open(buf, "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(rate)
            wf.writeframes(pcm)
        wav_bytes = buf.getvalue()
        if output_file:
            parent = os.path.dirname(output_file)
            if parent:
                os.makedirs(parent, exist_ok=True)
            with open(output_file, "wb") as f:
                f.write(wav_bytes)
        return wav_bytes
