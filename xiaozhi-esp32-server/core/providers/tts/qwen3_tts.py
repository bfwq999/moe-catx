import base64
import aiohttp
from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase
from core.utils.util import check_model_key

TAG = __name__
logger = setup_logging()

# 百炼 Qwen3-TTS 的 HTTP 合成端点（非流式，整句一次性合成）
DEFAULT_API_URL = (
    "https://dashscope.aliyuncs.com/api/v1/services/aigc/multimodal-generation/generation"
)


class TTSProvider(TTSProviderBase):
    """阿里百炼 Qwen3-TTS 非流式合成

    与流式（alibl_stream）不同：这里走 HTTP 接口，整句文本一次性提交、
    服务端返回完整音频（wav），由基类链路转成 opus 帧下发。
    """

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.api_key = config.get("api_key")
        self.api_url = config.get("api_url", DEFAULT_API_URL)
        self.model = config.get("model", "qwen3-tts-flash")
        # 中文女声：Cherry(甜美)、Serena(温柔)、Chelsie(知性)、Momo(可爱)
        self.voice = config.get("private_voice") or config.get("voice", "Cherry")
        self.audio_file_type = "wav"
        self.timeout = int(config.get("timeout", self.tts_timeout or 15))

        model_key_msg = check_model_key("TTS", self.api_key)
        if model_key_msg:
            logger.bind(tag=TAG).error(model_key_msg)

    async def text_to_speak(self, text, output_file):
        if not text or not text.strip():
            return None

        payload = {
            "model": self.model,
            "input": {"text": text.strip(), "voice": self.voice},
        }
        headers = {
            "Authorization": f"Bearer {self.api_key}",
            "Content-Type": "application/json",
        }
        timeout = aiohttp.ClientTimeout(total=self.timeout)

        try:
            async with aiohttp.ClientSession(timeout=timeout) as session:
                async with session.post(
                    self.api_url, json=payload, headers=headers
                ) as resp:
                    result = await resp.json(content_type=None)

                audio = (result.get("output") or {}).get("audio")
                if not audio:
                    raise Exception(
                        f"Qwen3 TTS合成失败: {result.get('code')} - {result.get('message')}"
                    )

                # 优先取内联 base64，否则下载返回的 wav 链接
                if audio.get("data"):
                    wav_bytes = base64.b64decode(audio["data"])
                else:
                    audio_url = audio.get("url")
                    if not audio_url:
                        raise Exception("Qwen3 TTS返回结果中没有音频地址")
                    async with session.get(audio_url) as audio_resp:
                        if audio_resp.status != 200:
                            raise Exception(
                                f"Qwen3 TTS音频下载失败: {audio_resp.status}"
                            )
                        wav_bytes = await audio_resp.read()
        except aiohttp.ClientError as e:
            raise Exception(f"Qwen3 TTS请求异常: {e}")

        if not wav_bytes:
            return None

        if output_file:
            with open(output_file, "wb") as file_to_save:
                file_to_save.write(wav_bytes)
            return None
        return wav_bytes
