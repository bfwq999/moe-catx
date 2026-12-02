# -*- coding: utf-8 -*-
"""IT-18 ThemeExpressionListPromptIT —— 跨单元链路集成测试（integration-test.md IP-18）。

链路：主题部署登记 cards（`data/xiaozhi/index.json`）→ 设备上报当前主题标识
（真实 handler 受理 `xiaozhi_theme_state`）→ 服务端判定当前主题（上报为准 +
`t_user_theme` 回退）→ 取该主题卡清单逐项渲染 → 注入 `{{expression_list}}`
占位符（真实 `connection._init_prompt_enhancement` → `prompt_manager.
build_enhanced_prompt` → Jinja2 模板）→ 同一清单供下发解析（`textUtils.
get_emotion` → `send_emote`）。

装配同构声明（IP-18 硬约束）：
  - 主题索引 = **真实部署登记** `data/xiaozhi/index.json`（两主题卡集不同，
    与 scripts 主题源 theme.json cards 逐字段一致性一并守护——部署登记滞后即红）；
  - 渲染走**生产同款模板与渲染入口**（真实 agent-base-prompt.txt + 真实
    PromptManager + 真实 ConnectionHandler._init_prompt_enhancement），
    禁止测试直接拼字符串绕过模板；
  - 主题卡数据 = 真实主题源（scripts themes/{paopao,robot}/theme.json cards），
    禁测试私造卡表；
  - 需要临时库/索引的断言（③ 回退链）沿既有测试替身缝：monkeypatch
    device_theme 的索引缝（`_xiaozhi_dir`，指向真实部署目录绝对路径）与会话缝
    （`get_session` → conftest 临时 SQLite），禁读写运行中 data/xiaozhi.db。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网、不读写运行中的
data/xiaozhi.db。
"""
import json
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

SERVER_ROOT = Path(__file__).resolve().parents[2]
WORKSPACE_ROOT = SERVER_ROOT.parent
MHA = WORKSPACE_ROOT / "xiaozhi-esp32-scripts" / "make_human_assets"
THEME_SOURCES = {
    tid: MHA / "themes" / tid / "theme.json" for tid in ("paopao", "robot")
}
DEPLOY_INDEX = SERVER_ROOT / "data" / "xiaozhi" / "index.json"

from core.utils import device_theme as device_theme_mod  # noqa: E402
from core.utils import textUtils  # noqa: E402
from core.utils.expression_catalog import (  # noqa: E402
    render_expression_list,
    resolve_theme_symbol,
)

# 渲染用设备 id（缓存键 device_prompt:{dev}[:{theme}] 按设备+主题隔离，测试后清理）
_DEVICE_IDS = ["dev-it18-1", "dev-it18-2", "dev-it18-3", "dev-it18-4"]
# 回退链用临时库行（唯一 ID，防 tests/it 无 clean_tables 的跨用例残留干扰）
_FB_DEV_A, _FB_USER_A = "dev-it18-fb1", 301
_FB_DEV_B, _FB_USER_B = "dev-it18-fb2", 402


def _extract_list_block(rendered: str) -> list:
    """从渲染产物提取表情清单段条目行（[Available expressions ...] 与下一个
    [ 段标题之间的非空行）。"""
    lines, in_block = [], False
    for line in rendered.splitlines():
        stripped = line.strip()
        if stripped.startswith("[Available expressions"):
            in_block = True
            continue
        if not in_block:
            continue
        if stripped.startswith("["):
            break
        if stripped:
            lines.append(stripped)
    return lines


# ── 装配缝与夹具 ─────────────────────────────────────────────────────────────


@pytest.fixture(autouse=True)
def it18_env(monkeypatch, session_factory):
    """索引缝 → 真实部署目录（绝对路径、cwd 无关）；会话缝 → conftest 临时
    SQLite（device_theme 的 t_user_theme 回退只触临时库）；真源 env 缝清空。"""
    monkeypatch.delenv("XIAOZHI_STANDARD_EMOTIONS_PATH", raising=False)
    monkeypatch.setattr(
        device_theme_mod, "_xiaozhi_dir",
        lambda: str(SERVER_ROOT / "data" / "xiaozhi"),
    )
    monkeypatch.setattr(device_theme_mod, "get_session", session_factory)
    yield


@pytest.fixture(scope="module")
def pm():
    """真实 PromptManager（仓库模板绝对路径；上下文获取与本链路无关按既有先例
    打桩，渲染入口 build_enhanced_prompt 保持全生产）。"""
    from core.utils.prompt_manager import PromptManager

    manager = PromptManager(
        {"prompt_template": str(SERVER_ROOT / "agent-base-prompt.txt")}, None
    )
    manager.context_data = ""
    manager.update_context_info = lambda conn, ip: None
    return manager


@pytest.fixture(autouse=True)
def _prompt_cache_hygiene(pm):
    """渲染产物缓存键清理（device_prompt:{dev}[:{theme}]），防跨用例残留。"""
    yield
    for dev in _DEVICE_IDS + [_FB_DEV_A, _FB_DEV_B]:
        for key in (
            f"device_prompt:{dev}",
            f"device_prompt:{dev}:paopao",
            f"device_prompt:{dev}:robot",
        ):
            pm.cache_manager.delete(pm.CacheType.DEVICE_PROMPT, key)


@pytest.fixture(scope="module")
def deploy_entries():
    """真实部署登记索引条目：{tid: entry}（生产读取路径 load_theme_entries）。"""
    from core.api.xiaozhi_handler import find_theme_entry, load_theme_entries

    entries = load_theme_entries(str(DEPLOY_INDEX.parent))
    out = {}
    for tid in ("paopao", "robot"):
        entry = find_theme_entry(entries, tid)
        assert entry is not None, f"部署索引未登记主题 {tid}"
        out[tid] = entry
    return out


@pytest.fixture(scope="module")
def theme_source_cards():
    """真实主题源 cards：{tid: cards[]}（直读 scripts theme.json）。"""
    out = {}
    for tid, path in THEME_SOURCES.items():
        data = json.loads(path.read_text(encoding="utf-8"))
        cards = data.get("cards")
        assert isinstance(cards, list) and cards, f"真实主题源 {tid} 缺 cards"
        out[tid] = cards
    return out


def _render_for_theme_id(pm, theme_id, device_id="dev-it18-1"):
    """生产渲染路径：真实 ConnectionHandler._init_prompt_enhancement——内部经
    device_theme 判定（上报为准）→ get_current_theme_cards → render_expression_list
    → build_enhanced_prompt 注入 {{expression_list}}。返回渲染产物文本。"""
    from core.connection import ConnectionHandler

    captured = []
    stub = SimpleNamespace(
        device_id=device_id,
        device_theme_id=theme_id,
        prompt_manager=pm,
        config={"prompt": "你是测试角色小墨"},
        client_ip=None,
        features={"emoji": True},
        logger=pm.logger,
        change_system_prompt=captured.append,
    )
    ConnectionHandler._init_prompt_enhancement(stub)
    assert captured, "渲染路径应产出系统提示词"
    return captured[0]


async def _report_and_rerender(stub, theme_id):
    """模拟设备上行一条 xiaozhi_theme_state（真实 handler 受理）并在主题变化时
    触发生产补渲染调度（executor.submit 即时执行 = 连接执行器同步替身）。"""
    from core.handle.textHandler.xiaozhiThemeStateMessageHandler import (
        XiaozhiThemeStateMessageHandler,
    )

    await XiaozhiThemeStateMessageHandler().handle(
        stub, {"type": "xiaozhi_theme_state", "theme_id": theme_id}
    )


class ThemeExpressionListPromptIT:
    """IP-18 四条断言（部署登记 cards → 设备上报 → 判定 → 渲染 → 同一清单供下发）。

    类名由 integration-test.md 集成点矩阵冻结（`ThemeExpressionListPromptIT`），
    非 pytest 默认 `Test*` 前缀，以 `__test__ = True` 显式纳入收集。
    """

    __test__ = True

    # ── 断言①（AC-107）──

    def test_it18_1_ac107_two_themes_render_different_lists_matching_cards(
        self, pm, deploy_entries, theme_source_cards
    ):
        """两主题渲染出的表情清单段内容**不同**且**各自等于其卡清单**：
        清单段逐行等于 render_expression_list 输出；渲染取卡（生产判定路径）
        == 部署登记 cards == scripts 主题源 cards（三源一致，部署滞后即红）。"""
        blocks = {}
        for tid in ("paopao", "robot"):
            # 生产判定路径取卡（真实部署索引）
            conn = SimpleNamespace(device_id="dev-it18-1", device_theme_id=tid)
            cards = device_theme_mod.get_current_theme_cards(conn)
            assert cards == deploy_entries[tid].get("cards"), (
                f"主题 {tid} 渲染取卡必须等于部署登记 cards"
            )
            assert cards == theme_source_cards[tid], (
                f"主题 {tid} 部署登记 cards 必须与 scripts 主题源逐字段一致"
                "（部署登记与主题源漂移）"
            )

            rendered = _render_for_theme_id(pm, tid, device_id="dev-it18-1")
            block = _extract_list_block(rendered)
            blocks[tid] = block

            # 清单段逐行等于 render_expression_list 输出（行数 = 卡数、逐行相等）
            expected_lines = render_expression_list(cards).split("\n")
            assert len(block) == len(cards), (
                f"主题 {tid} 清单段行数应等于卡数 {len(cards)}，实际 {len(block)}"
            )
            assert block == expected_lines, (
                f"主题 {tid} 清单段必须逐行等于 render_expression_list(cards) 输出，"
                f"实际：{block}"
            )
            # 逐行等于卡字段冻结格式「符号 语义名 — 描述」
            for line, card in zip(block, cards):
                assert line == f"{card['symbol']} {card['name']} — {card['desc']}", (
                    f"主题 {tid} 清单行与卡字段不符：{line!r}"
                )

        assert blocks["paopao"] != blocks["robot"], (
            "两主题渲染出的表情清单段内容必须不同"
        )
        assert len(blocks["paopao"]) == 20 and len(blocks["robot"]) == 6, (
            "真实主题卡数：paopao 20 / robot 6"
        )

    # ── 断言②（AC-107）──

    @pytest.mark.asyncio
    async def test_it18_2_ac107_rerender_follows_theme_switch(self, pm):
        """换主题后重渲染随之变化：设备上报真实 handler 受理 → 连接执行器补调度
        重渲染（生产 _init_prompt_enhancement）→ 清单段跟随新主题卡清单；
        robot → paopao → robot 双向切换各渲染一次即变。"""
        from core.connection import ConnectionHandler

        captured = []
        stub = SimpleNamespace(
            device_id="dev-it18-2",
            device_theme_id="robot",  # 初始已上报 robot（连接态）
            prompt_manager=pm,
            config={"prompt": "你是测试角色小墨"},
            client_ip=None,
            features={"emoji": True},
            logger=pm.logger,
            change_system_prompt=captured.append,
            # 主题变化时 handler 经 executor.submit 补调度重渲染（§1.11）：
            # 同步替身即时执行，重渲染读取最新连接态主题
            executor=SimpleNamespace(submit=lambda fn: fn()),
        )
        stub._init_prompt_enhancement = (
            lambda: ConnectionHandler._init_prompt_enhancement(stub)
        )

        ConnectionHandler._init_prompt_enhancement(stub)
        assert len(captured) == 1, "初始渲染恰一次"
        block_robot_1 = _extract_list_block(captured[0])

        # 上报 paopao：真实 handler 受理 → 重渲染随之变化
        await _report_and_rerender(stub, "paopao")
        assert stub.device_theme_id == "paopao", "上报 paopao 应被受理写入连接态"
        assert len(captured) == 2, "主题变化应补调度一轮重渲染"
        block_paopao = _extract_list_block(captured[1])
        assert block_paopao != block_robot_1, "换主题后重渲染清单段必须随之变化"

        # 回切 robot：再次上报 → 再次重渲染回到 robot 清单
        await _report_and_rerender(stub, "robot")
        assert stub.device_theme_id == "robot"
        assert len(captured) == 3, "第二次换主题应再补调度一轮重渲染"
        block_robot_2 = _extract_list_block(captured[2])
        assert block_robot_2 == block_robot_1, "回切 robot 后清单段应恢复原内容"

        # 重渲染产物与各主题卡清单的冻结行格式一致
        for block, tid in (
            (block_robot_1, "robot"), (block_paopao, "paopao"),
            (block_robot_2, "robot"),
        ):
            conn = SimpleNamespace(device_id="dev-it18-2", device_theme_id=tid)
            cards = device_theme_mod.get_current_theme_cards(conn)
            assert block == render_expression_list(cards).split("\n"), (
                f"重渲染清单段必须等于主题 {tid} 卡清单的 render_expression_list 输出"
            )

    # ── 断言③（AC-107 / AC-108）──

    @pytest.mark.asyncio
    async def test_it18_3_ac107_ac108_fallback_chain_empty_list_no_downlink(
        self, pm, session_factory, deploy_entries
    ):
        """回退口径正确；仍无 → 空清单 + 不下发：
        a. 未上报 → 回退 t_user_theme（robot）→ 清单 = 用户主题卡清单；
        b. 上报未登记主题 → 不采纳 → 仍回退用户主题；
        c. 未上报 + 无用户主题记录 → 判定 None → 渲染空清单段 + 下发链路零载荷。"""
        from core.connection import ConnectionHandler

        with session_factory() as session:
            from core.user.models import Device, UserTheme

            session.add(Device(device_id=_FB_DEV_A, device_name="设备回退甲",
                               user_id=_FB_USER_A, is_default=True))
            session.add(UserTheme(user_id=_FB_USER_A, theme_id="robot"))
            session.add(Device(device_id=_FB_DEV_B, device_name="设备回退乙",
                               user_id=_FB_USER_B, is_default=True))
            session.commit()

        # a. 未上报（连接无 device_theme_id 属性）→ 回退用户主题 robot
        captured_a = []
        stub_a = SimpleNamespace(
            device_id=_FB_DEV_A,
            prompt_manager=pm,
            config={"prompt": "你是测试角色小墨"},
            client_ip=None,
            features={"emoji": True},
            logger=pm.logger,
            change_system_prompt=captured_a.append,
        )
        assert device_theme_mod.get_current_theme_id(stub_a) == "robot", (
            "未上报时应回退 t_user_theme 用户主题"
        )
        ConnectionHandler._init_prompt_enhancement(stub_a)
        cards_robot = device_theme_mod.get_current_theme_cards(stub_a)
        assert cards_robot == deploy_entries["robot"].get("cards"), (
            "回退主题的渲染取卡应等于 robot 部署登记卡清单"
        )
        block_a = _extract_list_block(captured_a[0])
        assert block_a == render_expression_list(cards_robot).split("\n"), (
            "回退口径下清单段应等于用户主题（robot）卡清单渲染"
        )

        # b. 上报未登记主题 ghost → 真实 handler 不采纳 → 仍回退用户主题
        stub_b = SimpleNamespace(
            device_id=_FB_DEV_A,
            device_theme_id=None,
            prompt_manager=pm,
            config={"prompt": "你是测试角色小墨"},
            client_ip=None,
            features={"emoji": True},
            logger=pm.logger,
            change_system_prompt=captured_a.append,
            executor=SimpleNamespace(submit=lambda fn: fn()),
        )
        stub_b._init_prompt_enhancement = (
            lambda: ConnectionHandler._init_prompt_enhancement(stub_b)
        )
        before = len(captured_a)
        await _report_and_rerender(stub_b, "ghost-theme-not-registered")
        assert getattr(stub_b, "device_theme_id") is None, (
            "未登记主题上报不得写入连接态"
        )
        assert len(captured_a) == before, "未登记主题不采纳、不触发重渲染"
        assert device_theme_mod.get_current_theme_id(stub_b) == "robot", (
            "未登记上报被拒后应仍回退 t_user_theme"
        )

        # c. 未上报 + 无用户主题记录 → 判定 None → 空清单 + 不下发
        captured_c = []
        stub_c = SimpleNamespace(
            device_id=_FB_DEV_B,
            prompt_manager=pm,
            config={"prompt": "你是测试角色小墨"},
            client_ip=None,
            features={"emoji": True},
            logger=pm.logger,
            change_system_prompt=captured_c.append,
            websocket=SimpleNamespace(send=AsyncMock()),
            session_id="sess-it18-fb",
        )
        assert device_theme_mod.get_current_theme_id(stub_c) is None, (
            "无用户主题记录时判定应为 None"
        )
        assert device_theme_mod.get_current_theme_cards(stub_c) == [], (
            "无主题时卡清单应为空"
        )
        assert render_expression_list([]) == "", "空卡清单渲染应为空段"

        ConnectionHandler._init_prompt_enhancement(stub_c)
        assert captured_c, "无主题仍应产出系统提示词"
        block_c = _extract_list_block(captured_c[0])
        assert block_c == [], f"无主题应渲染空清单段，实际：{block_c}"
        for tid in ("paopao", "robot"):
            for card in deploy_entries[tid].get("cards", []):
                assert f"{card['symbol']} {card['name']} —" not in captured_c[0], (
                    f"无主题渲染不得混入 {tid} 卡行"
                )

        # 不下发：轮末/文本符号即使命中真源兜底扫描集，无卡即无解析 → 零载荷
        await textUtils.get_emotion(stub_c, "🙂嗨")
        assert stub_c.websocket.send.call_args_list == [], (
            "无主题时表情下发链路必须零载荷（不下发）"
        )

    # ── 断言④（AC-108）──

    @pytest.mark.asyncio
    async def test_it18_4_ac108_same_card_list_drives_downlink_mapping(
        self, deploy_entries
    ):
        """同一卡清单同时驱动下发映射：渲染取卡（get_current_theme_cards）的
        同一份清单，其符号 → 形象名解析结果即 get_emotion 实际下发载荷；
        双主题逐主题验证，且形象名在索引 expressions 登记内（真实 rig 拥有）。"""
        for tid in ("paopao", "robot"):
            conn = SimpleNamespace(
                device_id="dev-it18-4",
                device_theme_id=tid,
                session_id="sess-it18-4",
                logger=MagicMock(),
                websocket=SimpleNamespace(send=AsyncMock()),
            )
            cards = device_theme_mod.get_current_theme_cards(conn)
            assert cards == deploy_entries[tid].get("cards"), (
                f"主题 {tid} 下发解析的卡清单必须与渲染同源（部署登记）"
            )
            target_symbol = "😠"
            target_card = next(
                c for c in cards if c.get("symbol") == target_symbol
            )

            await textUtils.get_emotion(conn, f"有点{target_symbol}了")
            sent = conn.websocket.send.call_args_list
            assert len(sent) == 1, f"主题 {tid} 恰下发一条 emote"
            payload = json.loads(sent[0].args[0])
            assert payload == {
                "type": "emote",
                "emotion": target_card["expr"],
                "session_id": "sess-it18-4",
            }, (
                f"主题 {tid} 下发载荷必须由同一卡清单中 {target_symbol} 卡的 "
                f"expr={target_card['expr']!r} 驱动，实际：{payload}"
            )
            # 同一清单解析面一致（卡 → 形象名 + 标准表情）
            assert resolve_theme_symbol(cards, target_symbol) == (
                target_card["expr"], target_card["standard"],
            )
            # 形象名在该主题索引 expressions 登记内（真实 rig 拥有该形象）
            expr_ids = {
                e.get("id") for e in deploy_entries[tid].get("expressions", [])
            }
            assert payload["emotion"] in expr_ids, (
                f"主题 {tid} 下发形象名 {payload['emotion']!r} 应在索引 "
                f"expressions 登记内 {sorted(expr_ids)}"
            )
