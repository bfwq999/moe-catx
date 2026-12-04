# design.md — ota 公共·主纲（设计现状）

## SPEC 增量日志（需求↔设计回流）

（暂无增量；历史回流轨迹见「变更记录」与 changes 台账。）

## 0. 技术方案总览与设计思想

（待主控归纳）

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `design.md` 重排；章节编号沿袭原文，§0 为新增总览位。）

**宪法符合性：通过**（以子工程 `xiaozhi-esp32-embedded2/AGENTS.md` 为基准核对；`.speckit/constitution.md` 尚未生成，生成后需复检）

> 分文件导航：接口契约 → `xiaozhi-esp32-embedded2-api.md`（设备侧 `app::OtaService` 对外契约 + 请求/响应契约 + 装配顺序 + 偏差记录）；配置项/响应字段/常量/内存态 → `data-model.md`；端到端验证命令 → `quickstart.md`；确认区 → `checklists.md`（历史闭环留痕）。只引 spec 的 F/AC 编号，不重写需求。

## 1. 设计思想（总纲）

OTA 组件解决一件事：**设备网络就绪后从服务端拉取 WebSocket 连接地址 + 语音静默超时 + 绑定状态，并装配起连**。

- **能力边界**：本组件只做"取址 → 解析 → 装配起连"。生命期门控（配网态不联网 / 退出运行态拆连，F-5 / AC-8~11）设计已定但**未落地**，依赖 websocket2 `Stop()` 与 wifi-provisioning 自愈；本组件预留 `armed_`/`Exit()` 钩子、现不启用。
- **核心取舍**：
  - 解析：弃手写字符串提取，用 `espressif/cjson` 整段解析 + 类型校验，避免"解析失败被伪装成无地址"（偏差②）。
  - 请求形态：对齐服务端约定取 **POST + 头（Device-Id/Client-Id/Device-Version）+ body `{}`**，非 GET；URL query 仅历史约定保留（偏差⑤）。
  - 配置注入：走 `Start(net, cfg)` 由框架传入；`CONFIG_OTA_URL` 为板级无关项目级 Kconfig，主工程/框架不读 NVS（websocket2 契约）。
  - 退避重试：做指数退避（基数 1s / 封顶 30s），但**不做门控**，停止条件退化为"网络接口不可用"（偏差③）。
- **模块分工**：`app::OtaService`（落 `main/ota/`）对外暴露订阅/取址/超时读写接口；内部三函数 `ParseOtaResponse`/`FetchOtaConfig`/`OtaTask` 为非对外契约；起连交棒给 framework 的 `MessageChannel` + `WebSocketService`（契约归 websocket2/transport）；服务端 OTA 端点真源在 xiaozhi-service 组件，本组件只声明消费。
- **关键不变式（契约级）**：
  1. 空 url ⇒ 不建连、仅告警（"无地址不建连"）。
  2. `MessageChannel::Start` 必须先于 `WebSocketService::Start`（早注册防丢首批连接事件/数据）。
  3. `ClaimOtaTask()` CAS 防重入，任一时刻至多一个取址任务；`OtaTask` 退出前必 `ReleaseOtaTask()`。
  4. 网络接口不可用 ⇒ 在途重试立即退出（REQ-12 停止条件）。
- **落点总览**：接口契约 `xiaozhi-esp32-embedded2-api.md`、数据/字段/常量 `data-model.md`、验证 `quickstart.md`、决策留痕 `checklists.md`。
- **运行主流程（触发链路）**：`XiaozhiApp::Init()` 在网络就绪前调用 `OtaService::Start(app)` 订阅网络事件 → 板级网络就绪后 framework 事件总线广播 `kNetworkUp` → `OtaService::OnEvent` 现取 `::NetworkInterface*`、`ClaimOtaTask()` CAS 抢占、`xTaskCreate(OtaTask)` → `OtaTask` 指数退避循环取址（网络不可用即在途退出）→ 取得非空 url 后交棒 `MessageChannel::Start(WebsocketTransport)` → `WebSocketService::Start(net, cfg)` 起连；空 url 不建连仅告警。完整调用链见 `xiaozhi-esp32-embedded2-api.md` §2。

## 2. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），应用侧 `app` 命名空间 |
| 目标平台 | ESP32-S3（QEMU 虚拟板与真机板共用同一应用层，板级无关） |
| 主要依赖 | `espressif/cjson`（JSON 解析）；`esp_app_format`（`esp_app_desc.h`，PRIV_REQUIRES）；framework `WebSocketService`/`MessageChannel`/`EventBus`；`::NetworkInterface`（板级无关）；FreeRTOS 任务/定时器 |
| 存储 | 本组件无 NVS 写入；绑定缓存经 `Binding` 落 framework storage，本组件只调用 |
| 测试框架 | 结构断言（grep 静态扫描）+ `idf.py build` + 虚拟板日志；无独立 host 单测（解析逻辑依赖 ESP 类型，见 §4 复杂度表） |
| 性能目标 | 无独立量化目标；约束：HTTP 超时 10s、退避 1s 基数/30s 封顶、任务栈 16KB、优先级 `tskIDLE_PRIORITY+5` |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，业务不下沉框架；② 主工程不承载板级参数；③ 配置注入走 `Start(net, cfg)`，框架不读 NVS；④ HTTP/TLS 阻塞不得在事件回调内执行 |
| 规模/范围 | 设备侧 `main/ota/`（`ota_service.{h,cc}`）+ `main/Kconfig.projbuild` + 构建登记；服务端 OTA 端点属 xiaozhi-service 组件契约，本组件仅声明消费 |

## 3. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/specs/ota/                          # 本组件五件套
├── xiaozhi-esp32-embedded2/                  # 固件工程（唯一部署子工程）· 对应 xiaozhi-esp32-embedded2-api.md
│   ├── main/ota/                             # OtaService 实现（ota_service.cc）+ include/ota_service.h
│   ├── main/Kconfig.projbuild                # 项目级 CONFIG_OTA_URL（板级无关）
│   ├── main/CMakeLists.txt                   # 源登记 + REQUIRES cjson + PRIV_REQUIRES esp_app_format
│   ├── main/idf_component.yml                # espressif/cjson 依赖声明
│   └── components/framework/                 # 装配对端：ws / message（契约归 websocket2/transport 组件）
└── xiaozhi-esp32-server/                     # 服务端 OTA 端点实现方（真源在 xiaozhi-service 组件 plan）
```

## 4. 宪法/门禁符合性核对

- 分层：全部改动落 `main/ota/` 与 `main/` 配置面，框架零业务语义（装配仅调框架公开入口）——符合依赖方向红线。
- 配置：`CONFIG_OTA_URL` 为板级无关项目级配置（联动 framework AC-12 修订 / spec AC-7）。
- 复用第三方：`espressif/cjson` 成熟组件，无自研解析基础设施（偏差②弃手写提取）。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（请求形态修正仅对齐现状契约，见 embedded2-api 偏差⑤）。

## 5. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 取址重试循环自研 | 重试逻辑与 FreeRTOS 任务/板级接口取用耦合、体量小（循环 + 退避 + 防重入） | esp 生态无现成"HTTP 取配置退避重试"组件；通用重试库无法表达"每轮现取网络接口、链接断开即停"的停止条件。属业务装配逻辑，收敛在 `OtaTask` 循环（常量同构 WS 重连，真源见 data-model） |

- 可测性现状：`ParseOtaResponse` 依赖 cJSON 与 ESP 类型、未抽 host 纯逻辑单元（AGENTS"能 host 就不 QEMU"偏差项）。后续抽 `ota_wire` 纯逻辑落 host ctest 须回本 plan 更新，复用 xiaozhi-service `test/xiaozhi` 范式（列 tasks 未闭环候选，非本轮范围）。

## 6. 20261202_device-info-align 第二轮增量：F-7 服务端触发的固件升级（设计增量）

> batchId `20261202_device-info-align-03`（2026-12-03 用户裁定真做「立即升级」，切分方案 A：固件升级能力域归本组件）。

- **方案**：`OtaService` 增命令触发入口（订阅 `ota_trigger`，防重入与既有取址同源）+ 新建固件升级模块（`main/ota/`，声明头 `main/ota/include/`）：消费 F-1 取址响应中现状未消费的固件 URL，选型 **ESP-IDF 官方 `esp_https_ota` 组件**执行下载/校验/写分区/重启（DEC-1：官方组件内建分块下载、校验与回滚配合，裸写 `esp_ota_*` 无收益、自研排除——基础设施优先复用第三方）；进度/终态经 `ota_progress`/`ota_result` 帧上报（载荷构造单点纯函数，仿 `device_report_policy` 惯例）。
- **红线复用**：下载/写分区走既有共享下载 worker（20KB 片内栈，AGENTS 下载任务红线）；失败/no_update 不重启、保持当前固件运行与在线；命令帧协议与字段契约见 `embedded2-api.md` §5。
- **Project Structure 增量**：`main/ota/include/ota_upgrade.h` + `main/ota/ota_upgrade.cc`（升级本体）+ `main/ota/include/ota_report_policy.h/.cc`（上行帧载荷纯函数）+ `OtaService` 触发入口接线；框架层零改动。
- **门禁符合性**：分层（全部落 `main/ota/`）、复用第三方（esp_https_ota）、构建红线（共享 worker）均符合既有 §4 核对口径，无新增违反。

## 7. 变更记录

- 20261020_ota 自旧 `design.md` 拆分迁入：技术上下文/结构/门禁/自研举证归本文件；接口与请求响应契约归 `xiaozhi-esp32-embedded2-api.md`（20261028_specs-rewrite 起更名，原 `embedded2-api.md`）；Kconfig/字段/常量归 `data-model.md`；验证命令归 `quickstart.md`；并按当前实现对齐（请求形态 POST+头、补录语音静默超时与绑定事实解析、生命周期门控如实标未落地）。设计口径变更点逐条见 `xiaozhi-esp32-embedded2-api.md` 偏差段。
- 20261021 按 plan 新规范补「设计思想（总纲）」块，明确两层结构（总纲 + 详细设计），去铺垫废话。
- `20261202_device-info-align/D-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新增 §6 设计增量（F-7 命令触发入口 + esp_https_ota 升级本体 + 进度终态上报帧 + 共享 worker 红线复用）；原 §6 变更记录顺延为 §7。
