# 20261130_offline-wake-prompt 交付证据快照（③ IMPLEMENT 阶段 C）

- 需求：用户「唤起小智但服务器未连接 → 提示，提示完 10s 回钟表」
- 批次：`20261130_offline-wake-prompt-01`（AC-196~200）
- 分支：`xiaozhi-esp32-xiaozhi-service`（worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`）
- 日期：2026-11-30

## 任务→AC→证据对账

| 任务 | AC | 交付物 | 证据 |
|---|---|---|---|
| T92 | AC-196 | `make_offline_prompt.py` + `network_unavailable_prompt.{h,cc}`（49 帧/4541B Opus 裸帧） | 脚本生成输出 49 帧/4541B ≤8192；`network_unavailable_prompt.cc` 含 `kFrameSizes[]`；CMake `main/CMakeLists.txt` 纳入源 |
| T93 | AC-196/197/199 | `test/xiaozhi/test_offline_prompt_gate.cc` + `offline_prompt_gate.h` | host `xiaozhi` 模块 10/10 PASS（原 9 + 新 1），报告 `build/test_reports/xiaozhi.xml` tests=10 failures=0 |
| T94 | AC-196/199 | `xiaozhi_app.cc`：`StartOfflineHint`/`OfflineHintTask`/独立 `esp_opus_decoder`/codec 背压连续投递/互斥 | 两板 `idf.py build` EXIT=0；卡顿修复（去 60ms pacing）已编译验证 |
| T95 | AC-197/198/199/200 | `xiaozhi_app.cc`：`ArmOfflineReturn`/`OfflineReturnTimerCb`/`CancelOfflineHint`；`OnTtsMessage` 抢占、`StopChat` 取消、析构清理 | 两板编译 EXIT=0；host 全量 25/26 模块 PASS（clock 为既有失败，见下） |
| T96 | IP-29 / AC-196/198 | `test/boot/run_offline_prompt_e2e.sh`（REPL 5598、QEMU_NET=none、BUILD_DIR=build_qemu_idf） | 本环境 `SKIPPED(env)`：云端状态/网络行为不可控，wake→离线分支未稳定复现，未虚报 PASS/FAIL |
| T97 | AC-196~200 全覆盖 | 本报告 + `integration-test.md` IP-29 测试类回填 | 逐 AC `grep` 带号测试：AC-196（资源/元数据/降级）、AC-197（10s 常量+装载时机）、AC-198（到点投事件+回钟表，运行级条件项）、AC-199（互斥/抢占）、AC-200（在线零回归，host 全量 + 两板编译） |

## 关键实现决策（经用户裁定）

- DEC-9 终稿：Opus 裸帧约 4.6KB（16kbps/60ms），复用设备既有 `esp_opus_decoder`，独立 PSRAM 栈播放任务；原裸 PCM 90KB 作废（用户纠偏"90KB 太大"）。
- 音频生成：构建期 `edge-tts`（升 7.4.1 解决 403）出 mp3 → `ffmpeg` 转 Opus → 剥 ogg 取裸帧 → bin2c；设备运行时零联网/零密钥/零新增依赖。
- 10s 起算：播报结束回调内装载独立 `esp_timer`（10000ms 常量），到点 `StopChat()` + 投 `kXiaozhiIdleTimeout` 复用既有回钟表链路（状态机/AppManager/钟表零改动）。
- 互斥：本地播报 ↔ 服务端 TTS 经 `codec_owner_` 门控，TTS 到达抢占本地播报并取消定时器。

## 实现暴露修复（本批次内闭环）

- **卡顿修复**（用户反馈"声音很卡"）：初稿每帧投递后 `vTaskDelay(60ms)` 做 pacing，但音频 consumer 连续 16kHz 消费，60ms 空窗使 ring 每帧见底 → 断续卡顿。改为靠 codec ring 背压连续投递（写不进短让出 2ms 重试、不丢样本），去掉固定 delay；两板重新编译 EXIT=0。此为纯实现缺陷修复，AC 口径不变。

## 基线对比 / 既有失败

- host 全量：26 模块，25 PASS，1 FAIL = `clock` 的 `clock_pack_roundtrip`（`ModuleNotFoundError: No module named 'build_clock_theme'`，测试脚本 PYTHONPATH 配置问题）。**主干工作区同测试同样 FAIL，且 worktree `test/clock/` 零改动** → 既有失败，与本需求无关，不在本批次修复。
- server / mobile 子工程零改动；协议帧 / DB / DDL / vp-config 零变更。

## 交付闸门自检

- [x] AC-196~200 全部有对应测试/证据（运行级项如实标 SKIPPED）
- [x] 两板 `idf.py build` EXIT=0
- [x] host 全量无新增失败（clock 既有失败已隔离举证）
- [x] IP-29 矩阵缺口 0（测试类已回填）
- [x] 未改状态机/AppManager/钟表/协议/server/mobile
- [x] 无第三方运行时依赖、零 DDL、零 vp-config
