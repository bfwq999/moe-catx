# 交付证据快照：20261110_record-interaction-memory

> 按 implement 阶段 C 收口纪律（删 tasks 分节前落证据快照）补记。该需求已于 2026-11-12 通过交付闸门并自动合并主干（`loop-state.json` codeLocation=merged，mergedAt 2026-11-12），tasks 分节与增量记录状态收口为归档残留，本次（2026-11-14 进入下一轮 ③ IMPLEMENT 前）补齐。

## 任务 → AC → 证据映射（原 tasks.md 分节快照，任务历史查 git）

| 任务 | 回链 AC | 交付证据（原 tasks.md 勾选记录） |
| --- | --- | --- |
| T-01 设备端交互记忆存储门面 | AC-58、AC-59、AC-62 | interaction_memory.h（纯逻辑 + 键长 static_assert）/.cc（Storage::nvs 读写）；host ctest 7 例全绿（run_all_host_tests.sh interaction_memory）+ idf.py build PASS |
| T-02 唤醒读旧上报 + 成功返回后写新次序 | AC-60、AC-61 | protocol extra_fields（AC-63 兼容）+ StartChat 复位 one-shot + ReportToCloud 先读后报 + OnLlm/OnEmote 首条成功见证写；host 时序口径用例全绿 |
| T-03 服务端 listen.detect 受理 last_interaction | AC-64、AC-66、AC-68 | normalize_last_interaction（缺字段/非整数/bool/未来时刻→None）+ conn.last_interaction 挂接；pytest 6 例边界全绿 |
| T-04 服务端招呼上下文构造 + 禁用 wav 快速应答 | AC-65、AC-67 | _build_wake_greeting 按 §1.6 模板；唤醒词路径 startToChat，audio_to_data 计数=0、chat=1 |
| T-05 集成测试 IT-9 / IT-10 落地 | AC-58~AC-68 | host test/interaction_memory（ctest 7 例）+ server test_wake_interaction_memory.py（12 例，IP-9⑤/IP-10①~④ 全绿）+ 真实 QEMU interaction_memory_nvs_roundtrip_on_qemu PASS；测试类已回填 integration-test.md |
| T-06 端到端验证与 changes.md 状态回写 | AC-58~AC-68 | quickstart §7 回填；spec.md 验证状态汇总 AC-58~68 → PASS；server 全量回归 457 passed（失败集合与 master 一致） |

## 合并与验证

- 分支 `xiaozhi-esp32-xiaozhi-service` 已合并 master（`git merge-base --is-ancestor` 通过），worktree 复用于组件后续需求（20261113 三条并行在途）。
- 验证：host ctest 7 例全绿 + server pytest 全量回归 457 passed（失败集合与 master 一致：db_migration 2 既有 + clock 打包器收集错误 + sleep IT 环境项）+ idf.py build 退出码 0 + 真实 QEMU NVS 回读写读一致。
- 遗留条件项：真实 LLM 语气评测属人工验收条件项（冻结 IT 已声明）；OPUS T31~T36（20260926_audio-codec）独立轮次仍开放。

## 增量记录状态收口

`spec.md` / `design.md` / `integration-test.md` / `xiaozhi-esp32-embedded2-api.md` 中 batchId `20261110_record-interaction-memory-01` 的记录随本次补口置 `done`（20261108_multi-turn-chat-01、20261111_music-wakeup-01 同批已交付需求一并置 `done`）。
