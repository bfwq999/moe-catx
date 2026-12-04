-- ============================================================================
-- 小智服务端数据库表设计（最终态快照 / Final-state DDL）
-- ============================================================================
-- 本文件是服务端数据库表设计的「单一事实源快照」，集中描述当前所有表
-- （t_users / t_devices / t_reminders / t_alarms[deprecated] 等）的结构、字段、类型、
-- 约束与索引，供评审与新建库参考。
--
-- 与迁移链 sql/migrations/V*.sql 的最终态语义一致。schema 演进流程：
--   改 models.py -> 手写新迁移 sql/migrations/V<下一个序号>__<描述>.sql
--   -> 启动自动应用（或 python -m core.db_migrate 手动触发）
-- 本文件需与迁移链**手工保持同步**。
--
-- 方言说明：以下为 SQLite 语法（默认数据库）。切换到 MySQL 时：
--   BOOLEAN -> TINYINT(1)，AUTOINCREMENT -> AUTO_INCREMENT，DEFAULT CURRENT_TIMESTAMP 不变。
--
-- 命名规范（见 AGENTS.md）：表名以 t_ 开头；字段名不使用 MySQL 保留字
-- （历史保留字 repeat/label 已在 V0003 重命名为 repeat_mask/remark）。
-- ============================================================================


-- ---------------------------------------------------------------------------
-- 用户账户表 t_users
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_users (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,        -- 自增主键
    username      VARCHAR(64)  NOT NULL UNIQUE,             -- 登录名（唯一）
    email         VARCHAR(128) NULL UNIQUE,                 -- 邮箱（唯一，可空）
    password_hash VARCHAR(256) NOT NULL,                    -- 密码哈希（不存明文）
    nickname      VARCHAR(64)  NULL,                        -- 昵称
    is_active     BOOLEAN      NOT NULL DEFAULT 1,          -- 是否启用
    created_at    DATETIME     DEFAULT CURRENT_TIMESTAMP,   -- 创建时间
    updated_at    DATETIME     DEFAULT CURRENT_TIMESTAMP    -- 更新时间
);
CREATE INDEX IF NOT EXISTS ix_t_users_username ON t_users (username);
CREATE INDEX IF NOT EXISTS ix_t_users_email    ON t_users (email);


-- ---------------------------------------------------------------------------
-- 用户绑定设备表 t_devices
-- 一台设备全局唯一（device_id 唯一）；一个用户可绑定多台设备（user_id 可重复）。
-- 设备在线状态不入库，由 WebSocket 实时连接推导（见 DeviceService）。
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_devices (
    id                INTEGER PRIMARY KEY AUTOINCREMENT,    -- 自增主键
    user_id           INTEGER       NOT NULL,               -- 所属用户
    device_id         VARCHAR(64)   NOT NULL UNIQUE,         -- 设备唯一 ID
    device_name       VARCHAR(128)  NOT NULL,               -- 设备名称
    is_default        BOOLEAN       NOT NULL DEFAULT 0,      -- 是否默认设备
    role_name         VARCHAR(128)  NULL,                    -- 自定义角色名
    role_description  TEXT          NULL,                   -- 自定义角色描述
    current_emoji_id  VARCHAR(64)   NULL,                    -- 当前表情包 id（前端标记/置顶）
    current_clock_id  VARCHAR(64)   NULL,                    -- 最近一次下发成功的时钟主题 id（标记/置顶）
    current_clock_package_id VARCHAR(64) NULL,               -- 当前绑定的主题包（用户选择结果，可空）
    timezone_offset   INTEGER       NOT NULL DEFAULT 480 CHECK (timezone_offset BETWEEN -86400 AND 86400),
                                               -- 设备时区偏移（分钟，东为正；480=UTC+8；20261114_device-timezone）
    role_id           INTEGER       NULL,                   -- 绑定的小智角色（data/roles.json 稳定 id；NULL=未选角色；文件模式 D-CHA-03）
    wake_word         VARCHAR(64)   NULL,                   -- 唤醒词（所选 esp-sr WakeNet 模型名，取值=服务端固化清单；NULL=默认你好小智；OTA 恒携带 + WS 热更新下发；20261118_wakenet-switch DM-CHA-07，原 bot_name 列删除）
    model             VARCHAR(64)   NULL,                   -- 设备型号（OTA POST 覆盖更新；20261202_device-info-align DM-1）
    firmware_version  VARCHAR(64)   NULL,                   -- 设备上报固件版本（OTA POST 覆盖更新；同上）
    created_at        DATETIME      DEFAULT CURRENT_TIMESTAMP,
    updated_at        DATETIME      DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_devices_user_id          ON t_devices (user_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_device_id        ON t_devices (device_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_is_default       ON t_devices (is_default);
CREATE INDEX IF NOT EXISTS ix_t_devices_current_emoji_id ON t_devices (current_emoji_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_current_clock_id ON t_devices (current_clock_id);
CREATE INDEX IF NOT EXISTS ix_devices_clock_package      ON t_devices (current_clock_package_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_role_id          ON t_devices (role_id);


-- ---------------------------------------------------------------------------
-- 小智角色库（20261115_xiaozhi-role DM-4 · 文件模式 D-CHA-03）
-- 角色定义唯一真源 = data/roles.json（JSON 索引，随仓库进库；2026-11-16 用户裁定），
-- t_roles 表已去除（V20261115120000 仅承载 t_devices.role_id 列）。
-- 角色字段口径不变：gender 仅 male/female；age_tier 仅六档；tags 数组；
-- 移除角色 = JSON 删条目（绑定悬空按三分支优先级回退）。
-- 单点读取：core/user/roles_file.py（缺失/非法条目跳过，不崩服务）。


-- ---------------------------------------------------------------------------
-- 用户闹钟表 t_alarms
-- 与某台默认设备绑定；落库后通过 MCP 工具 self.alarm.* 同步到嵌入式设备端。
-- 对外 REST/MCP 字段键为 "repeat"/"label"，库内列名为 repeat_mask/remark（V0003 重命名）。
-- repeat_mask 为周位掩码（bit0=周一 … bit6=周日），0 表示仅一次。
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_alarms (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,      -- 自增主键
    user_id         INTEGER       NOT NULL,                 -- 所属用户
    device_id       VARCHAR(64)   NOT NULL,                 -- 绑定设备
    device_alarm_id INTEGER       NULL,                     -- 设备端本地闹钟 id（0-9）；服务端下发为 NULL
    hour            INTEGER       NOT NULL,                 -- 小时（0-23）
    minute          INTEGER       NOT NULL,                 -- 分钟（0-59）
    repeat_mask     INTEGER       NOT NULL DEFAULT 0,       -- 重复周期（周位掩码；原 repeat，MySQL 保留字）
    remark          VARCHAR(128)  NULL,                     -- 标签 / 备注（原 label）
    enabled         BOOLEAN       NOT NULL DEFAULT 1,       -- 是否启用
    created_at      DATETIME      DEFAULT CURRENT_TIMESTAMP,
    updated_at      DATETIME      DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_alarms_user_id          ON t_alarms (user_id);
CREATE INDEX IF NOT EXISTS ix_t_alarms_device_id        ON t_alarms (device_id);
CREATE INDEX IF NOT EXISTS ix_t_alarms_device_alarm_id  ON t_alarms (device_alarm_id);
-- [deprecated] t_alarms 自 V20261110220000__add_remind 起废弃：数据已并入单表 t_reminders
-- （kind='alarm'，device_alarm_id→device_slot、sound 缺省 'meow'），提醒相关读写一律走
-- t_reminders；本表保留不 DROP、仅供回滚观察，禁止新写入。


-- ---------------------------------------------------------------------------
-- 提醒配置单表 t_reminders（moecat-remind DM-1 · V20261110220000__add_remind）
-- kind 区分 alarm / custom / pomodoro 三类提醒，各 kind 只用其相关列，其余列置 NULL；
-- 服务端数据库为配置真相与跨会话源。对外键映射单点在 core/api/remind_handler.py
-- （repeat↔repeat_mask、label↔remark、days↔days_mask、intervalMinutes↔interval_minutes、
--  startTime/endTime↔start_time/end_time、focusMinutes/restMinutes/rounds↔同名列）。
-- 部分唯一索引：番茄钟每用户一条；alarm 槽位（0-9）每用户唯一。
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_reminders (
    id               INTEGER PRIMARY KEY AUTOINCREMENT,     -- 对外 id
    user_id          INTEGER       NOT NULL,                -- 所属用户（数据权限「本人」）
    kind             VARCHAR(16)   NOT NULL,                -- 枚举 alarm / custom / pomodoro
    device_id        VARCHAR(64)   NULL,                    -- 关联默认设备（下发用）；custom/pomodoro 可 NULL
    device_slot      INTEGER       NULL,                    -- 仅 alarm：设备本地 id 0-9；服务端下发为 NULL
    title            VARCHAR(64)   NULL,                    -- custom 提醒名称
    content          VARCHAR(256)  NULL,                    -- custom 播报内容（本期固件不播报仅存储）
    hour             INTEGER       NULL,                    -- alarm 时 0-23
    minute           INTEGER       NULL,                    -- alarm 分 0-59
    repeat_mask      INTEGER       NULL,                    -- alarm 重复周位掩码 0-127（0=单次，对外 repeat）
    days_mask        INTEGER       NULL,                    -- custom 重复日周位掩码 0-127（0=每天，对外 days）
    interval_minutes INTEGER       NULL,                    -- custom 间隔 1-1440（对外 intervalMinutes）
    start_time       VARCHAR(5)    NULL,                    -- custom 生效起始 HH:MM（对外 startTime）
    end_time         VARCHAR(5)    NULL,                    -- custom 生效结束 HH:MM（对外 endTime）
    focus_minutes    INTEGER       NULL,                    -- pomodoro 专注 15/25/45（对外 focusMinutes）
    rest_minutes     INTEGER       NULL,                    -- pomodoro 休息 5/10（对外 restMinutes）
    rounds           INTEGER       NULL,                    -- pomodoro 轮次（本期固定 4）
    sound            VARCHAR(32)   NOT NULL DEFAULT 'meow', -- alarm 铃声枚举 meow/bird
    remark           VARCHAR(128)  NULL,                    -- alarm 标签（对外 label）
    enabled          BOOLEAN       NOT NULL DEFAULT 1,      -- 启用状态（三类通用）
    created_at       DATETIME      DEFAULT CURRENT_TIMESTAMP,
    updated_at       DATETIME      DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_reminders_user_id   ON t_reminders (user_id);
CREATE INDEX IF NOT EXISTS ix_t_reminders_user_kind ON t_reminders (user_id, kind);
CREATE UNIQUE INDEX IF NOT EXISTS ix_t_reminders_pomodoro
    ON t_reminders (user_id) WHERE kind = 'pomodoro';
CREATE UNIQUE INDEX IF NOT EXISTS ix_t_reminders_alarm_slot
    ON t_reminders (user_id, device_slot) WHERE kind = 'alarm';


-- ---------------------------------------------------------------------------
-- 时钟主题表 t_clock_themes（clock-theme，E1）
-- 单个 CLKP 容器（data/clock/<id>/clock.bin）的元数据；id 即下载 / 预览路由的 {clock_id}
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_themes (
    id          VARCHAR(64)  PRIMARY KEY,          -- 主题标识（= 包体目录名）
    name        VARCHAR(128) NOT NULL,             -- 展示名
    cover       VARCHAR(255) NULL,                 -- 封面相对路径
    bin_path    VARCHAR(255) NOT NULL,             -- 容器文件相对 data/ 的路径
    size_bytes  INTEGER      NULL,                 -- 容器字节数（1 MiB 预算 / 下载总长）
    enabled     BOOLEAN      NOT NULL DEFAULT 1,   -- 停用后不出现清单、不参与解析
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP,
    updated_at  DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_clock_themes_enabled ON t_clock_themes (id, enabled);


-- ---------------------------------------------------------------------------
-- 主题包表 t_clock_packages（clock-theme，E3）
-- 用户的选择单位；包不是文件，只是库表中的一组槽位映射
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_packages (
    id               VARCHAR(64)  PRIMARY KEY,     -- 包标识（App 选择单位）
    name             VARCHAR(128) NOT NULL,
    cover            VARCHAR(255) NULL,
    default_theme_id VARCHAR(64)  NOT NULL,        -- 兜底主题（三级优先级最低一级）
    enabled          BOOLEAN      NOT NULL DEFAULT 1,
    created_at       DATETIME     DEFAULT CURRENT_TIMESTAMP,
    updated_at       DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_clock_packages_enabled ON t_clock_packages (id, enabled);


-- ---------------------------------------------------------------------------
-- 包内主题与槽位映射 t_clock_package_themes
-- 默认主题不落本表（落在包表 default_theme_id）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_package_themes (
    id           INTEGER      PRIMARY KEY AUTOINCREMENT,
    package_id   VARCHAR(64)  NOT NULL,
    theme_id     VARCHAR(64)  NOT NULL,
    slot_type    VARCHAR(16)  NOT NULL,            -- weekday / holiday
    weekday      INTEGER      NULL,                -- 1..7（1=周一 … 7=周日）
    month_day    VARCHAR(5)   NULL,                -- 节假日月日 MM-DD
    holiday_year INTEGER      NULL,                -- NULL = 每年重复
    sort_order   INTEGER      NOT NULL DEFAULT 0,  -- 同日多条命中时的裁决序（升序取首）
    created_at   DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_pkg_themes_package ON t_clock_package_themes (package_id);
CREATE INDEX IF NOT EXISTS ix_pkg_themes_theme   ON t_clock_package_themes (theme_id);
CREATE UNIQUE INDEX IF NOT EXISTS uq_pkg_slot_weekday
    ON t_clock_package_themes (package_id, slot_type, weekday);


-- ---------------------------------------------------------------------------
-- 设备状态当前值表 t_device_state（moecat-home · DEC-5 定稿 A；V20261106003053）
-- battery/charging：设备上报最新事实；online：连接生命周期推导（非设备自报）；
-- mood：服务端维护（初值 100、+1 钳制 [0,100]），未初始化为 NULL、推送不臆造（INV-6）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_device_state (
    device_id  VARCHAR(64)  PRIMARY KEY,              -- 设备标识（= t_devices.device_id）
    battery    INTEGER      NULL,                     -- 电量 0-100 整数；未上报过为 NULL
    charging   BOOLEAN      NOT NULL DEFAULT 0,       -- 是否充电中
    online     BOOLEAN      NOT NULL DEFAULT 0,       -- 在线（连接生命周期推导）
    mood       INTEGER      NULL,                     -- 心情值 0-100；未初始化为 NULL
    updated_at DATETIME     DEFAULT CURRENT_TIMESTAMP
);


-- ---------------------------------------------------------------------------
-- 用户当前应用数字人主题表 t_user_theme（20261106_dh-expr-pack-ui · V20261107000832）
-- user_id 唯一键一用户一条；应用成功写库、重复应用覆盖更新（AC-92）；
-- download_progress：设备 xiaozhi_theme_progress 上行实时写入，终态清空（AC-93）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_user_theme (
    id                INTEGER      PRIMARY KEY AUTOINCREMENT,
    user_id           INTEGER      NOT NULL UNIQUE,
    theme_id          VARCHAR(64)  NOT NULL,
    download_progress INTEGER      NULL,
    updated_at        DATETIME     DEFAULT CURRENT_TIMESTAMP
);
