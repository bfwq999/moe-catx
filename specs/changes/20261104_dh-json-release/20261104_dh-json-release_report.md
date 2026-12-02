# 20261104_dh-json-release — SPEC 完成报告

> 需求 ID：`20261104_dh-json-release`（本文件为第 1 轮完成报告，按需求 ID 追加不覆盖）
> 原始需求：`./requirement.md`；组件现状：`specs/specs/digital-human/specify/`；任务：`specs/specs/digital-human/tasks/tasks.md`

## 交付范围

回补被「按需求名一刀切丢弃」的正交内存收益：主题描述 cJSON 树在结构解析完成后即刻归还。
不改 XZRG v3 包格式、不改像素常驻形态（仍是压缩流常驻 + 懒展开 LRU）、不改渲染 / 送显 / 更新语义。

## AC 覆盖表

| AC | 判据 | 落地位置 | 验证 |
|---|---|---|---|
| AC-85 | `rig_pack_load` 成功返回时 `RigTheme::json` 为 NULL；结构按名查询仍正确；既有装载 / 等价类 / golden 用例无回归 | `main/digital_human/rig/rig_pack.c`（`parse_check()` 内 `parse_commands()` 之后）、`rig_types.c/.h`（`rig_json_delete`） | `test_AC85_json_tree_released_after_parse` PASS；host ctest `digital_human` 29/29 全绿 |
| REQ-1 | 释放时机在「结构已出、像素压缩流装载之前」 | `rig_pack.c` 释放点位于素材一致性检查与压缩流装载之前 | 代码评审 + ctest 全绿 |
| REQ-2 | 释放后结构完整可查、渲染输出逐像素不变 | 复用既有 `dup_str` 复制机制，未改解析产物 | `rig_theme_find_image` 断言 + `test_digital_human_render_consistency` golden 不退化 |
| REQ-3 | 复用既有 hooks 成对释放函数、不复制第二份；带 AC 号回归锁 | `rig_json_delete` 是对 `json_delete_with_rig_hooks` 的薄封装 | 编译链接通过 + `rig_pack.c` 内无第二份 `cJSON_InitHooks` 逻辑 |

## 验证证据（本次执行）

- host：`test/run_all_host_tests.sh` → 13/14 模块通过；`digital_human` `[ OK ]`，ctest `100% tests passed, 0 tests failed out of 29`；`build/test_reports/digital_human.xml` 含 `test_AC85_json_tree_released_after_parse:PASS`。
- 固件：`idf.py build`（waveshare_amoled_175c）`EXIT=0`；`XIAOZHI_BOARD=moe idf.py build` `EXIT=0`。
- 静态检查：本次改动的 4 个源码文件 lints 0 错误。
- 真机 8MB 接管 footprint / 装载峰值复核：**SKIPPED**（本环境无真机，不伪造 PASS，留作人工项）。

## 已知失配（非本需求引入，如实记录）

- 全量 host 唯一失败模块 `clock`：`clock_pack_roundtrip` 因 `ModuleNotFoundError: No module named 'build_clock_theme'`（打包器脚本不在仓）失败，其余 8/9 通过。该失配在 rebase 前的提交报告里已记录，与本次 JSON 释放无关。

## 偏差与遗留

- 无需求偏差；T27-1~3 全部完成。
- 历史处置不变：`20261101_dh-psram-budget` 的紧凑 3B/px 常驻路线仍保持丢弃（已被 `20261102_dh-lazy-pixel` 明确否决），本次只回补其 REQ-3 正交收益，并在需求台账 / 设计份标注来源，避免未来误认为该需求整条仍有效。
- 待人工：终审与真机装载 footprint 复核。
