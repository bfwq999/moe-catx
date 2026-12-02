# 20261123_idle-emote-return 交付快照（任务 → AC → 证据）

> 交付闸门通过后 tasks 分节与 loop-state.json 即删（sync 即删），本文件为删除前的证据快照，供 ④ 代码审核 / ⑤ 用户验收在合并后主干复核。

## 任务 → AC → 证据

| 任务 | 内容 | AC | 证据 |
| --- | --- | --- | --- |
| T62 | `main/xiaozhi/include/idle_two_stage_gate.h` 纯逻辑头（ArmAfterActivity / ArmAfterEmoteFallback / FireOfStage，kEmoteSilenceMs=10000 固件常量 DEC-2） | AC-154、AC-157（边界支）、design §3.12 | commit 398ac324；host 编译通过 |
| T63 | `test/xiaozhi/test_idle_two_stage.cc` host 单测（7→8 用例）+ CMake 接入 | AC-154/152/153、IT-22①~⑤ | `run_all_host_tests.sh xiaozhi` 通过；`build/test_reports/xiaozhi.xml` tests=6（ctest 条目）failures=0（2026-11-23 本次生成） |
| T64 | `xiaozhi_app.{h,cc}` 接线：IdleTimerCb 两档分流（表情档→ShowEmote("LISTENING")+续订；退出档→既有 StopChat+kXiaozhiIdleTimeout 零变更）；ResetIdleTimer 走 gate 装载、复位清回退状态 | AC-154、AC-155、AC-156、AC-157 | host 全量 25/26 模块绿（clock_pack_roundtrip 为 master 既有基线失败，前需求已留证）；`idf.py build` EXIT=0；commit 398ac324 后续提交 |
| T65 | IT-22 取证与回填 | IT-22⑤ | 复位点唯一取证：`esp_timer_create` idle 实例唯一（xiaozhi_app.cc:259，`"xiaozhi_idle"`；另一 revert_timer_ 为既有暂态表情机制 REQ-10）、`ResetIdleTimer` 定义唯一（:1086）、gate 装载调用仅复位与续订两处；测试类已回填 integration-test.md IP-22/IT-22 |
| T66 | 补 AC-155 带号用例（阶段 C 对账缺口修复：grep 'AC-155' 原无命中） | AC-155 | `test_ac151_emote_fallback_never_exits_session`（表情档动作 ≠ 退出动作）；复跑 xiaozhi 模块全绿 |

## 缺口四分类汇总

- 核对覆盖面：AC 全集 4 条（AC-154~153）+ 集成点 1 个（IP-22/IT-22 五段）+ design §3.12 设计要求 4 条 + 基线 MUST（embedded2 AGENTS.md：纯逻辑优先 host、声明头入 include/、统一 runner、端口纪律）核对通过；本项目无「跨工程基线」CB 条目（跳过，不阻塞）。
- missing：1 条（AC-155 无带号测试）→ 已补 T66 关闭。
- partial / contradicts / unrequested：0 条。
- 严重级：仅 P2（AC-155 测试名缺号，机制已覆盖）→ 已关闭。
- 本期不做：每主题默认表情（spec F-7 AC 行内标注理由+升级条件，用户 2026-11-23 裁定）。

## 交付物清单

- 代码：`idle_two_stage_gate.h`（新增）、`xiaozhi_app.{h,cc}`（接线）、`test/xiaozhi/{test_idle_two_stage.cc,CMakeLists.txt}`
- 零 DDL / 零接口契约变更 / 零平台配置（vp-config 不触发）/ 零新依赖
- 测试：host 单测 8 用例（AC-154×2 / AC-155×1 / AC-156×1 / AC-157×4，带号可 grep）+ 静态取证（实例/复位点唯一）
- 构建：`idf.py build` EXIT=0（esp32s3，BOARD 默认板）
