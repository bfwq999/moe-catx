# test_send_emote.py — 服务端情绪主动下发（20261116_standard-emotion-set AC-108/113
# 换代口径；REQ-43.1/43.2 消息结构契约沿用不变）。
#
# 覆盖：send_emote 的 JSON 结构/默认值/异常路径（结构与字段名零变更）；
# get_emotion 按「符号 → 当前主题卡 → 形象名」解析下发（主题外符号/无主题静默
# 不发，AC-108）；EMOJI_MAP 退役静态守护（AC-113）。
# mock 写法仿 tests/test_websocket_keepalive.py（SimpleNamespace + AsyncMock）；
# 主题卡经 monkeypatch device_theme.get_current_theme_cards 注入内存卡表
# （不读写 data/xiaozhi 索引与运行库；卡解析仍走真源文件直读，不打桩）。

import inspect
import json
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock, patch

import pytest

from core.utils import device_theme
from core.utils import textUtils

# 主主题卡表（🙂/😆/😔/😴 四卡；expr=形象名，AC-108 解析链输入）
THEME_CARDS = [
    {"symbol": "🙂", "expr": "HAPPY", "name": "微笑", "desc": "抿嘴笑"},
    {"symbol": "😆", "expr": "LAUGH", "name": "大笑", "desc": "咧嘴大笑"},
    {"symbol": "😔", "expr": "SAD", "name": "低落", "desc": "垂头丧气"},
    {"symbol": "😴", "expr": "SLEEPY", "name": "犯困", "desc": "打盹"},
]
# robot 主题卡表（无 😴 卡——AC-108 主题外符号夹具）
ROBOT_CARDS = [
    {"symbol": "🙂", "expr": "robot_smile", "name": "微笑", "desc": "机器人微笑"},
    {"symbol": "😆", "expr": "robot_cheer", "name": "欢呼", "desc": "机器人欢呼"},
]


def _make_conn(session_id="sess-001", cards=None):
    """ConnectionHandler 轻量替身：只含 emote 链路依赖字段（cards=内存主题卡表）。"""
    conn = SimpleNamespace(
        session_id=session_id,
        logger=MagicMock(),
        websocket=SimpleNamespace(send=AsyncMock()),
    )
    if cards is not None:
        conn.theme_cards = cards
    return conn


@pytest.fixture
def patch_theme_cards(monkeypatch):
    """device_theme.get_current_theme_cards → conn.theme_cards（§1.12 判定替身）。"""
    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )


# ── 既有契约：send_emote 独立下发（消息结构与字段名零变更）─────────────────


@pytest.mark.asyncio
async def test_send_emote_message_structure():
    """send_emote 须发送 {"type":"emote","emotion":...,"session_id":...} 的 JSON。"""
    conn = _make_conn(session_id="sess-42")
    await textUtils.send_emote(conn, "sad")
    conn.websocket.send.assert_awaited_once()
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["type"] == "emote"
    assert payload["emotion"] == "sad"
    assert payload["session_id"] == "sess-42"
    # emote 消息不带 text 字段（与 llm 消息区分）
    assert "text" not in payload


@pytest.mark.asyncio
async def test_send_emote_default_emotion():
    """默认参数 emotion="smile"（本体零变更，载荷取值域 = 主题形象名）。"""
    conn = _make_conn()
    await textUtils.send_emote(conn)
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["emotion"] == "smile"


@pytest.mark.asyncio
async def test_send_emote_send_failure_warns_not_raises():
    """websocket.send 抛异常时记录告警且不向上传播（会话不中断）。"""
    conn = _make_conn()
    conn.websocket.send = AsyncMock(side_effect=RuntimeError("boom"))
    await textUtils.send_emote(conn, "sad")  # 不得抛
    conn.logger.bind.return_value.warning.assert_called_once()
    assert "boom" in conn.logger.bind.return_value.warning.call_args[0][0]


# ── AC-108：get_emotion 符号 → 当前主题卡 → 形象名 ─────────────────────────


@pytest.mark.asyncio
async def test_AC108_5_symbol_resolves_to_theme_expr(patch_theme_cards):
    """🙂 → 当前主题卡解析出的形象名 HAPPY，载荷逐键断言（type/emotion/session_id）。"""
    conn = _make_conn(session_id="sess-7", cards=THEME_CARDS)
    await textUtils.get_emotion(conn, "🙂嗨")
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload == {
        "type": "emote",
        "emotion": "HAPPY",
        "session_id": "sess-7",
    }


@pytest.mark.asyncio
async def test_AC108_5_first_hit_order_preserved(patch_theme_cards):
    """扫文本首命中顺序语义保留：😆 先于 😔 → 发 😆 的形象名且恰一次下发。"""
    conn = _make_conn(session_id="sess-8", cards=THEME_CARDS)
    with patch.object(textUtils, "send_emote", new=AsyncMock()) as mock_send:
        await textUtils.get_emotion(conn, "😆你好😔世界")
    mock_send.assert_awaited_once_with(conn, "LAUGH")


@pytest.mark.asyncio
async def test_AC108_6_unknown_symbol_not_sent(patch_theme_cards):
    """主题外符号（robot 主题卡表无 😴 卡）→ 无 emote 下发、无异常（静默忽略）。"""
    conn = _make_conn(cards=ROBOT_CARDS)
    await textUtils.get_emotion(conn, "😴晚安")  # 😴 在真源兜底符号集但不在卡表
    conn.websocket.send.assert_not_awaited()


@pytest.mark.asyncio
async def test_AC108_6_unknown_symbol_ignored_not_blocking(patch_theme_cards):
    """主题外符号忽略不阻断后续符号：😴(主题外) 后随 😆(主题内) → 发 😆 形象名。"""
    conn = _make_conn(cards=ROBOT_CARDS)
    await textUtils.get_emotion(conn, "😴不过😆你好")
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload == {
        "type": "emote",
        "emotion": "robot_cheer",
        "session_id": "sess-001",
    }


@pytest.mark.asyncio
async def test_AC108_7_no_theme_not_sent(patch_theme_cards):
    """get_current_theme_cards==[]（无主题）→ 🙂 不可解析出卡 → 不发送（卡解析 None 即不发）。"""
    conn = _make_conn(session_id="sess-9", cards=[])
    await textUtils.get_emotion(conn, "🙂嗨")
    conn.websocket.send.assert_not_awaited()


@pytest.mark.asyncio
async def test_get_emotion_no_symbol_no_default_send(patch_theme_cards):
    """无符号文本不再默认发 smile（缺省兜底语义移交轮末 finish_round_emote）。"""
    conn = _make_conn(cards=THEME_CARDS)
    await textUtils.get_emotion(conn, "普通文本没有表情")
    conn.websocket.send.assert_not_awaited()


@pytest.mark.asyncio
async def test_get_emotion_send_failure_not_raised(patch_theme_cards):
    """发送失败不抛（经 send_emote 的告警路径）。"""
    conn = _make_conn(cards=THEME_CARDS)
    conn.websocket.send = AsyncMock(side_effect=RuntimeError("net down"))
    await textUtils.get_emotion(conn, "🙂嗨")  # 不得抛
    conn.logger.bind.return_value.warning.assert_called()


# ── AC-113：EMOJI_MAP 下发语义退役静态守护 ─────────────────────────────────


def test_AC113_1_emote_path_no_emoji_map_reference():
    """textUtils 源码不含 EMOJI_MAP 标识符（读源文件文本断言：下发路径零引用）。"""
    source = inspect.getsource(textUtils)
    assert "EMOJI_MAP" not in source
