# 20261112_dh-lipsync-sync · 下行口型音画同步时序修复（延迟补偿与交付对齐）

## 需求元信息

- **需求 ID**：20261112_dh-lipsync-sync
- **提出时间**：2026-11-12
- **提出人**：用户（ray）
- **类型**：缺陷根因修复（既有 F-6 口型驱动的时序对齐缺陷：AC-101 修复了响度归一化，未触及对齐时序）
- **影响的聚合根**：`digital-human`（设备侧 embedded2 单组件：MouthDriver 延迟线取帧语义 + AudioOutputTask 能量喂入时机；服务端 / 移动端 / 打包工具 / 主题资源零影响）
- **需求分支**：`xiaozhi-esp32-dh-lipsync-sync`（git worktree：`/home/leiyf/esp/xiaozhi-esp32.tag/xiaozhi-esp32-dh-lipsync-sync`）
- **执行口径**：2026-11-12 用户拍板「按此执行，先回归spec」——AI 先报三处改动文件清单与两项夹带决定（随修测试断言、本轮不做动态延迟测量），用户批准后先落 SPEC 再进实现。无新增 CHK/DEC 待裁定项（方案已拍板），契约随本轮落盘冻结，进 ③ IMPLEMENT。

## 原始需求（对话原文摘录）

> 嘴型和声音还是没同步

### 根因取证（2026-11-12）

- **缺陷 1（主因）· MouthDriver 延迟线取帧 off-by-one**：`dh_mouth_driver.c` 取帧循环把最新帧**自己的时长**先累加再判定 `acc >= latency_ms`——生产播放块长恰为 60ms、`kMouthLatencyMs=60`，首轮即命中 → 永远选中最新帧，**60ms 输出延迟补偿实际恒等于 0**，嘴恒定超前于声音（超前量 = I2S/QEMU 输出通路延迟）。既有单测全部以 16/20ms 小块喂入（`latency/dt ≥ 3`），恰好绕开该边界，测试全绿但生产路径补偿无效。
- **缺陷 2 · 输出 ring 满重试路径重复喂能量**：`xiaozhi_app.cc` AudioOutputTask 在 `DeliverPcm` **之前**按整块计算 RMS/峰值并喂下行能量；当输出 ring 满、剩余样本压回队头下一轮重试时，同一块音频的能量被**再次喂入**（能量双倍推进、talk start/stop 边沿随重试重复翻转），积压期嘴进一步超前。
- 上一轮 20261111_dh-lipsync-agc（AC-101）解决的是"响度归一化"（嘴不动），与本轮"时序对齐"（嘴超前）正交，两轮修复互不覆盖。

## 业务影响面

- **固件（embedded2）**：`main/digital_human/dh_mouth_driver.c`（延迟线取帧语义）；`main/xiaozhi/xiaozhi_app.cc`（AudioOutputTask 能量喂入时机与按实际写出样本计算）。
- **测试**：`test/digital_human/test_digital_human_mouth_pipeline.cc`（既有 `test_pipeline_delay_compensation` 断言编码了 off-by-one 行为，随修补一块静音；新增生产块长（60ms）用例）。
- **零影响**：归一化算法（AC-101 env_max 机制）、`voice` 行为区间、上行聆听（AC-66/67）、talk 二值激活、`dh_speak_synth_rms` REPL speak 合成路径、rig 引擎、theme.json、包格式 / 双槽 / 热替换、服务端 / 移动端 / 打包工具链。

## 待裁定项与裁定记录（CHK/DEC）

- 无新增待裁定项——修复方案（三处改动 + 两项夹带决定）已于 2026-11-12 由用户显式批准（对话拍板「按此执行」）：
  1. 修改既有单测断言（`test_pipeline_delay_compensation` 补喂一块静音）——现断言锁的是缺陷行为，必须随修同步；
  2. 本轮**不**引入动态延迟测量（`CodecDevice` 无输出缓冲占用量查询接口，加接口属框架变更；QEMU 宿主 PulseAudio 额外 100~250ms 延迟的补偿登记为后续候选——`kMouthLatencyMs` 板级可调），先修确定性缺陷。

> 机制详情见 `specs/specs/digital-human/specify/design.md` §14。
