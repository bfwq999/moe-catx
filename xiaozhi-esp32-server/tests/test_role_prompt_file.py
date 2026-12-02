# -*- coding: utf-8 -*-
"""IT-16（IP-16 断言⑧）：角色目录形态 + prompt_file 两级优先（20261116_role-prompt）。

真实依赖：生产同源读取链（roles_file.load_roles/find_role/read_prompt_text +
role_service.resolve_device_persona + 临时库 Device 表）；角色文件走临时目录替身
（索引 + 提示词文档，文档相对索引目录解析）。
断言（AC-122/123/124 + AC-125 清单载荷）：
⑧ 文档双分支：非空 ⇒ 解析产物 = 文档原文 strip（自动生成段不产出、persona_note
  不融入）；缺失/为空/缺省 ⇒ 与 AC-117 自动生成口径逐字一致；改文档二次解析
  即时取新值（不重启）；prompt_file 校验四分支（非字符串跳过 warn 其余生效 /
  缺省为空=未定义 / 穿越绝对路径拒绝 warn / 文档缺失为空=未定义）。
运行：cd xiaozhi-esp32-server && pytest tests/test_role_prompt_file.py -v
"""
import os
import sys
import tempfile

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.user import database as db_mod
from core.user import roles_file
from core.user.models import Device
from core.user.role_service import RoleService, resolve_device_persona
from core.user.roles_file import load_roles, read_prompt_text
from core.utils.role_persona import AGE_TIER_STYLES, PERSONALITY_TRAITS, build_persona_prompt

DOC = "该角色的人设提示词手写版。\n第二行手写内容。\n"


def _fresh_db():
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    return path


@pytest.fixture(scope="module")
def prompt_db():
    path = _fresh_db()
    db_mod.db.init(url=f"sqlite:///{path}")
    yield db_mod.db
    if os.path.exists(path):
        os.remove(path)


def _seed_and_bind(device_id: str, role_id: int):
    with db_mod.get_session() as s:
        s.add(Device(user_id=1, device_id=device_id, device_name="角色提示词设备",
                     is_default=True, role_id=role_id))
        s.commit()


def _bound_device(roles_json, name="手写角色", **kw):
    """追加角色并绑定一台新设备，返回 (device_id, role_id)。"""
    role_id = roles_json.append(name=name, gender="male", age_tier="youth",
                                persona_note="补充描述一句", **kw)
    device_id = f"dev-prompt-{name}"
    _seed_and_bind(device_id, role_id)
    return device_id, role_id


def _seed_device(device_id: str, role_id=None, wake_word=None):
    """按需播种设备行（role_id / wake_word 可选，AC-136 唤醒词句用）。"""
    with db_mod.get_session() as s:
        s.add(Device(user_id=1, device_id=device_id, device_name="称呼设备",
                     is_default=True, role_id=role_id, wake_word=wake_word))
        s.commit()


# ---------------------------------------------------------------------------
# AC-122：prompt_file 校验四分支（AC-125 清单载荷剥离一并核）
# ---------------------------------------------------------------------------
class TestPromptFileValidation_AC122:
    def test_AC_122_non_string_skipped_rest_effective(self, roles_json):
        """非字符串 prompt_file：跳过该属性并 warn，其余字段照常生效（不整条拒绝）。"""
        roles_json.append(name="类型错角色", gender="male", age_tier="youth",
                          prompt_file=123)
        roles = load_roles()
        target = [r for r in roles if r["name"] == "类型错角色"]
        assert len(target) == 1  # 条目未整条拒绝
        assert target[0]["prompt_file"] is None
        assert target[0]["gender"] == "male"  # 其余字段照常生效

    def test_AC_122_missing_or_empty_undefined(self, roles_json):
        """属性缺省 / 空串 = 未定义（prompt_file 归一为 None）。"""
        roles_json.append(name="缺省角色", gender="female", age_tier="youth")
        roles_json.append(name="空串角色", gender="female", age_tier="youth",
                          prompt_file="   ")
        by_name = {r["name"]: r for r in load_roles()}
        assert by_name["缺省角色"]["prompt_file"] is None
        assert by_name["空串角色"]["prompt_file"] is None

    def test_AC_122_traversal_rejected(self, roles_json):
        """路径穿越（`..` 分段 / 绝对路径）拒绝并 warn（归一 None）。"""
        roles_json.append(name="穿越角色", gender="male", age_tier="teen",
                          prompt_file="../escape.md")
        roles_json.append(name="绝对角色", gender="male", age_tier="teen",
                          prompt_file="/etc/passwd")
        by_name = {r["name"]: r for r in load_roles()}
        assert by_name["穿越角色"]["prompt_file"] is None
        assert by_name["绝对角色"]["prompt_file"] is None

    def test_AC_122_doc_missing_or_empty_undefined(self, roles_json):
        """文档缺失 / 为空 = 未定义（read_prompt_text 返回 None，回退自动生成）。"""
        role_id = roles_json.append(name="缺文档角色", gender="male", age_tier="youth",
                                    prompt_file="不存在的文档.md")
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        assert read_prompt_text(role) is None
        role_id2 = roles_json.append(name="空文档角色", gender="male", age_tier="youth",
                                     prompt_file="empty.md")
        roles_json.write_doc("empty.md", "   \n  ")
        role2 = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id2)
        assert read_prompt_text(role2) is None

    def test_AC_125_list_payload_strips_prompt_file(self, roles_json):
        """AC-125：GET roles 清单载荷字段集不变——内部键 prompt_file 不出现。"""
        roles_json.append(name="载荷角色", gender="male", age_tier="youth",
                          prompt_file="doc.md")
        result = RoleService().list_roles()
        assert result["success"]
        for role in result["roles"]:
            assert "prompt_file" not in role
        # 既有字段集不变（与缺省字段对拍）
        keys = set(result["roles"][0].keys())
        assert keys == {"id", "name", "gender", "age_tier", "personality_tags",
                        "persona_note", "enabled"}


# ---------------------------------------------------------------------------
# AC-123：两级优先（文档非空 ⇒ 原文；缺失/为空/缺省 ⇒ 自动生成逐字零回归）
# ---------------------------------------------------------------------------
class TestTwoLevelPriority_AC123:
    def test_AC_123_doc_nonempty_replaces_autogen(self, prompt_db, roles_json):
        """文档存在且非空 ⇒ 解析产物 == 文档原文 strip；自动生成要素不出现、
        persona_note 不融入。"""
        roles_json.write_doc("手写.md", DOC)
        device_id, _ = _bound_device(roles_json, prompt_file="手写.md")
        persona = resolve_device_persona(device_id)
        assert persona == DOC.strip()  # 等于文档原文 strip
        # 自动生成段要素不产出
        assert AGE_TIER_STYLES["youth"] not in persona
        assert "补充描述一句" not in persona  # persona_note 不融入
        assert "男性" not in persona

    def test_AC_123_doc_missing_falls_back_autogen_verbatim(self, prompt_db, roles_json):
        """文档缺失 ⇒ 与 AC-117 自动生成口径逐字一致（零回归对拍）。"""
        device_id, role_id = _bound_device(roles_json, name="缺文档设备",
                                                prompt_file="没有.md")
        persona = resolve_device_persona(device_id)
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        assert persona == build_persona_prompt(role)

    def test_AC_123_doc_empty_falls_back_autogen(self, prompt_db, roles_json):
        """文档为空（strip 后空）⇒ 自动生成段。"""
        roles_json.write_doc("空.md", "  \n ")
        device_id, role_id = _bound_device(roles_json, name="空文档设备",
                                                prompt_file="空.md")
        persona = resolve_device_persona(device_id)
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        assert persona == build_persona_prompt(role)

    def test_AC_123_no_prompt_file_autogen(self, prompt_db, roles_json):
        """prompt_file 缺省 ⇒ 自动生成段（既有路径逐字零回归）。"""
        device_id, role_id = _bound_device(roles_json, name="无属性设备")
        persona = resolve_device_persona(device_id)
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        assert persona == build_persona_prompt(role)
        assert PERSONALITY_TRAITS is not None  # 生成链在位（防误删 import 语义）

    def test_AC_123_preset_roles_doc_equals_autogen(self, roles_json):
        """预置 8 角色提示词文档初版 = 自动生成段等价文案（CHK-6，逐字对拍）。"""
        from core.utils.role_persona import build_persona_prompt as bp

        for r in roles_json.roles:
            doc_path = os.path.join(os.path.dirname(roles_json.path), f"{r['name']}.md")
            if not os.path.exists(doc_path):
                continue  # 替身目录无预置文档时跳过（真仓库 data/roles/ 由 T-45 全量核）
            assert read_prompt_text({**r, "prompt_file": f"{r['name']}.md"}) == bp(r)


# ---------------------------------------------------------------------------
# AC-124：运行时动态生效（改文档不重启，二次解析即时取新值）
# ---------------------------------------------------------------------------
class TestRuntimeDynamic_AC124:
    def test_AC_124_doc_rewrite_effective_immediately(self, prompt_db, roles_json):
        """改提示词文档后二次解析即时取到新值（每次读盘语义）。"""
        roles_json.write_doc("动态.md", "第一版提示词")
        device_id, _ = _bound_device(roles_json, name="动态设备",
                                          prompt_file="动态.md")
        assert resolve_device_persona(device_id) == "第一版提示词"
        roles_json.write_doc("动态.md", "第二版提示词")
        assert resolve_device_persona(device_id) == "第二版提示词"
        # 清空文档 ⇒ 回退自动生成（即时）
        roles_json.write_doc("动态.md", "   ")
        device_persona = resolve_device_persona(device_id)
        assert device_persona == build_persona_prompt(
            next(r for r in load_roles(include_disabled=True)
                 if r["name"] == "动态设备")
        )

    def test_AC_124_index_rewrite_effective_immediately(self, prompt_db, roles_json):
        """改索引（prompt_file 换文档）后二次解析即时生效。"""
        roles_json.write_doc("甲.md", "甲文档内容")
        roles_json.write_doc("乙.md", "乙文档内容")
        device_id, _ = _bound_device(roles_json, name="换文档设备",
                                          prompt_file="甲.md")
        assert resolve_device_persona(device_id) == "甲文档内容"
        roles_json.update("换文档设备", prompt_file="乙.md")
        assert resolve_device_persona(device_id) == "乙文档内容"


# ---------------------------------------------------------------------------
# AC-129：会话提示词身份句（bot_name 已设置 ⇒ 称呼句固定于角色段之前）
# ---------------------------------------------------------------------------
class TestWakeWordSentence_AC136:
    SENTENCE = "你的唤醒词是『嗨乐鑫』，用户会用它呼唤你。"
    DEFAULT_MODEL = "wn9l_nihaoxiaozhi_tts3"

    def test_AC_136_wake_word_before_role_segment(self, prompt_db, roles_json):
        """角色 + 非默认唤醒词：唤醒词句前置，角色段随后（AC-136 拼接口径）。"""
        role_id = roles_json.append(name="唤醒词角色", gender="male", age_tier="youth")
        device_id = "dev-ww-1"
        _seed_device(device_id, role_id=role_id, wake_word="wn9_hilexin")
        persona = resolve_device_persona(device_id)
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        assert persona == self.SENTENCE + "\n" + build_persona_prompt(role)
        assert persona.startswith(self.SENTENCE)
        assert persona.index(self.SENTENCE) < persona.index("你的名字叫「唤醒词角色」")

    def test_AC_136_wake_word_only_without_role(self, prompt_db):
        """无角色/无描述 + 非默认唤醒词：唤醒词句单独成段。"""
        device_id = "dev-ww-2"
        _seed_device(device_id, role_id=None, wake_word="wn9_hilexin")
        assert resolve_device_persona(device_id) == self.SENTENCE

    def test_AC_136_default_word_zero_regression(self, prompt_db, roles_json):
        """默认词 / 未设置（NULL / 空串）⇒ 解析产物与现状逐字一致（零回归对拍）。"""
        role_id = roles_json.append(name="默认词角色", gender="female",
                                    age_tier="senior")
        role = next(r for r in load_roles(include_disabled=True) if r["id"] == role_id)
        d1, d2, d3 = "dev-ww-3", "dev-ww-4", "dev-ww-5"
        _seed_device(d1, role_id=role_id, wake_word=self.DEFAULT_MODEL)
        _seed_device(d2, role_id=role_id, wake_word=None)
        _seed_device(d3, role_id=role_id, wake_word="")
        assert resolve_device_persona(d1) == build_persona_prompt(role)
        assert resolve_device_persona(d2) == build_persona_prompt(role)
        assert resolve_device_persona(d3) == build_persona_prompt(role)

    def test_AC_136_wake_word_overrides_description_order(self, prompt_db):
        """唤醒词句同样前置自由文本角色描述（role_description 旧链路共存）。"""
        device_id = "dev-ww-6"
        _seed_device(device_id, role_id=None, wake_word="wn9_hilexin")
        with db_mod.get_session() as sess:
            device = sess.query(Device).filter(Device.device_id == device_id).first()
            device.role_description = "你是一个爱讲故事的机器人"
            sess.commit()
        persona = resolve_device_persona(device_id)
        assert persona.startswith(self.SENTENCE)
        assert "你是一个爱讲故事的机器人" in persona
