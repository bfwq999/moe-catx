-- V20260908200824: 基线建表（最终态：t_users / t_devices / t_alarms）
-- 表名遵循 AGENTS.md 规范（t_ 前缀）；字段不使用 MySQL 保留字
-- （repeat -> repeat_mask、label -> remark，对外 REST/MCP 字段键 "repeat"/"label" 不变）。
-- 方言：SQLite（默认库）。切换 MySQL 时 BOOLEAN->TINYINT(1)、AUTOINCREMENT->AUTO_INCREMENT。
-- 注意：本文件已被应用的库不会重复执行（版本记账见 schema_migrations 表）。

CREATE TABLE IF NOT EXISTS t_users (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    username VARCHAR(64) NOT NULL UNIQUE,
    email VARCHAR(128) UNIQUE,
    password_hash VARCHAR(256) NOT NULL,
    nickname VARCHAR(64),
    is_active BOOLEAN NOT NULL DEFAULT 1,
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    updated_at DATETIME DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_users_username ON t_users (username);
CREATE INDEX IF NOT EXISTS ix_t_users_email ON t_users (email);

CREATE TABLE IF NOT EXISTS t_devices (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id INTEGER NOT NULL,
    device_id VARCHAR(64) NOT NULL UNIQUE,
    device_name VARCHAR(128) NOT NULL,
    is_default BOOLEAN NOT NULL DEFAULT 0,
    role_name VARCHAR(128),
    role_description TEXT,
    current_emoji_id VARCHAR(64),
    current_clock_id VARCHAR(64),
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    updated_at DATETIME DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_devices_user_id ON t_devices (user_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_device_id ON t_devices (device_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_is_default ON t_devices (is_default);
CREATE INDEX IF NOT EXISTS ix_t_devices_current_emoji_id ON t_devices (current_emoji_id);
CREATE INDEX IF NOT EXISTS ix_t_devices_current_clock_id ON t_devices (current_clock_id);

CREATE TABLE IF NOT EXISTS t_alarms (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id INTEGER NOT NULL,
    device_id VARCHAR(64) NOT NULL,
    device_alarm_id INTEGER,
    hour INTEGER NOT NULL,
    minute INTEGER NOT NULL,
    repeat_mask INTEGER NOT NULL DEFAULT 0,
    remark VARCHAR(128),
    enabled BOOLEAN NOT NULL DEFAULT 1,
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    updated_at DATETIME DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_t_alarms_user_id ON t_alarms (user_id);
CREATE INDEX IF NOT EXISTS ix_t_alarms_device_id ON t_alarms (device_id);
CREATE INDEX IF NOT EXISTS ix_t_alarms_device_alarm_id ON t_alarms (device_alarm_id);
