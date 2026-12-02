# 20261129_single-asr-turn-end 交付证据快照（③ IMPLEMENT 阶段 C · 2026-11-29）

> 分支 `xiaozhi-esp32-xiaozhi-service`，worktree `xiaozhi-esp32-xiaozhi-service`；基线 merge-base `25131e4a`（master `fix bug`）。
> 实现提交：`96e03186`(T75) / `b02961da`(T76) / `f491e096`(T77) / `134ff952`(T78) / `07afcc0e`(T79/T80/T81) / `f571259f`(T82) / `4c5d9457`(T83)。
> SPEC 提交：`b0f8af83` / `f746f7c3` / `0e12f265` / `006233f6`（全闭环冻结，CHK-1~4 / DEC-1~2 共 6 条裁定回写）。

## 任务 → AC → 证据对账

| 任务 | AC | 证据 |
| --- | --- | --- |
| T75 流式 ASR provider 先红 | AC-182/184 | `tests/test_sherpa_streaming.py`：工厂装配、逐帧喂入计数、累计文本单调、reset 另起 stream、模型缺失抛错；替身 `OnlineRecognizer`，真实模型档 `SKIPPED(env)`；红证据=4 failed / 1 skipped |
| T76 本地流式 provider | AC-182/184/188 | `core/providers/asr/sherpa_streaming.py`：`OnlineRecognizer.from_transducer` + `OnlineStream` 同话轮复用，`feed_frame`/`current_text`/`reset_stream`；零联网、缺模型显式报错；T75 转绿 4 passed / 1 skipped |
| T77 判停仲裁先红 | AC-183/185/187 | `tests/test_turn_taking.py` 追加 `StubTextSource` / `make_text_arbiter`、`TestASRTextSourceDecision_AC183`、`TestRevokeContinuesState_AC185`；红证据=3 failed |
| T78 判停仲裁改文本源 | AC-182/183/185/187 | `core/handle/turn_taking.py`：`_evaluate` 取 `current_text()` 直喂 `provider.predict`，删整段重识别与 `stable_prefix_lock`；工具迁 `core/utils/eou_tools.py`；T77 转绿 |
| T79 提交链路直送 | AC-183/184/188 | `core/providers/asr/base.py`：`receive_audio` 判停通过取当刻文本 → `handle_text_submit`（声纹并发/长度门/上报/`startToChat`）→ `reset_stream`，零二次 `speech_to_text`；静音回退与手动 listen 保持 |
| T80 装配改文本源 | AC-182/186/188 | `core/connection.py` 删 `_eou_recognizer`，`TurnTakingArbiter.recognizer` 指向本连接 ASR provider；`core/websocket_server.py::_initialize_eou` 只装配 EOU provider；S2S 不经 EOU |
| T81 删增量识别 | AC-187 | 删 `core/providers/eou/incremental_asr.py`、`tests/test_turn_prefix_lock.py`、FireRedASR 解耦类；`grep incremental_asr/stable_prefix_lock/_eou_recognizer` 仅剩注释与否定断言，无代码引用 |
| T82 配置模板 | AC-182 前置 | `config.yaml` 新增 `ASR.SherpaStreaming`（type/model_dir/output_dir/num_threads），既有 ASR 段零改动，`data/.config.yaml` 不动 |
| T83 IT-27 落地回填 | IT-27 / AC-89/90/92/94/182~188 | `tests/test_single_asr_turn_end_it.py`（替身装配，落 tests 根级、不占 8000/8003/8013）：八组断言——长句两停顿一次提交、停顿窗零响应、判停文本=送大模型文本且零二次识别、每帧只喂一次、撤回续喂、EOU/空文本失败路径、无 `incremental_asr`、provider 矩阵与 S2S 排除；`integration-test.md` IP-27/IT-27 已回填实测结论 |

## 验证结论（阶段 C 完工检查）

- **核心链路**：`pytest tests/test_sherpa_streaming.py tests/test_turn_taking.py tests/test_single_asr_turn_end_it.py tests/test_turn_end_eou_it.py -q` → `30 passed, 1 skipped in 7.02s`。
- **零新增失败（精确对比）**：基于 merge-base `25131e4a` 建干净 worktree `/tmp/xiaozhi-service-baseline` 跑同一组命令。
  - 基线：`19 failed, 923 passed, 1 skipped, 9 warnings in 226.33s`
  - 实现：`19 failed, 916 passed, 2 skipped, 11 warnings in 214.53s`
  - `awk '/^FAILED/{print $2}'` 提取两方失败用例名并 `sort | diff -u` → **19/19 集合精确一致，零新增失败**。
- **既有 19 个基线失败清单（与本需求无关）**：`test_chat_music_pump_it`(2)、`test_db_migration`(1)、`test_device_update`(5)、`test_echo_window`(3)、`test_eou_config_template`(1)、`test_sleep_playback_controls_it`(1)、`test_tts_stream_config`(4)、`test_tts_stream_it`(2)。失败模块均落音乐/迁移/设备更新/回声窗/TTS 等领域，本需求改动仅触 ASR/EOU/turn_taking。

## 一致性说明

- **统一契约**：provider 无关——任何 ASR（本地离线 / 本地流式 / 云端流式）输出文本 → EOU 判停 → 说完直送同一份文本（AC-182/183）；仅「判停后二次识别」与 `incremental_asr` 被移除，原 provider 全部保留（DEC-1）；云端 S2S 暂不处理、不经 EOU（DEC-2）。
- **判停文本同源**：`TurnEndDecision.middle_text`/`final_text` 与送大模型文本取同一 `current_text()` 快照，声纹/热词后处理不再造成判停文本与提交文本分叉（AC-183）。
- **撤回窗语义**：窗内有声帧只撤销判定结论，`OnlineStream` state 与累计文本继续保留（AC-185）。
- **T84 延后**：运行配置切换与冒烟属合并后主干执行——需模型权重 `sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30` 离线就位、用户裁定 `data/.config.yaml` 与判停参数，本批次不勾选、不落运行配置。
- **零 DDL / 零 vp-config / 协议帧与 `startToChat` 签名零变更**；设备端、移动端零改动。
- **上一轮 Q1/Q2**（`20261128_tts-language-route` 的 TTS 装配时序 P1、Kokoro RTF P2）仍为独立人工裁定项，见 `loop-state.json::pendingSteps` 与 `review.md` 对应分节，与本批次无关。
