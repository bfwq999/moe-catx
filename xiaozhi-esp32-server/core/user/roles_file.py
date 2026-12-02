# -*- coding: utf-8 -*-
"""小智角色文件目录（20261115_xiaozhi-role 文件模式改造，D-CHA-03；
20261116_role-prompt 条件 1 改目录形态，DM-CHA-05）。

角色定义唯一真源 = `data/roles/`（角色目录，随仓库进库）：
- 索引 `data/roles/roles.json`（JSON 数组，每条一个角色）；
- 各角色提示词文档（`prompt_file` 相对索引目录引用，如 `"豆豆.md"`）。
**t_roles 表已去除**——清单/绑定校验/人设与音色解析全部读本目录，
改索引或提示词文档 = 每次读盘即时生效（零迁移、零重启）。

索引文件形状（数组，每条一个角色）：
    [
      {"id": 1, "name": "豆豆", "gender": "male", "age_tier": "infant",
       "personality_tags": ["活泼", "暖心"], "persona_note": null,
       "enabled": true, "prompt_file": "豆豆.md"}
    ]

口径：
- id 稳定整数（t_devices.role_id 引用它），name 全局唯一；
- gender 仅 male/female，age_tier 仅六档（同 data-model §7.1 枚举）；
- `prompt_file`（20261116_role-prompt，AC-122）：可选属性——非字符串取值
  跳过该属性并 warn（不整条拒绝，其余字段照常生效）；属性缺省/为空 = 未定义；
  路径穿越（含 `..` / 绝对路径）拒绝并 warn；指向文档缺失/为空 = 未定义
  （回退自动生成段，read_prompt_text 承载）；文档内容按字面量原样注入
  （不做模板展开，CHK-3 冻结口径）；不出现在移动端载荷（AC-125，
  role_service.list_routes 输出剥离本键）；
- 移除角色 = 直接从 JSON 删条目（无墓碑）：已绑定设备的 role_id 悬空，
  解析链按既有三分支优先级回退（role 查不到 → role_description → 全局默认），
  绑定关系不清理、不可恢复属预期（用户裁定 2026-11-16）；
- 缺失/非法条目跳过并 warn（不崩服务）；清单整体缺失 → 空清单。
"""

import json
import os
from typing import Optional

TAG = __name__

# 枚举（与 data-model §7.1 冻结口径一致；越界条目跳过不入清单）
VALID_GENDERS = ("male", "female")
VALID_AGE_TIERS = ("infant", "child", "teen", "youth", "middle", "senior")

# 测试可注入的文件路径覆盖（None = 用默认路径）
_roles_file_override: Optional[str] = None


def get_roles_file() -> str:
    """角色索引 JSON 路径（data/roles/roles.json；测试经 set_roles_file 覆盖）。"""
    if _roles_file_override:
        return _roles_file_override
    # 项目根 = core/user/ 上两级（与 core/user/database.py 的 data 定位同源）
    project_root = os.path.dirname(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    )
    return os.path.join(project_root, "data", "roles", "roles.json")


def set_roles_file(path: Optional[str]) -> None:
    """测试注入路径（None 恢复默认）。"""
    global _roles_file_override
    _roles_file_override = path


def _log() -> object:
    """懒加载 logger（避免模块导入期日志依赖）。"""
    from config.logger import setup_logging

    return setup_logging().bind(tag=TAG)


def _safe_prompt_rel_path(value: str, role_id) -> Optional[str]:
    """prompt_file 相对路径安全校验（AC-122）。

    路径穿越（含 `..` 分段）或绝对路径一律拒绝并 warn；空串 = 未定义（不 warn）。
    """
    v = value.strip()
    if not v:
        return None
    segments = v.replace("\\", "/").split("/")
    if os.path.isabs(v) or ".." in segments:
        _log().warning(
            f"角色 {role_id} prompt_file 路径穿越/绝对路径已拒绝: {value!r}"
        )
        return None
    return v


def _normalize_role(raw: object) -> Optional[dict]:
    """单条角色校验与归一（非法返回 None；personality_tags 归一为列表）。

    `prompt_file` 归一（20261116_role-prompt，AC-122）：非字符串跳过该属性并
    warn（其余字段照常生效）；缺省/为空 = 未定义；穿越/绝对路径拒绝并 warn。
    归一化结果存内部键 `prompt_file`（安全相对路径或 None），
    移动端载荷剥离见 role_service.list_roles（AC-125）。
    """
    if not isinstance(raw, dict):
        return None
    role_id = raw.get("id")
    name = raw.get("name")
    gender = raw.get("gender")
    age_tier = raw.get("age_tier")
    if not isinstance(role_id, int) or isinstance(role_id, bool) or role_id <= 0:
        return None
    if not isinstance(name, str) or not name.strip():
        return None
    if gender not in VALID_GENDERS or age_tier not in VALID_AGE_TIERS:
        return None
    tags_raw = raw.get("personality_tags", [])
    tags = (
        [t for t in tags_raw if isinstance(t, str) and t.strip()]
        if isinstance(tags_raw, list)
        else []
    )
    note = raw.get("persona_note")
    prompt_file_raw = raw.get("prompt_file")
    if prompt_file_raw is None or (
        isinstance(prompt_file_raw, str) and not prompt_file_raw.strip()
    ):
        prompt_file = None  # 缺省/为空 = 未定义（AC-122）
    elif not isinstance(prompt_file_raw, str):
        _log().warning(
            f"角色 {role_id} prompt_file 非字符串已跳过该属性: {prompt_file_raw!r}"
        )
        prompt_file = None
    else:
        prompt_file = _safe_prompt_rel_path(prompt_file_raw, role_id)
    return {
        "id": role_id,
        "name": name.strip(),
        "gender": gender,
        "age_tier": age_tier,
        "personality_tags": tags,
        "persona_note": note if isinstance(note, str) and note else None,
        "enabled": raw.get("enabled") is not False,
        "prompt_file": prompt_file,
    }


def read_prompt_text(role: dict) -> Optional[str]:
    """读角色提示词文档（20261116_role-prompt，AC-123/AC-124）。

    相对索引文件所在目录解析；每次读盘即时（改文档不重启即时生效，AC-124）。
    文档存在且内容 strip 非空 ⇒ 返回 strip 原文（自动生成段不产出）；文档缺失
    /为空/`prompt_file` 未定义 ⇒ None（回退自动生成段，AC-117 口径）。
    """
    rel = role.get("prompt_file") if isinstance(role, dict) else None
    if not rel:
        return None
    # 纵深防御：非 load_roles 通道传入的 dict 也按 AC-122 复核穿越
    if _safe_prompt_rel_path(rel, role.get("id")) is None:
        return None
    path = os.path.join(os.path.dirname(get_roles_file()), rel)
    try:
        with open(path, "r", encoding="utf-8") as f:
            text = f.read().strip()
    except OSError as e:
        _log().warning(f"角色提示词文档读取失败: {path} ({e})（回退自动生成段）")
        return None
    return text or None  # 空文档 = 未定义（AC-122）


def load_roles(include_disabled: bool = False) -> list:
    """读角色清单（默认仅 enabled；返回以 to_dict 形状对齐的 dict 列表）。

    缺失/JSON 非法 → 空清单 + warn（服务不崩）；重复 id/name 跳过后者。
    """
    path = get_roles_file()
    if not os.path.exists(path):
        _log().warning(f"角色文件不存在: {path}（角色清单为空）")
        return []
    try:
        with open(path, "r", encoding="utf-8") as f:
            raw = json.load(f)
    except Exception as e:
        _log().warning(f"角色文件解析失败: {path} ({e})（角色清单为空）")
        return []
    if not isinstance(raw, list):
        _log().warning(f"角色文件应为数组: {path}（角色清单为空）")
        return []

    roles: list = []
    seen_ids, seen_names = set(), set()
    for item in raw:
        role = _normalize_role(item)
        if role is None:
            _log().warning(f"角色文件含非法条目已跳过: {item!r}")
            continue
        if role["id"] in seen_ids or role["name"] in seen_names:
            _log().warning(
                f"角色文件含重复 {'id' if role['id'] in seen_ids else 'name'}: "
                f"{role['id']}/{role['name']}，仅保留首个"
            )
            continue
        seen_ids.add(role["id"])
        seen_names.add(role["name"])
        roles.append(role)

    if not include_disabled:
        roles = [r for r in roles if r["enabled"]]
    roles.sort(key=lambda r: r["id"])
    return roles


def find_role(role_id) -> Optional[dict]:
    """按 id 查角色（含停用——绑定悬空回退判定用）；不存在返回 None。"""
    if not isinstance(role_id, int) or isinstance(role_id, bool):
        return None
    for role in load_roles(include_disabled=True):
        if role["id"] == role_id:
            return role
    return None
