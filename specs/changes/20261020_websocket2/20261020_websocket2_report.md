# WebSocket 传输层迁移（embedded2）完成报告（合并总工单 20261020_websocket2）

> 本文件聚合 8 个需求/增轮 + 1 个迁移对齐轮的完成报告（需求与验收原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/websocket2/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。
> 本组件的历史轮 PASS/BLOCKED/SKIPPED **全部照旧文件留档转录**，迁移轮未执行任何构建、烧写或运行动作。

## 202609_websocket2

#### [specify→implement] 2026-09 首轮（VERIFY：构建 PASS；运行验证未执行）

- **实现**：复用 `78/esp-ml307` 作传输栈；框架 `NetworkDevice` 加 `GetNetworkInterface()` 扩展点（默认 `nullptr`），`board_qemu` 的 `QemuNetworkDevice` 持有 `EspNetwork` 并覆写上抛；应用侧新建 `main/services/websocket_client.{h,cc}` 封装建连/强制关闭/保活/重连；订阅 `kNetworkEventBase`（up→建连并启用自动重连、down→强制断开并禁用）；连接成功/断开投 `kCloudUp`/`kCloudDown` 驱动 C 轴；`app::App` 持 `ws_client_` 并在 `Init()` 取接口后 `Start`；main REQUIRES `esp-ml307`。
- **验证**：`idf.py build` 退出码 0；AC-1/2/5/6/7/8 结构面绿。AC-6 边界（本组件不含业务语义，扫描 `BinaryProtocol`/`emote`/`hello` 为空）自该轮确立并沿用。
- **未验证**：T7 运行验证（QEMU 联网自动建连/断网自动断开日志）**当时即未执行**——无独立确认弹窗、无现成服务端，构建 PASS 与"启动期不崩溃"的静态判断不代替运行判据。该缺口沿第六/七轮一路带到迁移时点，AC-3/AC-4/AC-8 运行段留空。
- **偏差**：① 心跳采 WebSocket **Ping 控制帧**（传输层）而非老工程的 xiaoZhi JSON `ping/pong`（属聊天协议层、本次不迁，REQ-6）；② 连接参数不再走 NVS 命名空间 `websocket`，改调用方注入（框架板级无关、解耦存储）。首轮日志文案（`WS client connecting` / `CloudUp posted`）后被废止（偏差③）。

## 202609_websocket2-framework

#### [implement] 2026-09 第二轮（VERIFY：构建 PASS，AC-9~13 结构面 PASS）

- **实现**：能力上提 `components/framework/ws/`——`ws_config.h`（`WebSocketConfig{url, token, version, keepalive_interval_ms, reconnect_base_delay_ms, reconnect_max_delay_ms}`）、`ws_events.h`（`kWebSocketEventBase` + 四态枚举 + `WebSocketStatusEvent{code}` POD 载荷）、`ws_service.h/.cc`（`framework::WebSocketService` 单例，继承 `framework::Subscriber`）。延迟初始化：`Instance()` 不建连，`Start(net)` 才创建 `fw_ws_ka`/`fw_ws_rc` 定时器、订阅 `kNetworkEventBase`、置 `started_`。框架只广播传输层事件，C 轴翻译改由 `application.cc` 的监听器承担（原 `kNetworkUp→CloudUp` demo 桩移除）。依赖收口：framework REQUIRES `esp-ml307`，main 去掉该依赖与 `websocket_client`。
- **验证**：构建 PASS（AC-13）；AC-9/10/11/12 结构断言绿；`main` 无 `websocket_client` 残留。
- **偏差**：布局对齐工程硬约束「声明与实现分离」——声明头移入 `ws/include/`，`ws_service.cc` 留层目录，framework `INCLUDE_DIRS` 由 `ws` 改 `ws/include`，引用统一裸名（仅结构调整，不改行为/契约）。

## 20260918_websocket2-retry

#### [implement] 2026-09-18 第三轮（VERIFY PARTIAL：结构 PASS，运行待联调）

- **实现**：`Connect()` 失败分支补兜底——广播 `kError`（携带 `WebSocketStatusEvent`）使应用侧可把 C 轴回落到 C0；`auto_reconnect_` 为真时调 `ScheduleReconnect()` 按既有指数退避重试，为假（`kNetworkDown` 后）只广播不重试；`auto_reconnect_` 在锁内读、排定在锁外。
- **动因**：esp-ml307 的 `WebSocket::Connect()` 在 TCP/DNS 阶段失败时 `connected_` 从未置真、**不回调** `OnDisconnected`/`OnError`，既有重连触发点全部落空——一次 DNS 抖动即**永久不再重连**（实机 `connect failed: dns_failed` 后再无重试）。对照老工程 `websocket_protocol.cc::Reconnect()` 的等价兜底语义。
- **验证**：构建 PASS；AC-14 结构 PASS。运行级（首连失败后 1000→2000→4000… 周期重试日志）**未验**——当时可重生成的干净镜像 NVS 为空、固件启动即进配网态，走不到取址→注入→建连路径。design §10.2 记「无偏差」。
- **口径失效（第四轮）**：该轮留档的配网态观测日志 `FW-WS: started, network interface available (url=)` 自 REQ-16 起不再出现，不作为后续验收依据。

## 20260918_websocket2-start

#### [implement] 2026-09-18 第四轮（VERIFY PASS：AC-15/16/17 + 构建 0）

- **实现**：`ws_service.h` **删除 `SetConfig`**；`Start` 改签名 `Start(NetworkInterface* net, const WebSocketConfig& cfg)`，实现为「锁内写 `cfg_` → 置 `net_if_` → `if (!started_)` 护栏内建定时器/订阅/**常驻连接任务** → 末尾 `TriggerConnect()`」；`TriggerConnect()` 保留 public 且与 `kNetworkUp`、重连定时器**共用 `ConnectAsync()`**，重复 `Start` 不重建资源；`App::Init()` 删除 `ws.Start(net)` 及取值/include，`OtaTask` 改为取得地址后单次 `ws.Start(net_if, cfg)`；`ws_config.h` 注释同步。
- **验证**：三条 grep 结构断言（签名命中 / `SetConfig` 全工程空 / `TriggerConnect();` 在 `Start` 体内）+ 幂等护栏包含关系审查 + `idf.py build` 退出码 0 产出镜像，逐条记入 `.loop-state.json`。REQ-14 的动因是用户明确要求"SetConfig 与 Start 合并、Start 内触发 TriggerConnect、Start 做幂等"；REQ-15 属**补记既成实现**（`TriggerConnect` 早已存在并为 OTA 所用，旧三轮需求/设计/验收均无记录）；REQ-16 消除"两次 Start"冗余（前者空 url 只建资源、后者因幂等退化空转）。
- **跨 spec 回写**：`specs/ota` 的 REQ-3 / AC-3 / AC-4 / T4 / design 中 `SetConfig` 口径改为 `Start(net, cfg)`（T16）。
- **偏差**：④ 判据路径写作 `main/services/ota_service.cc`，现码为 `main/ota/ota_service.cc`。同轮登记遗留：ota 侧 T1~T7 勾选与实现一致性建议由 ota 轮复核。

## 20260921_websocket2-wifi-board

#### [implement] 2026-09-21 第五轮（VERIFY：该板构建 PASS；运行待联调）

- **实现**：`board_waveshare_amoled_175c/include/waveshare_devices.h` 引入 `esp_network.h`，`WifiNetworkDevice` 加私有成员 `EspNetwork network_` 并覆写 `GetNetworkInterface()` 返回 `&network_`；该板 `CMakeLists.txt` 的 `REQUIRES` 新增 `esp-ml307`（版本线 `^3.6.6`，与 QEMU 板同）。`waveshare_network.cc` **无需改动**——`sta_netif_` 经 `esp_netif_create_default_wifi_sta()` 已是默认路由，`EspNetwork` 默认构造即用。
- **动因**：该板固件运行时 `OtaService::OnEvent` 在 `kNetworkUp` 取到基类默认 `nullptr`，打印「无可用网络接口，跳过 OTA / WS 启动」并 return。
- **验证**：`idf.py build`（BOARD=waveshare_amoled_175c）退出码 0 + AC-18 构建/依赖断言 PASS；运行级（联网后不再打印无可用接口、Start 建连并出现连接/断开日志）待真机/本地服务端，未记 PASS。

## 20260921_websocket2-stop

#### [specify] 2026-09-21 规格轮（设计定稿；实现未随轮落地）

- **规格**：REQ-19 / AC-19——`WebSocketService` 增显式 `Stop()` 与 `enabled_` 门控：Stop 内"禁使能 + `ForceClose()`"且**不**重置 `started_`（定时器/订阅/常驻任务保留、可经 `Start` 复用恢复）；`OnEvent` 的 `kNetworkUp` 分支以 `enabled_` 守卫；`Start` 内置使能。动因：退出运行态须销毁 OTA（WebSocket）、重新进入再初始化，而当时仅有 `Start`/`TriggerConnect`，既不能拆连接也不能阻止配网期 `kNetworkUp` 自动拉起。
- **完成度**：**未落地**。旧 `tasks.md` 无该条任务号、`.loop-state.json` 无其验证记录；2026-10-20 迁移核实在码零命中（公开入口无 `Stop`、私有成员无 `enabled_`；`framework/transport/websocket_transport.cc` 的 `Stop()` 仅 `Unsubscribe`）。组件 spec 以 F-4「未落地·保留」如实承载（checklist DEC-1），目标口径冻结在 `plan/embedded2-api.md` §2.3，AC-19 不提供可跑判据（只留反向核实命令）。
- **跨组件影响**：本条是 ota 组件 F-5 生命周期门控（其 REQ-7~10 / AC-8~11，同样未落地）的**阻塞依赖**；与 wifi-provisioning REQ-22（退出配网不自伤断网，2026-09 已闭环）构成同一改动集。

## 20260922_websocket2-c-axis

#### [implement] 2026-09-22 第六轮（VERIFY：结构断言 + 构建 PASS）

- **实现**：C 轴「就绪/回落」判据由"传输层连接成功"改为**小智会话协商成功**；事件翻译点从 `main/application.cc` 上移到 `main/xiaozhi/xiaozhi_protocol.cc`——`kConnected` ⇒ 发 hello 并置"连接中"、协商成功投 `kCloudUp`、断开/错误/协商超时投 `kCloudDown`（实测 4 个投递点 / 3 类事件）。框架职责边界不变：仍只广播 `kWebSocketEventBase`、不投应用域事件、不含会话语义（REQ-11/12/AC-6）。
- **动因**：`specs/specs/xiaozhi-service` 迁移会话协议语义层后，若仍以 `kConnected` 即判 C2，则「连接已通但会话未协商」被误判为就绪，与真实链路不符。
- **验证**：三类投递点各命中 ≥1、`application.cc` 无 `kCloudUp` 投递、框架 ws 模块无 `kAppEventBase`、构建 0；`app::NetStateMachine` 据 C 轴参与派生 `kNetConnected`（W2 && C2）。AC-12 同步修订。
- **过程事实**：本轮**未生成旧 tasks 分节与任务号**（只落 AC 与代码）；AC-4 原判据（连接成功日志后紧接 `CloudUp posted`）随之废止，改写为现状通路判据。

## 20261018_websocket2-release

#### [implement] 2026-10-18 第七轮（VERIFY PARTIAL：结构 6/6 + 构建 PASS；运行待用户）

- **实现**：① **vendor 化** `78/esp-ml307`——受管内容复制为工程内可编辑组件（保留 `idf_component.yml` 与组件名口径），`board_qemu/idf_component.yml` 加 `override_path` 指向该目录，**受管目录一律不就地改**；② `esp_tcp.cc`——`DoDisconnect()` 在 `close(tcp_fd_)` **之前** `shutdown(tcp_fd_, SHUT_RDWR)` 唤醒阻塞中的 `recv()`；`Connect()` 建 socket 后设 `SO_RCVTIMEO` 令 `ReceiveTask` 可周期性检查 `connected_` 退出；接收任务栈 4096→**8192**；③ `web_socket.cc`——握手超时/失败、TCP 建连失败、握手请求发送失败共 **4 个失败分支**返回前显式 `CloseTransport()`，不再只靠析构兜底。
- **动因（2026-10-17 QEMU 实测）**：启动时服务端仍在加载模型致握手 10s 超时，每次超时必现 `EspTcp: Failed to wait for receive task exit`，各泄漏一个 4KB 栈接收任务 + 一个 lwIP socket；累积后 socket 耗尽，设备连续约 **4.5 分钟完全建不上连接**（服务端零握手记录，23:35:50~23:40:18），PCB 超时回收才恢复。
- **验证**：构建 PASS（`idf.py build` 0，`embedded2.bin` **0x1d54d0**，app 分区剩余 56%——修复前一次为 0x1d5140）；结构断言 6/6 PASS（override_path 命中、`shutdown` 先于 `close`（110→111）、`SO_RCVTIMEO` 命中、栈 8192、4 处 `CloseTransport`、声明命中）。运行级 **BLOCKED**：须先 `./gen_qemu_flash.sh` 重合成 `build/qemu_flash.bin` 再重启 QEMU，否则实例仍跑旧固件验不到修复；目标为连续失败 ≥5 次后 ≤60s 重连成功且 `Failed to wait for receive task exit` 出现 0 次。
- **偏差⑧（同轮发现并修复的回归）**：`ReceiveTask` 的 `SO_RCVTIMEO` 到期分支原只捕 `EAGAIN/EWOULDBLOCK`，而 **lwIP 下该超时的 errno 是 `ETIMEDOUT`** —— 正常接收空闲被误判致命错误 → `DoDisconnect` → 断链，致 OTA 的 `HttpClient` 在响应前被误断（`Wait for HTTP content receive timeout`）拿不到 ws 地址；服务端 curl 实测 200 + 含 `websocket.url`，确认为设备侧回归。补 `ETIMEDOUT` 后重编通过，`esp_tcp.cc` 注释同步写明 lwIP errno 语义。该修复同时坐实 REQ-21 目标（`ETIMEDOUT → continue → 检查 connected_` 可靠退出，不再依赖 `shutdown` 唤醒）。
- **偏差⑤**：任务写 `components/esp_ml307/`、spec 与现码为 `components/78__esp-ml307/`（须与受管目录同名，否则 CMake 短名别名 `esp-ml307` 失配）——旧文档同轮内两处路径互斥，按现码统一。
- **实现约束（上游）**：esp-ml307 上游 3.7.3 未修此问题，后续升级该组件须复核上游是否已修。

## [migration+realignment] 2026-10-20

#### 20261020_websocket2 结构迁移 + 实现对齐（VERIFY：迁移自检 PASS）

**落盘清单**（只新建，未删除/未编辑任何既有文件与共享索引）：

- `specs/specs/websocket2/spec/spec.md` —— REQ→F 映射表 + AC 状态处置表 + 7 条组件契约与不变量 + F-1~F-5（AC 就近挂载）+ P-1/P-2 + SC=N/A + 跨功能基线 + 工程约束 + 验收原则 + 验证状态汇总表
- `specs/specs/websocket2/plan/unittest.md` —— TP-1~22（功能 15 / 边界 5 / 性能 N/A / 安全 N/A / 规划项 2）
- `specs/specs/websocket2/spec/checklists.md` —— 迁移轮无待澄清项 + 核查结论（含 REQ-17 跳号说明）
- `specs/specs/websocket2/plan/plan.md` —— 技术上下文、工程结构、宪法门禁、复杂度举证、变更记录
- `specs/specs/websocket2/plan/data-model.md` —— 配置字段表（退避真源声明）/ 事件契约（含 kConnecting 未投递）/ 常量与内存态 / vendor 失败路径参数（含 ETIMEDOUT）/ 迁移回滚 N/A
- `specs/specs/websocket2/plan/embedded2-api.md` —— 7 个公开入口契约 + 板级扩展点 / §2.1 连接自愈主线、§2.2 失败释放、§2.3 显式停止（目标·未落地）、§2.4 线程与执行上下文 / §3 内部边界 / §4 偏差与对齐记录 ①~⑧
- `specs/specs/websocket2/plan/quickstart.md` —— 构建、结构断言组、AC-21 断言与 AC-19 反向核实、host 测试 N/A、运行验证期望日志（全为条件项）、已知环境偏差
- `specs/specs/websocket2/plan/checklist.md` —— DEC-1~DEC-6 + 历史已闭环决策摘要
- `specs/specs/websocket2/tasks/tasks.md` —— 历史轮 T1~T23 原号按轮归档 + 迁移轮 T24~T27 + 未闭环 V1~V4
- `specs/specs/websocket2/review/review.md` —— 首轮~第七轮 + 迁移轮归档
- `specs/specs/websocket2/.loop-state.json` —— migration_note / history_archive（7 轮）/ last_verify（alignment_findings + structure_asserts + cross_spec + compliance）/ next_target
- `specs/changes/20261020_websocket2/requirement.md` —— 合并总工单（8 轮原文分节 + AC-1~21 原文命令留档 + 业务影响面 + U-1~U-10）
- `specs/changes/20261020_websocket2/20261020_websocket2_report.md` —— 本文件

**执行摘要**：

- **重切**：旧四文件按"实现轮次"分节（同一域多轮反复修订）→ 按**能力域**单维重切 F-1~F-5；REQ-1~21 全量映射，AC-1~21 **原号零变更**，新增 AC-22~24；TP-1~22 为迁移新建号（旧测试计划为散文三条、无原号可沿）；命令归 quickstart、实现符号单点真源归 plan（spec 正文零符号）。
- **未落地（核实后如实保留）**：REQ-19 / AC-19 显式 `Stop()` + `enabled_` 门控——现码公开入口仅 `Start`/`TriggerConnect`/`SetOnData`/`Send`/`SendBinary`/`OnEvent`，私有状态位仅 `auto_reconnect_`/`started_`/`reconnect_delay_ms_`；反向核实 grep（`void Stop\(\)|enabled_` 于 `ws_service.h`）实测返回空。追溯面：旧 `design.md` §1~§12 对该条**零记载**、旧 `tasks.md` 无任务号、旧 `.loop-state.json` 无验证记录——需求→设计→任务→验证四链断三链，其目标设计口径由本次迁移首次成文（embedded2-api §2.3）。需求不删、正文保留 2026-09-21 定稿目标口径、不提供可跑判据（DEC-1）；连带组件状态**不得置 done**，维持 implementing。
- **被取代改写（编号保留、下游不断链）**：AC-2（首轮"应用侧服务目录存在 + App 持有"→ 换代后现状判据）、AC-4（首轮"连接成功即投 CloudUp"→ C 轴真实通路判据）。
- **补录（码里有、旧清单零承载）**：AC-22 连接执行上下文 + 任务创建失败留痕（`fw_ws_conn` 栈 16384、失败 `ESP_LOGE` 且不置 `started_`）、AC-23 四类握手头（Authorization + 无空格自动补 Bearer / Protocol-Version / Device-Id / Client-Id，MAC 优先有线回退无线）、AC-24 诊断日志节流（debug 级 + `kRecvLogMax=512` 固定缓冲截断 + 二进制不逐帧记录）。
- **口径漂移修正**：① 心跳=Ping 控制帧；② C 轴判据以投递点为准（原关键词扫描会命中 `ws_service.h:34` 注释文本）；③ 首轮日志文案废止 → `FW-WS: connecting to/connected/force close`；④ 启动调用点 `main/services/` → `main/ota/`；⑤ vendor 目录名 `components/esp_ml307/` → `components/78__esp-ml307/`；⑥ REQ-19 未落地；⑦ 事件枚举四态而投递点三类（`kConnecting` 无投递）；⑧ lwIP `SO_RCVTIMEO` 超时 errno = `ETIMEDOUT`。
- **真源声明**：退避基数 1000ms / 封顶 30000ms 的单一真源在本组件（`ws_config.h` 默认值 + 实现成员初值），`specs/specs/ota/` 取址重试按值同口径对齐；AC-6「传输层不含业务语义」边界自首轮至今未回归，升为组件契约不变量（框架内不得出现业务字段解析与会话状态判定）。
- **验证**：quickstart §3/§4 全部 grep 判用于 2026-10-20 逐条实测校验（含 5 处修正：相对路径 `../device/`、`../../../components`/`../../../main`；空兜底扫描改 `https?://|xiaozhi\.me|kFallback`；应用域事件扫描只取 `kAppEventBase`；投递点数改 4 点/3 类；`CloseTransport` 期望 ≥5；移除 `git` 命令改文件系统判据）。静态 PASS：AC-1/2/4/6/7/9/10/11/12/13/15/16/17/18/20/21/22/23/24；SKIPPED：AC-3、AC-8、AC-14、AC-18、AC-21 运行段；NOT-LANDED：AC-19。**未执行任何构建或运行**，构建结论沿用 2026-10-18 留档。
- **旧目录**：`specs/websocket2/` **无 artifacts/**，无附件复制、无悬空引用；目录保留未删、索引未改（移交主会话）。

**下一步就绪**：

- **V1（唯一功能增量，跨组件改动集的阻塞项）**：REQ-19/AC-19 停止 + 使能门控落地——设计口径已冻结于 embedded2-api §2.3（禁使能 + ForceClose + 不重置 `started_`、`kNetworkUp` 分支守卫、`Start` 内置使能），落地即可解锁 ota F-5 门控（其 AC-8~11）与 wifi-provisioning 退出配网不自伤的最后一道防线。判据（TP-21/TP-22）与反向核实命令已在册，落地后转正判据。
- **V2（运行级欠账集中清）**：AC-3/8/14/18/21 运行段从未补跑——quickstart §6 已备好期望日志序列与前置（AC-21 须先重合成 `qemu_flash.bin` 再重启实例），需要可控服务端 + 带凭据的 QEMU/真机环境；结果记 `.loop-state.json`，禁止以静态 PASS 顶替。
- **V3**：`kConnecting` 补投或从枚举删除（当前 AC/UT 按三态承载，不宣称四态可用）。
- **V4**：host 可测性候选（早退判定 / 退避序列 / 握手头拼装抽纯逻辑），非任何 AC 判据。
- **收口就绪**：T27 索引改指（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`）与旧 `specs/websocket2/` 移除，材料已备齐、由主会话执行。
- **人工终审**：待复核结构变更 + 3 处口径对齐 + 3 项补录入册；除 AC-2/AC-4 判据改写与 AC-12 判据收敛外，需求语义无变更。
