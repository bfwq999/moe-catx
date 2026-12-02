# SPEC 完成报告：20261025_wake-model（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

> **20261028_specs-rewrite 归位注记**：本文件由原散落于各组件目录的组件级完成报告（`specs/specs/<组件>/spec/<需求ID>_report.md`）合并归位而来；各组件视角分节仅把原文一级/二级标题降一级，其余逐字保留。原文中的相对路径为归位前旧口径：`../plan/` 现对应该组件 `specify/`（unittest.md 已并入 integration-test.md），兄弟组件报告现并入本文件对应分节。原始需求见同目录 `requirement.md`。


## wake 组件视角

- 需求：`specs/changes/20261025_wake-model/requirement.md`（REQ-23 本地唤醒模型资源出厂预置）
- 变更类型：同源增量（F-1 追加 REQ-23/AC-28；现状标注按现码修正）
- 本组件 delta：
  - `spec/spec.md`：F-1 追加 REQ-23 正文与 AC-28；「现状如实标注」修正（board_moe 已接入真检测设备 `MoeWake`，此前「两款受支持板均只降级」表述过时）；验证状态汇总补 AC-28 行；状态行补批次。
  - `plan/xiaozhi-esp32-embedded2-api.md`：新增 §5（REQ-23/AC-28 符号真源）——加载链路（`moe_wake.cc:31-38` → `wake_net.cc:32-40`：`esp_srmodel_init` 分区 mmap 恒败 → `srmodel_load` 回退）、出厂形态（`main/assets/wake_word` = esp-sr `movemodel.py` 打包 srmodels.bin）、AC-28①②③ 判据命令与运行锚点；偏差登记：无（零代码改动）。
  - `tasks/tasks.md`：新增本需求任务节 T58/T59（均 DONE）+ 未闭环节。
- VERIFY（2026-10-25）：
  - AC-28① PASS：host 端按 `srmodel_load` 同构格式解析 `main/assets/wake_word`——model_num=1、`wn9l_nihaoxiaozhi_tts3`、`wn9_data(291201B)/wn9_index(1200B)/_MODEL_INFO_(48B)` 齐备、`_MODEL_INFO_` 含 `wakenet9l`。
  - AC-28② PASS：`idf.py -B build_moe build` EXIT=0；分区表解析 `assets @0x800000 8M`；assets 镜像（含 `wake_word`）生成成功。
  - AC-28③ SKIPPED(env) 待用户侧：真机烧录后复核启动日志（无 `wake model not found`、srmodel 加载成功锚点、`IsAvailable=true`）；不判 FAIL、不伪造 PASS。
- 跨组件联动：`specs/specs/board-moe/` REQ-17/AC-21（assets 分区扩容，OTA 双槽 0x420000→0x3F0000、assets →0x800000@0x800000，8MiB）。
- 关联记录：1.75C 板构建阻断缺陷（CMakeLists 引用不存在的 `waveshare_display_bringup.cc`）属真实 bug，已由同源 T14b（board-waveshare-amoled-175c 组件，2026-10-25）删除该引用修复；本轮复核 1.75C 构建 EXIT=0 通过，本需求改动（main/assets 加 wake_word + moe 分区调整）对其无负面影响。


## board-moe 组件视角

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
