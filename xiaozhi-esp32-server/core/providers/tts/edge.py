import os
import uuid
import edge_tts
from datetime import datetime
from core.providers.tts.base import TTSProviderBase


class TTSProvider(TTSProviderBase):

    # 角色音色映射（20261115_xiaozhi-role T-27，AC-112）：Edge 神经语音
    # 男声 Yunxi(青年)/Yunye(中年)、童声 Xiaoyou；女声 Xiaoxiao(青年)/
    # Xiaomo(中年)/Xiaorui(老年)/Xiaoyi(儿童)。音色 id 需按订阅区域可用性核对。
    VOICE_MAP = {
        "male": {
            "infant": {"voice": "zh-CN-YunxiNeural"},
            "child": {"voice": "zh-CN-YunxiNeural"},
            "teen": {"voice": "zh-CN-YunxiNeural"},
            "youth": {"voice": "zh-CN-YunxiNeural"},
            "middle": {"voice": "zh-CN-YunyeNeural"},
            "senior": {"voice": "zh-CN-YunyeNeural"},
        },
        "female": {
            "infant": {"voice": "zh-CN-XiaoyiNeural"},
            "child": {"voice": "zh-CN-XiaoyiNeural"},
            "teen": {"voice": "zh-CN-XiaoyiNeural"},
            "youth": {"voice": "zh-CN-XiaoxiaoNeural"},
            "middle": {"voice": "zh-CN-XiaomoNeural"},
            "senior": {"voice": "zh-CN-XiaoruiNeural"},
        },
    }
    TTS_PARAM_CONFIG = [
        ("ttsVolume", "volume", 0, 100, 50, int),
        ("ttsRate", "speech_rate", -100, 100, 0, int),
        ("ttsPitch", "pitch_rate", -100, 100, 0, int),
    ]

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        if config.get("private_voice"):
            self.voice = config.get("private_voice")
        else:
            self.voice = config.get("voice")
        self.audio_file_type = config.get("format", "mp3")

        # 代理地址：优先配置项，否则读取系统环境变量（中国区直连微软端点常被封锁）
        self.proxy = (
            config.get("proxy")
            or os.getenv("HTTPS_PROXY")
            or os.getenv("HTTP_PROXY")
            or None
        )

        volume = config.get("volume", "50")
        self.volume = int(volume) if volume else 50

        speech_rate = config.get("rate", "0")
        self.speech_rate = int(speech_rate) if speech_rate else 0

        pitch_rate = config.get("pitch", "0")
        self.pitch_rate = int(pitch_rate) if pitch_rate else 0

        # 应用百分比调整
        self._apply_percentage_params(config)

        self.edge_rate = f"{self.speech_rate:+}%"
        self.edge_volume = f"{self.volume:+}%"
        self.edge_pitch = f"{self.pitch_rate:+}Hz"

    def generate_filename(self, extension=".mp3"):
        return os.path.join(
            self.output_file,
            f"tts-{datetime.now().date()}@{uuid.uuid4().hex}{extension}",
        )

    async def text_to_speak(self, text, output_file):
        try:
            communicate = edge_tts.Communicate(
                text,
                voice=self.voice,
                rate=self.edge_rate,
                volume=self.edge_volume,
                pitch=self.edge_pitch,
                proxy=self.proxy,
            )
            if output_file:
                # 确保目录存在并创建空文件
                os.makedirs(os.path.dirname(output_file), exist_ok=True)
                with open(output_file, "wb") as f:
                    pass

                # 流式写入音频数据
                with open(output_file, "ab") as f:  # 改为追加模式避免覆盖
                    async for chunk in communicate.stream():
                        if chunk["type"] == "audio":  # 只处理音频数据块
                            f.write(chunk["data"])
            else:
                # 返回音频二进制数据
                audio_bytes = b""
                async for chunk in communicate.stream():
                    if chunk["type"] == "audio":
                        audio_bytes += chunk["data"]
                return audio_bytes
        except Exception as e:
            error_msg = f"Edge TTS请求失败: {e}"
            raise Exception(error_msg)  # 抛出异常，让调用方捕获