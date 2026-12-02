# design.md — mcp 公共·主纲（设计现状）

> 本文是固件侧 MCP Server 组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（设备侧接口契约 + 协议处理 + 装配顺序 + 偏差记录）、`xiaozhi-esp32-server-api.md`（服务端受理/缓存/回退契约 + 偏差记录）、`data-model.md`（JSON-RPC 信封与响应字段契约 + 常量与内存结构 + 缓存结构）、`quickstart.md`（端到端验证命令）、`integration-test.md`（跨单元集成测试设计）、`checklists.md`（确认区，历史 CHK/DEC 已全部闭环留痕）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-20 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、可测性优先"能 host 就不 QEMU"、QEMU 端口纪律 5590–5599、固件禁用 C++ 异常）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | 设备侧 C++（ESP-IDF，`framework::mcp` 命名空间，固件构建禁用异常 `-fno-exceptions`）；服务端 Python（asyncio，`core/providers/tools/device_mcp`） |
| 目标平台 | 设备 ESP32-S3（QEMU 虚拟板与真机板共用同一框架层代码）+ 服务端进程（Python） |
| 主要依赖 | 设备侧：`espressif/cjson`（结构化 JSON 解析，ESP-IDF v6 已移除内置 json）；`esp_app_format`（`esp_app_get_description`，PRIV_REQUIRES）；框架 `MessageChannel`（`mcp` 类型订阅/回发 + `AddHelloProvider`/`RemoveHelloProvider`，契约归 transport）；FreeRTOS 队列/任务（tools/call worker）。服务端：`MCPClient`（`mcp_client.py` 单一事实源）、`sanitize_tool_name`/inputSchema 归一化（与逐条 add_tool 共用）、`DeviceMcpToolCache`（进程内） |
| 存储 | 设备侧：音量业务工具持久化经框架 storage/NVS，键 `volume`（int32）；MCP 服务本身无 NVS。服务端：工具清单缓存为**进程内内存**（用户拍板不落库、`specs/specs/db-schema/` 不介入） |
| 测试框架 | 设备侧 `test/mcp/` Unity host ctest（秒级，无需 IDF/QEMU，10 用例）+ `idf.py build` + 虚拟板日志；服务端 `tests/test_mcp_hello_tools.py` pytest（替身 conn，对齐 `test_text_message_processor.py` 范式）+ 全量 pytest 回归 |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：tools/call 执行脱离收数任务（worker 队列容量 8、满则丢弃回收）、清单序列化上限 3072B |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，MCP 服务落框架层、不依赖 `main`；② 固件禁用异常：核心逻辑不 throw/try-catch（host 段例外捕获工具回调异常转 `isError`），越界夹紧、缺属性断言；③ 不自建连接、不重复实现传输/信封层（复用 MessageChannel）；④ `mcp` 类型订阅由应用层统一承担并转发，服务不自订阅（避免重复消费）；⑤ 可测性：核心解析/路由/渲染零未门控 ESP 依赖、可 host 纯编译 |
| 规模/范围 | 设备侧 `components/framework/mcp/`（`mcp_server.{h,cc}` + `mcp_tool.{h,cc}`）+ `main/xiaozhi`（激活钩子 + 工具注册 + `OnMcpMessage` 转发）+ `test/mcp/` + `components/framework/CMakeLists.txt`/`idf_component.yml`；服务端 `core/providers/tools/device_mcp/`（`mcp_tool_cache.py` 新增 + `mcp_client.py` adopt_tools）+ `core/handle/helloHandle.py` 受理分支；hello 承载归 transport、入口拍平归 xiaozhi-service，本组件仅声明消费 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_mcp/                    # 需求台账（旧四文件原文 + 各轮 changelog 分节留档 + 完成报告）
│   └── specs/mcp/                               # 本组件五件套（含 artifacts/ 两份报文样例）
├── xiaozhi-esp32-embedded2/                     # 固件工程 · 对应 xiaozhi-esp32-embedded2-api.md
│   ├── components/framework/mcp/                # McpServer 单例 + McpTool/Property/ImageContent（框架层，板级无关）
│   │   ├── include/{mcp_server.h, mcp_tool.h}
│   │   └── {mcp_server.cc, mcp_tool.cc}
│   ├── components/framework/message/            # 装配对端：MessageChannel（mcp 订阅/回发 + HelloProvider）——契约归 transport 组件
│   ├── components/framework/device/codec.h      # 音量业务工具落点：SetVolume/ApplyVolume/kDefaultVolume（框架层）
│   ├── components/board_moe/ · board_qemu/      # 板级音量落点（写寄存器 / 样本缩放）
│   ├── main/xiaozhi/                            # 应用层装配：Connected→Activate、OnMcpMessage 转发、RegisterMcpTools（device.set_volume + NVS）
│   ├── components/framework/{CMakeLists.txt, idf_component.yml}  # mcp 源/包含登记 + REQUIRES cjson + PRIV_REQUIRES esp_app_format
│   └── test/mcp/                                # host 纯逻辑 Unity ctest（10 用例：协议/错误/激活/音量/序列化）
└── xiaozhi-esp32-server/                        # 服务端 · 对应 xiaozhi-esp32-server-api.md
    ├── core/providers/tools/device_mcp/         # mcp_tool_cache.py（DeviceMcpToolCache + normalize_reported_tools）、mcp_client.py（adopt_tools）、mcp_handler.py（单一 MCPClient 导入）
    ├── core/handle/helloHandle.py               # hello 受理三分支（上报/缓存命中/回退 initialize）
    └── tests/test_mcp_hello_tools.py            # 服务端 pytest（替身 conn 驱动 handleHelloMessage）
```

## 3. 宪法/门禁符合性核对

- 分层：MCP 服务全部落 `components/framework/mcp/`，框架零业务工具（业务工具 device.set_volume 落 `main/xiaozhi` 注册、音量落点走 `framework/device/codec.h` + 板级），装配仅调用框架公开入口——符合 embedded2 AGENTS 依赖方向红线（REQ-8 / AC-3 负向扫描）。
- 禁异常：`mcp_tool.h/cc` 不用 throw/try-catch（越界夹紧、`operator[]` assert）；`mcp_server.cc` 的 try/catch 仅在 `#ifndef ESP_PLATFORM` 段捕获工具回调异常转 `isError`——符合固件禁异常红线。
- 可测性（能 host 就不 QEMU）：核心解析/路由/渲染经 `SetSender`/`SetExecutor` 注入口在 host 纯编译（ESP 符号全在 `#ifdef ESP_PLATFORM` 段内），落 `test/mcp` ctest——满足 AGENTS 可测性优先，AC-10 承载（判定口径见 xiaozhi-esp32-embedded2-api 偏差③）。
- 复用第三方（总纲 §6.2）：JSON 解析用 `espressif/cjson`（成熟组件），无自研 JSON 基础设施；base64 用模块内本地实现（替代 mbedtls 以保 host 零依赖，见 xiaozhi-esp32-embedded2-api 偏差④），非通用基础设施自研扩张。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（订阅点/取值口径/AC-10 重述仅对齐现状契约，见 xiaozhi-esp32-embedded2-api 偏差段）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 工具模型（Property/PropertyList/ReturnValue/ImageContent）自研 | MCP 工具描述与参数取值/夹紧/渲染语义与固件禁异常、host 可纯编译约束强绑定，需薄封装 | 候选：直接引完整 MCP SDK——嵌入式无合适 C++ MCP SDK，且会引入异常/网络依赖违背禁异常与 host 门禁；体量收敛在 `mcp_tool.cc` 渲染，非通用基础设施 |
| 本地 base64（ImageContent） | 保 `mcp_tool.cc` 零 ESP/第三方依赖、可 host 纯编译 | 候选 `mbedtls/base64.h`——host 环境不便链接 mbedtls（旧 design §0 记 mbedtls，实现按 T2 改本地，偏差④）；体量 <50 行、无状态，属测试友好取舍 |
| tools/call worker 队列异步执行 | 音频/心跳链路纪律：收数任务不得被长耗时/复位类工具回调阻塞 | 候选同步执行——会阻塞 WS 收数与心跳致掉线（风险表）；host 侧以同步 executor 保证可测，固件侧注入 FreeRTOS worker（同一 `SetExecutor` 抽象） |
| 服务端进程内设备缓存 | 工具清单为连接期静态信息，避免每次连接 initialize+tools/list 双往返 | 候选落库持久化——用户拍板仅进程内内存（重启失效下次连接重取，`specs/specs/db-schema/` 不介入）；通用缓存库无法表达"按 device_id + 每次覆写 + adopt 语义" |

- 可测性现状：设备侧 `test/mcp` host ctest 10 用例覆盖协议/错误/激活/音量/序列化，服务端 `test_mcp_hello_tools.py` 覆盖受理/缓存/回退——两侧均自动判定（REQ-20/AC-18）；运行级（QEMU 联调 hello 携带清单）为条件项，本环境服务端不可达记 SKIPPED（quickstart §6）。

## 5. 变更记录

- 20261020_mcp 自旧 `design.md`（§0~§9.9 + 偏差 D1/D2/D9-A/B/C）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，设备侧接口与协议处理归 `xiaozhi-esp32-embedded2-api.md`，服务端受理/缓存归 `xiaozhi-esp32-server-api.md`，JSON-RPC 信封/字段/常量/缓存结构归 `data-model.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：订阅点位移/激活装配现状（偏差①=D1）、serverInfo 取值现状（偏差②=D2）、AC-10「零 ESP」判定口径重述（偏差③）、base64 本地实现替代 mbedtls（偏差④=D T2 已记）、服务端既有重复 MCPClient 死类清除（偏差⑤=D9-A）。REQ-1~20 全部在码核实落地，无未落地保留项（不同于 ota F-5 门控）。
