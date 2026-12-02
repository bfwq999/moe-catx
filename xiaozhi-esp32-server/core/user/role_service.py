# -*- coding: utf-8 -*-
"""小智角色服务（20261115_xiaozhi-role F-19，AC-105~107 / AC-108 / AC-117）。

服务端角色库读写与「设备 → 人设文本」解析；接口契约见
xiaozhi-esp32-server-api.md §1.10/§1.11/§1.12。

文件模式（D-CHA-03，2026-11-16 用户裁定）：角色定义唯一真源 =
`data/roles.json`（core/user/roles_file.py 单点读取），t_roles 表已去除；
t_devices.role_id 存 JSON 角色稳定 id，清单/校验/解析均走文件。

优先级（AC-108，契约冻结口径）：
① role_id（结构化角色，roles.json → role_persona.build_persona_prompt 生成角色段）
② role_description（既有自由文本角色，行为零回归）
③ 皆空 → 返回 None（调用方沿用全局/远程 prompt）
"""

from core.user.roles_file import find_role, load_roles
from core.utils.role_persona import build_persona_prompt

TAG = __name__


class RoleService:
    """小智角色库服务（只读清单 + 设备角色绑定）。"""

    def list_roles(self) -> dict:
        """可选角色清单（仅 enabled，按 id 升序，AC-105）。

        输出剥离内部键 `prompt_file`（20261116_role-prompt AC-125：清单响应
        载荷字段集不变，移动端不暴露该属性，DEC-1 冻结口径）。
        """
        try:
            roles = load_roles(include_disabled=False)
            public = [{k: v for k, v in r.items() if k != "prompt_file"} for r in roles]
            return {"success": True, "roles": public}
        except Exception as e:
            return {"success": False, "message": f"查询角色清单失败: {e}"}

    def bind_role(self, user_id: int, device_id: str, role_id) -> dict:
        """把设备绑定到某角色（绑定/更换/解绑共用，AC-107）。

        Args:
            user_id: 当前登录用户（设备归属校验）。
            device_id: 设备唯一标识。
            role_id: 目标角色 id（roles.json 中的稳定 id）；None 表示解绑（恢复默认人设）。

        Returns:
            dict: {success, message[, code], device}
        """
        device_id = (device_id or "").strip()
        if not device_id:
            return {"success": False, "code": "INVALID_PARAM", "message": "设备ID不能为空"}
        if role_id is not None and not isinstance(role_id, int):
            return {"success": False, "code": "INVALID_PARAM", "message": "role_id 需为整数或 null"}

        from core.user.database import get_session
        from core.user.models import Device

        # 绑定目标存在性校验改查角色文件（文件模式；停用角色不可绑定）
        if role_id is not None:
            role = find_role(role_id)
            if role is None or not role["enabled"]:
                return {"success": False, "code": "NOT_FOUND", "message": "角色不存在或已停用"}

        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(Device.device_id == device_id)
                    .first()
                )
                if device is None or device.user_id != user_id:
                    return {"success": False, "code": "NOT_FOUND", "message": "未找到该设备或无权操作"}
                device.role_id = role_id
                session.commit()
                return {
                    "success": True,
                    "message": "角色绑定已更新",
                    "device": device.to_dict(),
                }
        except Exception as e:
            return {"success": False, "message": f"角色绑定失败: {e}"}


def resolve_device_persona(device_id: str):
    """按设备解析人设文本（三分支优先级，AC-108/AC-117）。

    20261118_wakenet-switch AC-136：设备设置**非默认** `wake_word` 时，返回文本
    前置固定唤醒词句「你的唤醒词是『<词文本>』，用户会用它呼唤你。」（原
    bot_name 称呼身份句废止；句固定于角色段之前，无角色/无描述设备也生效——
    单独成段）；默认/未设置 ⇒ 返回值与现状逐字一致（零回归）。

    Returns:
        str | None: 结构化角色段 / 自由文本角色描述（含身份句前缀）；皆空且
        未设称呼返回 None（调用方沿用全局默认 prompt，AC-120 无角色回退）。
    """
    if not device_id:
        return None
    from core.user.database import get_session
    from core.user.models import Device

    with get_session() as session:
        device = (
            session.query(Device)
            .filter(Device.device_id == device_id)
            .first()
        )
        if device is None:
            return None
        persona = None
        if device.role_id:
            # 文件模式：按 role_id 查 roles.json（悬空 id → 查不到 → 走回退分支）
            role = find_role(device.role_id)
            if role is not None:
                # 两级优先（20261116_role-prompt AC-123，契约冻结口径）：
                # ① prompt_file 文档存在且 strip 非空 ⇒ 角色段 = 文档原文 strip
                #   （自动生成段不产出、persona_note 不融入；字面量原样注入，CHK-3）
                # ② 文档缺失/为空/属性缺省 ⇒ build_persona_prompt 自动生成
                #   （AC-117 口径逐字零回归）；读盘即时生效（AC-124）
                from core.user.roles_file import read_prompt_text

                persona = read_prompt_text(role)
                if persona is None:
                    persona = build_persona_prompt(role)
        if persona is None:
            # 既有自由文本角色链路（零回归，AC-108）
            persona = device.role_description or None
        # 唤醒词注入（20261118_wakenet-switch AC-136，DEC-4）：设置**非默认**
        # 唤醒词 ⇒ 唤醒词句固定于角色段之前（原 bot_name 称呼身份句废止）；
        # 默认/未设置 ⇒ 产物与现状逐字一致（零回归对拍）。
        from core.wake_words import DEFAULT_WAKE_WORD, text_of

        ww = (device.wake_word or "").strip()
        if ww and ww != DEFAULT_WAKE_WORD:
            wtext = text_of(ww) or ww
            identity = f"你的唤醒词是『{wtext}』，用户会用它呼唤你。"
            persona = (
                identity + "\n" + persona if persona else identity
            )
        return persona
