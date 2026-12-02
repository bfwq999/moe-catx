# 20261116_qemu-afe — QEMU 虚拟板增加 AFE（声学前端 · AEC 参考通道 + 播放期 barge-in）

## 1. 用户原始需求

> 给qemu也增加aef，先在qemu spec中写spec，确认后再进实现

（"aef"按上下文即 **AFE 声学前端**，与 F-18 全双工语音同口径：AEC 回声消除 + 播放期 VAD 打断 barge-in。）

会话推进留痕：

1. AI 初判「QEMU 无真实音频、AEC 无意义」→ 用户质疑「不是吧，moe的核心用的也是esp32-s3呀」；取证推翻误判：QEMU 虚拟音频设备（`hw/xtensa/esp32s3_qemu_audio.c`，MMIO 0x6000F000）**桥接宿主真实声卡**（`run_qemu_5557.sh` 走 `-audio pa`，mic 经 PulseAudio 采集、播放镜像 FIFO 由 paplay 播）→ **真实回声存在，AEC 有意义**。
2. AI 产出方案预览（纯固件软件回环，同 moE）→ 用户质疑「可不可以考虑在qemu工程中改，不是在xiaozhi这工程中改，是不是更合理」→ 取证后确认用户直觉正确：参考信号获取在 QEMU 侧做时延更确定、架构等价 waveshare 硬件参考通道。
3. 用户拍板：**「推荐乙，先写spec」**——方案乙＝**QEMU 侧供参考通道 + 固件侧 AEC（复用 F-18 的 AFE 引擎）**；本条即该指令的 SPEC 落盘（② 阶段，不进 ③ IMPLEMENT）。

## 2. 归属判定（受影响聚合根）

| 聚合根 | 角色 | 改动性质 |
| --- | --- | --- |
| `specs/specs/qemu/`（主） | QEMU 虚拟板 AEC 参考通道能力 + 交织帧契约 | 新增 F-9 / AC-12~15，就地增量 |
| `specs/specs/xiaozhi-service/`（次） | F-18/AC-103/DEC-1 契约修订（QEMU 由恒半双工改条件性） | 已冻结契约变更（回流） |

属对既有需求 `20261114_full-duplex-voice`（F-18 全双工语音，2026-11-14 契约冻结）的**需求变更/扩展**：AC-103 原文「QEMU 虚拟板与无 AEC 板维持既有半双工……全双工仅真机 AEC 板（DEC-1 已裁定）」与本需求直接冲突，按 SPEC 回流纪律**显式修订 AC-103 与 DEC-1 口径**，不绕过已冻结契约。

## 3. 方案乙（用户拍板）要点

- **QEMU 侧（虚拟硬件能力）**：`/home/leiyf/esp/qemu/hw/xtensa/esp32s3_qemu_audio.c`（+ `include/hw/xtensa/esp32s3_qemu_audio.h`）为播放流旁路出**参考通道**，与 mic 交织成 `[mic, ref]` 帧供 guest 读取（等价 waveshare ES7210 ch0=mic/ch1=功放回环的硬件参考通道语义）。QEMU 工程是 xiaozhi 自持定制的虚拟设备源码（非上游第三方），随本需求改动；**spec 仍落 xiaozhi 的 `specs/specs/qemu/`**（QEMU 虚拟板能力单一事实源），代码落 QEMU 源码仓 + 固件板级两处。
- **固件侧（业务策略）**：`xiaozhi-esp32-embedded2/components/board_qemu/qemu_codec.cc` 的 `Read()` 输出交织帧（契约与 waveshare/moe 统一：`samples`=总交织样本数、帧数=`samples/2`），覆写 `input_reference()=true` / `input_channels()=2`；AEC+VAD 复用 F-18 已交付的 `main/audio/afe_audio_engine.cc`（`XIAOZHI_AEC_CAPABLE` 编译开关扩到 qemu 板），**AFE 引擎零新增**。
- **形态（采推荐 A，留痕待复核）**：QEMU 侧以 CTRL 寄存器新增 `ref_en` 位（b3）控制 rec 流是否交织参考——默认 mono（向后兼容旧固件），固件按 AEC 需要置位；旧 QEMU 二进制无该位时固件探测退化、维持单声道半双工（优雅退化，不自激）。
- **时延对齐**：参考在 QEMU「写宿发声卡/FIFO」时刻旁路（最接近真实发声），QEMU 侧按 mic 时间戳配对交织，guest 读到的 `[mic,ref]` 帧天然同刻；残余物理时延（声卡 DAC+空气+麦克风）与 waveshare 功放回环同构，交 esp-sr AEC 自适应。固件侧**不需要** moE 式软件回环 ref 环形缓冲与 `kRefDelaySamples`。

## 4. 范围外（本期不做）

- 不改 waveshare / moE 既有 AEC 实现（已交付，moE 软件回环口径不变）；
- 不改服务端 abort 管道与 F-18 服务端即时 VAD 增强（AC-101/102 已就位，零改动）；
- 不做 QEMU 音频后端（pa/pipe）选型改造与 hiss 底噪根修（ISSUE-3 长期候选，另案）；
- 不做 QEMU AEC 效果调参专项（运行级观察项，留 ⑤ 验收）。

## 5. 阶段状态

- ② SPEC：本文件与 qemu 组件 F-9/AC-12~15、设计份、integration-test、checklists 及 xiaozhi-service AC-103/DEC-1 修订一并落盘；CHK/DEC 留痕见 `specs/specs/qemu/specify/checklists.md` 本需求分节（形态 A 采推荐待复核）。
- ③ IMPLEMENT：**未开始**（用户明令「先写spec，确认后再进实现」，待用户确认 spec 后另行推进）。
