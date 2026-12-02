# 需求原文：全双工语音输入（播放期可打断 barge-in）

- 需求 ID：20261114_full-duplex-voice
- 创建时间：2026-11-14
- 归属组件：xiaozhi-service（小智云端会话服务）
- 需求分支：无独立 worktree（占用裁定复用 xiaozhi-service worktree 并存交付，2026-11-14）
- 状态：② SPEC 落盘（需求份）

## 1. 原始需求（用户原话）

> 没有实现全双工，小智播放时，无法输入语音。

## 2. 现象与根因（取证）

- 现象：小智（服务端 TTS）正在播放语音回复时，用户无法同时开口输入语音打断，必须等播报结束才能再次说话。
- 根因（固件端主动半双工）：
  - `main/xiaozhi/xiaozhi_app.cc` 的 `OnTtsMessage` 收到 TTS 播放开始即置 `speaking_=true` 并「暂停上行（QEMU 无 AEC，避免回声自激）」；
  - `AudioInputTask` 在 `speaking_` 为真时把采集帧 `Read` 进 `dump` 后**直接丢弃、不编码不上行**，本地 VAD 也取不到这批数据；
  - 因此服务端永远收不到播放期音频，`core/handle/abortHandle.py` 的 abort 中断管道在播放期间无从触发。
- 服务端现状：中断 TTS 的 abort 管道已具备（被动），但完全依赖设备发来 abort 信号；当前设备播放期不上行，故无信号可触发。

## 3. 范围（用户 2026-11-14 裁定）

- 全双工**仅真机 AEC 板**（如 Waveshare 1.75C）启用；QEMU 虚拟板与无 AEC 板维持既有半双工（播放期上行抑制），不做 AEC 仿真。

## 4. 影响面

- 子工程：`xiaozhi-esp32-embedded2`（固件端：播放期持续采集 + AEC + 本地 VAD barge-in 打断 + `SendAbortSpeaking`）、`xiaozhi-esp32-server`（服务端：播放中音频帧即时 VAD abort 增强）。
- 不涉及移动端、不涉及数据库（零 DDL）、不调 vp-config。
- 协议零新增帧类型（复用既有 abort / 上行音频帧）。

## 5. 关联与归属纠偏

- 既有组件：`xiaozhi-service`（F-6 上行抑制口径、F-10 说话期间上行暂停、F-16 EOU 判停不回归）；`music-playback`（播放期唤醒打断，机制不同、不复用）。
- 用户纠偏（2026-11-14）：归属由「新建 full-duplex-voice 组件」改为「直接写入 xiaozhi-service 组件」（同源增量护栏 + 用户拍板）。
