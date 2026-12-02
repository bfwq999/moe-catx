# plan.md — websocket2 公共·主纲（设计现状）

> 本文是 WebSocket 传输层组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（设备侧接口契约 + 连接/事件契约 + 失败路径处置 + 偏差记录）、`data-model.md`（配置结构 + 事件契约 + 常量与内存态——本组件无数据库表与持久化键）、`quickstart.md`（端到端验证命令）、`checklist.md`（决策确认区，临时，当前无未闭环 DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-20 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、可测性设计优先"能 host 就不 QEMU"、QEMU 端口纪律 5590–5599、受管组件不可就地编辑）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），框架侧 `framework` 命名空间 |
| 目标平台 | ESP32-S3；QEMU 虚拟板与真机板（waveshare）共用同一框架能力，差异只在板级是否暴露底层网络接口 |
| 主要依赖 | `78/esp-ml307`（提供 `WebSocket` / `NetworkInterface` / `EspNetwork` / `Tcp`；本工程已 vendor 化，见 §2 与偏差⑤）；框架 `EventBus` / `kNetworkEventBase`；FreeRTOS 任务 + 软定时器 + `esp_event`；POSIX socket（lwIP） |
| 存储 | **本组件零持久化访问**（契约级不变量）：连接参数一律由调用方经启动入口注入，框架不读 NVS/文件（spec F-2 / AC-7） |
| 测试框架 | 结构断言（grep 静态扫描）+ `idf.py build`（qemu / waveshare 两板）+ 虚拟板日志；本组件无独立 host 单测目录（连接逻辑与 FreeRTOS/esp-ml307 类型强耦合——可测性现状记入 §4 说明项） |
| 性能目标 | 无独立量化目标（SC=N/A）；行为约束：保活间隔默认 30000ms、重连退避 1000ms 基数 / 30000ms 封顶、握手为阻塞式（10s 级）故必须出调用方上下文、常驻连接任务栈 16384B、接收任务栈 8192B、任务优先级 `tskIDLE_PRIORITY+5`、下行诊断日志单帧截断 512B |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，业务语义不下沉框架（spec F-5 边界）；② 框架不读持久化配置（spec F-2）；③ 阻塞式网络动作不得在事件回调 / 定时器守护任务 / 调用方线程内执行（spec AC-22）；④ **受管组件 `managed_components/` 一律不就地修改**，改动走工程内 vendor 副本 + 依赖覆盖路径（spec 工程约束 / AC-21）；⑤ 模块声明头入 `include/`、实现留模块根（spec 工程约束） |
| 规模/范围 | 设备侧框架模块 `components/framework/ws/`（1 实现文件 + 3 对外声明头）+ 板级接入点 2 处（`board_qemu` / `board_waveshare_amoled_175c`）+ 框架设备扩展点 1 处 + vendor 化的 `78__esp-ml307` 传输栈（其底层 `Tcp`/`WebSocket` 失败路径为第七轮改动落点）。**逻辑传输抽象与消息通道**归 `specs/specs/transport/`；**会话协商与 C 轴投递**归 `specs/specs/xiaozhi-service/`；**连接参数取得与传输装配**归 `specs/specs/ota/` |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_websocket2/              # 需求台账（第一~第七轮原文按轮分节留档 + 完成报告）
│   └── specs/websocket2/                         # 本组件五件套
├── xiaozhi-esp32-embedded2/                      # 固件工程（唯一部署子工程）· 对应 embedded2-api.md
│   ├── components/framework/ws/                  # ★本组件：WebSocketService 实现 + include/{ws_service,ws_config,ws_events}.h
│   ├── components/framework/device/network.h     # 板级扩展点（取底层网络接口，默认不可用）[F-1]
│   ├── components/framework/transport/           # 逻辑传输适配器（对端消费者，契约归 transport 组件）
│   ├── components/board_qemu/                    # QEMU 板接入点 + 传输栈依赖覆盖路径声明 [AC-1/AC-21]
│   ├── components/board_waveshare_amoled_175c/   # WiFi 板同构接入点 [AC-18]
│   ├── components/78__esp-ml307/                 # vendor 化的传输栈工程内副本（第七轮改动落点：esp_tcp / web_socket）
│   ├── main/ota/                                 # 唯一启动调用点与装配点（契约归 ota 组件）
│   └── main/xiaozhi/                             # C 轴翻译点（契约归 xiaozhi-service 组件）
└── xiaozhi-esp32-server/                         # 服务端（WebSocket 会话端点实现方；契约真源在 xiaozhi-service 组件 plan，本组件仅声明消费）
```

## 3. 宪法/门禁符合性核对

- 分层：能力全部落 `components/framework/ws/`（框架层）与板组件（板层），应用层只消费框架公开入口；框架内无应用域事件符号、无业务语义符号（AC-6/AC-11 扫描实证）——符合 embedded2 AGENTS 依赖方向红线。
- 存储：框架零持久化访问（AC-7 扫描实证），配置来源完全由调用方决定。
- 复用第三方（总纲 §6.2）：WebSocket/TCP 栈复用 `78/esp-ml307`（与既有工程同源同版本线），**未自研**传输栈；本工程仅在其上加 vendor 副本以承载失败路径资源释放的必要修复（见 §4 举证）。
- 受管组件纪律：vendor 副本 + `override_path`，`managed_components/` 未就地改动（AC-21 结构断言项）。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（三处口径修正仅对齐现状契约与真实路径，见 embedded2-api 偏差②③⑤）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 上游传输栈组件 vendor 化（第七轮 REQ-21） | 上游 `78/esp-ml307`（实测 3.7.3）建连失败路径存在资源泄漏：握手超时后接收任务永久阻塞在 `recv()`，每次泄漏一个接收任务 + 一个 lwIP socket，累积后 socket 耗尽致设备**分钟级完全不可连**（实测 2026-10-17，约 4.5 分钟零握手记录） | 候选①等上游修复——被否：验收时限不可控且已影响在用联调；候选②就地改 `managed_components/`——被否：`idf.py reconfigure`/换机会覆盖，且违反受管组件不可编辑约束；候选③在本服务侧兜底（超时后强制重建对象）——被否：泄漏在底层对象内部，上层无法回收其 fd 与任务。故取 vendor 副本 + 覆盖路径（组件名与 `REQUIRES esp-ml307` 口径不变，目录名须与受管组件同名，否则 CMake 短名别名失配）。**升级上游前须确认该缺陷是否已修，否则需重放本地补丁** |
| 常驻连接任务模型（自研，非组件提供） | 握手为阻塞式且较重：若在定时器守护任务（栈小）内执行曾致栈溢出；若在事件回调内执行则阻塞框架事件循环 | esp-ml307 只暴露同步 `Connect()`，不含"串行连接队列"能力；引入通用队列/线程池组件对一个连接生命周期而言过重。自研面收敛为"单任务 + 通知投递"（`ConnectTaskLoop` 等通知 → 执行 `Connect`），口径见 embedded2-api §2.1 |

- 可测性现状：连接/保活/重连与 FreeRTOS、`std::mutex`、esp-ml307 类型强耦合，无 host 可编译的纯逻辑单元（AGENTS"能 host 就不 QEMU"的偏差项）——迁移时如实记录；vendor 副本内的 `esp_tcp`/`web_socket` 亦为 ESP 目标码。后续如抽"退避计算 / 请求头组装"纯逻辑落 host ctest，须回本 plan 更新并可复用 xiaozhi-service `test/xiaozhi` 范式（列 tasks 未闭环候选，非本轮范围）。

## 5. 变更记录

- 20261020_websocket2 自旧 `specs/websocket2/design.md`（§1~§12，含第一~第五轮各节与两轮偏差记录）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，接口与连接/事件契约归 `embedded2-api.md`，配置结构/事件常量/内存态归 `data-model.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：① vendor 目录名按现码修正（旧 spec/部分 tasks 记作 `esp_ml307`，实际为 `78__esp-ml307`，偏差⑤）；② C 轴翻译判据收敛为"无投递语句"（旧判据"文件内关键词扫描为空"已被注释文本误命中，偏差②）；③ 首轮日志文案与"框架直投应用域事件"口径标注废止（偏差③）；④ 启动调用点历史路径修正（偏差④）；⑤ 显式停止与使能门控（第五轮 REQ-19 / AC-19）**如实标注未落地**——该条仅存于旧 `requirements.md` 与 `spec.md`，旧 `design.md`（§1~§12）与 `tasks.md` **均无任何记载**（无设计小节、无任务号、无验证记录），迁移时把目标设计口径补入 `embedded2-api.md` §2.3 与 spec F-4（偏差⑥）；⑥ 补录已落码未在册的三项现状能力（连接执行上下文与任务创建失败留痕、握手请求头契约、诊断日志节流 → AC-22/23/24）。设计口径变更点逐条见 `embedded2-api.md` 偏差段。

- 20261028_specs-rewrite 结构重写（续跑补正）：本文件自 \plan/plan.md\ **原文迁入**为 design.md 并完成路径改写；上一轮重写版改组为需求追溯式结构、丢失了「技术上下文 / Project Structure / 复杂度举证 / vendor 化决策」等原文小节，本版按内容零变更约束恢复原文（上轮重写版看 git 历史）。
