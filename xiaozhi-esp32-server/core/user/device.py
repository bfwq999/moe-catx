# -*- coding: utf-8 -*-
"""设备绑定业务逻辑（独立模块）。

约束：
    - 一个用户可绑定多台设备（按 user_id 查询）。
    - 同一设备 ID（device_id）全局唯一，不能重复绑定（见 models.Device）。
"""
from config.logger import setup_logging
from core.user.database import get_session
from core.user.models import Device
from core import wake_words

TAG = __name__


class DeviceService:
    """设备绑定 / 列表 / 解绑业务逻辑。"""

    def __init__(self):
        self.logger = setup_logging()

    def bind_device(
        self,
        user_id: int,
        device_id: str,
        device_name: str,
        force: bool = False,
        wake_word=None,
    ) -> dict:
        """绑定一台设备到当前用户，支持跨账号占用后的确认重绑（20261108_device-rebind）。

        设备状态不入库，由 WebSocket 实时连接推导。占用按归属区分：
        同账号占用维持拒绝（CHK-1）；跨账号占用失败体带机器码供弹确认框，
        携 force:true 时同一事务删旧绑 + 建新绑（DEC-1 候选 A、DEC-2 无额外校验）。

        Args:
            wake_word: 唤醒词（20261118_wakenet-switch AC-132，DM-CHA-07 冻结口径）——
                None = 缺省不变（新建/重建设备即 NULL = 默认词）；"" / 空白 = 清空回 NULL；
                携带 = trim 后必须命中固化清单（core/wake_words.py，AC-131），
                清单外拒绝（INVALID_PARAM 口径，VARCHAR(64) 约束）。

        Returns:
            dict: {"success": bool, "message": str, "device": dict|None, "code": str|None}
        """
        device_id = (device_id or "").strip()
        device_name = (device_name or "").strip()
        # wake_word 归一（AC-132）：校验先于占用判定（与空字段校验同位）
        if wake_word is not None:
            if not isinstance(wake_word, str):
                return {
                    "success": False,
                    "message": "wake_word 需为字符串",
                    "device": None,
                }
            wake_word = wake_word.strip()
            if wake_word and not wake_words.is_valid(wake_word):
                return {
                    "success": False,
                    "message": "wake_word 不在唤醒词清单内",
                    "device": None,
                }
        # 空字段校验优先于占用判定（含 force 抢绑路径）
        if not device_id or not device_name:
            return {
                "success": False,
                "message": "设备ID和设备名称均不能为空",
                "device": None,
            }

        try:
            with get_session() as session:
                # 同一设备 ID 全局唯一；按占用者归属区分处理
                existing = (
                    session.query(Device)
                    .filter(Device.device_id == device_id)
                    .first()
                )
                if existing is not None:
                    if int(existing.user_id) == int(user_id):
                        # 同账号占用：维持拒绝、文案明确、不带跨账号占用码（CHK-1 已裁定）
                        return {
                            "success": False,
                            "message": "该设备已绑定在当前账号下",
                            "device": None,
                        }
                    if not force:
                        # 跨账号占用且未确认：失败体带机器码（移动端据此弹重绑确认框）
                        return {
                            "success": False,
                            "code": "DEVICE_BOUND_BY_OTHER",
                            "message": "该设备已被其它账号绑定",
                            "device": None,
                        }
                    # 确认重绑：同一事务删旧绑 + 建新绑，原账号默认顺延（复用解绑语义）
                    old_user_id = int(existing.user_id)
                    was_default = bool(existing.is_default)
                    session.delete(existing)
                    # device_id 唯一约束：先落 DELETE 再 INSERT，避免同一 flush 内冲突
                    session.flush()
                    if was_default:
                        next_dev = (
                            session.query(Device)
                            .filter(Device.user_id == old_user_id)
                            .order_by(Device.created_at.desc())
                            .first()
                        )
                        if next_dev is not None:
                            next_dev.is_default = True

                device = Device(
                    user_id=user_id,
                    device_id=device_id,
                    device_name=device_name,
                )
                # 唤醒词落库（AC-132）：清单内写入、空串清空回 NULL（默认词）、缺省不动
                # （新建/重建设备缺省即 NULL = 默认词你好小智）
                if wake_word is not None:
                    device.wake_word = wake_word or None
                # 若用户尚无默认设备，则新绑定设备自动设为默认
                has_default = (
                    session.query(Device)
                    .filter(Device.user_id == user_id, Device.is_default == True)  # noqa: E712
                    .first()
                )
                if has_default is None:
                    device.is_default = True
                session.add(device)
                session.commit()
                return {
                    "success": True,
                    "message": "绑定成功",
                    "device": device.to_dict(),
                }
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"绑定设备失败: {e}")
            return {
                "success": False,
                "message": f"绑定失败: {str(e)}",
                "device": None,
            }

    def update_device(
        self,
        user_id: int,
        device_id: str,
        device_name=None,
        wake_word=None,
    ) -> dict:
        """修改当前用户某台设备的字段（设备名 / 机器人称呼），仅更新传入的字段。

        20261117 设备编辑需求：与 bind 分离的原地修改通道——已绑定设备可直接改名/改称呼，
        无需 force 抢绑。语义与 bind 的字段归一化保持一致，便于前后端口径统一：
            - device_name: 缺省（None）= 不改；携带则 trim，空串拒绝（VARCHAR(128) 非空），
              trim 后 >128 字拒绝。
            - wake_word:   缺省（None）= 不改；空串/空白 = 清空回 NULL（默认词）；
              携带则 trim 后必须命中固化清单（AC-132）；非字符串/清单外拒绝。
        两字段均缺省 → 视为无更新，按成功返回当前设备（零写库）。

        Returns:
            dict: {"success": bool, "message": str, "device": dict|None}
        """
        device_id = (device_id or "").strip()
        if not device_id:
            return {"success": False, "message": "设备ID不能为空", "device": None}

        # 字段归一化 + 校验（与 bind_device 同口径，校验先于查库）
        if device_name is not None:
            if not isinstance(device_name, str):
                return {"success": False, "message": "设备名称需为字符串", "device": None}
            device_name = device_name.strip()
            if not device_name:
                return {"success": False, "message": "设备名称不能为空", "device": None}
            if len(device_name) > 128:
                return {"success": False, "message": "设备名称需为 128 字以内", "device": None}
        if wake_word is not None:
            if not isinstance(wake_word, str):
                return {"success": False, "message": "wake_word 需为字符串", "device": None}
            wake_word = wake_word.strip()
            if wake_word and not wake_words.is_valid(wake_word):
                return {"success": False, "message": "wake_word 不在唤醒词清单内", "device": None}

        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录", "device": None}
                if device_name is not None:
                    device.device_name = device_name
                if wake_word is not None:
                    device.wake_word = wake_word or None
                session.commit()
                return {
                    "success": True,
                    "message": "设备信息已更新",
                    "device": device.to_dict(),
                }
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新设备信息失败: {e}")
            return {"success": False, "message": f"更新失败: {str(e)}", "device": None}

    def list_devices(self, user_id: int, online_ids: set = None) -> dict:
        """列出当前用户绑定的所有设备（按绑定时间倒序）。

        设备状态（在线 / 离线）由 online_ids 实时推导：
        若设备 device_id 当前存在活跃的 WebSocket 连接则视为在线，否则离线。
        online_ids 为 None 时（无 WebSocket 服务）统一标记为离线。
        """
        online_ids = online_ids or set()
        try:
            with get_session() as session:
                rows = (
                    session.query(Device)
                    .filter(Device.user_id == user_id)
                    .order_by(Device.created_at.desc())
                    .all()
                )
                devices = []
                for d in rows:
                    data = d.to_dict()
                    data["status"] = (
                        "online" if d.device_id in online_ids else "offline"
                    )
                    devices.append(data)
                return {"success": True, "devices": devices}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"获取设备列表失败: {e}")
            return {"success": False, "message": f"获取设备列表失败: {str(e)}", "devices": []}

    def unbind_device(self, user_id: int, device_id: str) -> dict:
        """解绑当前用户的一台设备。若解绑的是默认设备，则自动将最近绑定的设备设为默认。"""
        device_id = (device_id or "").strip()
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                was_default = bool(device.is_default)
                session.delete(device)
                # 解绑默认设备后，自动将最近绑定的设备设为默认，保证始终有一个默认设备
                if was_default:
                    next_dev = (
                        session.query(Device)
                        .filter(Device.user_id == user_id)
                        .order_by(Device.created_at.desc())
                        .first()
                    )
                    if next_dev is not None:
                        next_dev.is_default = True
                session.commit()
                return {"success": True, "message": "解绑成功"}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"解绑设备失败: {e}")
            return {"success": False, "message": f"解绑失败: {str(e)}"}

    def set_current_emoji(
        self, user_id: int, device_id: str, emoji_id: str
    ) -> dict:
        """记录某台设备当前使用的表情包 id（下发表情成功时调用）。

        仅更新该用户下指定设备的 current_emoji_id，不影响其他字段。
        """
        device_id = (device_id or "").strip()
        emoji_id = (emoji_id or "").strip()
        if not device_id or not emoji_id:
            return {"success": False, "message": "设备ID与表情ID均不能为空"}
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                device.current_emoji_id = emoji_id
                session.commit()
                return {"success": True, "message": "已记录当前表情"}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新设备当前表情失败: {e}")
            return {"success": False, "message": f"更新失败: {str(e)}"}

    def set_current_clock(
        self, user_id: int, device_id: str, clock_id: str
    ) -> dict:
        """记录某台设备当前使用的时钟主题 id（下发时钟主题成功时调用）。

        仅更新该用户下指定设备的 current_clock_id，不影响其他字段。
        """
        device_id = (device_id or "").strip()
        clock_id = (clock_id or "").strip()
        if not device_id or not clock_id:
            return {"success": False, "message": "设备ID与时钟主题ID均不能为空"}
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                device.current_clock_id = clock_id
                session.commit()
                return {"success": True, "message": "已记录当前时钟主题"}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新设备当前时钟主题失败: {e}")
            return {"success": False, "message": f"更新失败: {str(e)}"}

    def set_current_clock_package(
        self, user_id: int, device_id: str, package_id: str
    ) -> dict:
        """记录某台设备当前绑定的**时钟主题包** id（下发成功时调用）。

        clock-theme §5.3.4 / §5.5：`current_clock_package_id` 承载"用户选的是谁"，
        是 `/xiaozhi/clock/today` 今日主题解析的**唯一输入**；未绑定时任何解析都
        返回 NO_PACKAGE。故 App 通过包 id 下发成功后必须回写本字段。

        仅更新该用户下指定设备的 current_clock_package_id，不影响其他字段。
        """
        device_id = (device_id or "").strip()
        package_id = (package_id or "").strip()
        if not device_id or not package_id:
            return {"success": False, "message": "设备ID与主题包ID均不能为空"}
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                device.current_clock_package_id = package_id
                session.commit()
                return {"success": True, "message": "已记录当前时钟主题包"}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新设备当前时钟主题包失败: {e}")
            return {"success": False, "message": f"更新失败: {str(e)}"}

    def set_default_device(self, user_id: int, device_id: str) -> dict:
        """将指定设备设为当前用户的默认设备。

        同一用户下只会有一台默认设备：设置前会先清除该用户所有设备的默认标记，
        再将目标设备标记为默认。

        Returns:
            dict: {"success": bool, "message": str}
        """
        device_id = (device_id or "").strip()
        if not device_id:
            return {"success": False, "message": "设备ID不能为空"}
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                session.query(Device).filter(
                    Device.user_id == user_id
                ).update({Device.is_default: False})
                device.is_default = True
                session.commit()
                return {"success": True, "message": "已切换默认设备"}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"设置默认设备失败: {e}")
            return {"success": False, "message": f"设置默认设备失败: {str(e)}"}

    def update_device_role(
        self,
        user_id: int,
        device_id: str,
        role_name,
        role_description,
    ) -> dict:
        """更新某台绑定设备的角色信息（角色名 / 角色描述）。

        两个字段均可单独更新：调用方未传（None）的字段保持原值不变。
        role_description 用于驱动该设备连接时的系统提示词（人设）。
        """
        device_id = (device_id or "").strip()
        if not device_id:
            return {"success": False, "message": "设备ID不能为空"}
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(
                        Device.user_id == user_id,
                        Device.device_id == device_id,
                    )
                    .first()
                )
                if device is None:
                    return {"success": False, "message": "未找到该设备的绑定记录"}
                # 仅更新调用方显式传入的字段（None 表示不修改）
                if role_name is not None:
                    device.role_name = role_name
                if role_description is not None:
                    device.role_description = role_description
                session.commit()
                return {
                    "success": True,
                    "message": "角色信息已更新",
                    "device": device.to_dict(),
                }
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新设备角色失败: {e}")
            return {"success": False, "message": f"更新失败: {str(e)}"}
