# 20261108_dh-gate-rightsize — SPEC 完成报告

> 需求 ID：`20261108_dh-gate-rightsize`（本文件为第 1 轮完成报告，按需求 ID 追加不覆盖）
> 原始需求：`./requirement.md`；组件现状：`specs/specs/digital-human/specify/`；任务：`specs/specs/digital-human/tasks/tasks.md`

## 交付范围

真机第二次接管被水位门禁拒掉（空闲 5.39MB / 最大连续块 2.13MB，仅差 ~24KB 即降级为无渲染、不出画）。本轮把 `EnsureLoaded` 装载前置门禁由「最大连续块 ≥ 整工作集 2200KB」这一整包驻留时代的过期不变量，右尺寸化为「总量底线 + 连续块底线」双判，与流式逐素材装载（AC-70）/ 懒展开（AC-83）真实约束对齐。

判定抽零依赖纯函数 `dh_load_gate.h`（与 `dh_display_gate.h` 同范式），host 可直测；诊断日志同时打印空闲 / 最大块与两道底线。

范围边界（用户拍板「门禁右尺寸化（推荐先做）」）：**只**右尺寸化门禁判定与诊断日志；**不**改时钟 Pause 释放时序（碎片根源，登记后续候选）、**不**改像素缓存预算算法、**不**改包格式 / 双槽 / 热替换 / 送显。

## AC 覆盖表

| AC | 判据 | 落地位置 | 验证 |
|---|---|---|---|
| AC-86 ① 总量底线 | 空闲 PSRAM ≥ 工作集底线（2200KB）才放行；总量低于底线须拒 | `dh_load_gate.h` `kLoadTotalFloor` / `dh_load_water_ok` 首判 | `gate_total_shortage_rejected` PASS（host） |
| AC-86 ② 连续块底线 | 最大连续块 ≥ 单素材展开峰值 + 余量（768KB）才放行；最大块低于底线须拒 | `dh_load_gate.h` `kLoadContigFloor` / `dh_load_water_ok` 次判 | `gate_contig_shortage_rejected` PASS（host） |
| AC-86 ③ 不得再按整工作集卡连续块 | 真机第二次接管快照（空闲=5654436 / 最大块=2228212）须放行；旧门禁同快照 FAIL | `digital_human.cc` EnsureLoaded 改调 `dh_load_water_ok`，删除 `kLoadFloor=2200KB` 单一连续块判定 | `gate_second_takeover_snapshot_passes` PASS（host，含旧口径分歧断言） |
| AC-86 ④ 诊断日志可区分失效 | 拒绝日志同时打印空闲 / 最大块与两道底线 | `digital_human.cc` EnsureLoaded `ESP_LOGW` | 代码评审 + moe 板构建 PASS |
| AC-86 ⑤ 口径自洽 | 连续块底线 ≥ 518400B 且 < 总量底线；双底线不退化成单一连续块门禁 | `dh_load_gate.h` 两条 `static_assert` | 编译期断言 + `gate_constants_self_consistent` / `gate_both_floors_exactly_ok` PASS（host） |
| AC-86 ⑥ 纯函数可测 | 判定零依赖（不引 IDF / RTOS / 框架头），host 直编 | `dh_load_gate.h`（仅 `namespace app` + `constexpr` + `inline`） | `test_dh_load_gate` 独立可执行、无需 rig/cJSON/stubs 链接 |
| AC-69（回归） | 降级口径不变：门禁拒时仍快速失败、上层回滚，不阻断其他功能 | `digital_human.cc` EnsureLoaded 返回 false 分支保持 | 既有装载 / 等价类用例无回归（host ctest 全绿） |

## 验证证据（本次执行）

- host 单元测试：`bash test/run_all_host_tests.sh digital_human` → `[ OK ]`；`ctest --test-dir build/host_tests/digital_human --output-on-failure` → **`100% tests passed, 0 tests failed out of 30`**（`Total Tests: 30`）。新增 `Test #30: test_dh_load_gate` PASS，内含 5 个用例全部通过。
- 固件构建：`source export.sh && idf.py reconfigure && idf.py build`（`BOARD=moe`，esp32s3 / ESP-IDF v6.0.2）→ `Project build complete`，`embedded2.bin binary size 0x243fd0 bytes`，app 分区余量 42%（EXIT=0）。
- 静态检查：本次改动的 3 个源码文件（`dh_load_gate.h` / `digital_human.cc` / `test_dh_load_gate.cc`）lints 0 错误。
- 真机复核：**SKIPPED**（本环境无真机，不伪造 PASS）——待用户烧录后确认「第二次接管成功出画」及诊断日志两道底线取值。

## 过程说明（断点续做）

上一会话已完成 SPEC 回流文档（requirement.md / spec.md F-12 变更记录 + AC-86 / design.md §10 / api.md §3.2 纯逻辑模块表行）并开始写 tasks.md，但其 `cat >> ... <<EOF` 命令因 shell 引号 / 命令替换转义失败，导致 T28-1~3 条目里的文件路径与符号名被吃掉（`app::dh_load_water_ok(...)` 被当命令执行），且代码未落地。本轮按「先文档后实现」补做：

1. 修复 `tasks.md` T28 节（补回文件 / 符号名、填入真实验证证据、勾选完成）；
2. 落地 T28-1 `dh_load_gate.h`、T28-2 `digital_human.cc` 接线、T28-3 `test_dh_load_gate.cc` + CMake 注册；
3. 补 SPEC 收尾报告（本文件，含 AC 覆盖表）与 `changes.md` 索引行。

`spec.md` AC-86 状态行在上一会话即标注「已实现并 host 验证」，属**先于实现的提前标注**；本轮实现与测试 / 构建完成后该状态方与实际一致，已据实核销（真机复核仍为待办）。

集成测试口径：本需求为**单元内纯逻辑门禁**（`dh_load_gate.h` 零依赖 + `EnsureLoaded` 单点接线），AC-86 判据全 host 可判，不构成跨单元耦合，**不新增集成点**——`integration-test.md` 集成点矩阵无需回填、缺口仍为 0（既有 IP-4 是「显示通路门禁 `dh_display_gate.h`」，判据 / 函数 / 需求均不同，不混用）。

## 偏差与遗留

- 无需求偏差；T28-1~3 全部完成，范围边界（不改时钟 Pause / 不改预算算法 / 不改包格式）严格遵守。
- **碎片根源未治本**：时钟 Pause 后 ~1.3MB 皮肤 + 0.52MB 画布常驻钉在堆中部，最大连续块塌到 2.13MB。本轮靠双底线放行让流式装载（单素材 ≤518400B）在该碎片下仍可装入；若后续碎片进一步恶化到最大块 <768KB，仍会被连续块底线拒（此时属真实「连续块不足」，非口径错配）。根治候选（修时钟 Pause 可靠释放）登记为后续需求，不在本轮（design §10 备选 A）。
- 待人工：⑤ 代码审核与验证、⑥ 真机烧录复核第二次接管。
