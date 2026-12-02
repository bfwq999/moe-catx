# 需求规格：唤醒后连续多轮语音对话

## 0. 需求元信息

- 变更来源：用户 2026-11-08 设备端 QEMU 运行日志「wake 后只回答一次，再说话也不回应」；同日后续两轮指令「你看看老的 embedded 是怎么做的」与「按推荐，但是是先建/复用需求 worktree，再 回 SPEC 补 AC/契约。这个是需求问题，不用登记 feedback 候选呀」
- 类型：修改已有（补齐既有聚合根未覆盖的需求范围）
- 关联需求：20260922_xiaozhi-service（小智云端会话服务组件，需求份同源增量）
- 影响的聚合根 specs 清单：`specs/specs/xiaozhi-service/`（修改）；`specs/specs/wake/`（核对唤醒时序描述，零改动）
- 状态：进行中（完工后由 implement 阶段 C 更新 changes.md 状态为已交付）
- 分支/变更：需求 worktree 分支 `xiaozhi-esp32-xiaozhi-service`（仅记录；代码位置唯一真源见组件 `loop-state.json` 的 `codeLocation`）
- 归因说明：本条属需求范围缺口（既有规格未覆盖「唤醒后连续多轮语音对话」），非规范漏洞、非纯实现偏差；按 I-4.6 准入判据不登记 feedback 候选，按 I-4.4.1 在此留归因。

## 1. 原始需求

第 1 轮（现象）：

> wake后只回答一次，再说话也不回应：

日志关键片段（用户贴出的运行日志摘录，完整日志以设备侧复现为准）：

```text
I (21474) wake: ack
D (21475) FW-WS: send: {"session_id":"...","type":"listen","payload":{"state":"detect","text":"hi"}}
I (22161) xiaozhi-svc: recv stt: {"type": "stt", "text": "hi", ...}
I (22167) xiaozhi-svc: tts start → 暂停上行（避免回声自打断）
D (23811) FW-WS: send: {"session_id":"...","type":"listen","payload":{"state":"start","mode":"auto"}}
I (23819) xiaozhi-svc: start chat (running)
D (25633) FW-WS: recv(86): {"type": "tts", "state": "stop", ...}
I (25634) xiaozhi-svc: tts stop → 恢复上行
I (26373) xiaozhi-svc: 上行音频 50 帧（60ms/帧），近 50 帧原始峰值=13057 增益后≈6528
I (333) xiaozhi-svc: speech start (rms_x1e4=855 energy_x1e4=724)
I (465) xiaozhi-svc: speech stop (rms_x1e4=196 energy_x1e4=470)
I (628) xiaozhi-svc: speech start (rms_x1e4=806 energy_x1e4=720)
I (715) xiaozhi-svc: speech stop (rms_x1e4=253 energy_x1e4=494)
```

此后无任何 stt / tts 下行，用户再说话设备不回应。

第 2 轮（指令）：

> 你看看老的embedded是怎么做的

第 3 轮（拍板与两处口径纠正）：

> 按推荐，但是是先建/复用需求 worktree，再 回 SPEC 补 AC/契约。这个是需求问题，不用登记 feedback 候选呀

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| 20260922_xiaozhi-service | 用户唤醒后的语音对话旅程 | 业务能力补全 | 高（当前一轮即失声） | 唤醒后应可连续多轮说话，无需再次唤醒 |
| 20260922_xiaozhi-service | 会话内聆听与上行音频链路 | 行为契约 | 高 | 一轮结束后上行须保持可送达 |
| 20261020_listen-on-uplink | 上行语音活动信号（数字人聆听呈现） | 兼容 | 中 | 本地语音活动判定仍须产出，呈现语义不回归 |
| 20261020_wake | 唤醒进入会话时序 | 核对 | 低 | 唤醒时首次开启监听的时序不变 |
| xiaozhi-esp32-server | 服务端 VAD/ASR/TTS 与 listen 报文处理 | 上游依赖 | 中 | 依赖服务端既有「listen start 复位音频状态」与「auto 由服务端判句」语义，服务端零改动 |

无数据资产、合规或资损影响。

## 3. 未知项与假设

- U-1 原文未定义：唤醒词上报（文字直通）触发的首次回答是否算作「一轮」；假设：算，凡一轮播报结束即按同一口径续听；影响 AC-53/AC-55；验证方式：连续两轮联调断言每轮播报结束都有新一轮聆听。
- U-2 原文未定义：服务端识别为空、完全不下发播报时设备应如何表现；假设：保持上行推流、不自我静音，下一句仍可送达；影响 AC-56；验证方式：构造无播报轮次的 host 状态机断言。
- U-3 原文未定义：无 AEC 环境下播报期间的回声抑制是否保留；假设：保留（现有播报期间上行抑制不退化）；影响 AC-57；验证方式：既有 AC-50/51 派生用例复跑 + 门控断言。
