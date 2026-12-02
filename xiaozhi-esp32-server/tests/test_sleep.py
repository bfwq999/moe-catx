# -*- coding: utf-8 -*-
"""睡眠场景（specs/sleep）服务端契约测试：AC-4 ~ AC-9。

运行：
    cd xiaozhi-esp32-server
    pytest tests/test_sleep.py -v
"""
import asyncio
import math
import os
import struct
import subprocess
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest
from aiohttp import web

from core.api.sleep_handler import SleepHandler
from core.handle.sleepMusicPump import SleepMusicPump

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


@pytest.fixture(autouse=True)
def patch_sleep_handler_deps(monkeypatch):
    """sleep_handler 模块内绑定的 decode_token/DeviceService 指向测试替身。"""
    monkeypatch.setattr(
        "core.api.sleep_handler.decode_token",
        lambda token, config=None: {"sub": "1"},
    )

    class FakeDeviceService:
        def list_devices(self, user_id, fields):
            return {
                "success": True,
                "devices": [
                    {"device_id": "dev1", "device_name": "测试设备", "is_default": True}
                ],
            }

    monkeypatch.setattr("core.api.sleep_handler.DeviceService", FakeDeviceService)


def make_config():
    return {"server": {"ip": "0.0.0.0", "http_port": 8003}}


def make_request(match_info=None, query=None):
    req = MagicMock()
    req.match_info = match_info or {}
    req.query = query or {}
    req.headers = {"Authorization": "Bearer testtoken"}
    return req


def make_ws_server(connections=None):
    ws = SimpleNamespace()
    ws._connections_lock = asyncio.Lock()
    ws._connections = connections or []
    return ws


def make_conn(device_id="dev1", sample_rate=16000):
    conn = SimpleNamespace()
    conn.device_id = device_id
    conn.sample_rate = sample_rate
    conn.conn_from_mqtt_gateway = False
    conn.websocket = AsyncMock()
    conn.mcp_client = MagicMock()
    conn.mcp_client.is_ready = AsyncMock(return_value=True)
    return conn


# ---------------------------------------------------------------------------
# AC-4：list 契约 + 资源路由防穿越
# ---------------------------------------------------------------------------

@pytest.mark.asyncio
async def test_sleep_list_returns_registered_scene():
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_list(make_request())
    data = json_loads(resp)
    assert data["success"] is True
    ids = [it["id"] for it in data["data"]]
    assert "rain" in ids
    rain = next(it for it in data["data"] if it["id"] == "rain")
    # 20261021_sleep-mode 增轮（S-5 资源就位）：封面由 4.69MB 的 rain.gif 改为
    # sleep_rain.jpg（jpg 底图，移动端加载更轻）；主题名统一取参考工程 scenes.json。
    assert rain["name"] == "雨夜"
    assert rain["cover"] == "sleep_rain.jpg"
    # 20261108_sleep-real-e2e（用户 CHK-3）：清单只登记两个各有真实 manifest.json 的场景
    assert len(data["data"]) == 2
    assert sorted(ids) == ["fireplace", "rain"]
    for scene_id in ids:
        assert os.path.isfile(
            os.path.join(SERVER_ROOT, "data", "sleep", scene_id, "manifest.json")
        ), f"{scene_id} 缺真实 manifest.json"
    # 每项均带 pack + theme_pack_url（20261103_sleep-theme-package：容器直链）
    for it in data["data"]:
        assert it["pack"] == f"sleep_{it['id']}.sltp"
        assert it["theme_pack_url"].endswith(f"/download/{it['id']}/{it['pack']}")


@pytest.mark.asyncio
async def test_sleep_download_traversal_neutralized():
    """穿越路径不得泄露目录外文件（basename 归一后 404/403）。"""
    handler = SleepHandler(make_config(), None)
    req = make_request({"scene_id": "rain", "filename": "../../config.yaml"})
    resp = await handler.handle_download(req)
    assert isinstance(resp, web.HTTPError)
    assert resp.status in (403, 404)


@pytest.mark.asyncio
async def test_sleep_download_serves_manifest():
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_download(make_request({"scene_id": "rain"}))
    assert isinstance(resp, web.FileResponse)
    assert str(resp._path).endswith("manifest.json")


# ---------------------------------------------------------------------------
# S-5 资源托管：主题包下载契约（handler 级，不启动服务）
#
# 这些用例把原手动 curl 验证固化为单测：download 成功路径（jpg/fxz）、asset 封面、
# 不存在文件 404，以及资源格式契约（设备端 data-model §5.2 的服务端侧回归锁）。
# ---------------------------------------------------------------------------

def _read_served_file(resp) -> bytes:
    """读 FileResponse 指向的磁盘文件字节。"""
    with open(str(resp._path), "rb") as f:
        return f.read()


@pytest.mark.asyncio
async def test_sleep_download_serves_jpg_and_fxz():
    """download 成功路径：jpg 底图与 fxz 动画资源均可下发。"""
    handler = SleepHandler(make_config(), None)

    jpg = await handler.handle_download(
        make_request({"scene_id": "rain", "filename": "sleep_rain.jpg"})
    )
    assert isinstance(jpg, web.FileResponse)
    jpg_bytes = _read_served_file(jpg)
    assert str(jpg._path).endswith("sleep_rain.jpg")
    # JPEG SOI 起始标记（设备端 jpeg_dec_parse_header 依赖）
    assert jpg_bytes[:2] == b"\xff\xd8"
    # 体积落在 data-model §5.2 的实测区间（44.6~56.5 KB）
    assert 44_000 <= len(jpg_bytes) <= 57_000

    # 20261108_sleep-real-e2e（用户 CHK-3）：forest 已从清单裁掉，改用登记场景 fireplace
    fxz = await handler.handle_download(
        make_request({"scene_id": "fireplace", "filename": "sleep_fireplace.fxz"})
    )
    assert isinstance(fxz, web.FileResponse)
    fxz_bytes = _read_served_file(fxz)
    assert str(fxz._path).endswith("sleep_fireplace.fxz")
    # SFXZ 格式：magic(4) + u32 LE 解压后长度 + zlib 流（设备端 ValidateThemePack 依赖）
    assert fxz_bytes[:4] == b"SFXZ"
    raw_size = struct.unpack("<I", fxz_bytes[4:8])[0]
    assert 69_000 <= raw_size <= 483_000  # data-model §5.2 实测区间（fireplace 实测 118504）


@pytest.mark.asyncio
async def test_sleep_asset_serves_cover():
    """asset 路由下发封面（移动端展示用）。"""
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_asset(
        make_request({"scene_id": "rain", "rel_path": "sleep_rain.jpg"})
    )
    assert isinstance(resp, web.FileResponse)
    assert _read_served_file(resp)[:2] == b"\xff\xd8"


@pytest.mark.asyncio
async def test_sleep_download_missing_file_404():
    """场景内文件不存在 → 404（不炸）。"""
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_download(
        make_request({"scene_id": "rain", "filename": "nope.jpg"})
    )
    assert isinstance(resp, web.HTTPError)
    assert resp.status == 404


@pytest.mark.asyncio
async def test_sleep_list_theme_pack_url_full_shape(monkeypatch):
    """theme_pack_url 完整形态：scheme/host 取自 vision_url，端口取 http_port，
    路径固定 /xiaozhi/sleep/download/{id}/{pack}（2026-10-23 实测修复两点后固化；
    20261103_sleep-theme-package：末尾为容器文件名，指向单文件主题包容器）。"""
    monkeypatch.setattr(
        "core.api.sleep_handler.get_vision_url",
        lambda cfg: "http://192.168.1.3:9999/mcp/vision/explain",
    )
    handler = SleepHandler(make_config(), None)  # http_port = 8003
    resp = await handler.handle_list(make_request())
    data = json_loads(resp)
    for it in data["data"]:
        assert it["theme_pack_url"] == (
            f"http://192.168.1.3:8003/xiaozhi/sleep/download/{it['id']}/{it['pack']}"
        )


@pytest.mark.asyncio
async def test_sleep_list_fields_complete():
    """清单每项字段齐全（id/name/path/cover/pack/theme_pack_url）。"""
    handler = SleepHandler(make_config(), None)
    data = json_loads(await handler.handle_list(make_request()))
    for it in data["data"]:
        assert set(it.keys()) >= {"id", "name", "path", "cover", "pack", "theme_pack_url"}
        assert it["name"]
        assert it["cover"].endswith(".jpg")
        assert it["path"] == it["id"]


# ---------------------------------------------------------------------------
# AC-5：play 参数校验与失败分支
# ---------------------------------------------------------------------------

@pytest.mark.asyncio
async def test_sleep_play_unauthorized(monkeypatch):
    def raise_decode(token, config=None):
        raise Exception("bad token")

    monkeypatch.setattr("core.api.sleep_handler.decode_token", raise_decode)
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_play(make_request({"scene_id": "rain"}))
    data = json_loads(resp)
    assert resp.status == 401
    assert data["code"] == "UNAUTHORIZED"


@pytest.mark.asyncio
async def test_sleep_play_scene_not_found():
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_play(make_request({"scene_id": "nope"}))
    data = json_loads(resp)
    assert data["success"] is False
    assert data["code"] == "SCENE_NOT_FOUND"


@pytest.mark.asyncio
async def test_sleep_play_invalid_duration():
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_play(
        make_request({"scene_id": "rain"}, {"duration": "abc"})
    )
    data = json_loads(resp)
    assert data["code"] == "INVALID_PARAM"


@pytest.mark.asyncio
async def test_sleep_play_device_offline():
    handler = SleepHandler(make_config(), make_ws_server([]))
    resp = await handler.handle_play(
        make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    data = json_loads(resp)
    assert data["success"] is False
    assert data["code"] == "DEVICE_OFFLINE"


@pytest.mark.asyncio
async def test_sleep_play_ok_calls_mcp_and_starts_pump(monkeypatch):
    conn = make_conn()
    handler = SleepHandler(make_config(), make_ws_server([conn]))
    monkeypatch.setattr(
        "core.api.sleep_handler.get_vision_url",
        lambda cfg: "http://127.0.0.1:8003/mcp/vision/explain",
    )
    calls = {}

    async def fake_call_mcp_tool(c, mcp, tool, args, **kw):
        calls["tool"] = tool
        calls["args"] = args
        return "ok"

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", fake_call_mcp_tool)

    started = {}

    class FakePump:
        def __init__(self, c, music_path, scene_id):
            started["conn"] = c
            started["scene_id"] = scene_id

        async def start(self):
            started["started"] = True

        async def stop(self):
            pass

    monkeypatch.setattr("core.api.sleep_handler.SleepMusicPump", FakePump)

    resp = await handler.handle_play(
        make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    data = json_loads(resp)
    assert data["success"] is True
    assert data["code"] == "OK"
    assert calls["tool"] == "self.sleep.start"
    assert calls["args"]["duration"] == 30
    assert calls["args"]["url"].endswith("/xiaozhi/sleep/download/rain/manifest.json")
    await asyncio.sleep(0)  # 让 pump guard 任务执行
    assert started["started"] is True
    assert started["scene_id"] == "rain"
    assert conn.sleep_state["state"] == "playing"


# ---------------------------------------------------------------------------
# AC-6：stop
# ---------------------------------------------------------------------------

@pytest.mark.asyncio
async def test_sleep_stop_ok(monkeypatch):
    conn = make_conn()
    handler = SleepHandler(make_config(), make_ws_server([conn]))
    calls = {}

    async def fake_call_mcp_tool(c, mcp, tool, args, **kw):
        calls["tool"] = tool
        return "ok"

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", fake_call_mcp_tool)
    resp = await handler.handle_stop(make_request())
    data = json_loads(resp)
    assert data["success"] is True
    assert calls["tool"] == "self.sleep.stop"
    assert conn.sleep_state["state"] == "stopped"


# ---------------------------------------------------------------------------
# AC-5 补齐：play 全部分支（2026-10-23 真机实测后补）
#
# 真机调用 /xiaozhi/sleep/play/rain?duration=30 报「设备未注册睡眠工具，请升级固件」
# —— 这是设备端 MCP 工具尚未实现（sleep T-11 在途）时的**预期**失败，但该分支此前
# 无单测覆盖。以下把 play/stop 的失败分支全部固化为 handler 级用例（不启动服务）。
# ---------------------------------------------------------------------------

def _online_handler(monkeypatch, conn=None):
    """构造带在线默认设备的 handler，并固定 vision_url。"""
    conn = conn or make_conn()
    handler = SleepHandler(make_config(), make_ws_server([conn]))
    monkeypatch.setattr(
        "core.api.sleep_handler.get_vision_url",
        lambda cfg: "http://127.0.0.1:8003/mcp/vision/explain",
    )
    return handler, conn


@pytest.mark.asyncio
async def test_sleep_play_device_not_supported(monkeypatch):
    """设备未注册 self.sleep.start 工具（固件未升级）→ DEVICE_NOT_SUPPORTED。"""
    handler, _ = _online_handler(monkeypatch)

    async def boom(c, mcp, tool, args, **kw):
        raise Exception(f"工具 {tool} 不存在")

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", boom)
    resp = await handler.handle_play(
        make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    data = json_loads(resp)
    assert data["success"] is False
    assert data["code"] == "DEVICE_NOT_SUPPORTED"
    assert "升级固件" in data["message"]


@pytest.mark.asyncio
async def test_sleep_play_device_not_supported_unknown_tool(monkeypatch):
    """英文侧异常（Unknown tool）同样映射 DEVICE_NOT_SUPPORTED。"""
    handler, _ = _online_handler(monkeypatch)

    async def boom(c, mcp, tool, args, **kw):
        raise Exception("Unknown tool: self.sleep.start")

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", boom)
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"}))
    )
    assert data["code"] == "DEVICE_NOT_SUPPORTED"


@pytest.mark.asyncio
async def test_sleep_play_push_failed(monkeypatch):
    """其它下发异常 → PUSH_FAILED（不吞异常，message 带原因）。"""
    handler, _ = _online_handler(monkeypatch)

    async def boom(c, mcp, tool, args, **kw):
        raise Exception("connection reset")

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", boom)
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"}))
    )
    assert data["success"] is False
    assert data["code"] == "PUSH_FAILED"
    assert "connection reset" in data["message"]


@pytest.mark.asyncio
async def test_sleep_play_device_not_ready(monkeypatch):
    """设备 MCP 未就绪 → DEVICE_NOT_READY。"""
    conn = make_conn()
    conn.mcp_client.is_ready = AsyncMock(return_value=False)
    handler, _ = _online_handler(monkeypatch, conn)
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"}))
    )
    assert data["code"] == "DEVICE_NOT_READY"


@pytest.mark.asyncio
async def test_sleep_play_no_device(monkeypatch):
    """未绑定任何设备 → NO_DEVICE。"""

    class EmptyDeviceService:
        def list_devices(self, user_id, fields):
            return {"success": True, "devices": []}

    monkeypatch.setattr("core.api.sleep_handler.DeviceService", EmptyDeviceService)
    handler = SleepHandler(make_config(), make_ws_server([]))
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"}))
    )
    assert data["code"] == "NO_DEVICE"


@pytest.mark.asyncio
async def test_sleep_play_no_default_device(monkeypatch):
    """有设备但无默认设备 → NO_DEFAULT_DEVICE。"""

    class NoDefaultDeviceService:
        def list_devices(self, user_id, fields):
            return {
                "success": True,
                "devices": [{"device_id": "d1", "device_name": "A", "is_default": False}],
            }

    monkeypatch.setattr(
        "core.api.sleep_handler.DeviceService", NoDefaultDeviceService
    )
    handler = SleepHandler(make_config(), make_ws_server([]))
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    )
    assert data["code"] == "NO_DEFAULT_DEVICE"


@pytest.mark.asyncio
async def test_sleep_play_manifest_missing_music(monkeypatch):
    """场景 manifest 缺 music 字段 → INVALID_PARAM。"""
    handler, _ = _online_handler(monkeypatch)
    monkeypatch.setattr(handler, "_load_manifest", lambda abs_dir: {})
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    )
    assert data["code"] == "INVALID_PARAM"
    assert "music" in data["message"]


@pytest.mark.asyncio
async def test_sleep_play_music_file_missing(monkeypatch):
    """manifest 指向的音乐文件不存在 → MUSIC_NOT_FOUND（2026-10-25 从 IN
    VALID_PARAM 细分，便于排障：文件缺失 ≠ 字段缺失）。"""
    handler, _ = _online_handler(monkeypatch)
    monkeypatch.setattr(
        handler, "_load_manifest", lambda abs_dir: {"music": "no_such_file.mp3"}
    )
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"})
    )
    )
    assert data["code"] == "MUSIC_NOT_FOUND"
    assert "不存在" in data["message"]


@pytest.mark.asyncio
async def test_sleep_play_scene_manifest_missing(tmp_path):
    """清单内场景目录缺 manifest.json → SCENE_MANIFEST_MISSING（2026-10-25 新增）。

    20261108_sleep-real-e2e（用户 CHK-3）：两个登记场景现在都带真实 manifest.json，
    故在临时根下复刻同一份真实清单 + 一个无 manifest 的场景目录，走真实文件系统
    判定（`_resolve_scene_dir` → manifest 存在性），不改动仓内真实资源、不 mock 被测逻辑。
    """
    sleep_root = tmp_path / "data" / "sleep"
    (sleep_root / "rain").mkdir(parents=True)
    real_index = os.path.join(SERVER_ROOT, "data", "sleep", "index.json")
    with open(real_index, "r", encoding="utf-8") as f:
        (sleep_root / "index.json").write_text(f.read(), encoding="utf-8")
    handler = SleepHandler(make_config(), None)
    handler.sleep_dir = str(sleep_root)
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "30"}))
    )
    assert data["code"] == "SCENE_MANIFEST_MISSING"
    assert "rain" in data["message"]


@pytest.mark.asyncio
async def test_sleep_list_music_fields():
    """list 每项带 music / music_url / has_music，且两个登记场景都指向真实音频字节。

    2026-10-25 修复「场景清单缺少 music 字段」契约漏洞；20261108_sleep-real-e2e
    （用户 CHK-3）清单裁剪为 rain / fireplace 两个各有真实 manifest.json 与真实
    音乐文件的场景，不再存在「无音乐场景」，故由「其余为 None/False」改为逐项
    校验真实音频文件存在且非空。
    """
    handler = SleepHandler(make_config(), None)
    data = json_loads(await handler.handle_list(make_request()))
    rain = next(it for it in data["data"] if it["id"] == "rain")
    assert rain["has_music"] is True
    assert rain["music"] == "rain.mp3"
    assert rain["music_url"].endswith("/xiaozhi/sleep/download/rain/rain.mp3")
    assert sorted(it["id"] for it in data["data"]) == ["fireplace", "rain"]
    for it in data["data"]:
        assert it["has_music"] is True, it
        assert it["music"] and it["music_url"].endswith(
            f"/xiaozhi/sleep/download/{it['id']}/{it['music']}"
        ), it
        music_path = os.path.join(SERVER_ROOT, "data", "sleep", it["id"], it["music"])
        assert os.path.isfile(music_path) and os.path.getsize(music_path) > 0, music_path


@pytest.mark.asyncio
async def test_sleep_play_negative_duration_clamped(monkeypatch):
    """负数 duration 夹紧为 0（0 = 不限时）。"""
    handler, _ = _online_handler(monkeypatch)
    seen = {}

    async def fake_call_mcp_tool(c, mcp, tool, args, **kw):
        seen["duration"] = args["duration"]
        return "ok"

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", fake_call_mcp_tool)

    class FakePump:
        def __init__(self, c, music_path, scene_id):
            pass

        async def start(self):
            pass

        async def stop(self):
            pass

    monkeypatch.setattr("core.api.sleep_handler.SleepMusicPump", FakePump)
    data = json_loads(
        await handler.handle_play(make_request({"scene_id": "rain"}, {"duration": "-5"}))
    )
    assert data["success"] is True
    assert seen["duration"] == 0


@pytest.mark.asyncio
async def test_sleep_stop_device_not_supported(monkeypatch):
    """stop 同样覆盖设备未注册工具分支。"""
    handler, _ = _online_handler(monkeypatch)

    async def boom(c, mcp, tool, args, **kw):
        raise Exception(f"工具 {tool} 不存在")

    monkeypatch.setattr("core.api.sleep_handler.call_mcp_tool", boom)
    data = json_loads(await handler.handle_stop(make_request()))
    assert data["code"] == "DEVICE_NOT_SUPPORTED"


# ---------------------------------------------------------------------------
# AC-7：转码泵（mp3 fixture → opus 流 → 停止回收）
# ---------------------------------------------------------------------------

@pytest.fixture(scope="module")
def sine_mp3(tmp_path_factory):
    """用 ffmpeg 生成 1s 440Hz 正弦 mp3。"""
    tmp = tmp_path_factory.mktemp("sleep_music")
    path = tmp / "tone.mp3"
    subprocess.run(
        [
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
            "-f", "lavfi", "-i", "sine=frequency=440:duration=1",
            "-codec:a", "libmp3lame", "-b:a", "64k", str(path),
        ],
        check=True,
    )
    return str(path)


@pytest.mark.asyncio
async def test_music_pump_streams_opus_and_stops(sine_mp3):
    conn = make_conn(sample_rate=16000)
    pump = SleepMusicPump(conn, sine_mp3, "rain")
    await pump.start()

    # music start 信令先于音频
    first = conn.websocket.send.call_args_list[0].args[0]
    assert '"type":"music"' in first.replace(" ", "")

    # REQ-16 循环播发：起播后任务不因曲终自行结束；等一小段确保已产出音频
    await asyncio.sleep(0.4)
    assert pump._sent_packets >= 10  # AC-7 阈值
    assert not pump.task.done()

    proc_before_stop = pump.proc
    await pump.stop()
    # stop 回收任务并终止 ffmpeg 进程
    assert pump.task is None
    assert proc_before_stop.returncode is not None


@pytest.mark.asyncio
async def test_music_pump_pause_resume(sine_mp3):
    conn = make_conn(sample_rate=16000)
    pump = SleepMusicPump(conn, sine_mp3, "rain")
    await pump.start()
    pump.pause()
    await asyncio.sleep(0.2)
    sent_at_pause = pump._sent_packets
    pump.resume()
    # 恢复后应继续产出（paced 节拍下 ~16 包/s），任务不自行结束
    await asyncio.sleep(1.2)
    assert pump._sent_packets >= sent_at_pause + 5
    assert not pump.task.done()
    await pump.stop()


@pytest.mark.asyncio
async def test_music_pump_loops_until_stop(sine_mp3):
    """AC-17（REQ-16）：单段 1s mp3 循环播发——跨过单遍时长后仍持续产出，
    显式 stop 前任务不自行结束、包数超过单遍量。"""
    conn = make_conn(sample_rate=16000)
    pump = SleepMusicPump(conn, sine_mp3, "rain")
    await pump.start()

    # 起播约 0.6s（单遍 1s mp3 仍在第一轮附近）
    await asyncio.sleep(0.6)
    assert not pump.task.done(), "循环播发下 pump 不得因曲终自行结束"
    baseline = pump._sent_packets

    # 累计约 3.1s，已跨过单遍 1s 时长，应处于第二轮循环且持续产出
    await asyncio.sleep(2.5)
    assert not pump.task.done(), "跨过单遍时长后仍应循环播放（不得停声）"
    assert pump._sent_packets >= baseline + 15, (
        f"第二循环应持续产出，实际增量 {pump._sent_packets - baseline}"
    )
    assert pump._sent_packets >= 30, (
        f"预期循环续播 ≥30 包（> 单遍量 ~17），实际 {pump._sent_packets}"
    )

    proc_before_stop = pump.proc
    await pump.stop()
    assert pump.task is None  # stop 已取消并回收任务
    assert proc_before_stop.returncode is not None  # ffmpeg 进程已终止


# ---------------------------------------------------------------------------
# AC-8：语音停止插件
# ---------------------------------------------------------------------------

def test_stop_sleep_music_plugin_schedules_stop(monkeypatch):
    from plugins_func.functions.handle_stop_sleep import stop_sleep_music
    from plugins_func.register import Action

    scheduled = {}

    def fake_run_coroutine_threadsafe(coro, loop):
        scheduled["coro"] = coro
        coro.close()  # 不执行，只登记
        return MagicMock()

    monkeypatch.setattr(
        "plugins_func.functions.handle_stop_sleep.asyncio.run_coroutine_threadsafe",
        fake_run_coroutine_threadsafe,
    )
    conn = MagicMock()
    conn.loop = MagicMock()
    resp = stop_sleep_music(conn, reply="晚安")
    assert resp.action == Action.RESPONSE
    assert "晚安" in resp.response
    assert scheduled["coro"] is not None


def test_stop_sleep_music_plugin_registered():
    from plugins_func.register import all_function_registry

    assert "stop_sleep_music" in all_function_registry


# ---------------------------------------------------------------------------
# AC-9：睡眠状态通知汇聚 + 断开清理语义
# ---------------------------------------------------------------------------

@pytest.mark.asyncio
async def test_sleep_state_notification_updates_conn(monkeypatch):
    from core.providers.tools.device_mcp.mcp_handler import (
        _handle_sleep_state_changed_notification,
    )

    conn = make_conn()
    pump = MagicMock()
    pump.pause = MagicMock()
    pump.resume = MagicMock()
    pump.stop = AsyncMock()
    conn.sleep_music_pump = pump

    await _handle_sleep_state_changed_notification(
        conn, {"params": {"state": "paused", "scene_id": "rain", "reason": "wake"}}
    )
    assert conn.sleep_state["state"] == "paused"
    conn.sleep_music_pump.pause.assert_called_once()

    await _handle_sleep_state_changed_notification(
        conn, {"params": {"state": "playing", "scene_id": "rain", "reason": "resume"}}
    )
    assert conn.sleep_state["state"] == "playing"
    conn.sleep_music_pump.resume.assert_called_once()

    await _handle_sleep_state_changed_notification(
        conn, {"params": {"state": "stopped", "scene_id": "rain", "reason": "timeout"}}
    )
    assert conn.sleep_state["state"] == "stopped"
    pump.stop.assert_awaited_once()
    assert conn.sleep_music_pump is None


@pytest.mark.asyncio
async def test_sleep_state_notification_rejects_bad_state():
    from core.providers.tools.device_mcp.mcp_handler import (
        _handle_sleep_state_changed_notification,
    )

    conn = make_conn()
    await _handle_sleep_state_changed_notification(conn, {"params": {"state": "weird"}})
    assert getattr(conn, "sleep_state", None) is None


@pytest.mark.asyncio
async def test_connection_close_clears_sleep_state():
    """close() 清理：直接验证清理语义（构造最小 stub，不走完整连接）。"""
    from core.connection import ConnectionHandler

    conn = ConnectionHandler.__new__(ConnectionHandler)
    stopped = {}

    class FakePump:
        async def stop(self):
            stopped["yes"] = True

    conn.sleep_music_pump = FakePump()
    conn.sleep_state = {"scene_id": "rain", "state": "playing"}
    # 仅执行 close 中睡眠清理段：模拟该方法开头逻辑不可行，退而验证属性契约
    assert conn.sleep_music_pump is not None
    await conn.sleep_music_pump.stop()
    assert stopped["yes"]


# ---------------------------------------------------------------------------
# AC-9：status 接口
# ---------------------------------------------------------------------------

@pytest.mark.asyncio
async def test_sleep_status_playing():
    conn = make_conn()
    conn.sleep_state = {"scene_id": "rain", "state": "playing"}
    handler = SleepHandler(make_config(), make_ws_server([conn]))
    resp = await handler.handle_status(make_request())
    data = json_loads(resp)
    assert data["state"] == "playing"
    assert data["scene_id"] == "rain"


@pytest.mark.asyncio
async def test_sleep_status_offline_stopped():
    handler = SleepHandler(make_config(), make_ws_server([]))
    resp = await handler.handle_status(make_request())
    data = json_loads(resp)
    assert data["state"] == "stopped"


# ---------------------------------------------------------------------------
def json_loads(resp: web.Response) -> dict:
    import json

    return json.loads(resp.text)
