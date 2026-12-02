import asyncio
import json

from config.logger import setup_logging
from core.utils.opus_encoder_utils import OpusEncoderUtils
# 下行音频帧 v3 封装（type|route|payload_size|payload）：给睡眠音乐帧打 SLEEP_MUSIC_ROUTE_ID
# 路由，供设备 transport 按 route 分流（xiaozhi-server F-2）。
from core.handle.sendAudioHandle import build_audio_frame

TAG = __name__

# 起播突发包数（约 1s @60ms 帧）：作为设备端预缓冲，抗后续网络抖动
PREBUFFER_BURST_PACKETS = 16
# 睡眠音乐默认帧时长（ms），与设备端 OPUS_FRAME_DURATION_MS 一致
MUSIC_FRAME_DURATION_MS = 60

# 睡眠音乐帧的音频路由 id（20261021_sleep-mode 二次回流，xiaozhi-server F-2）。
#
# 与小智对话/语音（route 0）区分：服务端把睡眠音乐帧打成带路由的 v3 帧
# （type|route|payload_size|payload），设备 transport 按 route 把音乐帧分发到
# 独立的睡眠音频管线，实现「跟小智一样、从 transport 按类型分流」。
# 取值须与设备端 framework/message/include/audio_route.h 的 kAudioRouteSleepMusic
# 严格一致，否则设备端该 route 无订阅者、帧被丢弃。
#
# 注：这同时修复既有问题——服务端 hello 已无条件声明 audio_route=True，设备按 v3
# 解析下行二进制；此前本泵裸发 Opus（无 4 字节头），首字节非 0 会被 ParseAudioFrame
# 判为非音频帧丢弃，音乐实际播不出来。
SLEEP_MUSIC_ROUTE_ID = 2


class SleepMusicPump:
    """睡眠音乐实时转码泵（specs/sleep REQ-7/REQ-16）。

    ffmpeg（-stream_loop -1 循环输入）解码音乐源文件（mp3 等）为 PCM(16k/mono/s16le) 流，
    经 OpusEncoderUtils 编码为与 TTS 一致参数的 Opus 帧，
    起播突发预缓冲后按帧时长实时下发到设备 WebSocket。
    单段音乐播完自动从头续播（REQ-16），持续供流直到会话被停止。

    生命周期：
        start()  发 music start 信令 → 起转码循环（循环播发，不因曲终结束）
        pause()  对话 duck：转码循环挂起（ffmpeg 随管道写满自然阻塞，可续）
        resume() 对话结束：转码循环恢复
        stop()   取消循环、终止 ffmpeg、发 music stop 信令
    """

    def __init__(self, conn, music_path: str, scene_id: str):
        self.conn = conn
        self.music_path = music_path
        self.scene_id = scene_id
        self.logger = setup_logging()
        self.sample_rate = int(getattr(conn, "sample_rate", 16000))
        self.frame_ms = MUSIC_FRAME_DURATION_MS
        self.frame_bytes = int(self.sample_rate * self.frame_ms / 1000) * 2  # s16le 单声道

        self.proc = None
        self.task = None
        self.stopped = False
        self.paused = asyncio.Event()
        self.paused.set()  # 未暂停
        self.encoder = None
        self._sent_packets = 0

    # ---------- 信令 ----------

    async def _send_json(self, payload: dict):
        try:
            await self.conn.websocket.send(json.dumps(payload))
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"发送音乐信令失败: {e}")

    # ---------- 生命周期 ----------

    async def start(self):
        if self.conn.conn_from_mqtt_gateway:
            raise RuntimeError("MQTT 网关连接不支持音乐流下发")
        if self.task is not None and not self.task.done():
            return  # 已在运行
        self.stopped = False
        self.encoder = OpusEncoderUtils(self.sample_rate, 1, self.frame_ms)
        self.proc = await asyncio.create_subprocess_exec(
            "ffmpeg", "-hide_banner", "-loglevel", "quiet",
            # specs/sleep REQ-16：-stream_loop -1 无限循环输入，单段音乐播完无缝续播，
            # 持续供流直到会话被停止（定时到时/手动/语音/按键/断连）。修复"单段播完即停声"
            # （如 rain.mp3 仅 90s，远短于常见睡眠时长 15~60 分钟）。须置于 -i 之前作为输入选项。
            "-stream_loop", "-1",
            "-i", self.music_path,
            "-f", "s16le", "-acodec", "pcm_s16le",
            "-ac", "1", "-ar", str(self.sample_rate),
            "-",
            stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.DEVNULL,
        )
        await self._send_json({
            "type": "music", "state": "start", "scene_id": self.scene_id,
            "sample_rate": self.sample_rate, "frame_duration": self.frame_ms,
        })
        self.task = asyncio.create_task(self._transcode_loop())
        self.logger.bind(tag=TAG).info(
            f"睡眠音乐泵启动 scene={self.scene_id} rate={self.sample_rate} path={self.music_path}"
        )

    def pause(self):
        self.paused.clear()

    def resume(self):
        self.paused.set()

    async def stop(self):
        if self.stopped:
            return
        self.stopped = True
        self.paused.set()  # 唤醒可能挂起的循环以便退出
        if self.task and not self.task.done():
            self.task.cancel()
            try:
                await self.task
            except (asyncio.CancelledError, Exception):
                pass
            self.task = None
        if self.proc and self.proc.returncode is None:
            try:
                self.proc.terminate()
                try:
                    await asyncio.wait_for(self.proc.wait(), timeout=3)
                except asyncio.TimeoutError:
                    self.proc.kill()
                    await self.proc.wait()
            except ProcessLookupError:
                pass
        self.proc = None
        if self.encoder:
            self.encoder.close()
            self.encoder = None
        await self._send_json({"type": "music", "state": "stop"})
        self.logger.bind(tag=TAG).info(f"睡眠音乐泵停止 scene={self.scene_id} sent={self._sent_packets}")

    # ---------- 转码循环 ----------

    async def _transcode_loop(self):
        """ffmpeg stdout → Opus 帧 → 起播突发 + 实时 paced 下发。"""
        buffer = b""
        next_send_time = None
        try:
            while not self.stopped:
                # 对话 duck：挂起等待恢复（不取消 ffmpeg）
                await self.paused.wait()

                chunk = await self.proc.stdout.read(8192)
                if not chunk:
                    # REQ-16 后 -stream_loop -1 正常情况下不 EOF；此处仅源文件解码失败/不可循环
                    break
                buffer += chunk

                if self.encoder is None:
                    break
                packets = []
                self.encoder.encode_pcm_to_opus_stream(
                    buffer, end_of_stream=False,
                    callback=lambda pkt: packets.append(pkt),
                )
                # encoder 内部会保留不足一帧的余量；但 read 粒度下 buffer 引用需重置：
                # encode_pcm_to_opus_stream 返回后余量保存在 encoder.buffer，无需本地保留
                buffer = b""

                for pkt in packets:
                    await self.paused.wait()
                    if self.stopped:
                        return
                    if self._sent_packets < PREBUFFER_BURST_PACKETS:
                        # 起播突发：立即发送，构建设备端预缓冲
                        # 打睡眠路由（v3 帧头），设备按 route 分流到独立睡眠音频管线
                        await self.conn.websocket.send(
                            build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)
                        )
                    else:
                        # 实时 paced：按帧时长节拍发送（漂移校正）
                        now = asyncio.get_event_loop().time()
                        if next_send_time is None:
                            next_send_time = now
                        if next_send_time > now:
                            await asyncio.sleep(next_send_time - now)
                        await self.conn.websocket.send(
                            build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)
                        )
                        next_send_time += self.frame_ms / 1000.0
                    self._sent_packets += 1
        except asyncio.CancelledError:
            raise
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"睡眠音乐转码循环异常: {e}")
        finally:
            self.logger.bind(tag=TAG).debug(
                f"睡眠音乐转码循环退出 scene={self.scene_id} sent={self._sent_packets}"
            )
