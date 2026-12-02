# /assets/pomodoro/ —— 设备本地番茄钟配置目录（moecat-remind 第 5 轮 / DM-7.2 / DEC-12c）

本目录随出厂 assets 镜像预置（构建期由 `main/assets/` 整体烤进 assets littlefs 分区），
承载番茄钟配置本体 `/assets/pomodoro/config.json`（单条，服务端 `self.pomodoro.config`
工具下发落盘，幂等覆盖）。

**为什么需要预置目录**：同 `/assets/alarm/`、`/assets/reminder/`——littlefs VFS 运行期
`mkdir` 会触发 assert 崩溃，目录必须由出厂镜像携带；本 README.md 即占位文件。

同步元数据不落本目录：NVS 键 `pomo.sync_ms`（DM-7.2，最后一次 config 下发的墙钟基准）。
