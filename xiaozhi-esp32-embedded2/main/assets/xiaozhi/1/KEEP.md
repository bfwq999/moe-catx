数字人主题包**备份槽**目录（出厂为空槽，勿删本文件）。

- 本目录用于运行时主题包动态更新（`human update <url>` 下载到本槽 → 校验 → 翻槽）；
- 出厂镜像必须预置本目录（含本占位文件），因为 littlefs VFS 在本工程配置下
  运行期 `mkdir()` 会命中 `esp_partition_read(partition==NULL)` 断言崩溃（2026-10-15 QEMU 实测），
  故更新器**不调用 mkdir**，依赖出厂预置（specs/specs/digital-human/spec/spec.md F-13）。
- 活动槽为 `../0/emote.bin`，本槽初始无 `emote.bin`。
