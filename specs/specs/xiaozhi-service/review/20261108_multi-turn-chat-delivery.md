# 交付证据快照：20261108_multi-turn-chat（唤醒后连续多轮语音对话）

> 交付归档时快照（loop-state.json 与 tasks 本需求分节 sync 即删，过程数据不留痕；本文件为唯一留痕，历史查 git）。
> 代码位置：已合并主干 `master`（merge `ad5bf5b`，分支 `xiaozhi-esp32-xiaozhi-service` 已删）；codeLocation 终态 `merged`。

## 任务 → AC → 证据

| 任务 | 交付物 | 回链 | 证据 |
| --- | --- | --- | --- |
| T2 轮次决策纯逻辑 + 单测（先红后绿） | `xiaozhi-esp32-embedded2/main/xiaozhi/include/turn_gate.h`（DecideAfterTtsStop 三态）；`test/xiaozhi/test_multi_turn.cc` + CMake 目标 | AC-53、AC-55、AC-56 | 红：`turn_gate.h` 缺失编译失败（exit=2）；绿：host ctest **4/4 全绿**（`xiaozhi_emotion/xiaozhi_xiaozhi/xiaozhi_audio_backlog/xiaozhi_multi_turn`，2026-11-08） |
| T3 上行本地判停退出 | `xiaozhi_app.cc` 语音结束跃变不再发 stop/不暂停上行；`uplink_had_voice_` 成员及全部写点删除 | AC-54、AC-56 | 静态 grep：`uplink_had_voice_` 零残留；`SendStopListening` 在 `xiaozhi_app.cc` 调用点归零；`uplink_paused_.store(true)` 仅剩 486 行（下行 listen stop 告别路径） |
| T4 每轮播报结束自动续听 | `xiaozhi_app.cc` tts stop 分支按 `DecideAfterTtsStop` 分派：relisten ⇒ `speech_vad_reset` + `SendStartListening(kAutoStop)`；end_session ⇒ 既有 `StopChat()` 收尾 | AC-53、AC-55、AC-57 | 续听调用点恰一处（454 行）；`speaking_` 播报抑制逻辑未动（AC-57 不退化）；host 既有用例复跑全绿 |
| T5 集成测试落地与回填 | `integration-test.md` IP-8 回填测试类 `test_xiaozhi_multi_turn` + 取证口径；`spec.md` AC-53~57 验证状态 PASS | IP-8 / IT-8 | 回填在位；矩阵缺口 0；运行级两轮联调为条件项（并入 IT-4，`SKIPPED(env)` 口径） |

## 验证命令与结果

- `cmake --build /tmp/xz_mt -j && ctest --test-dir /tmp/xz_mt --output-on-failure` → **100% tests passed, 0 failed out of 4**
- `idf.py build`（ESP-IDF v6.0.2，esp32s3）→ **Project build complete**
- 提交链：`2086b5d`（SPEC+卡点闭环+任务拆分）→ `d230893`（T2）→ `b1c1bcc`（T3+T4）→ merge `ad5bf5b`

## 契约冻结与裁定留痕

- CHK-1~3 / DEC-1~3：2026-11-08 用户「都按推荐口径定稿」，逐条按推荐裁定并回写 `design.md` §3.1、`embedded2-api.md` §1.12/§1.22；确认区分节删空移除（原文查 git）。
- 归因（I-4.4.1）：本需求属需求范围缺口（既有 AC 未覆盖连续多轮），非规范漏洞，未登记 feedback 候选。
- 剩余事项：④ 代码审核在合并后的主干上复核已合入变更（`ad5bf5b`）；⑤ 用户验收测试（含 QEMU 两轮联调条件项）由人工执行。
