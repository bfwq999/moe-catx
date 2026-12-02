# MCP 服务（固件侧 MCP Server）需求台账（合并总工单 20261020_mcp）

> 本工单聚合 mcp 组件（`specs/specs/mcp/`）2026-10-17 ~ 2026-10-20 共 3 个同源原始需求轮 + 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/mcp/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_mcp_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/mcp/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/mcp/requirements.md`/`spec.md`/`design.md`/`tasks.md` + `.loop-state.json` + `artifacts/`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / 跨功能基线归属。REQ-12~20 的 hello 承载与入口拍平跨 spec 边界（归 `specs/specs/transport/` REQ-17~22 与 `specs/specs/xiaozhi-service/` REQ-48），本台账只留档本组件视角的清单载荷与服务端受理需求。

## 20261017_mcp 固件侧 MCP Server（REQ-1~10）

- 需求 ID：`20261017_mcp`
- 创建时间：2026-10-17
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：从老固件工程 `xiaozhi-esp32-embedded/main/mcp_server.*` 参考实现提炼、在重构工程 embedded2 抽取为框架层独立模块（依据用户澄清：固件=Server、仅 Tools）
- 组件现状入口：`specs/specs/mcp/spec/spec.md`（F-1 / F-2 / F-3 / F-4）

#### 背景 / 目标（原文留档）

小智固件需把设备本地能力（切换打断模式、重启、设置开关、上报状态等）以 MCP（Model Context Protocol）标准协议形式暴露给云端 LLM，使 LLM 能像调用普通工具一样调用设备能力。参考实现为老固件 `xiaozhi-esp32-embedded/main/mcp_server.*`（`McpServer` 单例 + `AddTool` 注册 + `ParseMessage` 解析 + `ReplyResult/ReplyError` 响应）。本次在重构工程 embedded2（遵循 `main → board → framework`）中单独抽取一个 MCP 服务模块：以固件侧 MCP Server 角色运行，提供工具注册与调用监听能力，对接既有传输通道/transport（`framework::message::MessageChannel` 的 `mcp` 类型消息），不重复实现传输层或信封层。

#### 范围（原文留档）

- 在范围内：固件侧 MCP Server 能力（JSON-RPC 2.0，符合 MCP 2024-11-05 会话形态）；工具注册接口（名称/描述/输入参数描述/处理函数）；对接既有传输通道（监听 mcp 类型、解析内层 JSON-RPC、响应经同通道回发）；初始化协商、清单查询、调用分发与结果回传；标准 JSON-RPC 错误响应与健壮性；框架层实现、应用层装配（不依赖 main）。
- 不在范围内（非目标）：MCP Client 角色；Resources/Prompts 原语；独立传输/信封实现（复用消息通道）；服务端主动 notifications（如 notifications/alarm-changed、时钟下载进度上报——属未来增量本期不做）；鉴权（沿用 transport 既有链路）；具体业务工具实现（AEC 模式、重启、按键说话等由应用/板级按需注册，例外：音量工具 REQ-11 作为机制范本纳入）。

#### 原始需求（原文留档）

- **REQ-1（角色定位）**：系统须能作为 MCP Server 运行于固件侧，向云端暴露本地工具能力；云端经传输通道发起调用，双方以 JSON-RPC 2.0 报文交互。
- **REQ-2（工具注册）**：系统须提供工具注册接口，允许应用层/板级组件登记本地工具，每条含名称、自然语言描述、输入参数描述（参数名/类型/是否必填/默认值/取值范围）、处理函数；处理函数返回结构化结果（文本/布尔/整数/结构化数据/图像）。
- **REQ-3（监听与对接 transport）**：系统须对接既有传输通道：作为 mcp 类型消息订阅者接收云端报文、解析内层 JSON-RPC；响应经同一通道回发。系统不自行建立连接、不重复实现传输层或信封层，仅消费/生产 mcp 类型消息。
- **REQ-4（初始化协商）**：系统须响应 initialize 请求，返回协议版本、server 能力（声明支持 tools）与服务端信息（名称/版本）。
- **REQ-5（工具清单）**：系统须响应 tools/list，返回当前已注册工具清单，每条含名称、描述与输入参数 schema。
- **REQ-6（工具调用与分发）**：系统须响应 tools/call，按工具名路由到已注册处理函数，将结果以 MCP content 数组回传。
- **REQ-7（错误与健壮性）**：系统须对未实现方法、未注册工具、处理函数抛异常等情形返回标准 JSON-RPC 错误响应；单次调用失败不得导致通道其它消息处理中断或崩溃，也不得在通道任务内长时间阻塞。
- **REQ-8（分层与装配）**：系统须将 MCP 服务机制置于框架层（板级无关），仅依赖框架消息通道、不直接依赖 main/应用层；工具注册入口由应用层在启动时装配调用，遵循 `main → framework` 依赖方向。
- **REQ-9（请求归属）**：系统须正确维护 JSON-RPC 请求标识（id），使多次工具调用的响应正确归属各自请求，互不串扰。
- **REQ-10（激活时机）**：系统须使 MCP 服务在传输通道进入 Connected 状态时即完成本地工具注册并进入可服务状态（开始监听 mcp 消息、可响应 initialize/tools/list），不等待 hello 握手往返；可用性不得依赖 hello 协商结果或 hello 中的能力声明。

#### 追加轮 changelog（原文留档）

- 2026-10-17：初版，依据用户澄清（固件=Server、仅 Tools）从老 embedded `mcp_server.*` 提炼 REQ-1~9，落盘 `specs/mcp/`。
- 2026-10-17：补充 REQ-10（激活时机）——用户明确须在 WebSocket 连接建立时即注册并进入可服务态，不等 hello 声明。
- 2026-10-17：实现轮（VERIFY）——`idf.py build` 退出码 0（V1）；host `test/mcp` ctest 7/7 PASS（V2，AC-1~8/10）；V3 `test/boot` SKIPPED(environment-flaky)、V4 AC-11 运行 SKIPPED(server-unreachable)。偏差 D1（订阅由应用层统一转发）、D2（serverInfo.name 固定 xiaozhi）。

## 20261017_mcp-volume 音量调节业务工具（REQ-11）

- 需求 ID：`20261017_mcp-volume`
- 创建时间：2026-10-17
- 状态：done（结构/构建/host；AC-12 运行级 SKIPPED）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/mcp/spec/spec.md`（F-5）

#### 原始需求（原文留档）

- **REQ-11（音量调节业务工具）**：系统须提供一个固件侧 MCP 工具 `device.set_volume`，使云端 LLM（经 `device_mcp`）可调「调节声音」；工具参数 `volume` 为 integer、取值范围 0-100、默认 60、越界自动夹紧；调用后把设备扬声器音量设置到该值，并将结果持久化到 NVS（键 `volume`），重启后由应用层从 NVS 恢复（默认 60）。工具返回设置后的实际音量值（夹紧后）。音量落点经 `CodecDevice::SetVolume` → 板级 `ApplyVolume()`（真实硬件写寄存器 / QEMU 转写入样本缩放）；codec 未就绪时返回错误文本。

#### 追加轮 changelog（原文留档）

- 2026-10-17：同源增量——追加 REQ-11（device.set_volume 含 NVS 持久化），回原 spec 追加（status 置回 implementing）。
- 2026-10-17：实现完成并验证——`idf.py build` 退出码 0；host 单测 `test_set_volume_tool` 8/8 PASS（含 150→夹紧 100、30→30）；QEMU 端到端（V8）因本环境 QEMU/服务端条件记 SKIPPED(server-unreachable/environment-flaky)；status 置回 review。

## 20261018_mcp-hello-tools 工具清单随握手上报 + 服务端按设备缓存（REQ-12~20）

- 需求 ID：`20261018_mcp-hello-tools`
- 创建时间：2026-10-18
- 状态：done（结构/host/pytest/构建；运行级 V13 SKIPPED）
- 涉及子工程：xiaozhi-esp32-embedded2、xiaozhi-esp32-server
- 组件现状入口：`specs/specs/mcp/spec/spec.md`（F-6 设备侧 / F-7 服务端 / 跨功能基线 REQ-19~20）

#### 触发意图（原文留档）

当前工具清单走「先 initialize、再 tools/list」两次往返，服务端每次连接都要反向向设备索取一次；而这套清单是连接期就确定的静态信息，没必要按次索取。用户裁定（2026-10-18）：工具清单随连接握手报文（hello）同步上报，服务端按设备标识缓存、跨连接复用，不再逐次索取。承接：hello 的触发时机与承载层变更属 transport REQ-17~22（其「多源载荷注入」能力），本 spec 只约束工具清单这一载荷本身的语义与服务端侧行为。

#### 原始需求（原文留档）

- **REQ-12（随握手上报工具清单）**：设备须能在建立连接的协商报文中同步携带当前已注册工具清单（每条含工具名、自然语言描述、输入参数 schema），使对端在一次握手内即取得，无需再单发工具清单请求。
- **REQ-13（清单语义与既有一致）**：随握手上报的清单内容须与既有 tools/list 响应同源同义（同一工具集合、同一裁剪口径），不得出现两份口径不一致的清单。
- **REQ-14（缺席容错，不拖累握手）**：工具清单不可得（尚未注册完成、长度受限等）时设备仍须正常完成握手，不得阻塞/错发/降级连接；此时仍须能通过既有 tools/list 提供清单（REQ-5 继续成立）。
- **REQ-15（服务端按设备缓存复用）**：服务端须以设备标识为键缓存该次上报的清单并跨连接复用，使同一设备的后续连接无需重新索取即获得工具可用性。
- **REQ-16（收到即覆写更新）**：服务端每收到一次上报即以其内容覆盖更新该设备缓存，以最近一次为准，不得长期沿用过期清单。
- **REQ-17（未上报则回退既有索取）**：对未携带工具清单的连接（未升级设备、或本次缺席），服务端须回退到既有请求-响应索取方式获取清单，行为与改动前一致，不得因此失去工具能力。
- **REQ-18（就绪提前，往返不再阻塞可用）**：工具清单一经受理（上报命中或缓存命中）即可供后续调用使用，工具的可用性不得依赖额外的索取往返。
- **REQ-19（两侧成对演进）**：清单载荷的两侧实现须成对演进，任一侧未升级时另一侧不得失效——设备未上报则服务端回退索取，服务端未受理则设备仍响应 tools/list（对齐 transport REQ-16/REQ-21）。
- **REQ-20（两端可测）**：设备侧「清单序列化 + 缺席容错」与服务端侧「受理/缓存/覆写/回退」逻辑须各自可被自动化判定（设备侧纳入既有宿主机门禁，服务端侧纳入既有 pytest 门禁），禁止以人工看日志作为验收手段。

#### 范围补充（本增量，原文留档）

- 在范围内：工具清单随握手上报的语义、清单与 tools/list 同源性、缺席容错、服务端按设备缓存与覆写更新、未上报时的回退、两侧成对演进与自动判定。
- 不在范围内（非目标，防蔓延）：hello 报文由谁发/何时发/如何装订其它载荷（归 transport REQ-17~22）；缓存的跨进程持久化/落库（用户裁定：仅进程内内存缓存，服务重启即失效并由下次连接重新取得）；MCP 其它原语；工具调用链路本身语义变化（tools/call 保持既有约定）；服务端既有工具调度策略与唤醒词/问候逻辑。

#### 追加轮 changelog（原文留档）

- 2026-10-18：同源追加 REQ-12~20。跨 spec 边界切分：hello 触发/多源载荷注入归 transport REQ-17~22，本 spec 只管清单载荷语义与服务端受理；用户拍板排除缓存落库（`specs/db-schema` 不介入）；`subprojects` 追加 xiaozhi-esp32-server；status review→implementing。
- 2026-10-18（VERIFY 实现轮）：设备侧 host `test/mcp` 1/1 ctest（10 用例，含 AC-13 同源、AC-14 超限/空缺席容错）全绿；服务端 pytest 新增 `tests/test_mcp_hello_tools.py` 11/11 PASS（AC-15 缓存与覆写 / AC-16 跨连接复用与回退 / AC-18③ 纯函数双路径一致）、全量 141 passed 不回归；`idf.py build` 退出 0；回归 test/message、test/xiaozhi（2/2）、test/digital_human（13/13）全绿；L2 启动链路 10/12（2 项渲染 FAIL 为既有数字人遗留、与本轮零交集）；运行 V13 SKIPPED(server-unreachable)。偏差 D9-A/B/C 回写（含 mcp_handler.py 重复 MCPClient 死类清除）。status implementing→**done**。下轮目标：① 服务端可达时补 QEMU 联调（V13）；② 设备侧工具热变更（运行期 AddTool）场景若出现，按 REQ-16 口径追加上报时机增量。

## 20261020_mcp 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_mcp`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=done，REQ-1~20 全部落地，运行级/L2 条件项 SKIPPED）
- 涉及子工程：specs（规格资产）+ 核实 embedded2 / server 现码，不动固件/服务端代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「按新spec规范，将ota、mcp、transport、websocket2重写」——经裁定：范围=迁移+重新对齐实现；台账=新建 `20261020_<组件>`；旧目录=迁移后删除并更新索引（删除与索引由主会话收口，本子任务仅新建 `specs/specs/mcp/` 与 `specs/changes/20261020_mcp/`）。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账 + artifacts 两份样例复制；REQ-1~20 按能力域重切为 F-1~F-7 + 跨功能基线；AC-1~19 原号保留，新增 AC-20。
- 对齐修正（口径变更点，不改行为/号）：① AC-10「零 ESP」判定按现码重述为「ESP 符号全在门控段、host 可纯编译」（偏差③）；② 订阅点位移（应用层统一转发，原 D1→偏差①）与 serverInfo.name 固定 xiaozhi（原 D2→偏差②）按现码续记；③ base64 本地实现（偏差④）、服务端重复 MCPClient 死类清除（原 D9-A→偏差⑤）既有偏差归位；④ artifact 样例陈旧点（serverInfo 示例、未注册工具文案示例）列观察项。
- 补录：入参/信封健壮性（非 2.0/缺字段/通知忽略、缺必填实参报错）已在 `mcp_server.cc` 落地但旧 AC-7 未承载本组 → 新 AC-20 + TP-12。
- REQ 落地性：REQ-1~20 **全部在码**，无「保留标注未落地」项（与 ota F-5 门控不同）；仅运行级/L2 为条件项 SKIPPED。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `components/framework/mcp/mcp_server.{h,cc}`、`mcp_tool.{h,cc}` 现码为设备侧行为事实源（信封校验/通知忽略/缺参报错/worker executor/去重/SerializeToolsJson 3072/AddHelloProvider 挂卸逐项 grep 核实）。
- U-2：以 `main/xiaozhi/xiaozhi_app.cc`（OnMcpMessage 订阅转发 line 206/300、Connected→Activate line 147、RegisterMcpTools + NVS SetInt<int32_t>("volume") + volume_restored_）与 `xiaozhi_protocol.cc`（kConnected→Activate / 断开→Deactivate line 142~162）为装配事实源。
- U-3：以 `components/framework/CMakeLists.txt`（mcp SRCS/INCLUDE/cjson REQUIRES/esp_app_format PRIV_REQUIRES）、`idf_component.yml`（espressif/cjson）为构建登记事实源。
- U-4：以服务端 `core/providers/tools/device_mcp/mcp_tool_cache.py`（DeviceMcpToolCache + normalize_reported_tools）、`mcp_client.py`（adopt_tools）、`mcp_handler.py`（单一 MCPClient 导入）、`core/handle/helloHandle.py`（三分支 line 60~99）与 `tests/test_mcp_hello_tools.py` 为受理/缓存/回退事实源。
- U-5：以 `test/mcp/test_mcp.cc`（10 RUN_TEST 用例）为 host 门禁覆盖度事实源；AC-10 esp_log 命中仅在 `#ifdef ESP_PLATFORM` 段（该段外无 ESP 依赖）为 host 可编译重述依据。
- U-6：跨 spec 边界——transport 多源载荷注入（`AddHelloProvider`/`RemoveHelloProvider` 在 `framework/message`）、xiaozhi-service 入口拍平 REQ-48 为既有前提；本组件不重复定义被引用契约。

#### 完成报告

见同目录 `20261020_mcp_report.md`。

## 验收标准原文留档（AC-1~19，旧 `spec.md` 逐条命令原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/mcp/plan/quickstart.md`；本节保留旧文原始命令作追溯。旧命令相对工程根 `xiaozhi-esp32-embedded2/` 执行；host 门禁统一为 `cmake -S test/mcp -B /tmp/mcp_host && cmake --build /tmp/mcp_host -j"$(nproc)" && ctest --test-dir /tmp/mcp_host --output-on-failure`；服务端门禁 `cd xiaozhi-esp32-server && python -m pytest -q`。

- **AC-1（REQ-1/8）**：`grep -nE "class McpServer|GetInstance" components/framework/mcp/include/mcp_server.h` 命中；framework `FRAMEWORK_SRCS` 含 mcp/mcp_tool.cc、mcp/mcp_server.cc、`FRAMEWORK_INCLUDE_DIRS` 含 mcp/include；`idf_component.yml` 含 espressif/cjson；`idf.py build` 0。
- **AC-2（REQ-2）**：`grep -nE "void AddTool|AddUserOnlyTool" mcp_server.h` 命中；host 注册 1 工具后 tools/list 含该工具名。
- **AC-3（REQ-3）**：`grep -nE "Subscribe\(\"mcp\"|Send\(\"mcp\"" mcp_server.cc` 命中（现码 Send 命中、Subscribe 因 D1 不在服务文件）；`grep -rnE "esp_websocket_client_connect|CreateClient|Application::GetInstance\(\)\.Send" components/framework/mcp` 返回空；build 0。
- **AC-4（REQ-4）**：host 喂 initialize，断言响应 `protocolVersion=="2024-11-05"`、`capabilities.tools` 非空、`serverInfo.name` 非空。
- **AC-5（REQ-5/9）**：host 注册 ≥2 工具后喂 tools/list（id=N），断言 tools name 集合==注册集合、响应 `id==N`（多次不串扰）。
- **AC-6（REQ-6）**：host 注册 `self.ping`（回显 arguments.text），喂 tools/call（id=M,name=self.ping,arguments={text:"hi"}），断言 `id==M`、`content[0].text=="hi"`、`isError==false`。
- **AC-7（REQ-7）**：host 覆盖三类——未知方法 error.message 且非零 id；未注册工具 tools/call error.message（"Tool not found"类，现码文案 "Unknown tool"）；callback 抛异常 isError==true 且进程不崩溃。
- **AC-8（REQ-10）**：`grep -nE "void Activate|void Deactivate|bool active" mcp_server.h` 命中；host Deactivate 态喂 mcp 不触发 sender、Activate 才转发；`grep -nE "kConnected.*Activate|Activate\(\)" main/xiaozhi` 命中。
- **AC-9（基线）**：build 0；`test/boot/run_boot_test.sh` 12 项断言；既有 `test/xiaozhi` host ctest 不回归。**SKIPPED（本环境 QEMU 劣化）**。
- **AC-10（REQ-3/8）**：`test/mcp/` 存在且 host 门禁退出码 0；`mcp_server.cc`/`mcp_tool.cc` 零 ESP 依赖（旧文 `grep -nE "esp_log|board.h|application.h|#include \"../main"` 返回空，仅允许 cJSON/mbedtls/base64/标准库）。**20261020_mcp 重述**：现码 esp_log 在 `#ifdef` 段内，判据改为「门控段外无 ESP 依赖、host 可纯编译」（偏差③）。
- **AC-11（REQ-1/3/6，运行）**：QEMU 启动（5590-5599）日志见 MCP 通道装配→连接即激活（无 hello）→tools/list 返回。**SKIPPED(server-unreachable)**。
- **AC-12（REQ-11）**：`grep "device.set_volume" main/xiaozhi/xiaozhi_app.cc` 命中；`grep "void SetVolume|void ApplyVolume" framework/device/codec.h` 命中；`grep "SetVolume|ApplyVolume" board_moe/moe_codec.cc board_qemu/qemu_codec.cc` 命中；`grep "SetInt<int>..volume|GetInt<int>..volume" xiaozhi_app.cc` 命中（现码为 `SetInt<int32_t>("volume")`，quickstart 判据按现码）；host `test_set_volume_tool`：inputSchema 含 minimum=0/maximum=100、call(150)→100、call(30)→30、isError==false。
- **AC-13（REQ-12/13）**：host 注册 ≥2（含 1 user_only）：① `SerializeToolsJson()` 解析数组 name 集合 == tools/list(false) name 集合；② user_only 不在序列化中、在 tools/list(true) 中；③ 每元素含 name/description/inputSchema，inputSchema 含 type/properties/required。
- **AC-14（REQ-14）**：host ① 未注册返回空串；② 超 `kHelloToolsMaxJsonBytes`(3072) 返回空串；③ 两种情况 hello 仍可发出（通道侧缺席字段，引用 transport AC-24②）、tools/list 仍返回（回退不破）。
- **AC-15（REQ-15/16）**：pytest（替身 conn 驱动 handleHelloMessage）① dev-A hello 带 mcp_tools=[t1,t2] ⇒ 缓存含之 + `conn.mcp_client.is_ready()` True + 工具数 2；② 同设备再带 [t1,t3] ⇒ 缓存 {t1,t3}（t2 覆写）；③ dev-B 不带 ⇒ 缓存未命中 ⇒ `send_mcp_initialize_message` 被调用、未 ready。
- **AC-16（REQ-17/18）**：pytest ① dev-A 首连上报后断开、二次不带 ⇒ 命中缓存 ⇒ ready 且工具来自缓存、未发 initialize；② 全新 dev-C 不带 ⇒ 发 initialize、后续同改动前；③ device-id 缺失缓存 key 回落 session_id。
- **AC-17（REQ-19）**：① 设备未升级服务端回退（AC-16②）；② 服务端未升级设备 tools/list 仍正确（AC-13①）；③ `artifacts/hello-mcp-tools-example.json` 与 tools/list 响应元素字段集合一致。
- **AC-18（REQ-20）**：① `test/mcp/` 覆盖 AC-13/AC-14；② `tests/test_mcp_hello_tools.py` 覆盖 AC-15/AC-16；③ 纯函数 `normalize_reported_tools` 单测：sanitize 名称映射、inputSchema 归一化与 `MCPClient.add_tool` 口径一致。
- **AC-19（基线）**：build 0；既有 test/mcp、test/message、test/xiaozhi(2/2)、test/digital_human(13/13) 不回归；`test/boot/run_boot_test.sh` 零 abort/零复位循环/单轮启动 PASS（provider 挂 Activate/Deactivate 不触碰启动链路）；服务端既有 pytest 全量不回归；对话冒烟（工具可被 LLM 调用）服务端可达时验证否则 SKIPPED。**L2 10/12（2 项数字人渲染既有遗留）**。

> 新增（20261020_mcp）：**AC-20**（绑 F-4，迁移对齐补录）入参与信封健壮性——非 2.0/缺 method/缺 id 静默忽略、`notifications/*` 不响应、tools/call 缺必填实参/arguments 非法标准报错（现码 `ParseMessage`/`DoToolCall` 已落地，旧 AC-7 未承载本组）；判据见 quickstart §1/§3 + TP-12。
