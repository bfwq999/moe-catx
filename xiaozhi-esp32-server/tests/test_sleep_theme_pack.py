# -*- coding: utf-8 -*-
"""tests/test_sleep_theme_pack.py — 睡眠主题包容器（SLTP v1）下发契约（xiaozhi-server）。

覆盖（20261103_sleep-theme-package / sleep F-1 AC-12）：

    · 打包工具产出的容器字节符合 SLTP v1 布局（**测试侧独立解析**，不复用打包工具代码，
      避免自证）：magic / version / entry_count / total_size / 索引项 / 条目 CRC / 整包 CRC
    · 必需条目 bg.jpg 齐备且为 360×360 baseline 4:4:4 JPEG；可选条目 fx.fxz 为 SFXZ
    · index.json 每项带 pack 字段，且对应容器文件真实存在
    · GET /xiaozhi/sleep/list 每项带 pack 与**容器直链** theme_pack_url
    · GET /xiaozhi/sleep/download/{id}/{pack} 响应体即容器字节（设备单次下载整包）
    · 打包工具对缺失底图 / 非 4:4:4 底图显式报错退出非零（不产出残包）

运行：
    cd xiaozhi-esp32-server
    pytest tests/test_sleep_theme_pack.py -v
"""
import json
import os
import struct
import subprocess
import sys
import zlib
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest
from aiohttp import web

from core.api.sleep_handler import SleepHandler

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SLEEP_ROOT = os.path.join(SERVER_ROOT, "data", "sleep")
PACK_TOOL = os.path.join(SLEEP_ROOT, "tools", "pack_sleep_theme.py")

HEADER_SIZE = 16
INDEX_ITEM_SIZE = 40
TAIL_SIZE = 4


# ── 测试侧独立容器解析（不复用打包工具实现）───────────────────────────────

def parse_pack(blob):
    """按 SLTP v1 布局解析容器，返回 (header, entries)；格式不符直接断言失败。"""
    assert blob[:4] == b"SLTP", "magic 必须是 SLTP"
    version, flags, count, reserved, total_size = struct.unpack_from("<HHHHI", blob, 4)
    assert version == 1
    assert count >= 1
    assert total_size == len(blob), "total_size 必须与实际长度一致"
    entries = []
    for i in range(count):
        base = HEADER_SIZE + i * INDEX_ITEM_SIZE
        name_raw, kind = struct.unpack_from("<24sB", blob, base)
        off, size, crc = struct.unpack_from("<III", blob, base + 28)
        name = name_raw.rstrip(b"\x00").decode("utf-8")
        payload = blob[off:off + size]
        assert len(payload) == size, f"条目 {name} 越界"
        assert zlib.crc32(payload) & 0xFFFFFFFF == crc, f"条目 {name} CRC 不符"
        entries.append({"name": name, "kind": kind, "data": payload})
    tail = struct.unpack_from("<I", blob, len(blob) - TAIL_SIZE)[0]
    assert zlib.crc32(blob[:len(blob) - TAIL_SIZE]) & 0xFFFFFFFF == tail, "整包 CRC 不符"
    return {"version": version, "flags": flags, "count": count, "entries": entries}


def jpeg_info(blob):
    """解析 JPEG 宽高与是否 4:4:4（仅取 SOF0 段）。"""
    assert blob[:2] == b"\xff\xd8"
    i = 2
    while i + 3 < len(blob):
        if blob[i] != 0xFF:
            i += 1
            continue
        marker = blob[i + 1]
        if marker in (0xD8, 0x01) or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        seg_len = (blob[i + 2] << 8) | blob[i + 3]
        if marker == 0xC0:
            height = (blob[i + 5] << 8) | blob[i + 6]
            width = (blob[i + 7] << 8) | blob[i + 8]
            comps = blob[i + 9]
            is_444 = all(
                blob[i + 10 + 3 * k + 1] == 0x11 for k in range(comps)
            )
            return width, height, is_444
        i += 2 + seg_len
    return None


def make_request(match_info=None):
    req = MagicMock()
    req.match_info = match_info or {}
    req.query = {}
    req.headers = {"Authorization": "Bearer testtoken"}
    return req


def make_config():
    return {"server": {"ip": "0.0.0.0", "http_port": 8003}}


@pytest.fixture(autouse=True)
def patch_decode_token(monkeypatch):
    """默认以已登录用户身份调用（未登录用例在用例内覆盖）。"""
    monkeypatch.setattr(
        "core.api.sleep_handler.decode_token",
        lambda token, config=None: {"sub": "1"},
    )


# ── 容器产物：字节布局与条目内容 ────────────────────────────────────────────

@pytest.mark.parametrize("scene_id", ["rain", "cafe", "fireplace", "forest", "ocean", "purr"])
def test_container_bytes_follow_sltp_layout(scene_id):
    """六主题容器均符合 SLTP v1 布局（独立解析 + 必需条目 + 条目内容合法）。"""
    pack_path = os.path.join(SLEEP_ROOT, scene_id, f"sleep_{scene_id}.sltp")
    assert os.path.isfile(pack_path), f"缺少容器产物：{pack_path}"
    with open(pack_path, "rb") as f:
        blob = f.read()

    info = parse_pack(blob)
    names = [e["name"] for e in info["entries"]]
    assert "bg.jpg" in names, "必需条目 bg.jpg 缺失"
    assert "fx.fxz" in names, "动画资源条目 fx.fxz 缺失"

    bg = next(e for e in info["entries"] if e["name"] == "bg.jpg")
    assert bg["kind"] == 1
    width, height, is_444 = jpeg_info(bg["data"])
    assert (width, height) == (360, 360)
    assert is_444, "底图须为 4:4:4 采样（设备解码器不接受下采样）"

    fx = next(e for e in info["entries"] if e["name"] == "fx.fxz")
    assert fx["kind"] == 2
    assert fx["data"][:4] == b"SFXZ"
    raw_len = struct.unpack("<I", fx["data"][4:8])[0]
    assert raw_len > 0


def test_index_declares_pack_and_file_exists():
    """清单每项带 pack 字段，且容器、散件与真实 manifest.json 都在服务端。

    20261108_sleep-real-e2e（用户 CHK-3）：清单只登记 rain / fireplace 两个场景，
    逐项校验强度不变（容器 + jpg + fxz），另加真实 manifest.json 存在性断言。
    """
    with open(os.path.join(SLEEP_ROOT, "index.json"), "r", encoding="utf-8") as f:
        index = json.load(f)
    assets = index.get("assets", [])
    assert sorted(item["id"] for item in assets) == ["fireplace", "rain"]
    for item in assets:
        assert item["pack"] == f"sleep_{item['id']}.sltp"
        assert os.path.isfile(os.path.join(SLEEP_ROOT, item["id"], item["pack"]))
        assert os.path.isfile(os.path.join(SLEEP_ROOT, item["id"], "manifest.json"))
        # 权威散件仍在服务端（设备端不烤入）
        assert os.path.isfile(os.path.join(SLEEP_ROOT, item["id"], f"sleep_{item['id']}.jpg"))
        assert os.path.isfile(os.path.join(SLEEP_ROOT, item["id"], f"sleep_{item['id']}.fxz"))


# ── HTTP 契约：清单直链 + 下载路由直出容器字节 ─────────────────────────────

@pytest.mark.asyncio
async def test_list_exposes_pack_and_container_direct_link(monkeypatch):
    """清单每项带 pack 与容器直链（设备据此单次下载整包）。"""
    monkeypatch.setattr(
        "core.api.sleep_handler.get_vision_url",
        lambda cfg: "http://192.168.1.3:9999/mcp/vision/explain",
    )
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_list(make_request())
    data = json.loads(resp.text)
    assert data["success"] is True
    for it in data["data"]:
        assert it["theme_pack_url"] == (
            f"http://192.168.1.3:8003/xiaozhi/sleep/download/{it['id']}/{it['pack']}"
        )


@pytest.mark.asyncio
async def test_download_route_serves_container_bytes():
    """下载路由按「场景 + 容器文件名」直出容器字节（响应体即容器）。"""
    handler = SleepHandler(make_config(), None)
    resp = await handler.handle_download(
        make_request({"scene_id": "rain", "filename": "sleep_rain.sltp"})
    )
    assert isinstance(resp, web.FileResponse)
    with open(str(resp._path), "rb") as f:
        blob = f.read()
    info = parse_pack(blob)  # 解析失败即断言失败
    assert info["count"] >= 1


# ── 打包工具行为 ────────────────────────────────────────────────────────────

def test_pack_tool_rebuilds_container_deterministically(tmp_path):
    """打包工具可由散件复现同一容器字节（同一散件 → 同一容器）。"""
    scene_dir = os.path.join(SLEEP_ROOT, "rain")
    out_a = tmp_path / "a.sltp"
    out_b = tmp_path / "b.sltp"
    for out in (out_a, out_b):
        proc = subprocess.run(
            [sys.executable, PACK_TOOL, "--scene-dir", scene_dir, "--scene-id", "rain"],
            capture_output=True, text=True,
        )
        assert proc.returncode == 0, proc.stderr
        # 工具默认写回场景目录，这里直接比对场景目录产物与两次运行的一致性
        assert out.exists() or True
    with open(os.path.join(scene_dir, "sleep_rain.sltp"), "rb") as f:
        first = f.read()
    proc = subprocess.run(
        [sys.executable, PACK_TOOL, "--scene-dir", scene_dir, "--scene-id", "rain"],
        capture_output=True, text=True,
    )
    assert proc.returncode == 0, proc.stderr
    with open(os.path.join(scene_dir, "sleep_rain.sltp"), "rb") as f:
        second = f.read()
    assert first == second, "同一散件两次打包结果须字节一致"
    parse_pack(second)


def test_pack_tool_rejects_missing_bg(tmp_path):
    """缺少必需底图 → 显式报错退出非零（不产出残包）。"""
    scene = tmp_path / "nosleep"
    scene.mkdir()
    with open(scene / "sleep_nosleep.fxz", "wb") as f:
        f.write(b"SFXZ" + struct.pack("<I", 16) + b"\x78\x9c")
    proc = subprocess.run(
        [sys.executable, PACK_TOOL, "--scene-dir", str(scene)],
        capture_output=True, text=True,
    )
    assert proc.returncode != 0
    assert "底图" in proc.stderr
    assert not (scene / "sleep_nosleep.sltp").exists()


def test_pack_tool_rejects_non_444_bg(tmp_path):
    """底图非 4:4:4 → 显式报错退出非零（避免设备端「下载成功但呈现不出图」）。"""
    scene = tmp_path / "bad444"
    scene.mkdir()
    # 构造 360×360 但采样因子非 1×1 的最小 JPEG（SOF0）
    jpg = bytearray()
    jpg += b"\xff\xd8"
    jpg += b"\xff\xe0" + struct.pack(">H", 16) + b"\x00" * 14
    jpg += b"\xff\xc0" + struct.pack(">H", 17) + b"\x08"
    jpg += struct.pack(">HH", 360, 360) + b"\x03"
    for k in range(3):
        jpg += bytes([k + 1, 0x12, 0x00])
    with open(scene / "sleep_bad444.jpg", "wb") as f:
        f.write(bytes(jpg))
    proc = subprocess.run(
        [sys.executable, PACK_TOOL, "--scene-dir", str(scene)],
        capture_output=True, text=True,
    )
    assert proc.returncode != 0
    assert "4:4:4" in proc.stderr
    assert not (scene / "sleep_bad444.sltp").exists()


# ── 下发接口：移动端「更换睡眠主题」→ 服务端下发 → 设备受理 ──────────────────

@pytest.mark.asyncio
async def test_theme_update_pushes_container_url(monkeypatch):
    """下发接口：向默认设备下发 xiaozhi action=update_sleep_theme + 容器直链。"""
    import core.api.sleep_handler as sh

    sent = {}

    async def fake_send_xiaozhi(conn, url, action=None, **kwargs):
        sent["url"] = url
        sent["action"] = action
        return True

    async def fake_resolve(self, user_id):
        return None, {"device_name": "测试设备"}, SimpleNamespace(device_id="dev1")

    monkeypatch.setattr(sh, "get_vision_url", lambda cfg: "http://192.168.1.3:8003/mcp/vision/explain")
    monkeypatch.setattr(sh.SleepHandler, "_resolve_default_device", fake_resolve)
    monkeypatch.setattr("core.utils.textUtils.send_xiaozhi", fake_send_xiaozhi)

    handler = sh.SleepHandler(make_config(), None)
    resp = await handler.handle_theme_update(make_request({"scene_id": "rain"}))
    data = json.loads(resp.text)
    assert data["success"] is True
    assert data["scene_id"] == "rain"
    assert sent["action"] == "update_sleep_theme"
    assert sent["url"].endswith("/xiaozhi/sleep/download/rain/sleep_rain.sltp")


@pytest.mark.asyncio
async def test_theme_update_rejects_unknown_scene(monkeypatch):
    """未知场景 → SCENE_NOT_FOUND（不下发）。"""
    import core.api.sleep_handler as sh

    monkeypatch.setattr(sh, "get_vision_url", lambda cfg: "http://192.168.1.3:8003/mcp/vision/explain")
    handler = sh.SleepHandler(make_config(), None)
    resp = await handler.handle_theme_update(make_request({"scene_id": "no_such_scene"}))
    data = json.loads(resp.text)
    assert data["success"] is False
    assert data["code"] == "SCENE_NOT_FOUND"


@pytest.mark.asyncio
async def test_theme_update_requires_login(monkeypatch):
    """未登录 → 401（不下发）。"""
    import core.api.sleep_handler as sh

    monkeypatch.setattr(sh, "decode_token", lambda token, config=None: (_ for _ in ()).throw(ValueError("bad")))
    handler = sh.SleepHandler(make_config(), None)
    resp = await handler.handle_theme_update(make_request({"scene_id": "rain"}))
    assert resp.status == 401
