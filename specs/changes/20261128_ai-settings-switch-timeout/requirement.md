# 需求台账：20261128_ai-settings-switch-timeout

## 需求元信息

| 项 | 值 |
|---|---|
| 需求 ID | `20261128_ai-settings-switch-timeout` |
| 名称 | 切换设备后 AI 设置聚合取值超时根治（服务端连接判据与就绪时序） |
| 提出时间 | 2026-11-28 |
| 提出人 | 用户（真机日志缺陷报告） |
| 状态 | 进行中（SPEC） |
| 目标分支 | `xiaozhi-esp32-moecat-ai`（worktree `/home/leiyf/esp/xiaozhi-esp32-moecat-ai`） |
| 受影响聚合根 | `moecat-ai`（主：AI settings 端点连接选择与失败语义）、`mcp`（MCP 就绪时序，服务端份）、`moecat-device`（`set-default` 切换动作） |

## 原始需求（原文）

> 移动端切换设备后，在ai页签settings接口报错：261128 12:42:40[0.9.5_00000000000000][core.api.timezone_handler]-INFO-设备上线补发时区设置 device=3c0f02f96c27 offset=480
> 261128 12:42:41[0.9.5_00000000000000][core.api.ai_settings_handler]-WARNING-AI 设置聚合取值失败: TimeoutError
> 261128 12:42:46[0.9.5_00000000000000][core.api.ai_settings_handler]-WARNING-AI 设置聚合取值失败: TimeoutError
> 261128 12:42:48[0.9.5_00000000000000][core.api.ai_settings_handler]-WARNING-AI 设置聚合取值失败: TimeoutError

## 业务影响面

- **现象**：移动端切换设备后进入 AI 页签，`GET /xiaozhi/ai/settings` 连续返回 `SERVER_ERROR`（服务端日志 `AI 设置聚合取值失败: TimeoutError`）；三值维持未知态、控件只读，须切走再切回或等设备重连后才恢复。
- **日志时间线取证（诊断埋点实测，2026-11-28 18:08 段）**：
  ```
  18:08:49  设备 3c0f02f96c27 新连接上线，MCP 工具列表 12 个收齐 → set_ready(True) → 就绪钩子（闹钟/提醒/时区）成功
  18:08:58  该连接收到 CLOSE 帧 → 服务端注销、资源释放
  18:09:11  AI 设置聚合取值失败: TimeoutError   ← 请求约 18:08:41 发出，等满 30s
  18:09:13  AI 设置聚合取值失败: TimeoutError   ← 请求约 18:08:43 发出，等满 30s
  ```
- **根因（取证后定稿，推翻早期推测）**：设备异常重启/切网后以**同一 device_id** 重连。服务端 `WebSocketServer.register_connection`（`core/websocket_server.py`）只做 `_connections.append(handler)`，**不在新连接注册时使同 device_id 旧连接失效**；旧连接对象仍留在索引里、`mcp_client.ready` 仍为真（粘滞，TCP FIN 未到）、`_ws_confirmed_closed` 因 `ws.state` 尚未变 CLOSED 也判存活。`select_device_connection`（`base_handler.py:64-102`）倒序遍历时，新连接因 MCP 未就绪被 `continue` 跳过，随后**回退选中旧连接**，对其发工具调用并等满 30s → TimeoutError。连接注销（18:08:58）不取消已发出的 `call_mcp_tool`，其 `result_future` 继续等到 30s 才超时——所以"连接已断"与"工具调用超时"是同一条旧连接的因果链。
  - **已排除的非根因**（早期推测，经日志与代码逐一证伪）：`set-default` 切换动作、byebye 语义、服务端/设备端 WS 保活策略（两端代码均遵守"byebye 不关连接"）、MCP `ready` 早于就绪钩子窗口、移动端多处触发——这些是放大因素或无关项，非首次超时的触发点。
- **既有 spec 未约束的边界**：`20261115_ai-switch-recover` 的 U-1「服务端可达判据（MCP 就绪）与首页在线判据（WS 连接存在）口径分裂…若仍复现『稳定只读』以现场日志另立服务端需求」——本需求即其升级条件触发。
- **用户裁定**：多轮取证后用户确认根因是"设备重启窗口选中残留旧连接"，拍板修复口径＝**新连接注册时把同 device_id 旧连接标记 suspect**（复用既有判据，不改保活、不动 byebye、不动移动端）。早期 A/B/C 方案与 DEC-1~3 已作废。

## 未知项与假设（U-n）

- **U-1**：旧连接失效的具体手段（标记 suspect vs 主动关 WS）与「设置可服务」标志的具体载体由 SPEC 设计份 DEC 给出候选与推荐，交设计出口卡点裁定；两者均不改变对外 HTTP 契约与移动端分区语义。
- **U-2**：窗口内快速失败后，移动端仍按既有 AC-29「失败态保持只读、不重试不轮询，下一在线沿再触发恰 1 次」恢复；本需求不改移动端触发次数与合并窗口（若需改移动端属另一需求范围）。
- **U-3**：本需求为零 DB 演进、零 vp-config 调用（workspace 规则：业务表全自建且本需求不涉表结构变更）——`data-model.md` 无新增表 / 字段 / 字典 / 菜单，其设计份零改动。
