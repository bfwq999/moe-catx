# 20261109_dh-render-uaf — 原始需求台账

## 1. 需求元信息

| 项 | 取值 |
| --- | --- |
| 需求 ID | `20261109_dh-render-uaf` |
| 提出时间 | 2026-11-09 |
| 来源 | 用户贴出的 QEMU 运行日志（唤醒 → 会话 → 表情/TTS → Core 1 panic 重启） |
| 需求类型 | 对已交付特性 `digital-human` 的缺陷修复 + 既有 SPEC 未约束的并发生命周期边界补齐 |
| 影响聚合根 | `specs/specs/digital-human`（主）；`xiaozhi-esp32-embedded2` 为落码子工程 |
| 用户裁定 | 「推荐」= 采纳方案 A（复用既有握手做同步 + 引擎防御校验，含 SPEC 回流与自动化回归） |

## 2. 原始需求

用户提供的日志关键片段（原文语义留档，非逐字全量）：

- `I (6969) dhuman.theme: loaded /assets/xiaozhi/0/emote.bin (1.16 MB, id=paopao)`、`I (6971) dhuman: PSRAM 空闲=4365472`、`I (7574) dhuman: DH 像素展开缓存预算=2798496`；
- `[dhuman] 接管画面: fg=yes active=1 presenting=1`、`I (7597) dhuman: play LISTENING`、`[dhuman] render loop: 首帧已提交`；
- 约 5.2s 后再次出现 `I (8636) dhuman.theme: loaded /assets/xiaozhi/0/emote.bin`、`PSRAM 空闲=3758216`、`预算=2191240`、`[dhuman] ready: ... presenting=1`、`[dhuman] 已在接管态(幂等重绘)`、`I (8640) dhuman: play HAPPY`、`D (8646) FW-WS: recv ... tts sentence_start`；
- `Guru Meditation Error: Core 1 panic'ed (LoadProhibited)`，`PC=0x42034c7e: rig_render_clip at .../main/digital_human/rig/rig_render.c:585`，回溯 `:568`，`EXCVADDR=0x00002260`，`A4=0x000021c8`，调用链 `app::dhuman_render_task` (`digital_human.cc:233`) → `vPortTaskWrapper`；
- 伴生现象：`clock_app: WaitTaskExit 超时：渲染任务未退 ... 本轮保留大块资源`、`GET /xiaozhi/clock/today` 返回 401、`opencores.emac RX frame dropped`、双核日志行交错。

用户诉求：定位并修复该崩溃，按推荐方案落地（含 SPEC 回流、host 单测与 QEMU 集成测试）。

## 3. 业务影响面

- 数字人在会话中切换表情 / 播报语音期间会整机重启，属 P0 可用性缺陷；影响唤醒后的会话呈现链路。
- 重复接管造成画布覆盖式泄漏（约 518400B）与主题重复装载，叠加时钟皮肤未释放造成的 PSRAM 碎片，进一步放大内存压力。
- 不改变对外协议、主题包格式、双槽/热替换用户可见语义、服务端与移动端；只补设备端生命周期同步与引擎防御。
- 时钟 `Pause` 释放时序（碎片根源）已在 `design.md` §10 登记为后续候选，本轮不纳入（避免范围扩围）。

## 4. 未知项与假设

- **U-1**：日志片段可能非全量串口输出（双核时间戳交错、部分行被省略），「交还/释放」相关日志未出现在片段中；本轮按「发生过一次交还释放后又重新装载」解释两次装载，结论依据是两次完整 `loaded` + 预算公式吻合，不依赖缺失日志行。
- **U-2**：`EXCVADDR=0x2260` 与 `A4=0x21c8` 相差 `0x98`（读取 `p->columns.n` 的字段偏移）为寄存器快照推断，精确字段布局以 `rig_types.h` 为准；不影响「悬空 `t->parts`」这一定性。
- **U-3**：本环境无真机，目标端证据以 QEMU 集成测试为第一事实源，真机烧录复核记 `SKIPPED(env)`，不伪造 PASS（沿用组件既有验收原则）。
