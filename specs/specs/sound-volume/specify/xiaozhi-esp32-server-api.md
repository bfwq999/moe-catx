# xiaozhi-esp32-server-api.md — sound-volume 服务端接口契约（批 2 扩入）

> 本份是本需求服务端侧接口契约唯一定义处；`F-CHA-04` / `D-CHA-05` 把"服务端经 WebSocket 指令获取数值"扩入本批（仅内部能力）。数据取值见 `data-model.md`，设备端工具契约见 `xiaozhi-esp32-embedded2-api.md`，需求判定见 `spec.md`。

> **基线符合性：通过（20261106_split-device-settings · B2 修订）**——按 I-5 核 `xiaozhi-esp32-server/AGENTS.md` 工程特有条款：异步优先（获取封装全 `async/await`，不阻塞事件循环）、Provider/工具机制复用不硬编码、日志统一 loguru `logger.bind(tag=TAG)`、数据库迁移前向-only（**本批零表变更**）。零新增帧类型、零新增 REST 端点、零新增请求-响应机制，逐条不违。

## API-0 契约边界

- **对外**：本批服务端**无新增对外接口**——零 REST 端点、零 WebSocket 帧类型、零消息类型；移动端入口归批 2 聚合接口。
- **对内（本契约承载）**：一个**内部获取能力**——供批 2 聚合接口等服务端模块程序化调用；复用既有 `call_mcp_tool`（`core/providers/tools/device_mcp/mcp_handler.py`：`tools/call` 下发 + Future + 默认 30s 超时）与设备端既有 `device.get_volume` 工具。
- **不变量**：服务端对该数值**零留存**（无缓存、无数据库表、无文件写入）；每次获取都实时下发 MCP 指令；失败语义明确、不返回缓存值或推算值；零新增错误码体系（复用 Python 异常）。

## API-1 对内契约

### 1. `获取设备扬声器音量`（内部能力 · 本批新增）

- **用途**：供服务端内部模块（批 2 聚合接口等）程序化获取设备端当前音量真值；也即 `spec.md` AC-8 的承载实现。
- **签名语义**：`async` 调用，入参为设备连接上下文（`conn` 与其 `mcp_client`）；返回 `int`（0–100）。具体函数名/落点见 API-3。
- **行为**：经既有 `call_mcp_tool(conn, mcp_client, "device.get_volume", "{}")` 下发 WebSocket `"mcp"` 帧 `tools/call` → 等回执 → 取 `content[0].text` → 解析为 0–100 整数返回。
- **错误·失败语义**（全部抛明确异常、不返回缓存或推算值）：
  - MCP 客户端未就绪 / 设备不在线 ⇒ 异常上抛（既有 `RuntimeError`）；
  - 工具不存在 ⇒ 异常上抛（既有 `ValueError`）；
  - 回执 `isError:true` ⇒ 异常上抛（既有 `RuntimeError`，沿用 `call_mcp_tool` 口径）；
  - 回执超时 ⇒ `TimeoutError`（沿用既有 30s 默认，不新增超时策略）；
  - `content[0].text` 缺失或无法解析为 0–100 整数 ⇒ 抛明确异常（本能力新增解析失败语义，AC-8 异常②）。
- **覆盖 AC**：AC-8。
- **变更记录**：
  - 20261106_split-device-settings（`F-CHA-04`/`D-CHA-05`）批 2 扩入：新增内部获取能力契约。

## API-2 编排

- 获取链（本批新增，全复用既有机制）：服务端内部调用方 → 本能力 → 既有 `call_mcp_tool` → WebSocket `"mcp"` 帧下发 `tools/call`（`device.get_volume`）→ 设备回执 → Future 唤醒 → `content[0].text` 解析为整数 → 返回调用方；逐跳透传、服务端不缓存不落库。
- 复用链（零改判）：LLM 函数调用路径（`DeviceMCPExecutor`）不受影响；hello `mcp_tools` 工具清单上报链不受影响。

## API-3 内部模块（落点登记，非契约）

| 落点 | 职责 | 归属 |
| --- | --- | --- |
| `core/providers/tools/device_mcp/`（新增获取封装） | API-1 内部能力：下发 `tools/call` + 解析 + 失败语义 | 本组件新增登记 |
| `core/providers/tools/device_mcp/mcp_handler.py`（既有） | `call_mcp_tool` 请求-响应与超时 | 只引用、零修改 |
| 设备端 `device.get_volume`（既有） | 真值来源 | 只引用、零修改 |

**变更记录**
- 20261106_split-device-settings（`F-CHA-04`/`D-CHA-05`）批 2 扩入首轮建份：API-0 边界、API-1 内部获取能力、API-2 编排、API-3 落点；服务端本批零 REST 端点、零表变更。契约冻结随本组件 B2 批次重新冻结。
