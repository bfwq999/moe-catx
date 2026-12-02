# /assets/alarm/ —— 设备本地闹钟副本目录（moecat-remind F-7 / DM-7）

本目录随出厂 assets 镜像预置（构建期由 `main/assets/` 整体烤进 assets littlefs 分区），
承载闹钟条目本体 `/assets/alarm/alarms.json`（≤10 条 JSON，服务端 `self.alarm.*` 工具下发落盘）。

**为什么需要预置目录**：本工程 littlefs VFS 下运行期 `mkdir` 会走
`vfs_littlefs_mkdir → lfs_mkdir → littlefs_esp_part_read → esp_partition_read(efs->partition==NULL)`
触发 assert 崩溃（见 `main/digital_human/theme_updater.cc` 同款纪律）——目录必须由
出厂镜像携带；本 README.md 即占位文件，保证 `alarm/` 目录被打包进镜像。

同步元数据不落本目录：NVS 两键 `alarm.copy_ver` / `alarm.last_sync_ms`（DM-7）。
