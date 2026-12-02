# QEMU 音频 codec 输入输出能力单元测试（20261030_qemu_audio）

> 本工单为 qemu 组件新增声音单测（F-8/AC-11），归口 qemu 组件（用户拍板：只验证 QEMU 虚拟板支持声音输入/输出、不阻塞、不连服务，区别于 xiaozhi-service 的会话音频运行闭环）。需求清单 F-8/AC-11 与契约落点见 `specs/specs/qemu/specify/spec.md` 与 `specs/specs/qemu/specify/xiaozhi-esp32-embedded2-api.md` §1；完成报告见 `20261030_qemu_audio_report.md`。

## 20261030_qemu_audio 声音输入输出单元测试

- 需求 ID：`20261030_qemu_audio`
- 创建时间：2026-10-30
- 状态：done（host 纯逻辑测试机器核验全绿；L1-QEMU UT 编译通过、运行级待 QEMU 实例复测）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/qemu/specify/spec.md`（F-8 / AC-11）、`specs/specs/qemu/specify/xiaozhi-esp32-embedded2-api.md` §1

#### 背景 / 目标

- 之前诊断「设备侧声音输入无法到服务端」涉及 `components/board_qemu/qemu_codec.cc`（QEMU 板级音频 codec MMIO 设备）与 `main/xiaozhi/xiaozhi_app.cc`（上行 pacing/削波，归 xiaozhi-service）。用户拍板：在 qemu 组件补一个单元测试，仅验证 QEMU 虚拟板支持声音输入/输出（REC/PLAY FIFO）、不阻塞、不连服务端。
- 组件 spec（spec.md 第41/158行）原有「音频 codec 整体归 xiaozhi-service」裁决；本次按用户拍板回流拆分为「设备能力验证（REC/PLAY FIFO 读写、限幅/缩放、不阻塞）归 qemu F-8/AC-11」，「会话/音频运行闭环（上行 pacing/削波/连服务）仍归 xiaozhi-service」。

#### 范围

- 范围内：QEMU 音频 codec 设备能力验证——`qemu_codec.cc` 的 `Read`/`Write`/`StartInput`/`StartOutput`/`ApplyVolume` 行为（REC 读到样本、PLAY 写入、超幅截断 int16、音量缩放、FIFO 空/满不阻塞、不连服务）；抽纯函数 `ClampPcm`/`VolumeToScale`（`components/board_qemu/include/codec_pcm.h`）；L1-QEMU 组件级 UT（`components/board_qemu/test/test_codec.cc`）+ host 纯逻辑测试（`test/codec/test_codec_pcm.cc`）。
- 非目标：会话音频运行闭环（上行 pacing/削波/连接服务，归 xiaozhi-service AC-27）；真机音频；QEMU 虚拟机本身。

#### 原始需求（AC-11 派生）

- **AC-11（绑 F-8）**：QEMU 音频 codec 输入输出可用且不阻塞、不连服务。在 patched QEMU 实例下，`StartInput` 后 `Read` 能从 REC FIFO 读到 >0 样本（宿主系统声音打通）、REC 空时 `Read` 快速返回 0 不阻塞；`StartOutput` 后 `Write` 能把样本写入 PLAY FIFO（满时快速返回已写数不阻塞）；`Write` 对超幅样本截断到 int16（>32767→32767、<-32768→-32768）；`ApplyVolume` 按音量(0-100)缩放写路径 PCM；全程无会话/WebSocket 依赖。

#### 边界回流（DEC-6）

- 音频 codec 归属拆分（F-8/AC-11）：用户拍板「验证 QEMU 支持声音输入输出、不阻塞、不连服务」归 qemu（实测对象为 `board_qemu/qemu_codec.cc`）。据此拆分 spec.md 第41/158行裁决；api.md §1 补音频 codec 接口契约段；不选「整体留 xiaozhi-service」（与用户指定落点冲突），不选「整体归 qemu」（会话闭环实质在 xiaozhi-service）。
