# 20261109_dh-render-uaf 交付证据快照

用途：阶段 C 归档（清除本需求 `tasks/` 分节与 `loop-state.json` 前落盘），供 ④ 代码审核与后续复盘按 AC 号追溯。

## 1. 任务 → AC → 证据

| 任务 | 交付内容 | 回链 | 证据 |
| --- | --- | --- | --- |
| T1 | `main/digital_human/include/dh_lifecycle_gate.h` + `test/digital_human/test_dh_lifecycle_gate.cc` | AC-95 / AC-96 | `test_AC95_concurrent_takeover_claims_exclusively`、`test_AC96_allow_only_after_render_idle`、`test_AC96_reject_on_busy_or_timeout` |
| T2 | `test/digital_human/test_dh_render_early_fail.cc` 追加表驱动非法结构用例 | AC-97 | `test_AC97_structure_mismatch_report_failure` |
| T3 | `main/digital_human/rig/rig_render.c` 入口结构一致性校验 | AC-97 | 负值 + `out_dirty` 四项清零 + 画布未写入；恢复后正常合成成功 |
| T4 | `digital_human.h` / `digital_human.cc`：`rebuild_busy_` 互斥、`ShouldRender()` 原子停帧、`ReleaseRuntimeGlobals()`、`ReloadTheme()` 真实空闲握手、画布重分配先释放 | AC-95 / AC-96 | 见下 §2 构建与 IT 证据 |
| T5 | `test/boot/run_dh_lifecycle_it14.sh` + `integration-test.md` IP-14/IT-14 回填 | IP-14 / IT-14 | 见下 §2 QEMU 实跑 |
| T6 | 完工检查与归档 | AC-95/96/97、IP-14 | 本文件 |

## 2. 实跑证据（2026-11-09，需求 worktree `xiaozhi-esp32-digital-human`）

- **host 全量单测**：`cmake -S xiaozhi-esp32-embedded2/test/digital_human -B /tmp/dh_host_uaf && cmake --build /tmp/dh_host_uaf -j && ctest --test-dir /tmp/dh_host_uaf --output-on-failure` → `100% tests passed, 0 tests failed out of 31`（含像素级 `test_digital_human_render_consistency`、增量渲染 golden 与帧完整性回归，均未退化）。修复过程中曾出现「结构校验误伤合法主题」的红阶段：`test_normal_path_still_renders` 与 3 个 golden 用例失败，根因是绑定参数上界错用 `param_count`（应为 `param_count + derived_count`），修正后转绿。
- **固件构建期**：`idf.py -DBUILD_TESTS=0 -B build_uaf build` 完成 1530/1531 步，`Successfully created ESP32-S3 image`、`embedded2.bin binary size 0x186990 bytes`（编译 + 链接成功）。最后一步「合成 QEMU 持久化镜像」因 CMake 钩子默认查 `build/flash_args` 而实际构建目录为 `build_uaf` 失败，属工程既有构建目录假设，非本需求引入；以 `BUILD=build_uaf ./gen_qemu_flash.sh` 手动生成 `build_uaf/qemu_flash.bin`（16MB，含预格式化 assets）解除。
- **`-DBUILD_TESTS=1` 构建**：编译阶段全通过，链接期报 `test_display_flush.cc` 与 `test_dh_render_preview_qemu.cc` 的 `setUp`/`tearDown`/`app_main` 多重定义，属两个 Unity 测试目标同链一个 elf 的既有配置问题，与本次改动无关，未修改测试配置去绕过。
- **QEMU IT-14**：`IMAGE=build_uaf/qemu_flash.bin REPL_PORT=5598 bash test/boot/run_dh_lifecycle_it14.sh` → 退出码 0，`PASS IT-14：呈现态重复接管 / 热替换 / 再接管序列无 panic、装载幂等、渲染持续、heap 漂移达标`。脚本注入 `human on` → 重复 `human on` → `human happy` → `human reload` → `human laugh` → `human off` → `human on`，四条断言全部通过；QEMU 进程与串口临时日志经 trap 清理，无残留。
- **条件项**：真机烧录复核 `SKIPPED(env)`（本环境无真机），按既有验收原则不判 FAIL、不伪造 PASS；时钟 `Pause` 释放时序（碎片根源）按 CHK-1 裁定不纳入本轮，留 `design.md` §10 后续候选。

## 3. 变更记录闭环

`F-CHA-01` / `D-CHA-01` / `API-CHA-01` / `TC-CHA-01` 均置 `done`；批次 `20261109_dh-render-uaf-01` 于 SPEC 设计出口冻结（`CHK-1~2` / `DEC-1~2` 按推荐口径裁定，确认区分节已删空移除）。

## 4. 交付物清单

- 实现：`main/digital_human/digital_human.cc`、`include/digital_human.h`、`include/dh_lifecycle_gate.h`、`rig/rig_render.c`
- 测试：`test/digital_human/test_dh_lifecycle_gate.cc`、`test_dh_render_early_fail.cc`、`CMakeLists.txt`、`test/boot/run_dh_lifecycle_it14.sh`
- SPEC：`spec.md`（AC-95~97 + 变更记录）、`design.md` §11、`xiaozhi-esp32-embedded2-api.md` §3.3、`integration-test.md` IP-14/IT-14、`checklists.md` 分节已删、`requirement.md`
