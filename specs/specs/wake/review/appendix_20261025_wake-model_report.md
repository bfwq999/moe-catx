# 20261025_wake-model 组件级完成报告 — wake（specify/plan 收尾留档）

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
