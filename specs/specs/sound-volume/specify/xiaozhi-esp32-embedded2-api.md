# xiaozhi-esp32-embedded2-api.md — sound-volume 设备端接口契约

> 本份是本子工程接口契约唯一定义处；数据取值见 `data-model.md`，需求判定见 `spec.md`。移动端本批零改动；服务端侧获取封装契约见 `xiaozhi-esp32-server-api.md`。
>
> **基线符合性：通过（20261106_split-device-settings · B2 修订后复检）**——按 I-5 只核工程特有条款：依赖方向 `main → board → framework`、框架零业务语义、声明入 `include/` 与裸名引用、统一存储门面先 Init 后取用且失败降级（`docs/storage.md`）、验收以自动化断言为第一事实源。工具经既有 `framework/mcp` `McpServer` 注册、零新增消息类型、零新增请求-响应机制、零数据库表，逐条不违。
>
> 编号说明：按总纲 I-1.5，接口契约层次编号由 `C-x` 改为 `API-x`（B2 修订轮顺势统一，语义不变）。

## API-0 契约边界

- **对外**：两个 **MCP 工具**（既有写入工具就地扩展 + 新增读取工具），供小智直调与服务端代调/程序化获取共用。
- **传输事实（写实）**：工具经既有 `framework/mcp` `McpServer` 暴露——WebSocket `"mcp"` 类型帧内的 JSON-RPC 2.0；`initialize` 握手、`tools/list` 枚举（含工具名/描述/参数 schema）、`tools/call` 调用；工具清单同时经 hello 扩展字段 `mcp_tools` 上报（缺席时服务端回退 `tools/list` 索取）。回执为 JSON-RPC result：`{"content":[{"type":"text","text":"<工具返回值>"}],"isError":false}`；工具内失败以 `isError:true` 表达、协议级失败走 JSON-RPC error（均为既有机制）。
- **复用边界**：MCP 服务器/工具注册/分发、`"mcp"` 帧上下行、服务端请求-响应与超时、统一存储门面、编解码设备音量抽象全部**引用既有实现**，本份只登记本组件的工具名、参数、回执与失败语义，不复制其机制、不新增错误码体系。
- **不变量**：数值唯一存设备端；只写 `volume` 专属键；服务端零留存；两个入口共用同一份回执契约；既有写入工具的工具名、参数与硬件路径零改判。

## API-1 对外契约

### 1. `device.set_volume` 写入声音大小（既有工具 · 本需求就地扩展）

- **用途**：把声音大小写入设备端唯一状态、持久化并应用硬件；两个入口共用。工具名与参数/取值面见 `data-model.md` TBL-1。
- **入参**：`volume`，整数 0–100（沿用既有口径，已冻结）。
- **出参**：写入成功时返回**写入后的实际音量值**（经 MCP result `content[0].text` 携带，沿用既有回执口径）；失败时返回明确失败语义，不携带推测值。
- **错误·失败语义**：越界 ⇒ 沿用既有夹紧口径（D-CHA-03）：生效值夹紧到 0–100、回执实际生效值，不产生越界真值；非数值 / 缺参 ⇒ 拒绝（MCP 参数校验层 `Missing valid argument` / 非法入参拒绝），旧值不变、不写存储、不改硬件参数；存储写失败 ⇒ 拒绝，旧值不变且可观察一次失败；板级不支持 ⇒ **不算失败**，数值仍写入并在回执中标注硬件未生效（AC-5 降级）。
- **兼容策略**：不改工具名、不改参数名与类型、不改既有硬件生效路径；既有调用方行为零改判（AC-6）。本需求只补统一失败语义与回执一致性（已冻结口径：就地扩展既有写入工具）。
- **处理逻辑**：① MCP 参数校验 → ② 经统一存储门面写 `volume` → ③ 更新设备侧状态 → ④ 经既有编解码设备链路应用硬件参数 → ⑤ 经 MCP result 回执实际值。
- **覆盖 AC**：AC-1 / AC-3 / AC-4 / AC-5 / AC-6。
- **变更记录**：
  - 20261106_split-device-settings 就地扩展既有写入工具的失败语义与回执口径（结构化增量见 `design.md` `D-CHA-04`）。
  - `F-CHA-04`（B2）：传输事实写实 MCP（出参/处理逻辑补 `content[0].text` 与参数校验层口径），工具名/参数/语义零改判。

### 2. `device.get_volume` 读取声音大小（本需求新增）

- **用途**：返回设备端当前真值，供小智、服务端代调与服务端程序化获取（`xiaozhi-esp32-server-api.md` API-1，本批扩入）读取。
- **入参**：无（`tools/call` `arguments` 为空对象）。
- **出参**：设备端当前音量值（经 MCP result `content[0].text` 携带）；键缺失或从未写入时返回明确默认值 60，不以 0 冒充真值。
- **错误·失败语义**：存储读失败 ⇒ 返回明确失败语义（`isError` 语义）、不返回推测值；未初始化 ⇒ 先按启动恢复流程读键并应用硬件再返回；硬件参数与数值不一致 ⇒ 以设备侧数值为真值，不反向改写（AC-5）。
- **兼容策略**：只读，不改变任何既有状态；不依赖服务端缓存、不触发上报帧；工具清单经既有 hello 扩展字段 `mcp_tools` 上报，不新开注册通道。
- **处理逻辑**：① 判定是否已恢复 → ② 未恢复则经统一存储门面读键（缺失回落默认）→ ③ 更新设备侧状态并应用硬件 → ④ 经 MCP result 回执真值。
- **覆盖 AC**：AC-2 / AC-3 / AC-5 / AC-6 / AC-8。
- **变更记录**：
  - 20261106_split-device-settings 新增读取工具契约（结构化增量见 `design.md` `D-CHA-04`）。
  - `F-CHA-04`（B2）：用途补服务端程序化获取入口；传输事实写实 MCP；覆盖 AC 增 AC-8。

## API-2 编排

- 写入链：小智直调 / 服务端代调 → WebSocket `"mcp"` 帧 `tools/call`（`device.set_volume`）→ MCP 参数校验 → 存储 + 状态 + 硬件 → MCP result 回执实际值。
- 读取链：`device.get_volume` `tools/call` → 状态（未恢复先读键）→ MCP result 回执真值。
- 服务端程序化获取链（本批扩入）：服务端内部调用方 → 既有 `call_mcp_tool` → WebSocket `"mcp"` 帧 `tools/call`（`device.get_volume`）→ MCP result 回执 → 服务端解析为整数（契约见 `xiaozhi-esp32-server-api.md` API-1）。 [← `F-CHA-04`]
- 启动恢复链：统一存储门面 Init → 开机读 `volume` → 设备侧状态（缺失取默认）→ 应用硬件 → 后续读取直接返回真值。 [← 20261106_split-device-settings]
- 两个入口不产生第二套状态副本；服务端代调/程序化获取的回执逐跳返回调用方，服务端不缓存、不落库。

## API-3 内部模块（落点登记，非契约）

| 落点 | 职责 | 归属 |
| --- | --- | --- |
| 既有应用装配点（`main/xiaozhi/xiaozhi_app.cc` `RegisterMcpTools()`） | 经 `framework/mcp` `McpServer::AddTool` 注册两工具 | 本组件新增登记 |
| `framework/mcp` McpServer / McpTool（既有） | JSON-RPC 解析、`tools/list`、`tools/call` 分发、hello `mcp_tools` 上报 | 只引用、零修改 |
| 设备侧音量状态（既有，沿用） | 持有当前值、启动恢复、写入/读取单点 | 本组件只引用 |
| 统一存储门面（既有） | `volume` 读写 | 只引用、零修改 |
| 编解码设备音量抽象（既有） | 数值 → 硬件参数应用 | 只引用、零修改 |

**变更记录**
- 20261106_split-device-settings 首轮建份：C-0 边界、C-1 两工具、C-2 三链、C-3 落点；对端 `F-CHA-03` / `D-CHA-04`。契约已冻结（2026-11-06，按用户拍板口径定稿）。
- `F-CHA-04` / `D-CHA-05`（批 2，2026-11-06）：传输事实写实 MCP（`"mcp"` 帧 / JSON-RPC 2.0 / hello `mcp_tools` / `content[0].text` 回执）；编号 C-x → API-x；新增服务端程序化获取链（API-2）；契约随本组件 B2 批次重新冻结。
