# /assets/reminder/ —— 设备本地自定义提醒副本目录（moecat-remind 第 5 轮 / DM-7.1 / DEC-12b）

本目录随出厂 assets 镜像预置（构建期由 `main/assets/` 整体烤进 assets littlefs 分区），
承载自定义提醒条目本体 `/assets/reminder/reminders.json`（≤10 条 JSON，DEC-12b，服务端
`self.reminder.*` 工具下发落盘）。

**为什么需要预置目录**：本工程 littlefs VFS 下运行期 `mkdir` 会触发
`esp_partition_read(efs->partition==NULL)` assert 崩溃（见 `main/digital_human/theme_updater.cc`
同款纪律）——目录必须由出厂镜像携带；本 README.md 即占位文件，保证 `reminder/` 目录被打包进镜像。

同步元数据不落本目录：NVS 两键 `remind.copy_ver` / `remind.sync_ms`（DM-7.1）。
