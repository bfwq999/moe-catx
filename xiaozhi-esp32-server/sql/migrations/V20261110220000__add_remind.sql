-- V20261110220000: moecat-remind 单表提醒（specs/specs/moecat-remind/specify/data-model.md DM-1）
-- 新建单表 t_reminders（kind 区分 alarm / custom / pomodoro 三类提醒配置），
-- 并把既有 t_alarms 数据并入（kind='alarm'，device_alarm_id -> device_slot，
-- sound 缺省 'meow'）；t_alarms 保留不 DROP、仅标记废弃（便于回滚观察）。
-- 前向-only；列名避开 MySQL 保留字（repeat_mask / remark / start_time / end_time / content）。

-- ---------------------------------------------------------------------------
-- 提醒配置单表 t_reminders（alarm / custom / pomodoro 三类共用，kind 区分）
-- 各 kind 只用其相关列，其余列置 NULL；服务端数据库为配置真相与跨会话源。
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_reminders (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,      -- 对外 id
    user_id         INTEGER       NOT NULL,                 -- 所属用户（数据权限「本人」）
    kind            VARCHAR(16)   NOT NULL,                 -- 枚举 alarm / custom / pomodoro
    device_id       VARCHAR(64)   NULL,                     -- 关联默认设备（下发用）；custom/pomodoro 可 NULL
    device_slot     INTEGER       NULL,                     -- 仅 alarm：设备本地 id 0-9；服务端下发为 NULL
    title           VARCHAR(64)   NULL,                     -- custom 提醒名称
    content         VARCHAR(256)  NULL,                     -- custom 播报内容（本期固件不播报仅存储）
    hour            INTEGER       NULL,                     -- alarm 时 0-23
    minute          INTEGER       NULL,                     -- alarm 分 0-59
    repeat_mask     INTEGER       NULL,                     -- alarm 重复周位掩码 0-127（0=单次，对外 repeat）
    days_mask       INTEGER       NULL,                     -- custom 重复日周位掩码 0-127（0=每天，对外 days）
    interval_minutes INTEGER      NULL,                     -- custom 间隔 1-1440（对外 intervalMinutes）
    start_time      VARCHAR(5)    NULL,                     -- custom 生效起始 HH:MM（对外 startTime）
    end_time        VARCHAR(5)    NULL,                     -- custom 生效结束 HH:MM（对外 endTime）
    focus_minutes   INTEGER       NULL,                     -- pomodoro 专注 15/25/45（对外 focusMinutes）
    rest_minutes    INTEGER       NULL,                     -- pomodoro 休息 5/10（对外 restMinutes）
    rounds          INTEGER       NULL,                     -- pomodoro 轮次（本期固定 4）
    sound           VARCHAR(32)   NOT NULL DEFAULT 'meow',  -- alarm 铃声枚举 meow/bird
    remark          VARCHAR(128)  NULL,                     -- alarm 标签（对外 label）
    enabled         BOOLEAN       NOT NULL DEFAULT 1,       -- 启用状态（三类通用）
    created_at      DATETIME      DEFAULT CURRENT_TIMESTAMP,
    updated_at      DATETIME      DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_reminders_user_id   ON t_reminders (user_id);
CREATE INDEX IF NOT EXISTS ix_t_reminders_user_kind ON t_reminders (user_id, kind);
-- 部分唯一索引：番茄钟每用户一条
CREATE UNIQUE INDEX IF NOT EXISTS ix_t_reminders_pomodoro
    ON t_reminders (user_id) WHERE kind = 'pomodoro';
-- 部分唯一索引：alarm 槽位每用户唯一（设备本地 0-9）
CREATE UNIQUE INDEX IF NOT EXISTS ix_t_reminders_alarm_slot
    ON t_reminders (user_id, device_slot) WHERE kind = 'alarm';

-- ---------------------------------------------------------------------------
-- 既有 t_alarms 数据并入单表（kind='alarm'）：
--   device_alarm_id -> device_slot；sound 缺省 'meow'；其余 alarm 字段原样搬运。
-- t_alarms 保留不 DROP、仅在此标记废弃（向后兼容观察期；后续迁移再清理）。
-- ---------------------------------------------------------------------------
INSERT INTO t_reminders (
    kind, user_id, device_id, device_slot,
    hour, minute, repeat_mask, sound, remark, enabled,
    created_at, updated_at
)
SELECT
    'alarm', user_id, device_id, device_alarm_id,
    hour, minute, repeat_mask, 'meow', remark, enabled,
    created_at, updated_at
FROM t_alarms;

--废弃标记：t_alarms 自本迁移（V20261110220000）起废弃，数据已并入 t_reminders（kind='alarm'）；
--alarm_handler 与提醒相关读写一律走 t_reminders，本表仅保留供回滚观察，禁止新写入。
