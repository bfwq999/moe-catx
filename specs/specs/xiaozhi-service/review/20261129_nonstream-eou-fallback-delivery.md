# 20261129_nonstream-eou-fallback 交付证据快照（③ IMPLEMENT 阶段 C · 2026-11-29）

> 分支 `xiaozhi-esp32-eou-fix`，worktree `/home/leiyf/esp/xiaozhi-esp32-eou-fix`；基线＝合并后主干 `7c8dbcd6`（上游 `20261129_single-asr-turn-end` 合并提交）。
> 提交链：`09eb781c`(SPEC 回流) / `cd514730`(T85 先红) / `30de3633`(T86 实现) + 本轮 T87 归档。

## 任务 → AC → 证据对账

| 任务 | AC | 证据 |
| --- | --- | --- |
| T85 非流式退化先红 | AC-189 / IP-27 断言⑨ | `tests/test_nonstream_eou_fallback.py` 3 例：① `should_attach_eou` 对无 `current_text()` 的 provider 返回 False ② 流式替身返回 True（AC-182 回归） ③ 非流式上行音频走既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat` 一次、零 `turn_taking`、零 `recognize` 调用（替身显式抛断言守护）。红证据＝`ImportError: cannot import name 'should_attach_eou'` |
| T86 装配门禁 + 删兼容分支 | AC-189 / AC-182 | `core/handle/turn_taking.py` 新增 `should_attach_eou(asr)`（判据＝`current_text()` callable）；`_evaluate` 删除 `recognize([])` else 分支、只走 `current_text()` 单通道；`core/connection.py` EOU 装配段以门禁包裹、非流式打 INFO 说明退化、不再误装仲裁器；`test_turn_taking.py` 旧 `StubRecognizer`（recogize 契约）迁移为 `StubTextSource`（current_text 契约）——契约同步、非降断言。T85 转绿，核心 30 passed / 1 skipped |
| T87 全量回归 + 证据 | AC-189 / IT-27⑨ | 核心 4 文件 30 passed / 1 skipped；全量 pytest 与 `7c8dbcd6` 基线失败集合精确一致（19/19），零新增失败；本证据快照 + `integration-test.md` 断言⑨测试类状态回填 |

## 验证结论（阶段 C 完工检查）

- **核心链路**：`pytest tests/test_nonstream_eou_fallback.py tests/test_sherpa_streaming.py tests/test_turn_taking.py tests/test_single_asr_turn_end_it.py -q` → `30 passed, 1 skipped in 1.18s`。
- **零新增失败（精确对比）**：基于合并后主干 `7c8dbcd6` 建干净 worktree `/tmp/eoufix-baseline` 跑同一组命令。
  - 基线：`19 failed, 916 passed, 2 skipped, 9 warnings in 221.14s`
  - 实现：`19 failed, 919 passed, 2 skipped, 8 warnings in 223.94s`
  - `awk '/^FAILED/{print $2}'` 提取两方失败用例名并 `sort | diff -u` → **19/19 集合精确一致，零新增失败**；实现分支多 3 passed 即本次新增三例。
- **既有 19 个基线失败**：与上轮交付证据（`/review/20261129_single-asr-turn-end-delivery.md`）同清单，落音乐/迁移/设备更新/回声窗/TTS 等领域，与本需求改动无关。

## 一致性说明

- **用户裁定落地**：① 装配门禁（无 `current_text()` 不装配 EOU）② 删 `recognize([])` 兼容分支 ③ 非流式（qwen3_asr_flash / sherpa_onnx_local 等）退化既有停顿阈值上传——三条全部落地。日志中的 `EOU_FALLBACK: AttributeError: recognize` 与非流式误入场路径被根除。
- **判据＝接口存在性**：`should_attach_eou` 只看 `current_text()` 是否 callable，provider 形态（本地/云端）不作为装配条件；流式 provider 链路零变更（AC-182/183/184/185 既有测试全绿）。
- **qwen 400 不处理**：`UNSUPPORTED_FORMAT: format is empty` 属 dashscope API 请求问题，用户裁定退化即止；本需求不碰 provider 自身实现。
- **SPEC 回流同步**：F-16 正文 / AC-182 就地改写 + AC-189、design §3.18（总取向/覆盖矩阵/失败传播/文本源判据 + D-CHA-25）、server-api §1.18（用途/输入/处理逻辑① + API-CHA-13）、IP-27 断言⑨（TC-CHA-20）、checklists 闭环摘要、新需求台账 `changes/20261129_nonstream-eou-fallback/requirement.md`。
- **零 DDL / 零 vp-config / 协议帧与 `startToChat` 签名零变更**；设备端、移动端零改动。
- **状态漂移修正**：上游交付后 `loop-state.json::codeLocation` 仍记旧 worktree（已清理），本次纠偏同步刷新为新 worktree 分支 `xiaozhi-esp32-eou-fix`。
