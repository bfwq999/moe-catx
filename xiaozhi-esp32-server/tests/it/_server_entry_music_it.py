# -*- coding: utf-8 -*-
"""音乐 IT 服务端进程入口（测试基建，非生产代码；music-playback T-8 / IT-3~IT-5）。

装配同构声明（integration-test.md IP-3/IP-4「真实链路档」观测点）：
  服务端进程 = 真实 `app.main()` 全栈（18200 设备 WS / 18203 HTTP / 真实组件装配），
  本入口只在进程启动早期安装**纯观测钩子**（不改任何生产行为、零生产文件改动）：
    ① ConnectionHandler._route_message 包一层计数——设备上行二进制音频帧
      （服务端真实收包计数，IT-4① 上行静默断言的判据面；文本消息不重复记录，
        既有 DEBUG [WS上行] 日志已覆盖）；
    ② build_audio_frame 包一层记录——服务端下行音频帧的路由值与时刻
      （route-3 音乐帧 / route-0 对话帧，IT-3② 路由隔离断言的服务端计数面）；
    ③ ChatMusicPump._send_json 包一层记录——music_playback start/stop 信令
      下发的精确时刻与载荷（IT-3③④ / IT-5① 时序锚点）。
  钩子只追加记录（JSONL 落盘 evidence 目录），不拦截、不修改、不吞异常。
"""
import asyncio
import json
import sys
import time
from pathlib import Path

SERVER_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(SERVER_ROOT))

EVIDENCE_DIR = Path(sys.argv[1]) if len(sys.argv) > 1 else SERVER_ROOT / "data" / "it_evidence" / "music"
RECORDS_PATH = EVIDENCE_DIR / "server_observations.jsonl"


def _record(obj: dict) -> None:
    """纯观测记录：JSONL 追加（失败静默，不影响生产行为）。"""
    try:
        with open(RECORDS_PATH, "a", encoding="utf-8") as f:
            f.write(json.dumps({"ts": time.time(), **obj}, ensure_ascii=False) + "\n")
    except Exception:
        pass


# ── 钩子①：设备上行二进制帧计数（服务端真实收包）──────────────────────────────
import core.connection as _conn_mod  # noqa: E402

_orig_route_message = _conn_mod.ConnectionHandler._route_message


async def _route_message_hook(self, message):
    if isinstance(message, (bytes, bytearray)):
        _record({
            "kind": "uplink_audio",
            "device_id": getattr(self, "device_id", None),
            "size": len(message),
        })
    return await _orig_route_message(self, message)


_conn_mod.ConnectionHandler._route_message = _route_message_hook

# ── 钩子②：下行音频帧路由记录（route-0 对话 / route-3 聊天音乐 / route-2 睡眠音乐）──
import core.handle.sendAudioHandle as _sah  # noqa: E402
import core.handle.chatMusicPump as _cmp  # noqa: E402

_orig_build_audio_frame = _sah.build_audio_frame


def _build_audio_frame_hook(opus_packet, route_id=0):
    frame = _orig_build_audio_frame(opus_packet, route_id)
    _record({"kind": "downlink_frame", "route": route_id, "size": len(frame)})
    return frame


# sendAudio 模块内引用 + chatMusicPump 的 from-import 引用都要覆盖（同一函数两处绑定）
_sah.build_audio_frame = _build_audio_frame_hook
_cmp.build_audio_frame = _build_audio_frame_hook

# ── 钩子③：music_playback 信令下发记录（精确时刻 + 载荷）──────────────────────
_orig_pump_send_json = _cmp.ChatMusicPump._send_json


async def _pump_send_json_hook(self, payload):
    _record({"kind": "music_signal", "payload": payload})
    return await _orig_pump_send_json(self, payload)


_cmp.ChatMusicPump._send_json = _pump_send_json_hook

# ── 真实服务端全栈（生产入口原样执行）─────────────────────────────────────────
import app  # noqa: E402

asyncio.run(app.main())
