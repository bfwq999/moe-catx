-- ============================================================================
-- V20261114112947__add_devices_timezone_offset
-- 设备时区偏移列落地（20261114_device-timezone，F-3 / AC-32）
-- 规格来源：specs/specs/clock-theme/specify/data-model.md §5.3.4
--
-- t_devices 新增一列；前向-only（无 down，回退 = 写新迁移）。
-- 方言：SQLite（切换 MySQL 时需按方言调整）。
-- 命名规范：字段避开 MySQL 保留字，不依赖反引号转义。
-- ============================================================================

-- ---------------------------------------------------------------------------
-- t_devices.timezone_offset：设备时区偏移（分钟，东为正；480 = UTC+8）
--   缺省 480 对齐 OTA 既有 timezone_offset=8（小时）；设备钟面按此分解本地时间
--   （self.device.set_timezone 下发与上线补发依据，F-3 / AC-30~AC-33）。
--   CHECK 范围 [-86400, 86400]：越界值一律拒绝入库（服务端 BAD_REQUEST 同口径）。
-- ---------------------------------------------------------------------------
ALTER TABLE t_devices ADD COLUMN timezone_offset INTEGER NOT NULL DEFAULT 480
    CHECK (timezone_offset BETWEEN -86400 AND 86400);
