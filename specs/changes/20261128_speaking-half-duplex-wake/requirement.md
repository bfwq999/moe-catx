# 需求规格：播报期回退半双工 + 唤醒词本地打断（撤销 F-18 播报期上行）

## 0. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261128_speaking-half-duplex-wake` |
| 变更来源 | 用户 2026-11-28 报「moe 中小智在说话时无法通过唤醒词打断」；经三轮取证后用户澄清真实口径 |
| 类型 | 修改已有（回退已交付需求 `20261114_full-duplex-voice` 的播报期全双工；修改 `20261125_afe-wake-bargein` 的播报期打断源） |
| 关联需求 | `20261114_full-duplex-voice`（F-18/AC-100~104/DEC-1）、`20261116_qemu-afe`（AC-103 条件性修订）、`20261125_afe-wake-bargein`（AC-167~169）、`20261125_wake-bargein-bypass-gates`、`20261124_self-echo-loop`、`20261111_music-wakeup`（音乐态唤醒口径参照） |
| 影响的聚合根 | `xiaozhi-service`（修改·主）、`wake`（修改）、`board-moe`（修改）、`qemu`（待裁定是否连带，见 CHK-4） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（主改）；`xiaozhi-esp32-server` 零代码改动（AC-102 契约保留但自然不触发）；移动端零改动 |
| 状态 | 已裁定冻结（2026-11-28 用户「确认」＝CHK-8~11 / DEC-4 全取 A；② SPEC 出口完成，待 ③ IMPLEMENT） |
| 分支/变更 | 需求分支 `xiaozhi-esp32-xiaozhi-service`（复用既有同名 worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`，已 fast-forward 至 master `82d9ed50`） |

## 1. 原始需求

用户原话（按对话顺序留档，未拆分）：

1. 「moe 中小智在说话时，无法通过唤醒词打断，是怎么回事？」
2. 附服务端日志一段（2026-11-28 12:33:17~12:33:32）：播报期 `VAD_HB` 持续 `voice=False / rms=0.0`，全程无上行 `abort` 帧。
3. 「首先 wakenet 肯定是 wakenet 已装载，否则不可能触发第一次唤醒。2- 没有喊唤醒词时出现 barge-in 3- 固件是最新代码」
4. 「我想知道老的 embedded 是怎么解决这问题的，为什么新的就不行了」
5. **口径澄清（决定本需求方向）**：「我不是不做全双工了 barge-in 了么，我只是要求在服务端没有返回时，设备端要持续上行。但服务端有返回后，就不允许上行了。」
6. 对方案预览回复「1」（确认按归属判定与文件清单落盘、播报期唤醒走推荐方案 A＝板级裸麦 wake）。

## 2. 业务影响面

| SPEC 组件 | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| `xiaozhi-service` | F-18 / AC-100~104 / DEC-1、F-6 / AC-51 | 主改·契约反转 | 高 | 播报期「持续上行 + barge-in」整体撤销，改为「播报期抑制上行 + 唤醒词本地打断」；思考期上行保留；AC-102 服务端侧保留但无触发源 |
| `wake` | F-1 / AC-16、`20261125_afe-wake-bargein` 口径澄清 | 修改 | 中 | 播报期唤醒源从 AFE 内置 wakenet 改回板级裸麦 WakeNet；会话态「关检测」白名单需开播报态 |
| `board-moe` | F-5 音频设备、`20261124_self-echo-loop` AC-25/26 口径 | 修改 | 中 | 播报期不再需要软件参考回环 / AEC / mic ducking；相关机制保留资产化但播报期不参与 |
| `qemu` | F-9 / AC-12~15 | 待裁定·连带同步 | 中 | F-18/AC-103 把 qemu 纳入条件性全双工，本需求反转后其「播报期持续上行 + barge-in」运行级断言须同步作废或改写 |
| `xiaozhi-esp32-server` | AC-102 | 零改动登记 | 低 | 播放中收帧即 VAD 中断 TTS 的能力保留，但设备端播报期不再上行，该路径自然不触发 |

## 3. 未知项与假设

- U-1 播报期「不允许上行」的判定时点：假设以设备收到服务端 TTS 播报开始（`tts start` / 首包音频）为准，而非以服务端 LLM 开始生成为准——因为用户原话「服务端有返回后」指音频返回。影响：AC-170 判据；验证方式：设备日志上行帧计数在 `tts start` 后归零。
- U-2 唤醒命中后的协议帧：假设沿用既有板级唤醒链路——发 `abort(reason=wake_word_detected)` + `listen.detect`（带唤醒词），重走 `StartChat` 并给本地反馈（`GiveLocalAck`），与待机唤醒语义一致；不同于 AFE 路径的 `abort(reason=空)`。影响：AC-172；验证方式：服务端日志帧序列断言 + 设备日志 `[wake] detected`。
- U-3 播报期上下文中的唤醒词误触：假设播报内容恰含唤醒词时允许一次自打断（`already_triggered` 每轮至多一次兜底，承 `20261125_wake-bargein-bypass-gates` 已裁定风险）；真机复现即按既有升级条件另立需求。影响 AC-173。
- U-4 AFE 引擎在播报期的处置：假设播报期停喂 AFE（节省 CPU、避开消回声路径），但引擎对象不销毁（避免每轮重建的 flash 读与内存抖动）；思考期恢复喂数。影响 AC-171；验证方式：设备日志 + 构建。
- U-5 QEMU 侧口径：假设本需求只改 `xiaozhi-service` 的 F-18/AC-103 主口径，qemu 组件文件是否连带改由 CHK-4 裁定；未裁定前不改 qemu 文件。影响 AC-174。
- U-6 `wake` 组件 AC-16 判决：会话态关检测口径要开播报态例外，但绑定/配网/OTA/睡眠等态维持关；假设只放开 `kAiChatting` 中的播报二级态（TTS playing），其余会话子态仍关。影响 AC-172/173；验证方式：设备日志 `detection=on` 仅出现在播报态。
