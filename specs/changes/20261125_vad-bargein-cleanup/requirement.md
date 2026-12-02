# 需求规格：VAD 彻底退出打断链路

## 0. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261125_vad-bargein-cleanup` |
| 名称 | 移除应用层 VAD 回调，VAD 完全不参与打断链路 |
| 类型 | 修改已有（`xiaozhi-service` F-18 / AC-168） |
| 关联需求 | `20261125_afe-wake-bargein`（上轮交付后用户纠偏）、`20261123_bargein-echo-gate` |
| 状态 | 进行中（② SPEC → ③ IMPLEMENT） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（仅 `main/xiaozhi/`）；服务端、移动端零改动 |
| 分支/变更 | 需求分支 `xiaozhi-esp32-vad-cleanup`，worktree `/home/leiyf/esp/xiaozhi-esp32-vad-cleanup` |

## 1. 原始需求

用户在 `20261125_afe-wake-bargein` 交付后针对遗留疑点「VAD 止音仍清 `barge_in_pending_`」追问，经澄清后确认（原话「确认」）：

- 既然打断触发源已换成唤醒词，VAD 不应再参与打断链路——删掉应用层 `SetVadCallback` 订阅与 `OnAfeVadState` 处理函数，止音清标志的竞态彻底消失。
- AFE 引擎本身保留（AEC + wakenet 是唤醒词打断的底座）；引擎内部 `VadEdgeDebouncer` 保留（供引擎内部 VAD 处理与既有单测，非打断用途）。

## 2. 业务影响面

| SPEC 组件 | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| `xiaozhi-service` | F-18 / AC-168 | 轻量改 | 低 | AC-168 由「VAD 仅消费止音清标志」改为「VAD 完全不参与打断链路」；删应用层回调订阅与处理函数；门控纯函数/去抖器/单测保留 |
| 其它组件 | — | 零改动 | — | music/wake/qemu/board-moe 本轮零改动 |

## 3. 未知项与假设

- U-1 引擎内部 `vad_cb_` 置空后是否有副作用；假设：无——AFE 引擎 `if (vad_cb_)` 判空即可，VAD 检测本身仍随 `cfg->vad_init=true` 运行（F-6 上行语音活动信号不受影响）；验证方式：静态 grep + host 单测 + 构建。
- U-2 F-6「上行语音活动信号」是否依赖应用层 VAD 回调；假设：不依赖——F-6 的语音活动判定由引擎内部 VAD 产出与 OPUS 上行帧承载，应用层回调此前仅服务于打断标志的止音清除；验证方式：核对 F-6 AC 描述与实际上行链路无变化。
