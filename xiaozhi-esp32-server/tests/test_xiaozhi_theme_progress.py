# test_xiaozhi_theme_progress.py — 设备主题包下载进度受理（F-16 / AC-93 / IT-11）。
#
# 覆盖（integration-test.md IP-11 断言 ①~④ 的服务端主闸）：
#   ① 合法进度消息写入对应行 download_progress（0~100 落库）；
#   ② 终态（progress=100 / status=failed）→ 清空（NULL）；清单回显归 null 由清单侧守护；
#   ③ 未登记 theme_id / 非法载荷 → 告警丢弃、库值不变、不抛异常（连接不断）；
#   ④ 无行用户不建行；非当前应用主题（theme_id 不匹配行）忽略。
#
# 装配同构：真实受理函数（core.api.xiaozhi_theme_progress）+ 真实索引 fixture +
# 真实测试库（conftest 临时文件 SQLite）；设备连接替身只含 device_id。
# 设备侧上报节奏（10%/≥1s 节流、终态补发）属 QEMU 集成复核，本环境不可达时
# 记 SKIPPED(env)，不判 FAIL、不伪造 PASS（IT-11 执行策略）。

import json
from types import SimpleNamespace

import pytest

import core.api.xiaozhi_handler as handler_mod
import core.api.xiaozhi_theme_progress as progress_mod
from core.user.models import Device, UserTheme

INDEX = {
    "themes": [
        {"id": "alpha", "name": "主题甲", "file": "alpha.bin", "cover": "covers/alpha.png",
         "expressions": [], "status": "factory", "member_only": False},
        {"id": "beta", "name": "主题乙", "file": "beta.bin", "cover": "covers/beta.png",
         "expressions": [], "status": "free", "member_only": False},
    ]
}


@pytest.fixture
def repo(tmp_path, monkeypatch, session_factory):
    """临时索引仓库 + 会话/绑定用户桩 + 已应用 alpha 的用户行。"""
    root = tmp_path / "data" / "xiaozhi"
    root.mkdir(parents=True)
    (root / "index.json").write_text(json.dumps(INDEX), encoding="utf-8")
    for name in ("alpha.bin", "beta.bin"):
        (root / name).write_bytes(b"XZRGv3-" + name.encode())
    monkeypatch.chdir(tmp_path)  # 受理模块按 cwd 定位 data/xiaozhi
    monkeypatch.setattr(progress_mod, "get_session", session_factory)
    monkeypatch.setattr(handler_mod, "get_session", session_factory)

    # 设备 dev1 绑定用户 7；用户 7 已应用 alpha（t_user_theme 行存在，进度 NULL）
    with session_factory() as session:
        session.add(Device(device_id="dev1", device_name="设备甲", user_id=7, is_default=True))
        session.add(UserTheme(user_id=7, theme_id="alpha"))
        session.commit()

    conn = SimpleNamespace(device_id="dev1")
    return session_factory, conn


async def _recv(conn, payload):
    """模拟设备上行一条进度消息（真实受理函数）。"""
    await progress_mod.handle_xiaozhi_theme_progress(conn, payload)


def _row(session_factory, user_id=7):
    with session_factory() as session:
        row = session.query(UserTheme).filter(UserTheme.user_id == user_id).one()
        session.refresh(row)
        return row.theme_id, row.download_progress


@pytest.mark.asyncio
async def test_progress_written_for_current_theme_AC93(repo):
    """断言①：合法进度写当前应用主题行（0~100 落库）。"""
    session_factory, conn = repo
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 30})
    assert _row(session_factory) == ("alpha", 30)
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 80})
    assert _row(session_factory) == ("alpha", 80)


@pytest.mark.asyncio
async def test_progress_terminal_clears_AC93(repo):
    """断言②：progress=100 与 status=failed 终态均清空（置 NULL）。"""
    session_factory, conn = repo
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 55})
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 100})
    assert _row(session_factory) == ("alpha", None)

    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 10})
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha",
                       "progress": 0, "status": "failed"})
    assert _row(session_factory) == ("alpha", None)


@pytest.mark.asyncio
async def test_progress_invalid_payload_dropped_value_unchanged_AC93(repo):
    """断言③：未登记主题 / 非法载荷 → 丢弃，库值不变，不抛异常。"""
    session_factory, conn = repo
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 20})
    baseline = _row(session_factory)

    # 未登记主题
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "ghost", "progress": 50})
    # 非法 progress（越界 / 非整数 / 缺失）
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 150})
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": "42"})
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha"})
    # 未知 status
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha",
                       "progress": 50, "status": "paused"})
    # theme_id 类型非法
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": None, "progress": 50})

    assert _row(session_factory) == baseline, "非法/未登记载荷不得改动库值"
    # 终态分支例外：failed 载荷即使 progress 越界也按终态清空（status 优先）
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha",
                       "progress": 999, "status": "failed"})
    assert _row(session_factory) == ("alpha", None)


@pytest.mark.asyncio
async def test_progress_no_row_no_create_and_wrong_theme_ignored_AC93(repo, monkeypatch,
                                                                      session_factory):
    """断言④：无行用户不建行；theme_id 与行不匹配（非当前应用主题）忽略。"""
    _, conn = repo
    # 设备 dev2 绑定用户 9，但用户 9 无 t_user_theme 行
    with session_factory() as session:
        session.add(Device(device_id="dev2", device_name="设备乙", user_id=9, is_default=True))
        session.commit()
    conn9 = SimpleNamespace(device_id="dev2")
    await _recv(conn9, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 30})
    with session_factory() as session:
        assert session.query(UserTheme).filter(UserTheme.user_id == 9).count() == 0, \
            "无行用户仅记日志，不建行"

    # 用户 7 已应用 alpha；上报 beta 进度 → 非当前应用主题，忽略
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "beta", "progress": 60})
    assert _row(session_factory) == ("alpha", None)


@pytest.mark.asyncio
async def test_progress_connection_device_without_binding_no_raise_AC93(repo):
    """未绑定设备的连接上报 → 忽略且不抛异常（连接安全）。"""
    _, conn = repo
    conn.device_id = "ghost-device"
    await _recv(conn, {"type": "xiaozhi_theme_progress", "theme_id": "alpha", "progress": 10})
    # 不抛异常即通过（受理链路对连接异常安全）
