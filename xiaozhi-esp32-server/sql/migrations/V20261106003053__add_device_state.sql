-- ============================================================================
-- V20261106003053__add_device_state
-- 设备状态当前值表（moecat-home · DEC-5 定稿 A 落库）
-- 规格来源：specs/specs/moecat-home/specify/xiaozhi-esp32-server-api.md §3
--           （20261102_moecat-home 第 4 轮契约冻结）
--
-- 一次建一张表；前向-only（无 down，回退 = 写新迁移）。
-- 方言：SQLite（切换 MySQL 时需按方言调整 BOOLEAN）。
-- 命名规范：表名 t_ 前缀；字段避开 MySQL 保留字，不依赖反引号转义。
-- ============================================================================

-- ---------------------------------------------------------------------------
-- t_device_state：设备状态当前值（device_id 唯一键）
--   battery / charging：设备经 device_state 报文上报的最新事实（服务端钳制后落库）
--   online：连接生命周期推导（设备 WS 连着 = true），非设备自报
--   mood：服务端维护的心情值（初值 100、互动 +1 钳制 [0,100]）；未初始化为 NULL，
--         推送侧不臆造该字段（固件不上报 mood，INV-6）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_device_state (
    device_id  VARCHAR(64)  PRIMARY KEY,              -- 设备标识（= t_devices.device_id）
    battery    INTEGER      NULL,                     -- 电量 0-100 整数；未上报过为 NULL
    charging   BOOLEAN      NOT NULL DEFAULT 0,       -- 是否充电中
    online     BOOLEAN      NOT NULL DEFAULT 0,       -- 在线（连接生命周期推导）
    mood       INTEGER      NULL,                     -- 心情值 0-100；未初始化为 NULL
    updated_at DATETIME     DEFAULT CURRENT_TIMESTAMP
);
