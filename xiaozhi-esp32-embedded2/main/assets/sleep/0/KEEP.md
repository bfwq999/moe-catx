# 睡眠主题包槽 0（活动槽占位）

本目录**出厂仅含本占位文件**，不预制任何睡眠主题资源。

- 主题资源的**唯一权威副本在服务端**：`xiaozhi-esp32-server/data/sleep/<scene_id>/`。
- 设备经服务端清单（`GET /xiaozhi/sleep/list`）发现主题，按需下载**单文件主题包容器**
  `sleep_<scene_id>.sltp`（容器格式 `SLTP` v1，判据见
  `specs/specs/sleep/specify/data-model.md` §5.1），整包校验通过后解包写入**备用槽**：
  `bg.jpg` → `sleep_<id>.jpg`、`fx.fxz` → `sleep_<id>.fxz`、`scene.json` → `sleep_<id>.scene.json`；
  随后翻 NVS 活动槽 `sleep_theme_slot` 生效（原子热替换，失败不翻槽、保留旧主题）。
- 运行期**禁止 `mkdir`**（littlefs VFS 下会 assert 崩溃），故两槽目录须由出厂镜像预置；
  本占位文件用于防止格式化时被丢弃。
- 无任何已下载主题时，睡眠模式以纯时钟兜底呈现（不拒绝进入、不崩溃）。
