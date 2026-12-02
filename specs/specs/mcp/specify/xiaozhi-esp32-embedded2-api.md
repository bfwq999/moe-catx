# 接口设计：xiaozhi-esp32-embedded2 子工程 · mcp 组件（现状）

> **测试追溯指针**：本文件标注的 `TP-n` / `UT-n` 编号映射见 `integration-test.md` 末尾「旧 TP/UT → 新落点映射」表。

- 契约来源：本文件即 embedded2 侧 `framework::mcp::McpServer` / `McpTool` 接口契约的定义处（服务端契约看 `xiaozhi-esp32-server-api.md`；字段口径看 `data-model.md`）。
- 落点：`xiaozhi-esp32-embedded2/components/framework/mcp/`（`include/mcp_server.h` + `mcp_server.cc` + `include/mcp_tool.h` + `mcp_tool.cc`）；应用层装配落点 `main/xiaozhi/`（激活钩子 + `OnMcpMessage` 转发 + `RegisterMcpTools`）。
- 分层：对外契约见 §1；跨接口流程见 §2；内部模块边界见 §3（非对外契约，不触发跨子工程评审）；偏差与对齐记录见 §4。

## 1. 对外契约接口（`framework::mcp::McpServer` 单例 / `McpTool` 模型）

### `McpServer::GetInstance()` —— 进程内唯一单例  [覆盖 AC-1, AC-2]  [稳定性：契约不变]
- 入参：无；出参：`McpServer&`
- 失败语义：拷贝/赋值删除，禁多实例
- 处理逻辑： Meyers 单例；工具表 `tools_`、可服务标志 `active_`、回发/执行注入口随实例存活
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-1/8，2026-10-17 落地）

### `McpServer::AddTool(McpTool*)` / `AddTool(name, desc, props, callback)` / `AddUserOnlyTool(...)` —— 工具注册  [覆盖 AC-2, AC-12, AC-13]  [稳定性：契约不变]
- 入参：工具名 / 描述 / `PropertyList` 参数集 / 回调（`McpTool::Callback`）；`AddUserOnlyTool` 等价后置 `user_only=true`
- 出参：无
- 失败语义：同名重复注册**不覆盖、释放新对象**去重（对齐重复 Activate 不重复注册的风险约束）；`AddTool(McpTool*)` 接管所有权
- 兼容策略：应用层/板级启动期累积调用、可重复调用；签名跨轮不变
- 处理逻辑：追加至 `tools_`；仅用户可见工具参与清单裁剪（list/序列化默认排除）
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-2，2026-10-17）；同名词去重行为 2026-10-20 迁移核实按现码记（旧 design 未展开去重实现细节）

### `McpServer::Activate()` / `Deactivate()` / `active()` —— 可服务态进出  [覆盖 AC-8, AC-13, AC-14]  [稳定性：契约不变]
- 入参：无；出参：无（`active()` 返回 bool）
- 失败语义：未激活态 `OnMessage` 直接忽略、不产任何回发
- 兼容策略：由**应用层**在传输进入 `kConnected` 时调 `Activate()`、断开/出错调 `Deactivate()`（连接建立即进入可服务态，不等 hello）
- 处理逻辑：置 `active_`；ESP 段 `Activate` 内装配回发出口 + 启 worker + 填 serverInfo + `AddHelloProvider`（挂清单产出），`Deactivate` 内 `RemoveHelloProvider(token)` 卸载
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-10，2026-10-17；REQ-12 provider 挂卸 2026-10-18，顺序保证见 §2.2）

### `McpServer::SetSender(fn)` / `SetExecutor(fn)` / `SetServerInfo(name, version)` —— 装配注入钩子  [覆盖 AC-3, AC-7, AC-10]  [稳定性：契约不变]
- 入参：回发出口 `fn(payload)`、执行策略 `fn(std::function<void()>)`、服务信息
- 出参：无
- 失败语义：默认回发为空操作、默认执行为同步（`f()`）；固件 ESP 段重设为通道回发 + worker 队列，host 段注入捕获器 + 同步执行
- 兼容策略：`SetExecutor` 为 host 可测性入口（**注意**：旧 design §6 记作 `SetSyncExecution(bool)`，现码为 `SetExecutor(std::function<...>)`，见 §4 偏差③附注）
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-3/8 + 可测性设计 §6）

### `McpServer::OnMessage(jsonrpc_payload)` —— 内层 JSON-RPC 入口  [覆盖 AC-4, AC-5, AC-6, AC-7, AC-20]  [稳定性：契约不变]
- 入参：内层 JSON-RPC 文本（外层信封已由通道解出）
- 出参：无（响应经注入的回发出口产出）
- 失败语义：未激活忽略；非法 JSON / 非 2.0 / 缺 method / 缺 id ⇒ 静默忽略不响应；`notifications/*` ⇒ 不响应；未知方法 ⇒ ReplyError
- 处理逻辑：解析 → 路由 initialize/tools/list/tools/call（详见 §2.1）
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-4/5/6/7/9，2026-10-17；缺省/通知忽略健壮面对应补录 AC-20，见 §4）

### `McpServer::SerializeToolsJson() const` —— 清单序列化（供 hello 扩展字段）  [覆盖 AC-13, AC-14]  [稳定性：契约不变]
- 入参：无；出参：JSON 数组文本；未注册或字节数 > `kHelloToolsMaxJsonBytes`(3072) ⇒ **空串**
- 失败语义：超限/空 ⇒ 空串即缺席（REQ-14），由服务端回退 tools/list
- 处理逻辑：与 `GetToolsList` 共用 `tool->to_json()` 元素渲染（同源 REQ-13），仅差异包裹与上限；默认排除 user_only
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-12/13/14，2026-10-18）

### 工具模型 `McpTool` / `Property` / `PropertyList` / `ImageContent`（`mcp_tool.h`）  [覆盖 AC-2, AC-6, AC-12, AC-13]  [稳定性：契约不变]
- `McpTool::to_json()`：产出 tools/list 条目（name/description/inputSchema，user_only 附 audience 注解）
- `McpTool::Call(props)`：调回调、把 `ReturnValue`（bool/int/string/cJSON/ImageContent*）渲染为 content 结果
- `Property`：整数携 `minimum`/`maximum`/`default`；越界（默认值与 set_value）**夹紧到边界不抛异常**；`PropertyList::GetRequired()` 返回无默认值参数名
- `ImageContent`：mimeType + 数据 **本地 base64**（非 mbedtls，见 §4 偏差④）
- 变更记录：
  - `20261020_mcp` 迁移登记（REQ-2，2026-10-17；`std::function<ReturnValue(const PropertyList&)>` 现码即 `McpTool::Callback` 别名）

## 2. 跨接口/全局流程

### 2.1 协议处理循环（`OnMessage` → `ParseMessage`）  [覆盖 AC-4, AC-5, AC-6, AC-7, AC-12, AC-20]
```
OnMessage：!active_ → return；cJSON_Parse 失败 → return（AC-20 健壮）
ParseMessage：
  jsonrpc != "2.0" / 缺 method / 缺 id → 静默忽略（AC-20）
  method 前缀 "notifications/" → 忽略不响应（AC-20）
  params 存在但非 object → 忽略
  initialize → {protocolVersion:"2024-11-05", capabilities:{tools:{}}, serverInfo:{name,version}}（AC-4）
  tools/list → 读 params.withUserTools(bool) → GetToolsList(id, list_user_only)（AC-5/AC-13 裁剪）
  tools/call：
     params 非 object → ReplyError("Missing params")
     name 非串 → ReplyError("Missing name")
     arguments 存在非 object → ReplyError("Invalid arguments")
     DoToolCall：查名未注册 → ReplyError("Unknown tool: <name>")
        逐参数按类型取值；无默认值且未取到合法值 → ReplyError("Missing valid argument: <name>")（AC-20）
        executor_ 内调 tool->Call（host try/catch 转 isError=true；固件不抛）→ ReplyResult（AC-6/AC-7）
  其他 method → ReplyError("Method not implemented: <m>")（AC-7）
```
- **请求归属**：`ReplyResult/ReplyError` 恒回带入参 `id`（REQ-9/AC-5）。

### 2.2 激活 → 清单上报时序（现状）  [覆盖 AC-8, AC-13, AC-14]
- 应用层 `Init` → `RegisterMcpTools()` 注册工具（含 device.set_volume）→ 传输 `kConnected` → `McpServer::Activate()`（置 active_ + 装配回发/worker/serverInfo + `AddHelloProvider(→{"mcp_tools":[...]} 或空串)`）。
- **顺序契约**：通道层在 `Activate`（注册完成）之后组握手，故组包时清单必已就绪；空/超限 ⇒ provider 产出空串（缺席容错）。断开 → `Deactivate()` → `RemoveHelloProvider(token)`，重连再挂。
- 对应 transport `AddHelloProvider`/`RemoveHelloProvider`（多源载荷注入，其 REQ-17~22）；本组件仅注册/卸载 provider 并产出清单载荷。

### 2.3 音量业务工具落点（REQ-11 / AC-12）
- `RegisterMcpTools` 注册 `device.set_volume`（`volume:int 0-100,默认60`）→ 回调（运行于 worker）`codec_->SetVolume(v)`（框架层夹紧存 `volume_` + 调板级 `ApplyVolume()`）→ `Storage::nvs().SetInt<int32_t>("volume", codec_->volume())` → 返回夹紧后实际音量；codec 未就绪返回错误文本。
- `EnsureCodec()` 首次取到 codec 时从 NVS `GetInt<int32_t>("volume")`（缺省 60）恢复一次，`volume_restored_` 守卫。
- 板级落点：`board_moe`（`esp_codec_dev_set_out_vol` 写 ES8311 寄存器）、`board_qemu`（换算 `out_volume_scale_` 缩放写入样本）。

## 3. 内部模块边界说明（非对外契约）

- `mcp_server.cc` 匿名命名空间（ESP 段）：`McpWorkerTask`/`EspExecutor`/自由函数 `SetupEspTransport(McpServer&)`——成员与自由函数同名，须命名空间限定调用（编译期细节，变更不触发跨子工程评审）。
- `mcp_tool.cc` 匿名命名空间 `Base64EncodeImpl`（本地 base64）——非对外契约。
- 可测性：`mcp_tool.cc` 零 ESP 依赖（仅 cJSON/标准库/stdexcept）；`mcp_server.cc` ESP 符号（esp_log/esp_app_desc/message_channel/freertos）全部置于 `#ifdef ESP_PLATFORM` 段内 → host 段（`#ifndef ESP_PLATFORM`）可纯编译（见 §4 偏差③）。

## 4. 偏差与对齐记录

- **偏差①（2026-10-17，订阅点位移 = 原 D1）**：原设计「McpServer 构造时自订阅 MessageChannel mcp」；实现改为**应用层 `XiaozhiApp` 统一订阅 `mcp` 业务类型并转发 `McpServer::OnMessage`**（应用层已为 llm/emote/tts/stt/mcp 各类型建订阅），服务侧仅装配回发出口 + 启 worker + 填 serverInfo。REQ-3「作为订阅者接收」语义由「订阅+转发」实现，可观测结果不变；AC-3 的「Send("mcp")」正向命中仍成立、「Subscribe("mcp")」不在服务文件（负向解耦扫描据 D1 保持）。
- **偏差②（2026-10-17，serverInfo.name = 原 D2）**：原设计引用板级宏 `BOARD_NAME`，但框架组件不依赖 board 不可用；实现 `serverInfo.name` 固定 `"xiaozhi"`，`version` 取 `esp_app_get_description()->version`（ESP 段填充）。AC-4 判据 `name` 非空仍满足。
- **偏差③（2026-10-20，迁移对齐 · host 可编译判定 = AC-10 重述）**：旧 `spec.md` AC-10 写作「`mcp_server.cc`/`mcp_tool.cc` 零 ESP 依赖，`grep esp_log 返回空`」。现码 `mcp_server.cc` 在 `#ifdef ESP_PLATFORM` 段内含 `#include "esp_log.h"`（且实际未调用任何 `ESP_LOGx`），字面 grep 不再返回空。据实现对齐：AC-10 判据重述为「**ESP 相关符号全部位于编译期门控段内、门控段外无 ESP 依赖、host 可纯编译且 ctest 退出码 0**」，不改行为、不改 AC 号。附注：旧 design §6 记执行策略注入为 `SetSyncExecution(bool)`，现码为 `SetExecutor(std::function<void(std::function<void()>)>)`（同步/worker 皆经此抽象，语义等价）。
- **偏差④（2026-10-18/迁移，base64 本地实现）**：旧 `design.md §0` 记图像内容沿用 `mbedtls/base64.h`；实现（原 tasks T2）改用 `mcp_tool.cc` 内本地 base64（`Base64EncodeImpl`）以保 host 零依赖。REQ-2 图像返回能力不变，落地方式对齐现状。
- **偏差⑤（2026-10-20，迁移对齐 · 错误文案与样例陈旧，观察项）**：现码未注册工具回发 `error.message="Unknown tool: <name>"`、缺参 `"Missing valid argument: <name>"`；`artifacts/mcp-protocol-example.json` 样例分别写作 `"Tool not found: …"`、serverInfo.name 示例 `"waveshare-amoled-175c"`。样例为契约示意、非判据；AC-7/AC-20 断言 `error.message` 存在与 `isError`，不受文案影响。artifact 陈旧点留作观察（如需对齐样例措辞另轮处理，不动 AC）。
- **补录（2026-10-20）**：入参/信封健壮性——非 2.0/缺 method/缺 id 静默忽略、`notifications/*` 不响应、tools/call 缺必填实参/arguments 非法标准报错——已在 `mcp_server.cc` `ParseMessage`/`DoToolCall` 落地但旧 AC-7 未承载本组，本次入 F-4/AC-20（host 穷尽用例列 quickstart §1 可测性候选）。
