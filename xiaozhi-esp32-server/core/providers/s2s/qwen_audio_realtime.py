import base64
import json
import os
import asyncio
import traceback

import numpy as np
import websockets
from opuslib_next import Decoder

from config.logger import setup_logging
from core.providers.s2s.base import S2SProviderBase
from core.providers.tts.dto.dto import SentenceType
from core.utils.opus_encoder_utils import OpusEncoderUtils
from core.handle.abortHandle import handleAbortMessage

TAG = __name__
logger = setup_logging()


def resample_pcm16(pcm: bytes, src_rate: int, dst_rate: int) -> bytes:
    """16bit 单声道 PCM 线性插值重采样（24k 译音 → 设备采样率）。

    纯函数，便于单测；空数据与同采样率直接原样返回。
    """
    if src_rate == dst_rate or not pcm:
        return pcm
    samples = np.frombuffer(pcm, dtype=np.int16)
    if len(samples) == 0:
        return pcm
    n_out = int(len(samples) * dst_rate / src_rate)
    if n_out <= 0:
        return b""
    idx = np.linspace(0, len(samples) - 1, n_out)
    out = np.interp(idx, np.arange(len(samples)), samples.astype(np.float64))
    return np.clip(out, -32768.0, 32767.0).astype(np.int16).tobytes()


class S2SProvider(S2SProviderBase):
    """千问实时语音对话 provider（qwen-audio-3.1-realtime-plus）。

    纯语音对话：设备语音直送实时对话模型，模型语音回复经既有 TTS 下发通路
    回到设备；回复文本/转写文本一律不下发设备（无字幕）。

    交互协议（DashScope realtime WebSocket）：
      建连 → session.update（人设 instructions/音色/模态）→ 等待 session.updated
      → 持续 input_audio_buffer.append（16k/16bit/单声道 PCM，base64）
      → 接收 response.audio.delta（24k PCM，base64，语音回复）
      → 用户开口（speech_started）打断当前播放，response.done 收敛轮次
      → 结束时 session.finish 握手，收到 session.finished 后才可关连接。
    """

    def __init__(self, config):
        super().__init__()
        self.api_key = config.get("api_key") or os.environ.get("DASHSCOPE_API_KEY", "")
        self.workspace_id = config.get("workspace_id", "")
        self.model = config.get("model", "qwen-audio-3.1-realtime-plus")
        self.region = config.get("region", "cn-beijing")
        self.voice = config.get("voice", "Cherry")
        # 连接人设（conn.prompt）为空时的兜底人设；两者皆空则不发 instructions
        self.instructions = config.get("instructions", "")
        self.auto_start = bool(config.get("auto_start", True))

        self.conn = None
        self.ws = None
        self._uplink = None  # asyncio.Queue：设备 opus/pcm 帧上行缓冲
        self._tasks = []
        self._session_ready = asyncio.Event()
        self._encoder = None  # 回复 PCM → 设备 opus 编码器（open 时按 conn 采样率创建）
        self._decoder = None  # 设备 opus → 16k PCM 解码器

    def _endpoint_url(self) -> str:
        """组装实时端点：配置了 workspace_id 走业务空间域名，否则走通用域名。"""
        query = f"?model={self.model}"
        if self.workspace_id:
            return (
                f"wss://{self.workspace_id}.{self.region}.maas.aliyuncs.com"
                f"/api-ws/v1/realtime{query}"
            )
        return f"wss://dashscope.aliyuncs.com/api-ws/v1/realtime{query}"

    def _build_session_update(self) -> dict:
        """组装 session.update 会话参数（人设注入 + 文本/音频双模态）。

        人设来源：连接人设 conn.prompt（与 LLM 聊天链路同一份，含设备角色
        覆盖），为空时回退配置 instructions；两者皆空不发 instructions 键。
        """
        session = {
            "output_modalities": ["text", "audio"],
            "voice": self.voice,
        }
        instructions = (getattr(self.conn, "prompt", None) or self.instructions or "").strip()
        if instructions:
            session["instructions"] = instructions
        return {"type": "session.update", "session": session}

    async def open_audio_channels(self, conn):
        self.conn = conn
        # 上行缓冲：限制积压防止网络抖动时内存无限增长（满则丢帧）
        self._uplink = asyncio.Queue(maxsize=100)
        self._session_ready = asyncio.Event()
        self._decoder = Decoder(16000, 1)
        self._encoder = OpusEncoderUtils(
            sample_rate=conn.sample_rate, channels=1, frame_size_ms=60
        )

        self._tasks = [
            asyncio.create_task(self._connect_and_run()),
        ]
        logger.bind(tag=TAG).info(
            f"S2S(QwenAudioRealtime) 初始化: model={self.model}, "
            f"voice={self.voice}, sample_rate={conn.sample_rate}"
        )

    def feed_audio(self, conn, audio: bytes):
        """上行音频入口（ASR 消费线程调用）：投递到上行队列，满则丢弃。"""
        if not self.active or self._uplink is None:
            return
        try:
            asyncio.run_coroutine_threadsafe(
                self._put_uplink(audio), self.conn.loop
            )
        except Exception as e:
            logger.bind(tag=TAG).warning(f"S2S 上行音频投递失败: {e}")

    async def _put_uplink(self, audio: bytes):
        if self._uplink.full():
            try:
                self._uplink.get_nowait()  # 挤掉最旧一帧，保实时性
            except asyncio.QueueEmpty:
                pass
        await self._uplink.put(audio)

    async def _connect_and_run(self):
        """建立模型连接，并行跑上行发送与下行接收，断开后自动重连（指数退避）。"""
        backoff = 1
        while not self.conn.stop_event.is_set():
            try:
                headers = {"Authorization": f"Bearer {self.api_key}"}
                async with websockets.connect(
                    self._endpoint_url(),
                    additional_headers=headers,
                    max_size=None,
                    open_timeout=30,
                ) as ws:
                    self.ws = ws
                    # 先启动接收循环再握手：session.updated 需要接收循环消费，
                    # 顺序颠倒会导致握手事件无人读取而死等超时
                    receiver = asyncio.create_task(self._receive_loop(ws))
                    try:
                        await ws.send(json.dumps(self._build_session_update()))
                        await self._wait_session_ready(ws)
                        backoff = 1
                        await self._uplink_loop(ws)
                    finally:
                        receiver.cancel()
                        # 结束握手：不发送 session.finish 会导致最后一段回复丢失
                        await self._finish_session(ws)
            except asyncio.CancelledError:
                raise
            except Exception as e:
                logger.bind(tag=TAG).error(
                    f"S2S 模型连接异常: {e}, 堆栈: {traceback.format_exc()}"
                )
            self.active = False
            self._session_ready.clear()
            if self.conn.stop_event.is_set():
                break
            logger.bind(tag=TAG).warning(f"S2S 连接断开，{backoff}s 后重连")
            await asyncio.sleep(backoff)
            backoff = min(backoff * 2, 30)

    async def _wait_session_ready(self, ws):
        """等待 session.updated，超时视为握手失败。"""
        try:
            await asyncio.wait_for(self._session_ready.wait(), timeout=15)
        except asyncio.TimeoutError:
            raise RuntimeError("session.update 握手超时（未收到 session.updated）")

    async def _uplink_loop(self, ws):
        """消费上行队列：opus 解码为 16k PCM 后 base64 推送到模型。"""
        while True:
            audio = await self._uplink.get()
            if audio is None:  # 停止哨兵
                break
            try:
                if self.conn.audio_format == "pcm":
                    pcm = audio
                else:
                    pcm = self._decoder.decode(audio, 960)
                if not pcm:
                    continue
                await ws.send(
                    json.dumps(
                        {
                            "type": "input_audio_buffer.append",
                            "audio": base64.b64encode(pcm).decode("ascii"),
                        }
                    )
                )
            except websockets.ConnectionClosed:
                raise
            except Exception as e:
                logger.bind(tag=TAG).warning(f"S2S 上行帧处理失败: {e}")

    async def _receive_loop(self, ws):
        """下行事件循环：语音回复入队 / barge-in 打断 / 轮次收尾。

        纯语音模式：回复文本与转写文本事件一律忽略，不产生任何文本下发。
        """
        try:
            async for message in ws:
                event = json.loads(message)
                etype = event.get("type", "")
                if etype == "session.updated":
                    self.active = True
                    self._session_ready.set()
                    logger.bind(tag=TAG).info("S2S 会话就绪（session.updated）")
                elif etype == "session.finished":
                    logger.bind(tag=TAG).info("S2S 会话已结束（session.finished）")
                    break
                elif etype == "input_audio_buffer.speech_started":
                    # 模型侧检出用户开口：打断当前播放，回到聆听态（barge-in）
                    await self._interrupt_current_playback()
                elif etype == "response.audio.delta":
                    self._handle_audio_delta(event.get("delta", ""))
                elif etype == "response.done":
                    # 一轮语音回复结束：复位首发标记，收敛播放状态
                    self._opus_started = False
                    self._push_tts_queue(SentenceType.LAST, None, None)
                elif etype == "error":
                    logger.bind(tag=TAG).error(f"S2S 模型错误事件: {event}")
        except websockets.ConnectionClosed:
            logger.bind(tag=TAG).warning("S2S 模型连接被关闭")
            raise

    async def _interrupt_current_playback(self):
        """barge-in：复用设备打断语义（清播放队列 + 下发 tts stop + 复位说话态）。"""
        self._opus_started = False
        try:
            await handleAbortMessage(self.conn)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"S2S barge-in 打断失败: {e}")

    def _handle_audio_delta(self, delta_b64: str):
        """回复语音分片：24k PCM → 设备采样率 → opus → TTS 下发队列。"""
        try:
            pcm = base64.b64decode(delta_b64)
            if not pcm:
                return
            pcm = resample_pcm16(pcm, 24000, self.conn.sample_rate)
            self._encoder.encode_pcm_to_opus_stream(
                pcm, False, self._push_opus_frame
            )
        except Exception as e:
            logger.bind(tag=TAG).warning(f"S2S 回复语音分片处理失败: {e}")

    def _push_opus_frame(self, opus_packet: bytes):
        # 首个 opus 包先放 FIRST 触发发送器初始化（sentence_start 无文本时不下发）
        if not getattr(self, "_opus_started", False):
            self._opus_started = True
            self._push_tts_queue(SentenceType.FIRST, None, None)
        self._push_tts_queue(SentenceType.MIDDLE, opus_packet, None)

    def _push_tts_queue(self, sentence_type, opus_data, text):
        """复用 TTS 下发通路（音频播放线程 + sendAudioMessage 流控）。"""
        self.conn.tts.tts_audio_queue.put(
            (sentence_type, opus_data, text, None)
        )

    async def _finish_session(self, ws):
        """结束握手：发 session.finish，短暂等待 session.finished 后关闭。"""
        try:
            await ws.send(json.dumps({"type": "session.finish"}))
            await asyncio.wait_for(
                ws.recv(), timeout=3
            )  # 等待 session.finished（忽略具体事件）
        except Exception as e:
            logger.bind(tag=TAG).debug(f"S2S 结束握手异常（忽略）: {e}")

    async def close(self):
        """资源清理：置哨兵 → 关闭模型连接 → 取消任务。"""
        self.active = False
        if self._uplink is not None:
            await self._put_uplink(None)
        if self.ws is not None:
            try:
                await self.ws.close()
            except Exception as e:
                logger.bind(tag=TAG).debug(f"关闭 S2S 连接异常（忽略）: {e}")
        for task in self._tasks:
            task.cancel()
        self._decoder = None
        self._encoder = None
