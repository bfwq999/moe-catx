# -*- coding: utf-8 -*-
"""tts stop 后回声窗（20261124_self-echo-loop · AC-164 / DEC-1 / DEC-2）。

背景（真机复盘 2026-11-24）：tts stop 后设备 mic 里仍有回声尾/混响（板级增益恢复过早
时被放大到饱和），服务端 auto 模式 VAD 起音 → ASR 把回声尾识别成用户语音（「导致现在
有点忙」/「是现在有点忙」）→ 同句重播死循环。

口径（DEC-2 已裁定，仅压起音边沿）：
- 回声窗（ECHO_WINDOW_MS=1200ms）内 VAD **帧级判定与 asr_audio 缓冲积累不受影响**
  （is_vad 返回值照常，AC-158 连续性口径零变更）；
- 仅判停状态 client_have_voice 不置位 → 不判停、不提交 stt、不开新话轮；
- 窗满后判定恢复正常，窗内持续语音窗满后正常命中（前段由既有 10 帧预卷保留）。
"""

import time

# 回声窗时长（ms，DEC-1 已裁定；常量承载可调）。
ECHO_WINDOW_MS = 1200


def mark_tts_stop(conn, now_ms=None):
    """下发 tts stop 时记录回声窗起点（sendAudioHandle.send_tts_message stop 分支调用）。"""
    conn.last_tts_stop_ms = time.time() * 1000 if now_ms is None else now_ms


def suppress_new_turn(conn, now_ms=None):
    """是否处于回声窗内（True=窗内，判停状态 client_have_voice 不置位、不开新话轮）。

    未记录 tts stop（新会话/从未播报）返回 False——行为与现状一致。
    """
    last_stop = getattr(conn, "last_tts_stop_ms", None)
    if not last_stop:
        return False
    now = time.time() * 1000 if now_ms is None else now_ms
    return (now - last_stop) < ECHO_WINDOW_MS
