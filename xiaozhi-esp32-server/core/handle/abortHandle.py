import json
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler
from core.handle.chatMusicPump import REASON_INTERRUPTED
TAG = __name__


async def handleAbortMessage(conn: "ConnectionHandler"):
    conn.logger.bind(tag=TAG).info("Abort message received")
    # 设置成打断状态，会自动打断llm、tts任务
    # REQ-14：用户打断 = 重新交互，撤销待播/已收尾的 byebye 状态
    conn.mark_user_interaction()
    conn.client_abort = True
    conn.clear_queues()
    # 20261123_interrupt-audio-continuity（AC-159）：打断复位 EOU arbiter——打断前残留的
    # 判停状态（voice 计时/中间态/提交窗）不得带入新话轮；已缓冲 asr_audio 不清，
    # barge-in 语音继续走提交链路（F-18「打断不丢新语音」口径延续闭环）。
    arbiter = getattr(conn, "turn_taking", None)
    if arbiter is not None and not getattr(arbiter, "degraded", True):
        try:
            arbiter.reset()
            conn.logger.bind(tag=TAG).info("EOU arbiter reset on abort")
        except Exception as arbiter_err:
            conn.logger.bind(tag=TAG).warning(f"打断复位 EOU arbiter 失败: {arbiter_err}")
    # 聊天态音乐泵停泵联动（music-playback server-api C-2 触发器 2，AC-9）：
    # 打断受理即终止活跃泵（pending 等待期亦取消且不发音乐信令）。
    # 无活跃泵 / 泵已停止时为空操作（幂等）；失败只记日志不阻断既有打断链路。
    pump = getattr(conn, "chat_music_pump", None)
    if pump is not None:
        try:
            await pump.stop(REASON_INTERRUPTED)
        except Exception as pump_err:
            conn.logger.bind(tag=TAG).warning(f"打断受理停止聊天音乐泵失败: {pump_err}")
        conn.chat_music_pump = None
    # 唤醒回应分档快照（20261129_wake-response-policy / AC-190）：在清 client_is_speaking
    # **之前**记录其当前值——播放中被唤醒打断时，detect 受理读取本快照强制走非久别档
    # （实时"我在"、零大模型），即使间隔已超久别阈值。快照为连接内瞬时态：detect 读取
    # 后即清，不落库、不进协议帧。
    conn.was_speaking = bool(conn.client_is_speaking)
    # 打断客户端说话状态
    await conn.websocket.send(
        json.dumps({"type": "tts", "state": "stop", "session_id": conn.session_id})
    )
    conn.clearSpeakStatus()
    conn.logger.bind(tag=TAG).info("Abort message received-end")
