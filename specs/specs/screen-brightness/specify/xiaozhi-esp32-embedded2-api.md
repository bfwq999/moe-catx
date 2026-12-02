# xiaozhi-esp32-embedded2-api.md — screen-brightness 设备端接口契约

> 本份是本子工程接口契约唯一定义处；数据取值见 `data-model.md`，需求判定见 `spec.md`。服务端与移动端本批零改动，不另出 api/ui 份。
>
> **基线符合性：通过（20261106_split-device-settings）**——按 I-5 只核工程特有条款：依赖方向 `main → board → framework`、框架零业务语义、声明入 `include/` 与裸名引用、统一存储门面先 Init 后取用且失败降级（`docs/storage.md`）、验收以自动化断言为第一事实源。本契约零新增消息类型、零新增请求-响应机制、零数据库表，逐条不违；冻结后复检一次。

## C-0 契约边界

- **对外**：两个 **MCP 工具**（写入 / 读取）——即既有 MCP over WebSocket 通道上的能力工具，供小智直调与服务端代调共用。注册走既有 MCP Server（`components/framework/mcp/`，`AddTool`）；工具清单随 hello 扩展字段 `mcp_tools` 一次性上报；调用收发走 WS 上既有 `"mcp"` 消息类型（JSON-RPC `tools/call`，方法名即工具名）。本批不新增任何消息类型、不新增服务端 HTTP 端点、不新增数据库字段。
- **复用边界**：MCP 工具注册/分发（既有 `mcp_server`）、`mcp` 消息上下行（既有 `MessageChannel::Send("mcp", …)`）、hello `mcp_tools` 上报（既有 `SerializeToolsJson`）、服务端 MCP 代调（既有 `call_mcp_tool` 请求-响应与超时）、统一存储门面全部**引用既有实现**，本份只登记本组件的工具名、参数、回执与失败语义，不复制其机制、不新增错误码体系。
- **不变量**：数值唯一存设备端；只写 `brightness` 专属键（DM-CHA-1，2026-11-08：原名 `screen_brightness` 超 NVS 15 字符键长上限，真实 NVS 写入必败，IT-9 真实三端联调暴露后改名并 `static_assert` 防回归）；服务端零留存；两个入口共用同一份回执契约。

## C-1 对外契约

### 1. `device.set_brightness` 写入屏幕亮度（本需求新增）

- **用途**：把屏幕亮度写入设备端唯一状态并持久化；两个入口共用。本工具是 **MCP 工具**：经既有 MCP Server 注册、随 hello `mcp_tools` 上报、由小智直调或服务端经 WS `"mcp"` 帧（JSON-RPC `tools/call`）调用。工具名与参数/回执的取值面见 `data-model.md` TBL-1。
- **入参**：`brightness`，整数 0–100（已冻结口径）；缺省不设默认值，缺参按非法输入拒绝。
- **出参**：写入成功时返回**写入后的实际亮度值**（已冻结口径）；失败时返回明确失败语义，不携带推测值。
- **错误·失败语义**：越界（负数 / >100）/ 非数值 / 缺参 ⇒ 拒绝，旧值不变、不写存储；存储写失败 ⇒ 拒绝，旧值不变且可观察一次失败；板级 `SetBrightness` 失败（如 CO5300 IO 错误）⇒ **不算失败**，仅日志、数值仍生效、不阻断链路；QEMU 虚拟板为帧缓冲像素增益仿真（非真实硬件变化），生效方式由 `BrightnessIsReal()` 判别（AC-5/5a~5c）。
- **兼容策略**：与既有睡眠域亮度配置完全隔离，互不读写；不改既有 MCP 工具名与既有消息类型；工具清单经既有 hello 扩展字段 `mcp_tools` 上报，不新开注册通道。
- **处理逻辑**：① 校验入参 → ② 经统一存储门面写 `brightness`（DM-CHA-1 键名）→ ③ 更新设备侧状态 → ④ 经 `DisplayDevice::SetBrightness` 真调硬件背光：Waveshare 映射 0–100→0x51(0–255)、MOE 经 LEDC PWM 驱动 GPIO2、QEMU 按帧缓冲像素增益仿真（`BrightnessIsReal()` 区分真实/仿真）；失败仅日志且不阻断数值链路（AC-5/5a~5c）→ ⑤ 回执实际值。
- **覆盖 AC**：AC-1 / AC-3 / AC-4 / AC-5 / AC-6。
- **变更记录**：
  - 20261106_split-device-settings 新增写入工具契约（结构化增量见 `design.md` `D-CHA-02`）。

### 2. `device.get_brightness` 读取屏幕亮度（本需求新增）

- **用途**：**通过 WebSocket 获取设备亮度的接口**——返回设备端当前真值，供小智直调与服务端代调（批 2 聚合查询）读取。本工具是 **MCP 工具**：经既有 MCP Server 注册、随 hello `mcp_tools` 上报；调用链＝调用方经 WS 既有 `"mcp"` 消息类型下发 JSON-RPC `tools/call`（方法名 `device.get_brightness`、无参）→ 固件执行本契约处理逻辑 → 以 `tools/call` result 回执真值，经既有 result 上行逐跳返回调用方。
- **入参**：无。
- **出参**：设备端当前亮度值；键缺失或从未写入时返回明确默认值 100，不以 0 冒充真值。
- **错误·失败语义**：存储读失败 ⇒ 返回明确失败语义、不返回推测值；未初始化 ⇒ 先按启动恢复流程读键再返回；板级硬件状态与数值不一致 ⇒ 以设备侧数值为真值，不反向改写（AC-5）。
- **兼容策略**：只读，不改变任何既有状态；不依赖服务端缓存、不触发上报帧。
- **处理逻辑**：① 判定是否已恢复 → ② 未恢复则经统一存储门面读键（缺失回落默认）→ ③ 更新设备侧状态 → ④ 回执真值。
- **覆盖 AC**：AC-2 / AC-3 / AC-5 / AC-6。
- **变更记录**：
  - 20261106_split-device-settings 新增读取工具契约（结构化增量见 `design.md` `D-CHA-02`）。

## C-2 编排

- 写入链：小智直调 / 服务端代调 → WS `"mcp"` 帧下行 `tools/call device.set_brightness` → MCP 工具分发 → 存储 + 状态 → 回执实际值（`tools/call` result 上行逐跳返回）。
- 读取链（通过 WebSocket 获取设备亮度）：小智直调 / 服务端代调 → WS `"mcp"` 帧下行 `tools/call device.get_brightness`（无参）→ 状态（未恢复先读键）→ 回执真值（result 上行逐跳返回）。
- 启动恢复链：统一存储门面 Init → 开机读 `brightness`（DM-CHA-1 键名）→ 设备侧状态（缺失取默认）→ 后续读取直接返回真值。 [← 20261106_split-device-settings]
- 两个入口不产生第二套状态副本；服务端代调的回执逐跳返回调用方，服务端不缓存。

## C-3 内部模块（落点登记，非契约）

| 落点 | 职责 | 归属 |
| --- | --- | --- |
| MCP 工具注册处（既有应用装配点 `xiaozhi_app.cc`） | 经既有 MCP Server `AddTool` 注册上述两个 MCP 工具、捕获设备侧状态对象 | 本组件新增登记 |
| 设备侧亮度状态（新增，应用侧） | 持有当前值、启动恢复、写入/读取单点 | 本组件 |
| 统一存储门面（既有） | `brightness`（DM-CHA-1 键名）读写 | 只引用、零修改 |
| 板级背光（既有 `DisplayDevice::SetBacklight`；新增 `SetBrightness(int)`/`BrightnessIsReal()`） | Waveshare 0x51 / MOE LEDC PWM / QEMU 像素增益仿真 | AC-5/5a~5c |

**变更记录**
- 20261106_split-device-settings 首轮建份：C-0 边界、C-1 两工具、C-2 三链、C-3 落点；对端 `F-CHA-01` / `D-CHA-02`。契约已冻结（2026-11-06，按用户拍板口径定稿）。
- 2026-11-07：按用户纠偏补正机制表述（对端 `F-CHA-02` / `D-CHA-03`）——C-0 / C-1 明确两工具即 **MCP 工具**（注册走既有 MCP Server、清单随 hello `mcp_tools` 上报、调用走 WS 既有 `"mcp"` 消息类型 JSON-RPC `tools/call`），`device.get_brightness` 定位为「通过 WebSocket 获取设备亮度」的接口并补帧级调用链；C-2 三链同步帧级表述。工具名、入参、出参、失败语义、覆盖 AC 全部零改动；服务端本批零改动不变。
- 2026-11-08：AC-5 升级（对端 `F-CHA-03` / `D-CHA-04`）——C-1 步骤④由「跳过」改为经 `DisplayDevice::SetBrightness` 真实分发（Waveshare 0x51 / MOE LEDC PWM / QEMU 像素增益仿真）、错误语义标注仿真、C-3 落点补 `SetBrightness`/`BrightnessIsReal`；工具名/入参/出参零改动。
- 2026-11-09：持久化键改名落契约（对端 `DM-CHA-1`，同日随分支合入）——C-1 步骤②、C-2 启动恢复链、C-3 门面落点的键名由 `screen_brightness` 改为 `brightness`（缘由与防回归口径见 `data-model.md` TBL-1.F-1 / DM-CHA-1）；工具名（`device.set_brightness` / `device.get_brightness`）、入参、出参、失败语义、覆盖 AC 零改动。
