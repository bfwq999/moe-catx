# 20261112_dh-lipsync-active · 下行口型 voice 行为反复停用导致嘴完全不动

## 需求元信息

- **需求 ID**：20261112_dh-lipsync-active
- **提出时间**：2026-11-12
- **提出人**：用户（ray）
- **类型**：缺陷根因修复（承接 20261112_dh-lipsync-sync：上轮修复了补偿时序，用户复测报「还是不行」，实为**嘴完全不动**，非时序偏移）
- **影响的聚合根**：`digital-human`（设备侧 embedded2 单组件：下行播放任务的 talk 边沿门控；服务端 / 移动端 / 打包工具 / 主题资源零影响）
- **需求分支**：`xiaozhi-esp32-dh-lipsync-active`（worktree：`/home/leiyf/esp/xiaozhi-esp32.tag/xiaozhi-esp32-dh-lipsync-active`）
- **执行口径**：2026-11-12 用户先报「还是不行」，经澄清（QEMU 虚拟板 / 已重烧含上轮修复固件 / 嘴「不动」）并补充「用 human speak，是能说话的」；AI 端到端复现取证后报方案预览（四要素 + 夹带决定），按用户上轮已表达的「按此执行，先回归spec」口径先落 SPEC 再进实现。无新增 CHK/DEC 待裁定项（阈值复用既有 `kDownlinkSilenceStopBlocks` 口径，不引新调参），契约随本轮落盘冻结。

## 原始需求（对话原文摘录）

> 还是不行
> 看日志判断正常，但嘴型没变：`[DBG-MOUTH] set_speaking=1` / `set_speaking=0` 高频交替……（tts sentence_start / stop、下行音频已写出均正常，渲染脏区恒定 ≈17537px²、静止跳过 100+ 帧）
> 用 human speak，是能说话的。

### 根因取证（2026-11-12）

- **复现**：QEMU（master 最新固件）→ 用户常驻真实服务端（HTTP 8003 / WS 8000）→ REPL `human on` + `say` 触发真实 TTS 播报；抓到 tts sentence_start / stop、OPUS 音频帧、`下行音频已写出 16320 样本`，但渲染统计显示均脏区恒定 ≈17537px²、静止跳过 100+ 帧 → **嘴一帧未动**。
- **差分线索**：`human speak` 走 `TickSpeakAnimation` **合成 RMS 直喂 rig**（绕过 MouthDriver，期间从不下发 talk:stop），嘴会动 ⇒ rig voice 行为、主题参数、渲染、送显全链路正常；真实 TTS 走 `OnDownlinkAudio → MouthDriver → rig` 不动 ⇒ 断点在 `talk` 边沿激活侧。
- **决定性证据**：临时埋点显示 `mouth_driver_set_speaking` 的 1/0 **高频交替**（tts 之前即出现 6 对）。查 `xiaozhi_app.cc:1505`——**播放队列一瞬空就立即发 `talk:stop`（无任何去抖）**；真实 TTS 由服务端实时节流下发（60ms/块），设备消费后队列几乎每块后都排空一次 → 每块一对 stop/start；`rig_rule.c:450` 的 `if (!s->active) continue` 使 inactive 期间**跳过 RMS→开合度映射**，voice 行为几乎全程停用 → 嘴完全不动。
- 与 20261112_dh-lipsync-sync 的关系：上轮修的是「补偿延迟线取帧 + 能量按实际交付喂入」（时序/对齐），本轮修的是「talk 激活门控」（voice 是否 active）；两者正交，不互相覆盖。

## 业务影响面

- **固件（embedded2）**：`main/xiaozhi/xiaozhi_app.cc`（队列空 / 播放块两条 talk 边沿判定统一走门控）；`main/xiaozhi/include/xiaozhi_app.h`（成员替换）；新增纯逻辑门控 `main/digital_human/dh_voice_gate.h/.c`（host 可编译）。
- **测试**：新增 host `test/digital_human/test_dh_voice_gate.cc` + CMake 注册（回归锁：每块瞬空不翻转、静音块去抖、真结束才停、会话强制收尾）。
- **零影响**：MouthDriver 延迟线 / 归一化（AC-101/102/103）、`human speak` 合成包络路径、`rig_rule` 引擎、theme.json、包格式 / 双槽 / 热替换、上行聆听、服务端 / 移动端 / 打包工具链。

## 待裁定项与裁定记录（CHK/DEC）

- 无新增待裁定项——修复方案（队列空去抖 + 把边沿判定抽成 host 可编译纯逻辑门控 + QEMU 真链路验证）已按上轮口径报方案预览并开工；阈值复用 `kDownlinkSilenceStopBlocks=4`（240ms）与既有块时长口径，不引新参数。

> 机制详情见 `specs/specs/digital-human/specify/design.md` §15。
