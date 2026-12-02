# test_xiaozhi_theme_state.py — 设备当前主题上报受理与判定（T38-7 / server-api §1.12 / DEC-5）。
#
# 覆盖：
#   · AC-107_6：上报已登记 theme_id → conn.device_theme_id 生效、get_current_theme_id 命中上报值；
#   · AC-107_7：上报未登记 id → 不采纳（保留原值/None），回退 t_user_theme 命中用户主题；
#   · AC-107_8：未上报 + 用户记录存在 → 回退用户主题；
#   · AC-107_9：未上报 + 无用户记录 → None、get_current_theme_cards == []；
#   · AC-108_4：cards 来源跟随当前主题（双主题索引夹具，切换上报 → 卡清单跟随变化，
#     同一卡清单即下发解析 §1.2 的输入侧来源）；
#   · AC-107_10：连接级渲染路径（真实 ConnectionHandler._init_prompt_enhancement）
#     将上报主题卡清单注入 build_enhanced_prompt（expression_list/theme_id），
#     渲染产物含该主题卡行（连接级集成面由 IT-18 兜底）；
#   · AC-107_11：handler 对缺载荷/非串 theme_id 忽略不崩、不采纳；
#   · AC-107_12（补充维度）：上报主题变化时向连接执行器补一轮提示词重渲染调度
#     （§1.11「换主题后重渲染」在连接期渲染一次形态下的生效保证）；
#   · 注册表分发接线（xiaozhi_theme_state → handler）。
#
# 装配同构（沿 test_xiaozhi_theme_progress.py 先例）：真实 device_theme 判定函数 +
# 真实 handler + 真实索引 fixture（tmp data/xiaozhi/index.json）+ 真实测试库
# （conftest 临时 SQLite，device_theme.get_session 桩指向 session_factory）；
# 设备连接替身只含 device_id / device_theme_id（渲染用例另桩 dialogue/logger）。
#
# 端口纪律：不起服务、不监听端口、不联网、不读写运行中的 data/xiaozhi.db
# （索引与库均为 tmp 夹具）。
import json
from types import SimpleNamespace

import pytest

SERVER_ROOT = __file__.rsplit("/tests/", 1)[0]

import core.utils.device_theme as device_theme_mod
from core.handle.textHandler.xiaozhiThemeStateMessageHandler import (
    XiaozhiThemeStateMessageHandler,
)
from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry
from core.handle.textMessageType import TextMessageType
from core.user.models import Device, UserTheme
from core.utils import device_theme
from core.utils.prompt_manager import PromptManager

# 双主题索引夹具：各带 cards（部署登记期已校验卡缺描述拒绝，AC-105，本夹具给全）
INDEX = {
    "themes": [
        {
            "id": "alpha", "name": "主题甲", "file": "alpha.bin",
            "cover": "covers/alpha.png", "expressions": [],
            "status": "factory", "member_only": False,
            "cards": [
                {"symbol": "😺", "name": "cheerful", "desc": "bright greeting and easy joy"},
                {"symbol": "🌙", "name": "dreamy", "desc": "soft late-night winding down"},
            ],
        },
        {
            "id": "beta", "name": "主题乙", "file": "beta.bin",
            "cover": "covers/beta.png", "expressions": [],
            "status": "free", "member_only": False,
            "cards": [
                {"symbol": "🎩", "name": "formal", "desc": "polite ceremonial composure"},
            ],
        },
    ]
}


@pytest.fixture
def repo(tmp_path, monkeypatch, session_factory):
    """临时索引仓库 + device_theme 会话桩 + 已应用 alpha 的用户行。

    设备 dev1 绑定用户 7；用户 7 在 t_user_theme 已应用 alpha。
    """
    root = tmp_path / "data" / "xiaozhi"
    root.mkdir(parents=True)
    (root / "index.json").write_text(json.dumps(INDEX), encoding="utf-8")
    monkeypatch.chdir(tmp_path)  # device_theme 按 cwd 定位 data/xiaozhi（生产同口径）
    monkeypatch.setattr(device_theme_mod, "get_session", session_factory)

    with session_factory() as session:
        session.add(Device(device_id="dev1", device_name="设备甲", user_id=7, is_default=True))
        session.add(UserTheme(user_id=7, theme_id="alpha"))
        session.commit()

    conn = SimpleNamespace(device_id="dev1")
    return session_factory, conn


async def _report(conn, theme_id):
    """模拟设备上行一条 xiaozhi_theme_state 消息（真实 handler 受理）。"""
    payload = {"type": "xiaozhi_theme_state"}
    if theme_id is not ...:  # ... 表示完全不携带 theme_id 键
        payload["theme_id"] = theme_id
    await XiaozhiThemeStateMessageHandler().handle(conn, payload)


# ── AC-107：设备上报采纳 / 校验拒绝与回退 ─────────────────────────────────


@pytest.mark.asyncio
async def test_AC107_6_reported_theme_adopted_when_registered(repo):
    """上报已登记 theme_id → 连接态属性生效、get_current_theme_id 返回上报值。"""
    _, conn = repo
    await _report(conn, "beta")
    assert conn.device_theme_id == "beta", "有效上报应写入连接态 device_theme_id"
    assert device_theme.get_current_theme_id(conn) == "beta", (
        "判定应以设备上报为准（§1.12）"
    )


@pytest.mark.asyncio
async def test_AC107_7_unregistered_report_rejected_falls_back(repo):
    """上报未登记 id → 不采纳；用户 t_user_theme 有记录 → 回退命中用户主题。"""
    _, conn = repo
    # 未登记 id：不采纳，连接态保持 None，判定回退用户已应用主题 alpha
    await _report(conn, "ghost")
    assert getattr(conn, "device_theme_id", None) is None, "未登记上报不得写入连接态"
    assert device_theme.get_current_theme_id(conn) == "alpha", (
        "上报被拒后应回退 t_user_theme 用户主题"
    )
    # 已有采纳值时再报未登记 id → 保留原值（不采纳不清空）
    conn.device_theme_id = "beta"
    await _report(conn, "ghost")
    assert conn.device_theme_id == "beta", "未登记上报应保留原值"


def test_AC107_8_fallback_to_user_theme_when_no_report(repo):
    """未上报 + 用户记录存在 → 判定命中 t_user_theme 用户主题。"""
    _, conn = repo
    assert getattr(conn, "device_theme_id", None) is None, "夹具前提：连接未上报"
    assert device_theme.get_current_theme_id(conn) == "alpha"


def test_AC107_9_no_theme_yields_empty(repo, session_factory):
    """未上报 + 无用户记录 → None、get_current_theme_cards == []。"""
    # dev2 绑定用户 9，用户 9 无 t_user_theme 行
    with session_factory() as session:
        session.add(Device(device_id="dev2", device_name="设备乙", user_id=9, is_default=True))
        session.commit()
    conn = SimpleNamespace(device_id="dev2")
    assert device_theme.get_current_theme_id(conn) is None
    assert device_theme.get_current_theme_cards(conn) == []
    # 无 device_id 的连接同样安全回 None（不抛异常）
    assert device_theme.get_current_theme_id(SimpleNamespace()) is None


# ── AC-108：cards 来源跟随当前主题（下发解析输入侧同源证明）──────────────


def test_AC108_4_cards_source_follows_current_theme(repo):
    """双主题索引夹具：判定主题在用户回退 / 上报切换间变化 → cards 跟随变化。"""
    _, conn = repo
    # 未上报：回退用户主题 alpha → alpha 的卡
    cards_alpha = device_theme.get_current_theme_cards(conn)
    assert [c["name"] for c in cards_alpha] == ["cheerful", "dreamy"]
    # 上报切换 beta → cards 跟随变为 beta 的卡
    conn.device_theme_id = "beta"
    cards_beta = device_theme.get_current_theme_cards(conn)
    assert [c["name"] for c in cards_beta] == ["formal"]
    assert cards_beta != cards_alpha, "切换主题后卡清单应跟随变化"
    # 上报未登记 id → 回退用户主题 alpha → 卡清单回到 alpha
    conn.device_theme_id = "ghost"
    assert [c["name"] for c in device_theme.get_current_theme_cards(conn)] == [
        "cheerful", "dreamy",
    ]


# ── AC-107：连接级渲染路径注入上报主题清单（AC107_10 / IT-18 兜底）────────


def _make_prompt_manager():
    """真实 PromptManager（仓库模板绝对路径，避免 tmp cwd 找不到模板）。"""
    template_path = SERVER_ROOT + "/agent-base-prompt.txt"
    return PromptManager({"prompt_template": template_path}, None)


def test_AC107_10_prompt_render_uses_reported_theme(repo, monkeypatch):
    """fake conn 上报主题 beta → 经真实 connection._init_prompt_enhancement 渲染路径：
    注入 build_enhanced_prompt 的清单为 beta 的卡渲染文本，产物含 beta 卡行、
    不含 alpha 卡行（最小可测路径，连接级集成面由 IT-18 兜底）。"""
    from core.connection import ConnectionHandler

    _, conn = repo
    conn.device_theme_id = "beta"  # 模拟设备已上报 beta（经 handler 采纳后的连接态）

    pm = _make_prompt_manager()
    monkeypatch.setattr(pm, "update_context_info", lambda c, ip: None)  # 上下文获取与本用例无关
    captured = []
    stub_conn = SimpleNamespace(
        device_id=conn.device_id,
        device_theme_id=conn.device_theme_id,
        prompt_manager=pm,
        config={"prompt": "你是测试角色小墨"},
        client_ip=None,
        features={"emoji": True},
        logger=pm.logger,
        change_system_prompt=captured.append,
    )
    try:
        ConnectionHandler._init_prompt_enhancement(stub_conn)
        assert captured, "渲染路径应产出系统提示词"
        rendered = captured[0]
        assert "🎩 formal" in rendered, "渲染产物应含上报主题 beta 的卡行"
        assert "😺 cheerful" not in rendered, "渲染产物不得混入其它主题卡行"
    finally:
        pm.cache_manager.delete(
            pm.CacheType.DEVICE_PROMPT, f"device_prompt:{stub_conn.device_id}:beta"
        )


# ── AC-107：handler 受理面（畸形载荷忽略不崩 + 重渲染调度）────────────────


@pytest.mark.asyncio
async def test_AC107_11_handler_ignores_malformed_payload(repo):
    """缺载荷/非串 theme_id → 忽略并 debug 日志，不采纳、不崩、保留原值。"""
    _, conn = repo
    conn.device_theme_id = "beta"  # 预置已采纳值，畸形上报不得改动
    for theme_id in (..., None, 42, ["alpha"], "", {"a": 1}):
        await _report(conn, theme_id)  # 不抛异常即通过
    assert conn.device_theme_id == "beta", "畸形载荷不得改动连接态"
    assert device_theme.get_current_theme_id(conn) == "beta"


@pytest.mark.asyncio
async def test_AC107_12_rerender_scheduled_on_theme_change(repo):
    """补充维度（§1.11 换主题后重渲染）：主题变化的上报向连接执行器调度一轮
    提示词重渲染；同主题重复上报不重复调度；无执行器替身安全跳过。"""
    submitted = []
    conn = SimpleNamespace(
        device_id="dev1",
        device_theme_id=None,
        _init_prompt_enhancement=lambda: None,
        executor=SimpleNamespace(submit=submitted.append),
    )
    await _report(conn, "beta")
    assert conn.device_theme_id == "beta"
    assert len(submitted) == 1, "主题首次采纳应调度一轮重渲染"
    await _report(conn, "beta")
    assert len(submitted) == 1, "同主题重复上报不得重复调度"
    # 无 executor 的连接（如测试替身）安全跳过、不抛异常
    bare = SimpleNamespace(device_id="dev1")
    await _report(bare, "beta")
    assert bare.device_theme_id == "beta"


@pytest.mark.asyncio
async def test_registry_dispatch_xiaozhi_theme_state():
    """注册表分发接线：xiaozhi_theme_state → XiaozhiThemeStateMessageHandler。"""
    assert TextMessageType.XIAOZHI_THEME_STATE.value == "xiaozhi_theme_state"
    handler = TextMessageHandlerRegistry().get_handler("xiaozhi_theme_state")
    assert isinstance(handler, XiaozhiThemeStateMessageHandler)
