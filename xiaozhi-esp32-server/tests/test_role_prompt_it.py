# -*- coding: utf-8 -*-
"""IT-16（IP-16 断言①②③④）：角色绑定数据 ↔ 分段提示词组装 ↔ 会话装配。

真实依赖：生产同源渲染路径（PromptManager.build_enhanced_prompt，真实
agent-base-prompt.txt 模板）+ 角色数据解析（resolve_device_persona，真实迁移链
临时库 + 临时 roles.json）；不桩数据访问层、不出桩替代渲染。
断言（specs/specs/xiaozhi-service/specify/integration-test.md IP-16）：
① 绑定角色后渲染产物角色段含性别称呼/年龄档锚点/性格行为化/补充文本（AC-117）
② 占位符契约与固定段内容不破坏；表情清单段经 {{expression_list}} 按主题卡渲染
  （AC-118 占位符契约 + AC-107 清单注入——旧「模板内联 23 名清单」契约已随
  EMOJI_MAP 退役被 AC-107 取代）
③ 无角色渲染产物与现状一致（AC-119）
④ 未知/空性格标签安全忽略（AC-120）
断言⑦（既有 AC-70~77 渲染契约回归）由全量回归中的 test_agent_prompt_render.py
复跑承载，本文件不重复建副本。
运行：cd xiaozhi-esp32-server && pytest tests/test_role_prompt_it.py -v
"""
import os
import sys
import tempfile

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.user import database as db_mod
from core.user.models import Device
from core.user.role_service import resolve_device_persona
from core.utils.expression_catalog import render_expression_list
from core.utils.prompt_manager import PromptManager
from core.utils.role_persona import AGE_TIER_STYLES, PERSONALITY_TRAITS

# IT-16 表情清单段对拍卡（AC-107）：语义名刻意避开退役 23 名，防与模板固定段混淆
CARDS_IT16 = [
    {"symbol": "🌟", "name": "it16_shine", "desc": "IT-16 清单段对拍卡①"},
    {"symbol": "🧸", "name": "it16_cozy", "desc": "IT-16 清单段对拍卡②"},
]


def _fresh_db_url():
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    return f"sqlite:///{path}", path


@pytest.fixture(scope="module")
def role_db():
    """模块级临时库：真实迁移链建库（t_roles + 种子 + t_devices.role_id）。"""
    url, path = _fresh_db_url()
    db_mod.db.init(url=url)
    yield db_mod.db
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(scope="module")
def prompt_manager():
    """生产同源渲染器：真实模板文件（agent-base-prompt.txt）。"""
    config = {"prompt_template": "agent-base-prompt.txt"}
    return PromptManager(config)


def _seed_device(device_id: str, role_description: str = None):
    with db_mod.get_session() as s:
        s.add(Device(user_id=1, device_id=device_id, device_name="IT16设备",
                     is_default=True, role_description=role_description))
        s.commit()


def _bind_role(roles_json, device_id: str, role_name: str, **overrides):
    """文件模式绑定：改写临时 roles.json 中角色字段 + Device.role_id 落库。

    personality_tags 传数组（文件形态）；overrides 其余键直接覆盖角色定义。
    """
    if overrides:
        roles_json.update(role_name, **overrides)
    role_id = roles_json.id_by_name(role_name)
    with db_mod.get_session() as s:
        device = s.query(Device).filter(Device.device_id == device_id).first()
        device.role_id = role_id
        s.commit()
        return role_id


GLOBAL_PROMPT = "全局默认人设（无设备角色时沿用）"


def _render(prompt_manager, device_id: str, base_prompt: str, emoji_enabled=True,
            expression_list: str = ""):
    """生产同源渲染：与 connection._init_prompt_enhancement 的装配口径一致
    （表情清单经 render_expression_list 产出后注入 {{expression_list}}，AC-107）。"""
    return prompt_manager.build_enhanced_prompt(
        base_prompt, device_id, None, emoji_enabled=emoji_enabled,
        expression_list=expression_list,
    )


# ---------------------------------------------------------------------------
# 断言①（AC-117）：绑定角色后渲染产物角色段四要素
# ---------------------------------------------------------------------------
def test_IT16_assert1_AC117_persona_segment_rendered(role_db, roles_json, prompt_manager):
    _seed_device("dev-it16-1")
    _bind_role(roles_json, "dev-it16-1", "小雨", persona_note="会记得你上次聊到的话题")
    persona = resolve_device_persona("dev-it16-1")
    assert persona, "绑定角色后应解析出角色段"
    rendered = _render(prompt_manager, "dev-it16-1", persona)

    # 角色段经 {{base_prompt}} 注入：四要素出现在渲染产物
    assert "小雨" in rendered
    assert "女性" in rendered
    assert AGE_TIER_STYLES["youth"] in rendered
    assert PERSONALITY_TRAITS["温柔"] in rendered
    assert "会记得你上次聊到的话题" in rendered


# ---------------------------------------------------------------------------
# 断言②（AC-118）：占位符契约与固定段不破坏、表情清单维持模板内联
# ---------------------------------------------------------------------------
def test_IT16_assert2_AC118_template_contract_intact(role_db, roles_json, prompt_manager):
    _seed_device("dev-it16-2")
    _bind_role(roles_json, "dev-it16-2", "豆豆")
    persona = resolve_device_persona("dev-it16-2")
    expr_list = render_expression_list(CARDS_IT16)
    rendered = _render(prompt_manager, "dev-it16-2", persona, emoji_enabled=True,
                       expression_list=expr_list)

    # 占位符契约：角色段完整替换 {{base_prompt}}，无残留占位符
    assert "{{base_prompt}}" not in rendered
    assert persona in rendered
    # 固定段内容不破坏（模板既有固定段示例句）
    assert "Current time" in rendered
    # 表情清单段经 {{expression_list}} 按主题卡渲染（AC-107，取代旧内联清单契约）
    assert "{{expression_list}}" not in rendered
    for card in CARDS_IT16:
        assert f"{card['symbol']} {card['name']} — {card['desc']}" in rendered


# ---------------------------------------------------------------------------
# 断言③（AC-119）：无角色渲染产物与现状一致（角色链路零动作）
# ---------------------------------------------------------------------------
def test_IT16_assert3_AC119_no_role_matches_current_behaviour(role_db, roles_json, prompt_manager):
    _seed_device("dev-it16-3")  # role_id NULL、role_description NULL
    assert resolve_device_persona("dev-it16-3") is None

    # 角色链路零动作：_resolve_device_role 不改写 config prompt
    from config.logger import setup_logging
    from core.connection import ConnectionHandler

    config = {"prompt": GLOBAL_PROMPT}
    fake_self = type("FakeConn", (), {})()
    fake_self.device_id = "dev-it16-3"
    fake_self.config = config
    fake_self.logger = setup_logging()
    ConnectionHandler._resolve_device_role(fake_self)
    assert config["prompt"] == GLOBAL_PROMPT

    # 渲染产物与「直接渲染全局 prompt」现状一致
    with_persona_path = _render(prompt_manager, "dev-it16-3", GLOBAL_PROMPT)
    baseline = _render(prompt_manager, "dev-no-role-baseline", GLOBAL_PROMPT)
    assert with_persona_path == baseline


# ---------------------------------------------------------------------------
# 断言④（AC-120）：未知/空性格标签安全忽略（渲染产物不含意外词）
# ---------------------------------------------------------------------------
def test_IT16_assert4_AC120_unknown_tags_safe(role_db, roles_json, prompt_manager):
    _seed_device("dev-it16-4")
    _bind_role(roles_json, "dev-it16-4", "皮皮", personality_tags=["活泼", "{{injected}}", "捣蛋鬼"])
    persona = resolve_device_persona("dev-it16-4")
    assert persona
    rendered = _render(prompt_manager, "dev-it16-4", persona)

    assert PERSONALITY_TRAITS["活泼"] in rendered
    assert "{{injected}}" not in rendered
    assert "捣蛋鬼" not in rendered
    # 空标签档位：personality_tags 置空后角色段仍可渲染
    _bind_role(roles_json, "dev-it16-4", "皮皮", personality_tags=[])
    persona_empty = resolve_device_persona("dev-it16-4")
    assert persona_empty and "皮皮" in persona_empty
