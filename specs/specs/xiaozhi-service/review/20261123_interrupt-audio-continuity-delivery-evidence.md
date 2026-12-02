# 20261123_interrupt-audio-continuity 交付证据快照（阶段 C，删 tasks 分节与 loop-state 前落盘）

## 任务 → AC → 证据

| 任务 | AC / IT | 结果 | 证据 |
|---|---|---|---|
| T63 listen start 不清 asr_audio | AC-158 / IT-23① | passed | `test_ac158_listen_start_keeps_asr_audio`、`test_ac158_listen_start_then_stop_submits_interrupted_voice` 全绿（tests/test_interrupt_audio_continuity.py） |
| T64 abort 复位 EOU arbiter | AC-159 / IT-23② | passed | `test_ac159_abort_resets_arbiter_and_keeps_audio`、`test_ac159_abort_skips_arbiter_reset_when_degraded` 全绿 |
| T65 移除 just_woken_up 丢帧 | AC-160 / IT-23③ | passed | `test_ac160_woken_up_frames_still_received`、`test_ac160_no_vad_resume_task_created` 全绿 |
| T66 服务端单测 | AC-158~160 / IP-23/IT-23①②③ | passed | 6 passed（pytest，临时 venv 隔离环境） |
| T67 tts stop 排空 AEC 门控 | AC-161 | passed | `ShouldFlushUplinkOnTtsStop` 纯函数（main/xiaozhi/include/uplink_flush_gate.h）+ xiaozhi_app.cc 接线；moe 板 `idf.py build` Project build complete（0 error） |
| T68 host 单测 | AC-161 / IP-23/IT-23④ | passed | test/xiaozhi 7/7 全绿（含新增 xiaozhi_uplink_flush_gate 3 用例） |
| T69 全量回归 | AC-162 / AC-163 | passed | 服务端 853 passed（= master 基线 847 + 新增 6），FAILED 33 条与 master 基线逐字一致（零新增回归）；固件 host 25/26 模块过，唯一失败 clock_pack_roundtrip 与 master 同源既有；协议帧零变更（既有用例零改动全绿） |

## 覆盖面统计

- AC：6/6 覆盖（AC-158~163，均 grep 可定位带 AC 号用例或文档+回归证据）；本期不做：无
- 集成点：IP-23 / IT-23 落地并回填测试类，缺口 0
- 契约：server-api §1.16、embedded2-api §1.26 实现同步（API-CHA-08/04 置 done）
- 工程基线：已核两子工程 AGENTS.md 工程特有条款（端口纪律/隔离验证/测试目录约定均遵守）；「跨工程基线」小节无 CB 条目，按 I-5 跳过不阻塞

## 环境条件项（非本需求缺陷）

- `tests/test_clock_package_import.py` 依赖 gitignore 的本机生成物 `build_clock_theme.py`（仅主工作区存在），worktree 内天然不可收集——基线既有条件项。
- `tests/test_fire_red_asr.py` 需 ~2GB 不入库模型文件，worktree 内未跑（上一需求交付时已验证）；其收集依赖 modelscope 已装齐。
- 固件 host 首轮"3 模块编译失败"为并行构建抢 build/ 目录假红，串行复跑三模块全过。
