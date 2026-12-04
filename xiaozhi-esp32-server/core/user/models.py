# -*- coding: utf-8 -*-
"""用户表 ORM 模型。"""
from sqlalchemy import (
    Boolean,
    Column,
    DateTime,
    Integer,
    String,
    Text,
    func,
)
from sqlalchemy.orm import synonym

from core.user.database import Base


class User(Base):
    """用户账户表。"""

    __tablename__ = "t_users"

    id = Column(Integer, primary_key=True, autoincrement=True)
    username = Column(String(64), unique=True, nullable=False, index=True)
    email = Column(String(128), unique=True, nullable=True, index=True)
    password_hash = Column(String(256), nullable=False)
    nickname = Column(String(64), nullable=True)
    is_active = Column(Boolean, default=True, nullable=False)
    created_at = Column(DateTime(timezone=True), server_default=func.now())
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def to_dict(self, include_email: bool = True) -> dict:
        """序列化为字典（不暴露密码哈希）。"""
        data = {
            "id": self.id,
            "username": self.username,
            "nickname": self.nickname,
            "is_active": self.is_active,
            "created_at": self.created_at.isoformat() if self.created_at else None,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }
        if include_email:
            data["email"] = self.email
        return data


class Device(Base):
    """用户绑定的设备表。

    一个用户可绑定多台设备（user_id 可重复）；
    同一设备 ID（device_id）全局唯一，不能重复绑定。
    """

    __tablename__ = "t_devices"

    id = Column(Integer, primary_key=True, autoincrement=True)
    user_id = Column(Integer, nullable=False, index=True)
    device_id = Column(String(64), unique=True, nullable=False, index=True)
    device_name = Column(String(128), nullable=False)
    is_default = Column(Boolean, default=False, nullable=False, index=True)
    role_name = Column(String(128), nullable=True)
    role_description = Column(Text, nullable=True)
    # 当前使用的表情包 id（下发表情时同步写入），用于前端标记/置顶默认表情
    current_emoji_id = Column(String(64), nullable=True, index=True)
    # 当前使用的时钟主题 id（下发时钟主题时同步写入），用于前端标记/置顶默认主题。
    # 语义已收窄：只表示「最近一次实际下发成功的那个时钟主题」，
    # 「用户选的是谁」由 current_clock_package_id 承载（data-model.md §5.3.4）
    current_clock_id = Column(String(64), nullable=True, index=True)
    # 当前绑定的主题包（用户选择结果，App 选择单位）；今日主题解析的输入，未选包时为 NULL
    current_clock_package_id = Column(String(64), nullable=True, index=True)
    # 绑定的小智角色（20261115_xiaozhi-role F-19）；NULL = 未选角色。
    # 优先级：role_id（结构化角色，data/roles.json 稳定 id，文件模式 D-CHA-03）>
    # role_description（自由文本，既有列）> 全局默认
    role_id = Column(Integer, nullable=True, index=True)
    # 设备型号与固件版本（20261202_device-info-align DM-1）：设备 OTA POST 按 device_id 覆盖更新
    model = Column(String(64), nullable=True)
    firmware_version = Column(String(64), nullable=True)
    # 唤醒词（20261118_wakenet-switch F-23，DM-CHA-07）；NULL = 默认词
    # （你好小智 wn9l_nihaoxiaozhi_tts3）。bind/update 可选设置（清单内校验/
    # 空串清空回 NULL/缺省不变，AC-132）；下发双通道 = OTA 恒携带三键（AC-134）
    # + bind/update 即 WS 热更新帧 type=wake_word（AC-135）；提示词注入（AC-136）。
    # 原 bot_name 列（20261116_role-prompt 称呼链）随迁移删除
    wake_word = Column(String(64), nullable=True)
    # 设备时区偏移（分钟，东为正，默认 480 = UTC+8；20261114_device-timezone F-3）。
    # 移动端「时区设置」经 POST /xiaozhi/timezone 保存回写；self.device.set_timezone
    # 下发与设备上线补发的依据（范围 [-86400, 86400]，迁移 CHECK 同口径）
    timezone_offset = Column(Integer, nullable=False, default=480)
    created_at = Column(DateTime(timezone=True), server_default=func.now())
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def _wake_word_text(self):
        """所选唤醒词展示文本（20261118_wakenet-switch）；未设置/清单外为 None。"""
        from core.wake_words import text_of

        return text_of(self.wake_word)

    def to_dict(self) -> dict:
        """序列化为字典。设备状态不存库，由 WebSocket 实时连接推导（见 DeviceService）。"""
        return {
            "id": self.id,
            "user_id": self.user_id,
            "device_id": self.device_id,
            "device_name": self.device_name,
            "is_default": bool(self.is_default),
            "role_name": self.role_name,
            "role_description": self.role_description,
            "current_emoji_id": self.current_emoji_id,
            "current_clock_id": self.current_clock_id,
            "current_clock_package_id": self.current_clock_package_id,
            "timezone_offset": self.timezone_offset,
            "role_id": self.role_id,
            "wake_word": self.wake_word,
            "wake_word_text": self._wake_word_text(),
            "created_at": self.created_at.isoformat() if self.created_at else None,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }


class Reminder(Base):
    """提醒配置单表 ORM（moecat-remind DM-1，20261102_moecat-remind）。

    单表 ``t_reminders`` 用 ``kind`` 列（alarm / custom / pomodoro）区分三类提醒，
    各 kind 只用其相关列，其余列置 NULL；服务端数据库为配置真相与跨会话源，
    设备端本地存储为派生离线副本（经 MCP 下发链同步，失败静默降级）。

    列名避开 MySQL 保留字（repeat→repeat_mask、label→remark、from/to→
    start_time/end_time、text→content）；与 sql/migrations/V20261110220000__add_remind.sql
    及 sql/schema.sql 三处逐字段一致（禁止 Python 内 CREATE TABLE，运行时事实源为本类）。

    部分唯一索引在迁移 SQL 中定义（SQLite 方言）：
    - ``ix_t_reminders_pomodoro(user_id) WHERE kind='pomodoro'``（每用户一条番茄钟）
    - ``ix_t_reminders_alarm_slot(user_id, device_slot) WHERE kind='alarm'``（0-9 槽位唯一）
    """

    __tablename__ = "t_reminders"

    id = Column(Integer, primary_key=True, autoincrement=True)
    # 取 request["user_id"]；数据权限「本人」，所有查询/更新必须带 user_id 条件
    user_id = Column(Integer, nullable=False, index=True)
    # 枚举 alarm / custom / pomodoro；兼作单表继承的多态判别列（Alarm 子类 identity='alarm'）
    kind = Column(String(16), nullable=False)
    # 关联默认设备，用于下发；custom / pomodoro 可 NULL（不下发）
    device_id = Column(String(64), nullable=True)
    # 仅 alarm：设备本地 id 0-9，服务端下发为 NULL（去重由部分唯一索引兜底）
    device_slot = Column(Integer, nullable=True)
    # custom 提醒名称（对外 title）；alarm 可 NULL
    title = Column(String(64), nullable=True)
    # custom 播报内容（对外 content）；本期固件不播报仅存储
    content = Column(String(256), nullable=True)
    # alarm 时 0-23（对外 hour）
    hour = Column(Integer, nullable=True)
    # alarm 分 0-59（对外 minute）
    minute = Column(Integer, nullable=True)
    # alarm 重复周位掩码 0-127，0=单次（对外 repeat）；与 days_mask 的 0=每天语义不同
    repeat_mask = Column(Integer, nullable=True)
    # custom 重复日周位掩码 0-127，0=每天（对外 days）
    days_mask = Column(Integer, nullable=True)
    # custom 间隔 1-1440 分钟（对外 intervalMinutes）
    interval_minutes = Column(Integer, nullable=True)
    # custom 生效起始 HH:MM（对外 startTime），须早于 end_time
    start_time = Column(String(5), nullable=True)
    # custom 生效结束 HH:MM（对外 endTime）
    end_time = Column(String(5), nullable=True)
    # pomodoro 专注 15/25/45（对外 focusMinutes）
    focus_minutes = Column(Integer, nullable=True)
    # pomodoro 休息 5/10（对外 restMinutes）
    rest_minutes = Column(Integer, nullable=True)
    # pomodoro 轮次，本期固定 4（对外 rounds）；运行态（阶段/剩余/轮次/是否运行）不落库
    rounds = Column(Integer, nullable=True)
    # alarm 铃声枚举 meow/bird（DM-6）；迁移并入旧 t_alarms 时缺省填 'meow'
    sound = Column(String(32), nullable=False, default="meow")
    # alarm 标签（对外 label）
    remark = Column(String(128), nullable=True)
    # 启用状态（三类通用）
    enabled = Column(Boolean, default=True, nullable=False)
    created_at = Column(DateTime(timezone=True), server_default=func.now())
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    __mapper_args__ = {"polymorphic_on": kind}

    def to_dict(self) -> dict:
        """序列化为字典（库内列名口径；对外键映射单点在 core/api/remind_handler.py）。"""
        return {
            "id": self.id,
            "user_id": self.user_id,
            "kind": self.kind,
            "device_id": self.device_id,
            "device_slot": self.device_slot,
            "title": self.title,
            "content": self.content,
            "hour": self.hour,
            "minute": self.minute,
            "repeat_mask": self.repeat_mask,
            "days_mask": self.days_mask,
            "interval_minutes": self.interval_minutes,
            "start_time": self.start_time,
            "end_time": self.end_time,
            "focus_minutes": self.focus_minutes,
            "rest_minutes": self.rest_minutes,
            "rounds": self.rounds,
            "sound": self.sound,
            "remark": self.remark,
            "enabled": bool(self.enabled),
            "created_at": self.created_at.isoformat() if self.created_at else None,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }


class Alarm(Reminder):
    """[deprecated · 单表兼容层] 用户闹钟表（原 t_alarms ORM）。

    moecat-remind（20261102_moecat-remind DM-CHA-02）把 t_alarms 并入单表
    t_reminders（kind='alarm'）后，本类保留为**单表继承兼容子类**：
    - 映射仍指向 t_reminders，查询自动带 ``kind='alarm'`` 条件；
    - ``device_alarm_id`` 为 ``device_slot`` 的同义词（迁移衔接
      device_alarm_id→device_slot，REQ-13/REQ-14 的设备本地索引语义不变）；
    - 设备上行 notifications/alarm-changed（core/providers/tools/device_mcp/mcp_handler.py）
      等既有 Alarm 引用经本类零改动续用，不再新建/读写 t_alarms 表。
    新代码一律使用 ``Reminder``（对外映射单点在 core/api/remind_handler.py）。
    """

    # 设备端本地闹钟 id（0-9，由 AlarmManager 分配）：单表化后由 device_slot 承载
    device_alarm_id = synonym("device_slot")

    __mapper_args__ = {"polymorphic_identity": "alarm"}

    def to_dict(self) -> dict:
        """序列化为字典（含可阅读的 repeat_text；对外字段键与单表化前逐字一致）。"""
        return {
            "id": self.id,
            "user_id": self.user_id,
            "device_id": self.device_id,
            "device_alarm_id": self.device_alarm_id,
            "hour": self.hour,
            "minute": self.minute,
            "repeat": self.repeat_mask,
            "repeat_text": self.repeat_text(),
            "label": self.remark,
            "enabled": bool(self.enabled),
            "created_at": self.created_at.isoformat() if self.created_at else None,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }

    def repeat_text(self) -> str:
        """将周位掩码转换为可阅读的中文描述（bit0=周一 … bit6=周日）。"""
        if self.repeat_mask == 0:
            return "仅一次"
        weekdays = ["一", "二", "三", "四", "五", "六", "日"]
        selected = [weekdays[i] for i in range(7) if self.repeat_mask & (1 << i)]
        if self.repeat_mask == 0b00011111:  # 周一至周五
            return "工作日"
        if self.repeat_mask == 0b01100000:  # 周六、周日
            return "周末"
        if self.repeat_mask == 0b01111111:  # 每天
            return "每天"
        return "周" + "、".join(selected)


class CustomReminder(Reminder):
    """kind='custom' 的多态标记子类（单表继承，无新增列）。

    仅为单表多态装载注册身份（基类 polymorphic_on=kind 需各 kind 均有
    已注册 identity 方可正常 flush/load）；新代码通常直接用 ``Reminder`` 加
    ``kind=='custom'`` 条件（对外映射单点在 core/api/remind_handler.py）。
    """

    __mapper_args__ = {"polymorphic_identity": "custom"}


class PomodoroConfig(Reminder):
    """kind='pomodoro' 的多态标记子类（单表继承，无新增列）。

    仅为单表多态装载注册身份；运行态（阶段/剩余/轮次/是否运行）不落库，
    本类只承载每用户一条的配置行（部分唯一索引 ix_t_reminders_pomodoro）。
    """

    __mapper_args__ = {"polymorphic_identity": "pomodoro"}


class ClockTheme(Base):
    """时钟主题（E1）元数据。

    设备侧的呈现单位：一个 CLKP 容器（`clock/<id>/clock.bin`，格式见
    specs/specs/clock-theme/specify/data-model.md §1）。id 与容器目录同名，
    即下载 / 预览路由中的 {clock_id}。
    """

    __tablename__ = "t_clock_themes"

    id = Column(String(64), primary_key=True)
    name = Column(String(128), nullable=False)
    cover = Column(String(255), nullable=True)
    bin_path = Column(String(255), nullable=False)
    size_bytes = Column(Integer, nullable=True)
    enabled = Column(Boolean, default=True, nullable=False)
    created_at = Column(DateTime(timezone=True), server_default=func.now())
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def to_dict(self) -> dict:
        return {
            "id": self.id,
            "name": self.name,
            "cover": self.cover,
            "bin_path": self.bin_path,
            "size_bytes": self.size_bytes,
            "enabled": bool(self.enabled),
        }


class ClockPackage(Base):
    """主题包（E3）——用户在 App 端的选择单位。

    包不是文件，只是库表中的一组槽位映射（星期 / 节假日 / 默认三类时钟主题）；
    包体仍是各自独立的 clock.bin，「单 bin 容器 + 单件原子替换」的硬约束不被破坏。
    """

    __tablename__ = "t_clock_packages"

    id = Column(String(64), primary_key=True)
    name = Column(String(128), nullable=False)
    cover = Column(String(255), nullable=True)
    default_theme_id = Column(String(64), nullable=False)   # 三级优先级的最低一级
    enabled = Column(Boolean, default=True, nullable=False)
    created_at = Column(DateTime(timezone=True), server_default=func.now())
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def to_dict(self) -> dict:
        return {
            "id": self.id,
            "name": self.name,
            "cover": self.cover,
            "default_theme_id": self.default_theme_id,
            "enabled": bool(self.enabled),
        }


class ClockPackageTheme(Base):
    """包内主题与槽位映射（星期 / 节假日两类；默认主题落在包表 default_theme_id）。"""

    __tablename__ = "t_clock_package_themes"

    id = Column(Integer, primary_key=True, autoincrement=True)
    package_id = Column(String(64), nullable=False, index=True)
    theme_id = Column(String(64), nullable=False, index=True)
    slot_type = Column(String(16), nullable=False)     # weekday / holiday
    weekday = Column(Integer, nullable=True)           # 1..7（1=周一 … 7=周日）
    month_day = Column(String(5), nullable=True)       # 节假日月日 MM-DD
    holiday_year = Column(Integer, nullable=True)      # NULL = 每年重复
    sort_order = Column(Integer, nullable=False, default=0)
    created_at = Column(DateTime(timezone=True), server_default=func.now())

    def to_dict(self) -> dict:
        return {
            "id": self.id,
            "package_id": self.package_id,
            "theme_id": self.theme_id,
            "slot_type": self.slot_type,
            "weekday": self.weekday,
            "month_day": self.month_day,
            "holiday_year": self.holiday_year,
            "sort_order": self.sort_order,
        }


class DeviceState(Base):
    """设备状态当前值表（moecat-home · DEC-5 定稿 A 落库）。

    承载设备最新一次上报的电量 / 充电 / 在线事实与服务端维护的心情值
    （specs/specs/moecat-home/specify/xiaozhi-esp32-server-api.md §3）：
    服务重启、重连快照、多进程部署都拿到一致值。

    口径：
    - ``mood`` 由服务端维护（初值 100，互动 +1 钳制 [0,100]），固件不上报（INV-6）；
      未初始化（从未互动）时为 NULL，推送侧不臆造该字段。
    - ``battery`` 未上报过时为 NULL，推送侧不臆造电量字段（AC-4 未知态口径的服务端侧）。
    """

    __tablename__ = "t_device_state"

    device_id = Column(String(64), primary_key=True)
    battery = Column(Integer, nullable=True)                 # 0-100 整数；未上报过为 NULL
    charging = Column(Boolean, default=False, nullable=False)
    online = Column(Boolean, default=False, nullable=False)  # 连接生命周期推导，非设备自报
    mood = Column(Integer, nullable=True)                    # 服务端维护；未初始化为 NULL
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def to_dict(self) -> dict:
        return {
            "device_id": self.device_id,
            "battery": self.battery,
            "charging": bool(self.charging),
            "online": bool(self.online),
            "mood": self.mood,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }


class UserTheme(Base):
    """用户当前应用数字人主题表（20261106_dh-expr-pack-ui · CHK-1 裁决）。

    用户维度一用户一条（user_id UNIQUE）：应用成功（§1.8 下发成功）写库、重复应用
    覆盖更新（UPSERT）；``download_progress`` 由设备经 xiaozhi_theme_progress 上行
    实时写入（0~100），下载完成/失败清空（置 NULL）。规格来源：
    specs/specs/digital-human/specify/data-model.md §5（F-16 / AC-92 / AC-93）。
    """

    __tablename__ = "t_user_theme"

    id = Column(Integer, primary_key=True, autoincrement=True)
    user_id = Column(Integer, nullable=False, unique=True)   # 一用户一条（AC-92）
    theme_id = Column(String(64), nullable=False)            # 当前应用主题（索引 id）
    download_progress = Column(Integer, nullable=True)       # 0~100；NULL=无进行中的下载
    updated_at = Column(
        DateTime(timezone=True), server_default=func.now(), onupdate=func.now()
    )

    def to_dict(self) -> dict:
        return {
            "user_id": self.user_id,
            "theme_id": self.theme_id,
            "download_progress": self.download_progress,
            "updated_at": self.updated_at.isoformat() if self.updated_at else None,
        }
