"""tests/test_sleep_theme_push.py — 睡眠主题包下发与音乐帧路由（xiaozhi-server）。

覆盖（20261021_sleep-mode 增轮，xiaozhi-server F-1 / F-2）：

F-1 主题包托管与主动推送
    AC-1  update_sleep_theme 工具存在；url 必填，空/非法 url 拒绝下发
    AC-2  GET /xiaozhi/sleep/list 每项含 theme_pack_url（指向 download 路由）
    AC-3  推送报文结构：{"type":"xiaozhi","action":"update_sleep_theme","url":...,
          "session_id":...}（与设备侧按 action 分发的解析一致）

F-2 睡眠音乐帧路由标记
    AC-1  音乐帧经 build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID) 封装（不再裸发）
    AC-2  SLEEP_MUSIC_ROUTE_ID 取值与设备端 kAudioRouteSleepMusic 一致
    AC-3  既有 voice/route 0 帧不受影响（默认 route 仍为 0）
"""

import asyncio
import json
from types import SimpleNamespace

import pytest

from core.handle.sendAudioHandle import build_audio_frame
from core.handle.sleepMusicPump import SLEEP_MUSIC_ROUTE_ID
from core.utils.textUtils import send_xiaozhi
from plugins_func.functions.update_sleep_theme import (
    is_valid_theme_url,
    update_sleep_theme,
    update_sleep_theme_function_desc,
)


# ── F-1 AC-1：工具注册与 url 校验 ────────────────────────────────────────────

def test_tool_descriptor_registered():
    """工具名与参数 schema 就位（url 必填）。"""
    assert update_sleep_theme_function_desc["function"]["name"] == "update_sleep_theme"
    params = update_sleep_theme_function_desc["function"]["parameters"]
    assert params["required"] == ["url"]
    assert "url" in params["properties"]


@pytest.mark.parametrize(
    "url,expected",
    [
        ("https://example.com/sleep/rain.stpk", True),
        ("http://192.168.1.10:8003/xiaozhi/sleep/download/rain/", True),
        (None, False),
        ("", False),
        ("   ", False),
        ("ftp://example.com/a.stpk", False),
        ("example.com/a.stpk", False),
    ],
)
def test_is_valid_theme_url(url, expected):
    """url 校验纯函数：仅接受 http(s) 绝对地址。"""
    assert is_valid_theme_url(url) is expected


def test_update_sleep_theme_rejects_invalid_url():
    """空/非法 url 直接拒绝下发，不下发任何报文。"""
    conn = SimpleNamespace(loop=SimpleNamespace(is_running=lambda: True))
    for bad in (None, "", "ftp://x/a.stpk"):
        resp = update_sleep_theme(conn, bad)
        assert resp.result == "url 非法"


# ── F-1 AC-3：推送报文结构 ──────────────────────────────────────────────────

class _FakeWebSocket:
    def __init__(self):
        self.sent = []

    async def send(self, text):
        self.sent.append(text)


def test_send_xiaozhi_sleep_theme_message_structure():
    """action=update_sleep_theme 的报文结构（与设备侧解析一致）。"""
    ws = _FakeWebSocket()
    conn = SimpleNamespace(websocket=ws, session_id="sess-1")

    asyncio.run(send_xiaozhi(conn, "https://h/sleep/rain.stpk",
                             action="update_sleep_theme"))

    assert len(ws.sent) == 1
    msg = json.loads(ws.sent[0])
    assert msg["type"] == "xiaozhi"
    assert msg["action"] == "update_sleep_theme"
    assert msg["url"] == "https://h/sleep/rain.stpk"
    assert msg["session_id"] == "sess-1"


def test_send_xiaozhi_default_action_unchanged():
    """既有数字人推送（默认 action=update）不受睡眠增量影响（AC-3 回归面）。"""
    ws = _FakeWebSocket()
    conn = SimpleNamespace(websocket=ws, session_id="s")

    asyncio.run(send_xiaozhi(conn, "https://h/emote.bin"))

    msg = json.loads(ws.sent[0])
    assert msg["action"] == "update"


# ── 清单基址端口：以 server.http_port 为准（实测发现并修复）──────────────────

def test_sleep_base_url_port_follows_http_port(monkeypatch):
    """theme_pack_url 的端口须取 server.http_port，而非 vision_url 的端口。

    背景（2026-10-23 实测）：vision_url 与 http_port 分属不同配置项，端口可能
    不一致；若直接用 vision_url 端口，设备会连错端口而下不了主题包。
    """
    import core.api.sleep_handler as sh

    monkeypatch.setattr(
        sh, "get_vision_url", lambda cfg: "http://192.168.1.3:8003/mcp/vision/explain"
    )
    handler = sh.SleepHandler({"server": {"http_port": 8004}}, None)
    assert handler._get_sleep_base_url() == (
        "http://192.168.1.3:8004/xiaozhi/sleep/download"
    )


def test_sleep_base_url_without_port_config(monkeypatch):
    """未配 http_port 时退回 vision_url 端口（不炸）。"""
    import core.api.sleep_handler as sh

    monkeypatch.setattr(
        sh, "get_vision_url", lambda cfg: "http://192.168.1.3:8003/mcp/vision/explain"
    )
    handler = sh.SleepHandler({"server": {}}, None)
    assert handler._get_sleep_base_url() == (
        "http://192.168.1.3:8003/xiaozhi/sleep/download"
    )


# ── F-2 AC-1/AC-2：睡眠音乐帧路由标记 ───────────────────────────────────────

def test_sleep_music_route_id_value():
    """路由取值：非零（与 route 0 小智对话区分），且与设备端常量一致。"""
    assert SLEEP_MUSIC_ROUTE_ID != 0
    # 设备端 framework/message/include/audio_route.h 的 kAudioRouteSleepMusic
    assert SLEEP_MUSIC_ROUTE_ID == 2


def test_sleep_music_frame_is_routed():
    """音乐帧经 build_audio_frame 封装：type=0 / route=睡眠路由 / 长度大端。"""
    payload = bytes(i % 256 for i in range(120))
    frame = build_audio_frame(payload, SLEEP_MUSIC_ROUTE_ID)

    assert frame[0] == 0x00                      # OPUS 类型
    assert frame[1] == SLEEP_MUSIC_ROUTE_ID      # 睡眠路由
    assert frame[2:4] == (120).to_bytes(2, "big")
    assert frame[4:] == payload
    assert len(frame) == 4 + len(payload)


# ── F-2 AC-3：voice/route 0 不受影响 ────────────────────────────────────────

def test_voice_route_zero_unchanged():
    """既有语音/对话帧仍走默认 route 0（本需求不改动既有发送路径）。"""
    frame = build_audio_frame(b"\x01\x02\x03")
    assert frame == bytes([0x00, 0x00, 0x00, 0x03, 0x01, 0x02, 0x03])


# ── 20261105：self.sleep.start 下发报文携带 theme_pack_url / list_url ──────────

def test_sleep_start_carries_pack_and_list_url(monkeypatch, tmp_path):
    """sleep_handler 经 self.sleep.start 下发时随调携带 theme_pack_url（容器绝对直链）
    与 list_url（清单绝对地址）；设备以 theme_pack_url 为下载地址权威（20261105 纠正）。
    """
    import core.api.sleep_handler as sh

    scene = "rain"
    scene_dir = tmp_path / scene
    scene_dir.mkdir()
    (scene_dir / "manifest.json").write_text("{}")
    (scene_dir / "m.bin").write_text("x")

    handler = sh.SleepHandler({"server": {"http_port": 8004}}, None)
    captured = {}

    async def fake_call_mcp_tool(conn, client, tool, args, **kw):
        captured["tool"] = tool
        captured["args"] = args

    class FakeMcpClient:
        async def is_ready(self):
            return True

    async def fake_resolve(uid):
        return (None, {}, SimpleNamespace(mcp_client=FakeMcpClient()))

    async def fake_stop(c):
        return None

    monkeypatch.setattr(handler, "_current_user_id", lambda req: "u1")
    monkeypatch.setattr(handler, "_resolve_scene_dir", lambda sid: (str(scene_dir), None))
    monkeypatch.setattr(handler, "_load_manifest", lambda d: {"music": "m.bin"})
    monkeypatch.setattr(handler, "_resolve_default_device", fake_resolve)
    monkeypatch.setattr(handler, "_stop_local_pump", fake_stop)
    monkeypatch.setattr(sh, "call_mcp_tool", fake_call_mcp_tool)

    class Req:
        match_info = {"scene_id": scene}
        query = {"duration": "30"}

    asyncio.run(handler.handle_play(Req()))

    assert captured.get("tool") == "self.sleep.start"
    args = captured["args"]
    assert args["url"].endswith(f"/{scene}/manifest.json")
    assert args["theme_pack_url"].endswith(f"/{scene}/sleep_{scene}.sltp")
    assert args["list_url"].endswith("/xiaozhi/sleep/list")
    assert args["duration"] == 30
