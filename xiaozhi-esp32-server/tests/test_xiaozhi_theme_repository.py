# test_xiaozhi_theme_repository.py — 服务端数字人主题仓库（F-13 / AC-75~78 + F-16 / AC-92）。
#
# 覆盖：
#   AC-75 清单只认索引登记项（含文件缺失跳过 / 无索引 / 索引损坏）——统一响应体 {ok,data} 包络；
#   AC-76 封面/预览图读取（字节一致）+ 未登记 404 + 穿越 403 + 缺参数 400；
#   AC-77 用户端切换：未登录 401 / 未登记 404 / 成功下发一次且 URL 指向登记表登记的下载路由 /
#        无设备/无默认设备/离线三个失败分支均不产生下发；
#   AC-78 真实仓库下两个主题登记在册，且下载路由返回字节与仓库文件一致；
#   AC-92（20261106_dh-expr-pack-ui）：应用成功写 t_user_theme（UPSERT 覆盖更新）、
#        清单带登录态回显 is_default 置顶 + download_progress、无登录态全假；
#   F-16 字段面：清单项 expressions/status/member_only/download_progress。
#
# 替身口径：临时主题仓库（tmp_path）为主；WebSocket 连接与设备服务用轻量替身，
# 真实仓库存在时补一条数量 ≥2 的回归断言（AGENTS.md：环境不可达记 SKIPPED、不伪造 PASS）。
# 响应包络：{ok,...} 统一响应体（SP-CHA-28；themes 兼容键已退役）。

import asyncio
import json
import os
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest
from aiohttp import web

SERVER_ROOT = Path(__file__).resolve().parents[1]

import core.api.xiaozhi_handler as handler_mod  # noqa: E402

CONFIG = {
    "server": {
        "vision_explain": "http://127.0.0.1:8003/mcp/vision/explain",
        "http_port": 8003,
    }
}


# ───────────────────────────── 替身 ─────────────────────────────
class FakeConn:
    """设备 WebSocket 连接替身：只含 send_xiaozhi 依赖字段。"""

    def __init__(self, device_id="dev1"):
        self.device_id = device_id
        self.session_id = "sess-xiaozhi"
        self.logger = MagicMock()
        self.websocket = SimpleNamespace(send=AsyncMock())


class FakeWsServer:
    def __init__(self, connections):
        self._connections = connections
        self._connections_lock = asyncio.Lock()


def make_repo(tmp_path, index=None, files=("alpha.bin", "beta.bin"),
              covers=("alpha", "beta"), extra=()):
    """建一个临时主题仓库：默认登记 alpha/beta 两个主题 + 一个未登记文件。"""
    root = tmp_path / "xiaozhi"
    root.mkdir(parents=True, exist_ok=True)
    for name in list(files) + list(extra):
        (root / name).write_bytes(b"XZRGv3-" + name.encode())
    for name in covers:
        cover_dir = root / "covers"
        cover_dir.mkdir(exist_ok=True)
        (cover_dir / f"{name}.png").write_bytes(b"\x89PNG\r\n\x1a\n" + name.encode())
    if index is not None and index != "MISSING":
        (root / "index.json").write_text(
            json.dumps(index) if isinstance(index, (dict, list)) else index,
            encoding="utf-8",
        )
    return root


DEFAULT_INDEX = {
    "themes": [
        {"id": "alpha", "name": "主题甲", "file": "alpha.bin", "cover": "covers/alpha.png"},
        {"id": "beta", "name": "主题乙", "file": "beta.bin", "cover": "covers/beta.png"},
    ]
}


@pytest.fixture
def handler(tmp_path):
    h = handler_mod.XiaozhiThemeHandler(CONFIG)
    return h


def _request(**match_info):
    return SimpleNamespace(match_info=match_info, headers={})


# ───────────────────────────── AC-75 清单 ─────────────────────────────
@pytest.mark.asyncio
async def test_list_only_registered_themes_AC75(handler, tmp_path):
    root = make_repo(tmp_path, index=DEFAULT_INDEX, extra=("orphan.bin",))
    handler.xiaozhi_dir = str(root)

    resp = await handler.handle_list(_request())
    body = json.loads(resp.text)

    assert resp.status == 200 and body["ok"] is True
    assert len(body["data"]) == 2
    ids = [it["id"] for it in body["data"]]
    assert set(ids) == {"alpha", "beta"}
    assert "orphan.bin" not in json.dumps(body, ensure_ascii=False)
    assert "themes" not in body  # SP-CHA-28：themes 兼容键随包络换代退役
    # 清单项须含前端消费所需的字段，且下载地址/封面同源（F-16 字段面）
    for it in body["data"]:
        assert it["name"] and it["cover"] and it["cover_url"] and it["url"]
        assert it["url"].endswith("/xiaozhi/xiaozhi/download/" + (
            "alpha.bin" if it["id"] == "alpha" else "beta.bin"))
        assert it["cover_url"].endswith("/xiaozhi/xiaozhi/asset/%s/%s"
                                        % (it["id"], it["cover"]))
        assert it["is_default"] is False
        assert it["status"] == "free" and it["member_only"] is False
        assert it["expressions"] == [] and it["download_progress"] is None


@pytest.mark.asyncio
async def test_list_empty_on_missing_or_corrupt_index_AC75(handler, tmp_path):
    for index in ("MISSING", "{ 这不是合法 JSON"):
        root = make_repo(tmp_path / ("n" + str(abs(hash(index)) % 999)), index=index)
        handler.xiaozhi_dir = str(root)
        resp = await handler.handle_list(_request())
        body = json.loads(resp.text)
        assert resp.status == 200, "索引缺失/损坏不得报错（须 200）"
        assert body["ok"] is True and body["data"] == []


@pytest.mark.asyncio
async def test_list_skips_registered_theme_without_file_AC75(handler, tmp_path):
    index = {"themes": [
        {"id": "alpha", "name": "主题甲", "file": "alpha.bin", "cover": "covers/alpha.png"},
        {"id": "gone", "name": "文件缺失", "file": "gone.bin", "cover": "covers/gone.png"},
    ]}
    root = make_repo(tmp_path, index=index, files=("alpha.bin",))
    handler.xiaozhi_dir = str(root)

    body = json.loads((await handler.handle_list(_request())).text)
    assert [it["id"] for it in body["data"]] == ["alpha"]


# ───────────────────────────── AC-76 封面 ─────────────────────────────
@pytest.mark.asyncio
async def test_asset_serves_registered_cover_AC76(handler, tmp_path):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)

    resp = await handler.handle_asset(
        _request(theme_id="alpha", rel_path="covers/alpha.png"))
    assert resp.status == 200
    assert (root / "covers" / "alpha.png").read_bytes() == (
        Path(resp._path).read_bytes())


@pytest.mark.asyncio
async def test_asset_rejects_unregistered_theme_and_missing_rel_AC76(handler, tmp_path):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)

    resp = await handler.handle_asset(_request(theme_id="nope", rel_path="covers/alpha.png"))
    assert resp.status == 404
    resp = await handler.handle_asset(_request(theme_id="alpha", rel_path=""))
    assert resp.status == 400


@pytest.mark.asyncio
@pytest.mark.parametrize("rel_path", [
    "../index.json",
    "../../etc/passwd",
    "covers/../../index.json",
])
async def test_asset_rejects_path_traversal_AC76(handler, tmp_path, rel_path):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)

    resp = await handler.handle_asset(_request(theme_id="alpha", rel_path=rel_path))
    assert resp.status in (403, 404)


# ───────────────────────────── AC-77 用户端切换 ─────────────────────────────
def _patch_login(monkeypatch, user_id=1):
    monkeypatch.setattr(handler_mod, "decode_token",
                        lambda token, config=None: {"sub": str(user_id)})


def _patch_devices(handler, devices):
    """替换 handler 已实例化的设备服务（构造时已绑定，故替换实例属性而非类）。"""
    handler.device_service = SimpleNamespace(
        list_devices=lambda user_id, fields: {"success": True, "devices": devices})


def _authed_request(theme_id, token="tok"):
    return SimpleNamespace(match_info={"theme_id": theme_id},
                           headers={"Authorization": f"Bearer {token}"})


def _patch_xiaozhi_session(monkeypatch, session_factory):
    """把 xiaozhi_handler 的 get_session 指向 conftest 临时文件库。"""
    monkeypatch.setattr(handler_mod, "get_session", session_factory)


@pytest.mark.asyncio
async def test_update_requires_login_AC77(handler, tmp_path, monkeypatch):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)
    monkeypatch.setattr(handler_mod, "decode_token",
                        lambda token, config=None: (_ for _ in ()).throw(Exception("bad")))

    resp = await handler.handle_update(_request(theme_id="alpha"))
    assert resp.status == 401
    assert json.loads(resp.text)["code"] == "UNAUTHORIZED"


@pytest.mark.asyncio
async def test_update_unknown_theme_AC77(handler, tmp_path, monkeypatch):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)
    _patch_login(monkeypatch)
    _patch_devices(handler, [{"device_id": "dev1", "is_default": True}])

    resp = await handler.handle_update(_authed_request("nope"))
    assert resp.status == 404
    assert json.loads(resp.text)["code"] == "NOT_FOUND"


@pytest.mark.asyncio
async def test_update_sends_once_with_registered_download_url_AC77(handler, tmp_path,
                                                                   monkeypatch):
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)
    _patch_login(monkeypatch)
    _patch_devices(handler, [{"device_id": "dev1", "device_name": "测试设备",
                               "is_default": True}])
    conn = FakeConn("dev1")
    handler.ws_server = FakeWsServer([conn])

    resp = await handler.handle_update(_authed_request("beta"))
    body = json.loads(resp.text)

    assert resp.status == 200 and body["ok"] is True
    assert body["data"]["theme_id"] == "beta"
    conn.websocket.send.assert_awaited_once()  # 只下发一次
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["type"] == "xiaozhi"
    assert payload["action"] == "update"
    assert payload["url"].endswith("/xiaozhi/xiaozhi/download/beta.bin")  # 与清单同源


@pytest.mark.asyncio
@pytest.mark.parametrize("devices,expected", [
    ([], "NO_DEVICE"),
    ([{"device_id": "dev1", "is_default": False}], "NO_DEFAULT_DEVICE"),
    ([{"device_id": "dev1", "is_default": True}], "DEVICE_OFFLINE"),
])
async def test_update_failure_branches_do_not_send_AC77(handler, tmp_path, monkeypatch,
                                                        devices, expected):
    """三个失败分支：返回对应失败码，且绝不产生下发。"""
    root = make_repo(tmp_path, index=DEFAULT_INDEX)
    handler.xiaozhi_dir = str(root)
    _patch_login(monkeypatch)
    _patch_devices(handler, devices)
    conn = FakeConn("dev1")
    # 离线分支：ws_server 里没有任何连接；其余分支故意放连接，验证也不下发
    handler.ws_server = FakeWsServer([] if expected == "DEVICE_OFFLINE" else [conn])

    resp = await handler.handle_update(_authed_request("alpha"))
    body = json.loads(resp.text)
    assert body["ok"] is False and body["code"] == expected
    conn.websocket.send.assert_not_awaited()


# ───────────────────────────── AC-78 真实仓库 ─────────────────────────────
@pytest.mark.asyncio
async def test_real_repository_has_two_themes_and_download_bytes_AC78(handler):
    real_dir = SERVER_ROOT / "data" / "xiaozhi"
    if not (real_dir / "index.json").is_file():
        pytest.skip("服务端主题仓库未部署（data/xiaozhi/index.json 不存在）")

    handler.xiaozhi_dir = str(real_dir)
    body = json.loads((await handler.handle_list(_request())).text)
    ids = [it["id"] for it in body["data"]]
    assert len(body["data"]) >= 2, "须同时看到出厂主题与 robot 两个主题"
    assert {"robot", "paopao"} <= set(ids)

    entry = next(it for it in body["data"] if it["id"] == "robot")
    resp = await handler.handle_download(_request(filename=os.path.basename(
        entry["url"].rsplit("/", 1)[-1])))
    assert isinstance(resp, web.FileResponse)
    expected = (real_dir / os.path.basename(entry["url"])).read_bytes()
    assert Path(resp._path).read_bytes() == expected


# ───────────────────── F-16（20261106_dh-expr-pack-ui）─────────────────────
F16_INDEX = {
    "themes": [
        {"id": "alpha", "name": "主题甲", "file": "alpha.bin", "cover": "covers/alpha.png",
         "expressions": [{"id": "HAPPY", "name": "开心", "icon": "previews/alpha/HAPPY.png"},
                          {"id": "SAD", "name": "伤心", "icon": "previews/alpha/SAD.png"}],
         "status": "factory", "member_only": False},
        {"id": "beta", "name": "主题乙", "file": "beta.bin", "cover": "covers/beta.png",
         "expressions": [{"id": "HAPPY", "name": "开心", "icon": "previews/beta/HAPPY.png"}],
         "status": "coming_soon", "member_only": True},
    ]
}


@pytest.fixture
def handler16(tmp_path):
    """F-16 索引仓库 handler（expressions/status/member_only 已登记）。"""
    h = handler_mod.XiaozhiThemeHandler(CONFIG)
    root = make_repo(tmp_path / "f16", index=F16_INDEX)
    h.xiaozhi_dir = str(root)
    return h, root


@pytest.mark.asyncio
async def test_list_f16_fields_expressions_status_member_only(handler16):
    """F-16 字段面：清单项回显索引登记的 expressions/status/member_only。"""
    handler, _ = handler16
    body = json.loads((await handler.handle_list(_request())).text)
    items = {it["id"]: it for it in body["data"]}
    assert items["alpha"]["status"] == "factory" and items["alpha"]["member_only"] is False
    assert items["beta"]["status"] == "coming_soon" and items["beta"]["member_only"] is True
    exprs = items["alpha"]["expressions"]
    assert [e["id"] for e in exprs] == ["HAPPY", "SAD"]
    assert exprs[0]["name"] == "开心"
    assert exprs[0]["icon"] == "previews/alpha/HAPPY.png"


@pytest.mark.asyncio
async def test_apply_writes_user_theme_and_list_echoes_AC92(handler16, monkeypatch,
                                                             session_factory):
    """AC-92：应用成功写 t_user_theme；带登录态清单该主题置顶 + is_default=true + 进度回显。"""
    from core.user.models import UserTheme

    handler, _ = handler16
    _patch_login(monkeypatch, user_id=7)
    _patch_xiaozhi_session(monkeypatch, session_factory)
    _patch_devices(handler, [{"device_id": "dev1", "device_name": "测试设备",
                              "is_default": True}])
    handler.ws_server = FakeWsServer([FakeConn("dev1")])

    resp = await handler.handle_update(_authed_request("beta"))
    assert json.loads(resp.text)["ok"] is True

    # 落库断言：一用户一条 + 进度 NULL（新应用重新计）
    with session_factory() as session:
        row = session.query(UserTheme).filter(UserTheme.user_id == 7).one()
        assert row.theme_id == "beta" and row.download_progress is None

    # 清单回显：置顶 + is_default + download_progress（模拟下载中进度 42）
    with session_factory() as session:
        row = session.query(UserTheme).filter(UserTheme.user_id == 7).one()
        row.download_progress = 42
        session.commit()
    body = json.loads((await handler.handle_list(_authed_request("beta"))).text)
    assert body["data"][0]["id"] == "beta" and body["data"][0]["is_default"] is True
    assert body["data"][0]["download_progress"] == 42
    assert all(it["is_default"] is False for it in body["data"][1:])

    # 重复应用另一主题 → 覆盖更新（仍一用户一条）
    resp = await handler.handle_update(_authed_request("alpha"))
    assert json.loads(resp.text)["ok"] is True
    with session_factory() as session:
        rows = session.query(UserTheme).filter(UserTheme.user_id == 7).all()
        assert len(rows) == 1 and rows[0].theme_id == "alpha"
        assert rows[0].download_progress is None  # 覆盖后进度重置
    body = json.loads((await handler.handle_list(_authed_request("alpha"))).text)
    assert body["data"][0]["id"] == "alpha" and body["data"][0]["is_default"] is True


@pytest.mark.asyncio
async def test_list_without_login_all_defaults_false_AC92(handler16, monkeypatch):
    """AC-92：无登录态（或无记录）清单全部 is_default=false、顺序与索引一致。"""
    handler, _ = handler16
    body = json.loads((await handler.handle_list(_request())).text)
    assert [it["is_default"] for it in body["data"]] == [False, False]
    assert [it["id"] for it in body["data"]] == ["alpha", "beta"]


@pytest.mark.asyncio
async def test_update_failure_does_not_write_user_theme_AC92(handler16, monkeypatch,
                                                              session_factory):
    """AC-92 不变量：下发失败/失败分支不写 t_user_theme。"""
    from core.user.models import UserTheme

    handler, _ = handler16
    _patch_login(monkeypatch, user_id=7)
    _patch_xiaozhi_session(monkeypatch, session_factory)
    _patch_devices(handler, [])  # NO_DEVICE 分支

    resp = await handler.handle_update(_authed_request("alpha"))
    assert json.loads(resp.text)["ok"] is False
    with session_factory() as session:
        assert session.query(UserTheme).count() == 0


@pytest.mark.asyncio
async def test_asset_serves_registered_preview_icon_AC94(handler16, tmp_path):
    """AC-94：索引登记的 expressions[].icon 预览图经 asset 路由 200 + 字节一致。"""
    handler, root = handler16
    preview = root / "previews" / "alpha" / "HAPPY.png"
    preview.parent.mkdir(parents=True, exist_ok=True)
    preview.write_bytes(b"\x89PNG\r\n\x1a\n-preview-HAPPY-")
    # 索引未登记的文件（仓库里存在但没写进 expressions[].icon）不可读
    unregistered = root / "previews" / "alpha" / "SECRET.png"
    unregistered.parent.mkdir(parents=True, exist_ok=True)
    unregistered.write_bytes(b"should-not-be-readable")

    resp = await handler.handle_asset(
        _request(theme_id="alpha", rel_path="previews/alpha/HAPPY.png"))
    assert resp.status == 200
    assert Path(resp._path).read_bytes() == preview.read_bytes()

    resp = await handler.handle_asset(
        _request(theme_id="alpha", rel_path="previews/alpha/SECRET.png"))
    assert resp.status == 404, "索引未登记的路径不可读（只认登记项）"


# ───────────────────── AC-88 试看单表情（§1.10 preview 路由）─────────────────────
@pytest.mark.asyncio
async def test_preview_sends_emote_once_for_registered_expr_AC88(handler16, monkeypatch,
                                                                  session_factory):
    """AC-88：试看下发单表情 emote 指令（非整包 update），不写 t_user_theme。"""
    from core.user.models import UserTheme

    handler, _ = handler16
    _patch_login(monkeypatch, user_id=7)
    _patch_xiaozhi_session(monkeypatch, session_factory)
    _patch_devices(handler, [{"device_id": "dev1", "device_name": "测试设备",
                              "is_default": True}])
    conn = FakeConn("dev1")
    handler.ws_server = FakeWsServer([conn])

    resp = await handler.handle_preview(
        SimpleNamespace(match_info={"theme_id": "alpha", "expr_id": "HAPPY"},
                        headers={"Authorization": "Bearer tok"}))
    body = json.loads(resp.text)
    assert resp.status == 200 and body["ok"] is True
    assert body["data"] == {"theme_id": "alpha", "expr_id": "HAPPY"}
    # 下发的是 emote 单表情指令（send_emote），非 xiaozhi update
    conn.websocket.send.assert_awaited_once()
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["type"] == "emote"
    assert payload["emotion"] == "HAPPY"
    # 试看不持久化当前主题
    with session_factory() as session:
        assert session.query(UserTheme).count() == 0


@pytest.mark.asyncio
async def test_preview_unregistered_theme_or_expr_AC88(handler16, monkeypatch):
    """AC-88 失败语义：未登记主题 / 未登记表情 → NOT_FOUND 且零下发。"""
    handler, _ = handler16
    _patch_login(monkeypatch, user_id=7)
    conn = FakeConn("dev1")
    handler.ws_server = FakeWsServer([conn])

    resp = await handler.handle_preview(
        SimpleNamespace(match_info={"theme_id": "nope", "expr_id": "HAPPY"},
                        headers={"Authorization": "Bearer tok"}))
    assert resp.status == 404 and json.loads(resp.text)["code"] == "NOT_FOUND"
    resp = await handler.handle_preview(
        SimpleNamespace(match_info={"theme_id": "alpha", "expr_id": "GHOST"},
                        headers={"Authorization": "Bearer tok"}))
    assert resp.status == 404 and json.loads(resp.text)["code"] == "NOT_FOUND"
    conn.websocket.send.assert_not_awaited()


@pytest.mark.asyncio
async def test_preview_requires_login_AC88(handler16, monkeypatch):
    """AC-88：未登录 401（统一响应体），不下发。"""
    handler, _ = handler16
    monkeypatch.setattr(handler_mod, "decode_token",
                        lambda token, config=None: (_ for _ in ()).throw(Exception("bad")))
    conn = FakeConn("dev1")
    handler.ws_server = FakeWsServer([conn])
    resp = await handler.handle_preview(_request(theme_id="alpha", expr_id="HAPPY"))
    assert resp.status == 401
    assert json.loads(resp.text)["code"] == "UNAUTHORIZED"
    conn.websocket.send.assert_not_awaited()
