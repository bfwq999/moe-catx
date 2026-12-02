# 20261129_wake-response-policy 交付证据（任务 → AC → 证据对账）

- 交付分支：`xiaozhi-esp32-xiaozhi-service`（worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`）
- 代码基线：`d88c352c`（= 合并后主干 `67420a1e` + SPEC 文档增量，代码同基）
- 测试环境：`/home/leiyf/.conda/envs/esp/bin/python`（Python 3.10），不联网、不起服务、不占 8000/8003/8013

## 任务 → AC 对账

| 任务 | 内容 | AC | 证据 | 结果 |
|---|---|---|---|---|
| T88 | 先级测试 `tests/test_wake_response_policy.py`（IP-28 断言①~⑦ 带号） | AC-190~195 | 实现前运行：ImportError `classify_wake_tier`（先红确认） | 先红 ✓ |
| T89 | `abortHandle.py` 清 `client_is_speaking` 前写 `was_speaking` 快照 | AC-190 | `test_ip28_d1_abort_snapshot_sequence[True/False]`：快照值=abort 前播放状态、detect 读后即清、LLM=0、"我在"=1 | ✓ |
| T90 | `listenMessageHandler.py` detect 分档双路径 + `intentHandler.py::speak_txt` 可选参数 `record_dialogue`（默认 True 零变更）+ `config.yaml` 可选键 `wake_long_absence_seconds`（默认 14400） | AC-64~66、AC-190~194 | `tests/test_wake_response_policy.py` 13 passed；`classify_wake_tier` 边界矩阵（3h59m/4h01m/恰4h/跨日2.5h/同日2.5h/快照强制/缺失/非整数/未来）全过 | ✓ |
| T91 | 全量回归基线对账 + IT-28 回填 + 本证据 | AC-195 | 全量 `pytest tests/`（忽略既有收集错误 `test_clock_package_import.py`）：改动后 19 failed + 26 errors = 45 条，与基线 `d88c352c` 同口径 45 条**逐条一致**（`comm` 差集双侧均为空）→ 零新增失败、零消失 | ✓ |

## 既有测试同步改写（旧口径残留，非放宽断言）

| 文件 | 用例 | 原因 | 改写方式 |
|---|---|---|---|
| `tests/test_wake_interaction_memory.py` | AC-64/65/67/68 招呼档断言 | F-13 口径反转后 `VALID_TS`（1 小时前）落非久别档（不再走大模型） | `VALID_TS` 改两天前（久别档），招呼上下文断言全部保留；AC-66 无效值用例按新口径断言"我在"（LLM=0） |
| `tests/test_chat_music_pump_it.py` | `test_pump_trigger_wake` / `test_ac69_wake_acceptance_stops_music_greeting_intact` | 同上：detect 报文无 `last_interaction` ⇒ 非久别档 | 两次 detect 均带 2 天前时间戳（久别场景），「停泵联动 + 招呼恰一次走大模型」断言全保留 |

AC-67/68 语义随分档调整的说明：AC-67「单轮对白恰一次」现约束久别档（非久别档为"我在"恰一次）；AC-68「信封拍平保留字段」不随分档变化（`last_interaction` 挂接断言保留）。

## 基线既有失败（与本需求无关，未触碰）

- `test_clock_package_import.py`：收集错误（`build_clock_theme` 模块缺失，基线既有）
- 其余 45 条失败/错误分布：`test_chat_music_pump_it.py` 2（`test_pump_trigger_close`/`test_ac13_close_silent_cleanup`）、`tests/it/test_music_playback_real_e2e.py` 14 errors、`tests/it/test_sleep_real_three_end.py` 等——与基线清单完全一致。

## 冻结口径落实核对

- 非久别档：`speak_txt(conn, "我在", record_dialogue=False)`——store_tts_text → FIRST/ACTION → tts_one_sentence → LAST/ACTION（emote_scan=False），零大模型、零 wav 预生成、不写对话历史（AC-191）；合成异常 → 告警 + 静默 `send_tts_message(conn, "stop")`，不调大模型兜底（AC-195 失败语义）。
- 久别档：`_build_wake_greeting` 追加「本次回应务必简短（一两句）即可」+ 保留既有语气约束（AC-193）→ `startToChat` 恰一次（AC-64/67）。
- 续听：收尾 `tts stop` 由既有 TTS 消费循环发出，设备侧 F-11 既有 `listen start(auto)` 续听，服务端零新增帧类型（AC-194，静态断言 `'\"type\": \"listen\"' not in 源码`）。
- 快照：abort 受理点（`clearSpeakStatus` 前）写 `conn.was_speaking`，detect 读取后即清；连接内瞬时态、不落库、不进协议（AC-190）。
