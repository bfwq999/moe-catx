import asyncio
import json
import time

from config.logger import setup_logging
from core.utils.opus_encoder_utils import OpusEncoderUtils
# 下行音频帧 v3 封装（type|route|payload_size|payload）：给聊天态音乐帧打独立路由，
# 供设备 transport 按 route 分流（specs/music-playback server-api C-1）。
from core.handle.sendAudioHandle import build_audio_frame

TAG = __name__

# 起播突发包数（约 1s @60ms 帧）：作为设备端预缓冲，抗后续网络抖动（形态对齐睡眠泵）
PREBUFFER_BURST_PACKETS = 16
# 聊天态音乐默认帧时长（ms），与设备端 OPUS_FRAME_DURATION_MS 一致
MUSIC_FRAME_DURATION_MS = 60

# 聊天态音乐帧的音频路由 id（specs/music-playback data-model.md §1）。
#
# 与睡眠音乐帧路由（SLEEP_MUSIC_ROUTE_ID = 2）互不共用、与小智对话（route 0）隔离；
# 取值须与设备端音乐组件的订阅路由严格一致，否则该 route 无订阅者、帧被安全丢弃。
CHAT_MUSIC_ROUTE_ID = 3

# 泵状态机（data-model.md §3）：idle → pending（等待引导语清空）→ playing → stopped
STATE_IDLE = "idle"
STATE_PENDING = "pending"
STATE_PLAYING = "playing"
STATE_STOPPED = "stopped"

# stop 信令 reason 枚举（data-model.md §1，冻结字段值）：
#   finished   曲目播完（泵自终，触发器 1）
#   interrupted 打断受理 / 唤醒受理（触发器 2 / 3）
#   replaced   替换点歌（触发器 4）
#   error      起播失败清理（C-1 错误语义）
REASON_FINISHED = "finished"
REASON_INTERRUPTED = "interrupted"
REASON_REPLACED = "replaced"
REASON_ERROR = "error"
STOP_REASONS = (REASON_FINISHED, REASON_INTERRUPTED, REASON_REPLACED, REASON_ERROR)


class ChatMusicPump:
    """聊天态音乐实时转码泵（specs/music-playback server-api C-1/C-2）。

    ffmpeg 解码本地音乐源文件（mp3/wav 等）为 PCM(16k/mono/s16le) 流，经 OpusEncoderUtils
    编码为与 TTS 一致参数的 Opus 帧，起播突发预缓冲后按帧时长实时下发到设备 WebSocket，
    全部帧打 CHAT_MUSIC_ROUTE_ID 独立路由（v3 帧）。与睡眠泵结构同构但代码独立：
    不 import 睡眠泵、不抽公共基类（避免动已验证 sleep 链路）。

    生命周期（状态机 idle → pending → playing → stopped）：
        __init__()    idle（受理层创建）
        mark_pending() pending（等待引导语 TTS 音频队列清空；等待期被打断/替换即取消）
        start()       playing：发 music_playback start 信令 → 起 ffmpeg 解码与泵送循环
        stop(reason)  触发器 1~4 命中：终止泵 + 清理子进程 + 按 reason 下发 stop 信令
        close()       触发器 5（连接关闭）：静默清理，不下发信令（对端已失联）

    信令契约（data-model.md §1，字段逐字一致）：
        start: {"type":"music_playback","state":"start","track":<呈现名>,"session_id":<会话>}
        stop:  {"type":"music_playback","state":"stop","reason":<finished|interrupted|replaced|error>}
    未起播过（未下发过 start 信令）的泵终止时不下发任何音乐信令（等待期取消语义）。
    """

    def __init__(self, conn, music_path: str, track: str):
        self.conn = conn
        self.music_path = music_path
        self.track = track
        self.logger = setup_logging()
        self.sample_rate = int(getattr(conn, "sample_rate", 16000))
        self.frame_ms = MUSIC_FRAME_DURATION_MS
        self.frame_bytes = int(self.sample_rate * self.frame_ms / 1000) * 2  # s16le 单声道

        self.state = STATE_IDLE
        self.stop_reason = None
        self.stopped = False
        self._start_signaled = False  # 是否已下发 start 信令（未起播的终止静默处理）
        self.proc = None
        self.task = None
        self.encoder = None
        self._sent_packets = 0

    # ---------- 信令 ----------

    async def _send_json(self, payload: dict):
        try:
            await self.conn.websocket.send(json.dumps(payload, ensure_ascii=False))
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"发送音乐信令失败: {e}")

    # ---------- 生命周期 ----------

    def mark_pending(self):
        """idle → pending：进入"等待引导语 TTS 音频队列清空"阶段（受理层定序编排）。"""
        if self.state == STATE_IDLE and not self.stopped:
            self.state = STATE_PENDING

    async def start(self):
        """pending → playing：发 start 信令、起 ffmpeg 解码子进程与泵送循环。

        仅允许 pending 态进入一次；已停止 / 已起播为空操作（幂等）。
        """
        if self.stopped or self.state != STATE_PENDING:
            return
        if self.conn.conn_from_mqtt_gateway:
            raise RuntimeError("MQTT 网关连接不支持音乐流下发")
        self.state = STATE_PLAYING
        self.encoder = OpusEncoderUtils(self.sample_rate, 1, self.frame_ms)
        self.proc = await asyncio.create_subprocess_exec(
            "ffmpeg", "-hide_banner", "-loglevel", "quiet",
            "-i", self.music_path,
            "-f", "s16le", "-acodec", "pcm_s16le",
            "-ac", "1", "-ar", str(self.sample_rate),
            "-",
            stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.DEVNULL,
        )
        # 起播前置信令（data-model.md §1 字段逐字一致，无多余字段）
        await self._send_json({
            "type": "music_playback",
            "state": "start",
            "track": self.track,
            "session_id": getattr(self.conn, "session_id", ""),
        })
        self._start_signaled = True
        self.task = asyncio.create_task(self._run())
        self.logger.bind(tag=TAG).info(
            f"聊天音乐泵启动 track={self.track} rate={self.sample_rate} path={self.music_path}"
        )

    async def stop(self, reason: str):
        """泵终止（触发器 1~4，幂等）：置停止标志 → 泵送循环退出 → 子进程回收 →
        按 reason 下发 stop 信令。reason 按触发器映射（data-model.md §1 枚举）。"""
        if reason not in STOP_REASONS:
            raise ValueError(f"非法的停泵 reason: {reason}")
        if self.stopped:
            return  # 幂等：已停止的泵重复触发为空操作，不覆盖首次原因、不重复下发信令
        self.stopped = True
        self.stop_reason = reason
        self.state = STATE_STOPPED
        await self._cleanup()
        if self._start_signaled:
            await self._send_json({
                "type": "music_playback",
                "state": "stop",
                "reason": reason,
            })
        self.logger.bind(tag=TAG).info(
            f"聊天音乐泵停止 track={self.track} reason={reason} sent={self._sent_packets}"
        )

    async def close(self):
        """连接关闭兜底（触发器 5）：静默清理，不下发信令（对端已失联）。"""
        if self.stopped:
            return
        self.stopped = True
        self.stop_reason = None
        self.state = STATE_STOPPED
        await self._cleanup()
        self.logger.bind(tag=TAG).info(
            f"聊天音乐泵随连接关闭静默清理 track={self.track} sent={self._sent_packets}"
        )

    async def _cleanup(self):
        """取消泵送任务、回收 ffmpeg 子进程、释放编码器；清理失败只记日志不抛出。"""
        current = asyncio.current_task()
        if self.task and not self.task.done() and self.task is not current:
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
            try:
                self.encoder.close()
            except Exception as encoder_err:
                self.logger.bind(tag=TAG).warning(f"释放音乐编码器失败: {encoder_err}")
            self.encoder = None

    # ---------- 转码循环 ----------

    async def _run(self):
        """泵送任务外壳：正常 EOF → 曲目播完 finished；解码失败 → error（C-1 错误语义）。"""
        try:
            await self._transcode_loop()
            # stdout EOF：核对 ffmpeg 退出码——0 为曲目播完，非 0 为解码失败
            rc_code = 0
            if self.proc is not None:
                try:
                    rc_code = await asyncio.wait_for(self.proc.wait(), timeout=5)
                except asyncio.TimeoutError:
                    rc_code = -1
            if not self.stopped:
                await self.stop(REASON_FINISHED if rc_code == 0 else REASON_ERROR)
        except asyncio.CancelledError:
            raise
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"聊天音乐泵转码循环异常: {e}")
            if not self.stopped:
                try:
                    await self.stop(REASON_ERROR)
                except Exception as stop_err:
                    self.logger.bind(tag=TAG).warning(f"异常停泵清理失败: {stop_err}")

    async def _send_frame(self, pkt: bytes):
        """下发单帧 v3 音乐帧并刷新连接活动时间戳。

        与 TTS 下行同一单一机制（sendAudioHandle 逐包刷新 last_activity_time）：
        聊天音乐播放即"设备正在体验的下行活动"，闲置 byebye 只看时间戳、
        无需为音乐态新增任何豁免开关（20261129 真机复盘：播放中被 30s byebye
        下发 listen stop 强制切回 idle）。播完曲目后计时自然从最后一帧起算。
        """
        await self.conn.websocket.send(build_audio_frame(pkt, CHAT_MUSIC_ROUTE_ID))
        self.conn.last_activity_time = time.time() * 1000

    async def _transcode_loop(self):
        """ffmpeg stdout → Opus 帧 → 起播突发 + 实时 paced 下发（独立 route-3 v3 帧）。"""
        buffer = b""
        next_send_time = None
        while not self.stopped:
            if self.proc is None or self.proc.stdout is None or self.encoder is None:
                break
            chunk = await self.proc.stdout.read(8192)
            if not chunk:
                break
            buffer += chunk

            packets = []
            self.encoder.encode_pcm_to_opus_stream(
                buffer, end_of_stream=False,
                callback=lambda pkt: packets.append(pkt),
            )
            # encoder 内部保留不足一帧的余量；本地 buffer 引用无需保留
            buffer = b""

            for pkt in packets:
                if self.stopped:
                    return
                if self._sent_packets < PREBUFFER_BURST_PACKETS:
                    # 起播突发：立即发送，构建设备端预缓冲
                    await self._send_frame(pkt)
                else:
                    # 实时 paced：按帧时长节拍发送（漂移校正）
                    now = asyncio.get_event_loop().time()
                    if next_send_time is None:
                        next_send_time = now
                    if next_send_time > now:
                        await asyncio.sleep(next_send_time - now)
                    if self.stopped:
                        return
                    await self._send_frame(pkt)
                    next_send_time += self.frame_ms / 1000.0
                self._sent_packets += 1
