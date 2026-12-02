# 数据模型：mcp 组件（现状）

> 本组件**无数据库表**。服务端工具缓存为**进程内内存**（不落库、`specs/specs/db-schema/` 不介入，用户 2026-10-18 拍板）。设备侧仅音量业务工具经 framework storage/NVS 落一标量键。本文承载：内层 JSON-RPC 信封与响应字段契约、工具 inputSchema 结构、hello `mcp_tools` 载荷契约、常量与内存态结构、服务端缓存结构。

## 1. 内层 JSON-RPC 信封（经消息通道封装外层）

外层由消息通道封装为 `{session_id, type:"mcp", payload:<内层>}`；本表只定义**内层 JSON-RPC 2.0** 字段口径。样例见 `../artifacts/mcp-protocol-example.json`。

| 方向 | 字段 | 类型 | 语义 | 消费/来源 |
| --- | --- | --- | --- | --- |
| 请求 | `jsonrpc` | string | 须为 `"2.0"`，否则忽略不响应（AC-20） | 服务解析 |
| 请求 | `id` | number | 请求标识；响应严格回带同值（REQ-9/AC-5） | 服务透传 |
| 请求 | `method` | string | `initialize` / `tools/list` / `tools/call`；`notifications/*` 不响应；其余 ReplyError（AC-7/AC-20） | 服务路由 |
| 请求 | `params` | object | 存在但非对象 ⇒ 忽略；tools/call 携 `name`/`arguments` | 服务路由 |
| 响应 | `result` | object | 成功响应体（见下 §2） | ReplyResult |
| 响应 | `error.message` | string | 协议级错误（未知方法/未注册工具/缺参/缺 name/arguments 非法） | ReplyError |

## 2. 响应结果字段契约（`result` 对象）

| 方法 | 字段路径 | 类型 | 缺省/裁剪语义 | 来源 |
| --- | --- | --- | --- | --- |
| initialize | `protocolVersion` | string | 固定 `"2024-11-05"` | AC-4 |
| initialize | `capabilities.tools` | object | 恒为空对象 `{}`（声明支持 tools） | AC-4 |
| initialize | `serverInfo.name` | string | 框架层不依赖板级，现码固定 `"xiaozhi"`（偏差②=D2） | AC-4 |
| initialize | `serverInfo.version` | string | 取运行固件真实版本描述（`esp_app_get_description()->version`，门控段填充） | AC-4/AC-12 |
| tools/list | `tools[]` | array | 每条含 `name`/`description`/`inputSchema`；默认排除 user_only，携 `params.withUserTools=true` 时含入 | AC-5/AC-13 |
| tools/call | `content[]` | array | 文本项 `{type:"text",text}`；图像项 `{type:"image",image:<ImageContent.to_json()>}`；bool/int/cJSON 结果转文本表达 | AC-6/AC-12 |
| tools/call | `isError` | bool | 正常 `false`；工具回调抛异常（host 段捕获）转 `true` + 错误文本（AC-7） | AC-7 |

### inputSchema 结构（工具模型产出，`McpTool::to_json()`）
- `{type:"object", properties:{<name>:{type,...}}, required:[<无默认值参数名>]}`
- `properties` 单项：`type`∈boolean/integer/string；integer 可带 `minimum`/`maximum`/`default`；非整数类型静默忽略范围；越界默认值/入参**夹紧**到边界（不抛异常）。
- user_only 工具附 `annotations.audience:["user"]`（参与 list/序列化裁剪）。

**变更记录**
- 20261020_mcp 迁移登记（原 design §1.2/§3）；`serverInfo.name` 现固定 `"xiaozhi"`（偏差②）；`content` 图像项包裹口径按现码记；新增信封健壮项（非 2.0/缺字段忽略）对应 AC-20。

## 3. hello `mcp_tools` 载荷契约（设备侧产出 → 服务端受理）

- 序列化入口 `McpServer::SerializeToolsJson()`：产出**无外层包裹的 JSON 数组文本**；元素与 tools/list 响应元素**同构同源**（共用 `tool->to_json()`，REQ-13/AC-13）。
- 裁剪：默认不含 user_only（与 tools/list 默认口径一致）。
- 缺席信号：未注册任何工具、或序列化字节数 > `kHelloToolsMaxJsonBytes`（3072）⇒ **返回空串**（provider 不带 `mcp_tools`，REQ-14/AC-14）。
- 协商信号 = **字段存在性**：存在且为非空数组 ⇒ 服务端采用；缺失/空数组/非数组 ⇒ 服务端回退（详见 `xiaozhi-esp32-server-api.md`）。样例见 `../artifacts/hello-mcp-tools-example.json`。
- hello 报文由谁发/何时发/如何装订其它字段归 `specs/specs/transport/`（多源载荷注入 `AddHelloProvider`）；服务端入口拍平（`{**msg_json, **payload}`）归 `specs/specs/xiaozhi-service/`（REQ-48），本表只声明清单载荷口径。

**变更记录**
- 20261020_mcp 迁移登记（原 design §9.3/§9.4）。

## 4. 常量与内存态结构

| 名称 | 值/类型 | 含义 | 口径 |
| --- | --- | --- | --- |
| `kHelloToolsMaxJsonBytes` | 3072（size_t） | 清单序列化上限，超限返回空串（缺席容错） | `mcp_server.h` 常量 |
| `active_` | bool | 是否进入可服务态；未激活时 `OnMessage` 直接忽略 | Activate/Deactivate 维护 |
| `tools_` | `vector<McpTool*>` | 进程内注册工具表；`AddTool` 去重（同名不覆盖、释放新对象） | 注册期（应用 Init 单线程）写入、worker 只读 |
| `hello_provider_token_` | int | hello provider 挂载令牌（仅 ESP 段使用，host 恒 0） | Activate 挂 / Deactivate 卸 |
| worker 队列容量 | 8（`xQueueCreate`） | tools/call 异步执行队列；满则丢弃并回收（背压不泄漏） | 任务栈 8192、优先级 5 |
| `ReturnValue` | `variant<bool,int,std::string,cJSON*,ImageContent*>` | 工具回调返回值 | 渲染为 content |
| NVS 键 `volume` | int32 | 音量业务工具持久化（默认 60，恢复一次由 `volume_restored_` 守卫） | 归 `main/xiaozhi`，键语义真源在 xiaozhi-esp32-embedded2-api |

**变更记录**
- 20261020_mcp 迁移登记（原 design §9 + 现码 `mcp_server.cc` 常量/队列/去重核实）。

## 5. 服务端进程内缓存结构（不落库）

`DeviceMcpToolCache`（`mcp_tool_cache.py`，进程内单例、锁保护 dict）：

| 字段 | 类型 | 语义 |
| --- | --- | --- |
| key | `conn.device_id or conn.session_id` | 设备标识（缺失回落会话标识，对齐声纹 client_id 惯例；AC-16③） |
| value | `{tools, tools_raw, name_mapping, updated_at}` | `tools_raw` 供二次 adopt 复用避免重解析偏差；`normalize_reported_tools` 规范化结果 |

- 覆写语义：每次上报命中即 `update` 覆盖为最近一次（REQ-16/AC-15②）。
- 生命周期：进程重启即清空、下次连接重新取得（用户拍板不落库）。
- 纯函数 `normalize_reported_tools(tools_data)`：sanitize 名称映射 + inputSchema 归一化（缺 `properties`/`required` 补默认），与 `MCPClient.add_tool` 逐条口径一致（REQ-13/AC-18③双路径比对）。

**变更记录**
- 20261020_mcp 迁移登记（原 design §9.5）。

## 6. 迁移与回滚

- N/A：本组件无数据库结构迁移。设备侧音量键 `volume` 为既有 NVS 标量，改动随固件重编译生效、回滚即回退代码；服务端缓存为进程内内存，回滚即回退代码并在下次连接按回退路径重新索取，无残留状态需迁移。
