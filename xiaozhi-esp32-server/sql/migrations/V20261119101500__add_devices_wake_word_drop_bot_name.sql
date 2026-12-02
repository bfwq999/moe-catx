-- 20261118_wakenet-switch（AC-137）：t_devices 唤醒词化——新增 wake_word 列，
-- 删除 bot_name 列（20261116_role-prompt 称呼链废止，MultiNet 命令词移除）。
-- 存量 bot_name 自由文本不映射（无法对应内置词集，DEC-3 采推荐）：统一回默认词
-- （设备侧 NULL/缺列 ⇒ 默认 wn9l_nihaoxiaozhi_tts3「你好小智」）。SQLite ≥3.35。
ALTER TABLE t_devices ADD COLUMN wake_word VARCHAR(64) NULL;
ALTER TABLE t_devices DROP COLUMN bot_name;
