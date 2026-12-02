# 20261025_wake-model 组件级完成报告 — board-moe（specify/plan 收尾留档）

- 需求：`specs/changes/20261025_wake-model/requirement.md`（REQ-17 assets 分区扩容；台账原文编号 REQ-13，实现轮定 REQ-17——13~16 已预留外设/按键候选批）
- 变更类型：同源增量（F-3 追加 REQ-17/AC-21；分区布局变更）
- 本组件 delta：
  - `spec/spec.md`：F-3 正文追加 REQ-17 段与 AC-21；状态行与变更记录补批次。
  - `plan/data-model.md`：§4 分区表 ota_0/ota_1、assets 两行更新 + 变更记录。
  - `plan/quickstart.md`：§4 补 AC-21 判据命令。
  - `tasks/tasks.md`：新增本需求任务节 T31/T32（均 DONE）。
  - 实现：`components/board_moe/partitions.csv`——ota_0/ota_1 `0x420000`→`0x3F0000`（等大，各缩 192KiB；ota_0 结束 0x410000 恰 64KiB 对齐、无空洞）、assets `0x860000,0x7A0000`→`0x800000,0x800000`（8MiB，与 board_qemu 同几何）；表头注释同步。
- 设计修订（三轮构建实测，记录于需求台账 REQ-13 修订记录）：
  1. 初稿 0x418000/0x7B0000@0x850000：app 分区须 64KiB 对齐，ota_1 顺接对齐 0x440000（结束 0x858000）与 assets 起点重叠 → `CSV Error: Partitions overlap`。
  2. 0x408000/0x7B8000@0x848000：littlefs 按 4KiB block 分配，数据块 + 元数据块超限 → `No more free space`。
  3. 终版 0x3F0000 / 0x800000@0x800000：当前 app 实测 ≈2.31MiB（数字人资源已外置 assets），单槽余量 ≈1.57MiB（历史峰值 3.58MiB 下仍余 ≈0.3MiB）。
- VERIFY（2026-10-25）：
  - AC-21 PASS：`idf.py -B build_moe build` EXIT=0；分区表解析输出 `ota_0,app,ota_0,0x20000,4032K / ota_1,app,ota_1,0x410000,4032K / assets,data,littlefs,0x800000,8M`；assets 镜像（含 `wake_word`）生成成功。
  - 运行级归用户侧：分区表变更后真机须**全量重烧**（bootloader+分区表+app+assets）。
- 关联记录：1.75C 板构建阻断缺陷（CMakeLists 引用不存在的 `waveshare_display_bringup.cc`）已由同源 T14b（board-waveshare-amoled-175c，2026-10-25）删除该引用修复；本轮复核 1.75C 构建 EXIT=0 通过，与本需求改动无冲突。
