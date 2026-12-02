from abc import ABC, abstractmethod
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__


class S2SProviderBase(ABC):
    """实时语音到语音（speech-to-speech）provider 基类。

    与「VAD → ASR → LLM → TTS」四段流水线不同，S2S provider 在服务端内
    直接维护一条到实时模型的音频双工通道：
      - 上行：设备音频帧经 feed_audio() 进入 provider，provider 负责编码并
        推送到模型；
      - 下行：模型返回的译文音频由 provider 重采样/编码为设备 opus 帧后，
        直接投递到 conn.tts.tts_audio_queue，复用既有 TTS 下发通路
        （sendAudioMessage 流控 + 设备播放）。

    约定：
      - 每个设备连接持有一个独立 provider 实例（内部含实时 WS 连接）；
      - 上行分流由 handleAudioMessage 在最前判断 conn.s2s.active 完成，
        翻译模式下音频不再进入 VAD/ASR 链路；
      - 文本显示（原文/译文）由 provider 自行经 send_display_message 下发，
        不依赖 ASR/LLM/TTS 的文本链路。
    """

    def __init__(self):
        # 是否处于激活状态（连接已建立、可接收音频）。由子类维护。
        self.active = False

    @abstractmethod
    async def open_audio_channels(self, conn: "ConnectionHandler"):
        """建立到实时模型的连接并启动收发任务（连接级别，每连接调用一次）。"""
        pass

    @abstractmethod
    def feed_audio(self, conn: "ConnectionHandler", audio: bytes):
        """接收一帧设备音频（opus，60ms；或 pcm，视 conn.audio_format 而定）。

        由 ASR 消费线程（线程侧）调用，实现必须线程安全且不阻塞事件循环。
        """
        pass

    async def close(self):
        """资源清理：关闭模型连接、取消收发任务。"""
        pass
