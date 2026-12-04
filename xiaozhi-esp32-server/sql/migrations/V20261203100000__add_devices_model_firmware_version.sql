-- 20261202_device-info-align 第二轮（DM-1）：t_devices 增加型号与固件版本两列
-- 设备 OTA POST 时按 device_id 覆盖更新；App 端版本查询接口读取。
ALTER TABLE t_devices ADD COLUMN model VARCHAR(64) NULL;
ALTER TABLE t_devices ADD COLUMN firmware_version VARCHAR(64) NULL;
