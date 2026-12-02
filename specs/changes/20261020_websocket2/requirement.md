# WebSocket 传输层迁移（embedded2）需求台账（合并总工单 20261020_websocket2）

> 本工单聚合 websocket2 组件（`specs/specs/websocket2/`）2026-09 ~ 2026-10-20 共 **7 个原始需求轮 + 1 个迁移对齐补录轮**，按时间顺序分节保留原文（照搬旧 `specs/websocket2/requirements.md` 与 `spec.md` 的需求/验收原文，不丢失追溯）；完成报告见 `20261020_websocket2_report.md`。组件现状（需求清单 F-n / AC / 设计 / 任务）以 `specs/specs/websocket2/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/websocket2/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）。**节 ID 为派生**——旧文件只有"第 N 轮"标题与日期、无需求 ID，本台账按其标题日期派生节 ID 以便寻址；`20261020_websocket2` 为本工单正式 ID。
>
> 编号事实：REQ 存在**跳号**——**无 REQ-17**（第四轮止于 REQ-16，第五轮自 REQ-18 起）；AC-1~21 **连续无缺号**。旧文档中指向 `main/services/websocket_client.*`、`main/services/ota_service.cc`、`components/esp_ml307/` 的路径判据均为**历史事实原文留档**（现落点分别为已废止/`main/ota/`/`components/78__esp-ml307/`），现判据以组件 `plan/quickstart.md` 为准。

## 202609_websocket2 传输层迁移首版（REQ-1~8）

- 需求 ID：`202609_websocket2`（旧文件无日期，按实现轮序归于 2026-09）
- 状态：done（REQ 本身已交付；其 REQ-2/REQ-4 的**实现形态**随后被第二/六轮取代）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：第一轮（迁移启动轮）
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-1 / F-2 / F-3 / F-4 / F-5 + 基线 AC-8）

#### 背景 / 目标（原文留档）

把 `xiaozhi-esp32-embedded` 中 **WebSocket 传输逻辑**（连接生命周期 / 心跳保活 / 断线重连 / 网络耦合）迁移到重构工程 `xiaozhi-esp32-embedded2`，并**结合应用网络 `app_net_state`**。本次**只迁 WebSocket 传输层**，不迁 xiaozhi 聊天协商（hello / audio 二进制协议）与表情（emote）逻辑。

#### 范围与现状（原文留档）

- 源：embedded `main/protocols/websocket_protocol.cc`（常驻长连接 + 保活 + 重连）。
- 目标工程：`xiaozhi-esp32-embedded2`（ESP-IDF v6.0.2，esp32s3，QEMU 板）。
- 目标工程现状：框架 `framework::NetworkDevice` 仅发网络事件、取 IP，**没有** `NetworkInterface`/`WebSocket` 抽象；底层 WebSocket 传输来自 `78/esp-ml307` 组件（embedded 各板共用的网络栈，提供 `WebSocket`/`NetworkInterface`/`Tcp`）。
- 不迁内容：xiaozhi 协议层 `GetHelloMessage`/`ParseServerHello`、audio 二进制 `BinaryProtocol2/3` 协商、表情 `crying` 等——这些属聊天/表情业务，留待后续。

#### 原始需求（原文留档）

- **REQ-1（接入 WebSocket 组件）**：embedded2 复用 `78/esp-ml307` 组件作为 WebSocket 传输栈；板级 `board_qemu` 的 `QemuNetworkDevice` 暴露 `NetworkInterface*`，使上层可经其 `CreateWebSocket()` 创建 `WebSocket`。
- **REQ-2（传输层服务）**：新建 `main/services/websocket_client` 服务类，封装常驻 WebSocket 连接的建立 / 关闭 / 心跳保活 / 断线重连，作为纯传输层（不解析业务语义）。
- **REQ-3（结合 app_net_state 的网络耦合）**：`WebSocketClient` 订阅 `kNetworkEventBase` —— 链路就绪 `kNetworkUp` 时自动建连并启用自动重连；链路断开 `kNetworkDown` 时强制断开底层连接并禁用重连。
- **REQ-4（上报云端会话 C 轴）**：WebSocket 连接成功（握手完成）经 `kAppEventBase` 投递 `kCloudUp`（C2），断开投递 `kCloudDown`（C0）；由此 `app::NetStateMachine` 的派生 `NetState`（W2 && C2 ⇒ `kNetConnected`）真实反映云端会话状态。
- **REQ-5（心跳保活 + 重连退避）**：空闲超过 `keepalive_interval_ms`（默认 30000）时发送 WebSocket **Ping 控制帧**（`websocket_->Ping()`），`OnPong` 刷新活跃时间；断线后按 1000→2000→…→30000ms 指数退避经定时器异步重连，全程不阻塞事件循环任务。
- **REQ-6（仅传输层，不迁聊天/表情）**：`OnData` 回调只把**原始字节**透传给上层注册的业务回调，不做 hello/audio 协商、不下发表情；业务语义（聊天/表情）由后续服务在其上叠加，本次不实现。
- **REQ-7（配置注入）**：连接参数 `url` / `token` / `version` / 心跳 / 退避由**调用方经 `SetConfig` 显式注入**，`framework::WebSocketService` 不访问 NVS（解耦存储细节、保持框架板级无关）；缺失 `url` 时不建连（仅日志提示）。
- **REQ-8（可构建可运行）**：`cd xiaozhi-esp32-embedded2 && idf.py build` 零错误通过；QEMU 网络连通后自动建连、断网自动断开，日志可见连接/断开事件。

> 后续修订（以组件 spec 现状为准）：REQ-2 的落点由"应用侧 `main/services/websocket_client`"改为框架级服务（第二轮 REQ-9 上提，REQ-2 编号与 AC-2 保留）；REQ-4 的"C 轴由连接成功驱动 + 框架直投应用域事件"被 REQ-12（翻译点移到应用侧）与 REQ-20（触发条件改协商成功、翻译点再上移到会话服务）两轮取代；REQ-7 的 `SetConfig` 入口被 REQ-14 取消并入 `Start`。

#### 完成报告

见同目录 `20261020_websocket2_report.md`（首轮 VERIFY：构建 PASS；T7 运行验证当时即未执行）。

## 202609_websocket2-framework 能力上提到 framework（REQ-9~12）

- 需求 ID：`202609_websocket2-framework`（旧标题无日期，依轮序归于 2026-09）
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-2 / F-5 + 基线 AC-13）

#### 原始需求（原文留档）

- **REQ-9（能力上提到 framework）**：把 WebSocket 能力从 `main/services` 上提到 `components/framework/ws`，作为框架服务 `framework::WebSocketService`（单例），对外暴露 `SetConfig` / `Start` / `Send` / `SendBinary` / `SetOnData`；`main` 不再持有具体实现，只消费框架能力（REQ-10/11）。
- **REQ-10（配置可设 + 延迟初始化）**：配置经 `SetConfig(const WebSocketConfig&)` 显式设置，`framework::WebSocketService` 不访问 NVS（配置来源完全由调用方决定）；**只有应用端主动调用 `Start(net)` 才真正初始化**（创建定时器、订阅网络事件），构造期不做任何连接动作（延迟初始化）。
- **REQ-11（事件驱动业务）**：框架 websocket 经 `kWebSocketEventBase` 广播 `Connecting`/`Connected`/`Disconnected`/`Error`；原始数据经 `SetOnData` 回调透传；应用端**订阅 websocket 事件处理业务**（如连接成功发 hello、收数解析），框架不内嵌业务语义。
- **REQ-12（net_state 耦合改由应用端翻译）**：框架 websocket **不再直接投应用域事件**（`kCloudUp/kCloudDown`）；改为由 `application.cc` 订阅 `kWebSocketEventBase`，`kConnected` → 投 `kCloudUp`、`kDisconnected/kError` → 投 `kCloudDown`，从而驱动 `app::NetStateMachine` 的云端会话轴（C 轴）；框架保持不感知应用业务。

> 后续修订：REQ-9/10 的 `SetConfig` 与单参 `Start(net)` 由 REQ-14 收口为 `Start(net, cfg)`；REQ-11 的四态事件**至今只有三态有投递点**（`kConnecting` 无投递，见组件 data-model §2.1 偏差⑦）；REQ-12 的翻译点由 REQ-20 再上移至 `main/xiaozhi/`。

#### 完成报告

见同目录报告（第二轮 VERIFY：构建 PASS，AC-9/10/11/12/13 结构面 PASS）。

## 20260918_websocket2-retry 连接失败兜底重试（REQ-13）

- 需求 ID：`20260918_websocket2-retry`
- 创建时间：2026-09-18（同源追加）
- 状态：done（结构面）；运行级未验
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-3 / AC-14）

#### 原始需求（原文留档）

- **REQ-13（连接未建立即失败须兜底重试）**：`WebSocketService::Connect()` 在**连接尚未建立就失败**（DNS 解析失败、TCP 建连失败、握手失败 / 超时等 `WebSocket::Connect()` 返回失败）时，**必须**与「断线」路径同等处理，而不是一次性放弃：
  1. 广播 `kError`（携带 `WebSocketStatusEvent{code}`），使应用端能把云端会话轴回落到 C0（REQ-11/12 的 Error 态在首连失败场景应可达）；
  2. 在 `auto_reconnect_` 为真时按既有退避序列（1000→2000→…→`reconnect_max_delay_ms`）调度重连；`auto_reconnect_` 为假（`kNetworkDown` 后）时不重试。
  - 来源：`ws_service.cc` 的 `Connect()` 失败分支仅 `ESP_LOGE` 后 `return`；esp-ml307 的 `WebSocket::Connect()` 在 TCP/DNS 阶段失败时（`connected_` 从未置真）**不会**回调 `OnDisconnected` / `OnError`，故本服务既有的重连触发点全部落空——一次 DNS 抖动即导致**永久不再重连**（实机日志：`connect failed: dns_failed` 后再无任何重试）。对照 embedded `websocket_protocol.cc` 的 `Reconnect()`，其已有「立即重连失败 → 启动指数退避定时器兜底」的等价语义（注释：确保后续网络恢复/对端可用后能自动恢复，避免死锁）。
  - 验收绑定：AC-14

#### 完成报告

见同目录报告（VERIFY：构建 PASS + AC-14 结构 PASS；运行级待联调，转组件 tasks V2）。

## 20260918_websocket2-start 启动入口收口（REQ-14~16）

- 需求 ID：`20260918_websocket2-start`
- 创建时间：2026-09-18（同源追加）
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（跨 spec 同步 `specs/specs/ota/`）
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-2 / AC-15~17）、`plan/embedded2-api.md` §1.1

#### 原始需求（原文留档）

- **REQ-14（启动入口合并为单一 `Start(net, cfg)`）**：`WebSocketService` 的对外启动入口须收口为**一个** `Start(NetworkInterface* net, const WebSocketConfig& cfg)`，一次性完成「配置注入 + 延迟初始化 + 首次起连」三件事；原 `SetConfig` 接口**取消**（配置随 `Start` 注入），框架仍不访问 NVS（配置来源完全由调用方决定，REQ-7/10）。`Start` 须**幂等**：重复调用只更新配置与网络接口，定时器 / 总线订阅 / 常驻连接任务**仅首次创建**（不重复创建、不泄漏资源）。`Start` 内部**触发一次连接**——经既有 `TriggerConnect()`（`ConnectAsync()` 通知常驻任务），不在调用方上下文执行握手。
  - 来源：用户明确要求「把 SetConfig 和 Start 合并成一个，就叫 Start，Start 内部触发 TriggerConnect，后续应用可以手动触发 TriggerConnect，Start 做幂等」。
  - 验收绑定：AC-15
- **REQ-15（`TriggerConnect` 保留为显式起连入口）**：`Start` 之后，应用侧仍须能**随时**显式调用 `TriggerConnect()` 请求一次连接；它与 `kNetworkUp` 事件驱动起连、断线指数退避重连**共用同一** `ConnectAsync()` 路径，语义恒为「请求一次连接」（已连则由 `Connect()` 内跳过），不引入新的连接状态与新的初始化副作用。
  - 来源：补记既成实现——`TriggerConnect` 此前已在代码中存在并为 OTA 流程所用，但在 `specs/websocket2` 三轮需求 / 设计 / 验收中**均无记录**（spec 未覆盖既成实现）。
  - 验收绑定：AC-16
- **REQ-16（启动时机：配置就绪后才 Start）**：`Start` 的调用时机须在**网络链路就绪且连接参数（url）已具备**之后；启动期（`app::App::Init()`）**不得**以空 url 调用 `Start` 空跑初始化。未取得 url 时不得调用 `Start` / `TriggerConnect`（即不发起任何 WebSocket 连接）。
  - 来源：用户明确要求「ota 拿到 url 后才 start」。此前 `App::Init()` 与 `OtaTask` 各调用一次 `Start`：前者 url 为空（只建定时器 / 订阅 / 常驻任务），后者因 `started_` 幂等退化为空转（仅更新 `net_if_` + 打日志），形成冗余的「两次 Start」，且与用户要求的时机相悖。
  - 接受的行为变化（已确认）：配网态 / OTA 未取得 url 时传输层**完全不初始化**（无定时器、无总线订阅、无 `FW-WS: started…` 日志）；`kNetworkEventBase` 订阅推迟到 `Start` 之后生效，此后的 `kNetworkDown` 强制断开、`kNetworkUp` 自动重连仍按 REQ-3/REQ-13 工作。
  - 验收绑定：AC-17

> 注：REQ-15 是"补记既成实现"，与本台账迁移轮的"补录现状能力（AC-22~24）"同一手法——旧 spec 落后于码的情形在该轮已被识别过一次。

#### 完成报告

见同目录报告（第四轮 VERIFY PASS：AC-15/16/17 结构断言 + 构建 0，2026-09-18 留档）。

## 20260921_websocket2-wifi-board WiFi 板接入传输层（REQ-18）

- 需求 ID：`20260921_websocket2-wifi-board`
- 创建时间：2026-09-21（第五轮同源追加）
- 状态：done（结构 + 构建）；运行级未验
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-1 / AC-18）

#### 原始需求（原文留档）

- **REQ-18（WiFi 板暴露 NetworkInterface）**：`board_waveshare_amoled_175c` 的 `WifiNetworkDevice` 与 `board_qemu` 同构地持有 `EspNetwork`（来自 `78/esp-ml307`）并覆写 `GetNetworkInterface()` 返回之；组件构建配置（`CMakeLists.txt` 的 `REQUIRES`）新增 `esp-ml307`；使 `OtaService` 经其 `CreateHttp()` 取 ws 配置、`framework::WebSocketService::Start(net, cfg)` 经其 `CreateWebSocket()` 建连。STA 主链路经 `esp_netif_create_default_wifi_sta()` 创建的 `sta_netif_` 即默认路由接口，`EspNetwork` 默认构造即走该默认 netif，无需额外绑定 netif 句柄（与 QEMU 板 `EspNetwork network_;` 默认构造同构，REQ-1 的板级覆盖由「仅 qemu」扩到「qemu + waveshare」）。
  - 来源：运行 waveshare 板固件（QEMU 或真机）时 `OtaService::OnEvent` 在 `kNetworkUp` 检查到 `board->GetNetwork()->GetNetworkInterface()` 返回框架基类默认 `nullptr`，打印 `无可用网络接口，跳过 OTA / WS 启动` 并 return；`WifiNetworkDevice` 此前未接 websocket2 传输层（缺 `EspNetwork` 成员与 `GetNetworkInterface()` 覆写、缺 `esp-ml307` 依赖）。
  - 验收绑定：AC-18

#### 完成报告

见同目录报告（第五轮 VERIFY：该板构建 0 + 结构 PASS；运行级待真机/服务端）。

## 20260921_websocket2-stop 显式停止与启停门控（REQ-19，设计定稿 · 未落地）

- 需求 ID：`20260921_websocket2-stop`
- 创建时间：2026-09-21（changelog 同源追加）
- 状态：**implementing（规格已定稿，实现从未落地）**——20261020_websocket2 迁移核实：码中无 `Stop()`、无 `enabled_`（见组件 checklist DEC-1）
- 涉及子工程：xiaozhi-esp32-embedded2（跨组件依赖：`specs/specs/ota/` F-5、`specs/specs/wifi-provisioning/`）
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-4 未落地子段 + P-2 目标流程）、`plan/embedded2-api.md` §2.3

#### 原始需求（原文留档）

- **REQ-19（显式停止与恢复连接）**：`framework::WebSocketService` 须提供显式 `Stop()` 能力，使调用方可在不销毁框架资源（定时器 / 总线订阅 / 常驻连接任务）的前提下，**停止底层连接、禁用基于 `kNetworkUp` 的自动连接与断线后台重连**；`Start(net, cfg)` 须可幂等复用既有资源恢复连接（仅更新配置与网络接口并触发一次连接）。该能力用于「应用主状态离开运行态时拆除已连 WebSocket、且不令其在配网期被网络事件自动拉起」。
  - 来源：用户要求「退出运行态时销毁 OTA（WebSocket）」「重新进入运行态再重新初始化」；当前 `WebSocketService` 仅有 `Start` / `TriggerConnect`，无 `Stop`，无法在离开运行态时拆除已建立连接，也无法阻止配网期 `kNetworkUp` 将其自动拉起。
  - 验收绑定：AC-19

#### 追加轮 changelog（原文留档）

- 2026-09-21：同源追加 REQ-19（显式 `Stop()` 与恢复能力）。来源：ota 生命周期门控（REQ-7~REQ-10）要求离开运行态拆除已连 WebSocket、且配网期不被网络事件自动拉起；当前 `WebSocketService` 仅有 `Start`/`TriggerConnect`，无 `Stop`。验收绑定 AC-19。

> 迁移核实结论（2026-10-20）：旧 `tasks.md` **无 REQ-19 对应任务号**、旧 `design.md`（§1~§12）**无其设计小节**、`.loop-state.json` **无其验证记录**——需求与 AC 在册，但需求→设计→任务→验证四链断了三链，实现从未发生。本条是 `specs/specs/ota/` F-5 门控（其 AC-8~11 同样未落地）的**阻塞依赖**，需求保留不废弃；其目标设计口径由本次迁移在组件 `plan/embedded2-api.md` §2.3 首次成文。

## 20260922_websocket2-c-axis C 轴语义改为「会话协商成功」（REQ-20 / AC-12 修订）

- 需求 ID：`20260922_websocket2-c-axis`
- 创建时间：2026-09-22（第六轮同源追加，与 xiaozhi-service 衔接）
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（跨组件：`specs/specs/xiaozhi-service/`）
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-5 / AC-12 / AC-20 / AC-4 改写）

#### 原始需求（原文留档）

- **REQ-20（C 轴由会话协商结果驱动）**：云端会话轴（C 轴）的「会话就绪 / 回落」判据须由**传输层连接成功 / 断开**（原 REQ-12）改为**小智会话协商成功 / 断开或协商失败**；事件翻译点由 `main/application.cc` 上移到应用侧小智会话服务（`main/xiaozhi/`，见 `specs/specs/xiaozhi-service`）：`kConnected` ⇒ 发 hello 并投「连接中」，协商成功投 `kCloudUp`，断开 / 错误 / 协商超时投 `kCloudDown`。传输层（框架）职责不变 —— 仍只广播 `kWebSocketEventBase`、不投应用域事件、不含任何会话语义（REQ-11 / REQ-12 / AC-6 边界不变）。
  - 来源：`specs/specs/xiaozhi-service` 迁移会话协议语义层（老工程 `main/protocols/`）。若仍以 `kConnected` 即判 C2，则「连接已通但会话未协商」会被误判为云端会话就绪，与真实链路不符。
  - 验收绑定：AC-20

#### 追加轮 changelog（原文留档）

- 2026-09-22：同源追加 REQ-20（C 轴由会话协商结果驱动、翻译点上移到 `main/xiaozhi`）；同步修订 spec.md AC-12 表述。来源：`specs/specs/xiaozhi-service` 落地小智会话协议语义层。验收绑定 AC-20。

> 事实登记：该轮在旧 `tasks.md` **未生成分节与任务号**（只落 AC 与代码）。投递点实测为 4 个 `Post` 语句 / 3 类应用域事件，全部位于 `main/xiaozhi/xiaozhi_protocol.cc`。

## 20261018_websocket2-release 握手失败 / 超时路径的资源释放（REQ-21）

- 需求 ID：`20261018_websocket2-release`
- 创建时间：2026-10-18（第七轮同源追加）
- 状态：done（结构 + 构建）；运行级待补跑
- 涉及子工程：xiaozhi-esp32-embedded2 + vendor 化的 `78/esp-ml307` 副本
- 组件现状入口：`specs/specs/websocket2/spec/spec.md`（F-3 / AC-21 + 工程约束"受管组件不可就地编辑"）、`plan/data-model.md` §4

#### 原始需求（原文留档）

- **REQ-21（建连失败后传输层资源须确定性释放）**：WebSocket 建连在任一失败分支（DNS 解析失败 / TCP 建连失败 / 握手超时 / 握手被拒）返回后，底层 `Tcp` 传输对象持有的 **socket fd 与其接收任务**必须被确定性地释放，不得出现「`close(fd)` 之后接收任务仍永久阻塞在 `recv()`、等待其退出的 10s 超时并打印 `Failed to wait for receive task exit`」的情况；连续多次建连失败后，传输层仍须能正常建立新连接，**不得因 socket / 任务资源耗尽进入「永久不可连」状态**。
  - 来源：2026-10-17 QEMU 联调实测——设备启动时服务端尚在加载模型（event loop 阻塞），握手 10s 超时；此后每次超时日志均出现 `EspTcp: Failed to wait for receive task exit`，每次泄漏一个 4KB 栈接收任务与一个 lwIP socket；累积若干次后 lwIP socket 耗尽，设备连续约 4.5 分钟完全建不上连接（服务端侧无任何握手记录），直到 PCB 超时回收才自行恢复。
  - 边界说明：既有 REQ-13（指数退避重连）只约束「失败后要重试」，**未约束「失败后要释放」**；本条补的是失败路径的资源释放边界，不改变 REQ-13 的退避口径，也不改变 REQ-11 / REQ-12 的框架职责边界。
  - 验收绑定：AC-21

#### 追加轮 changelog（原文留档）

- 2026-10-18：同源追加 REQ-21。**本轮 VERIFY：AC-21 部分 PASS** —— 结构断言 6/6 全绿、`idf.py build` 退出码 0（embedded2.bin 0x1d5140 bytes，app 剩余 56%）；**运行验证待用户**：须先 `./gen_qemu_flash.sh` 重合成 `build/qemu_flash.bin` 再重启 QEMU，确认连续建连失败 ≥5 次后能重连成功、且 `Failed to wait for receive task exit` 出现 0 次。下轮目标：完成 T23 运行验证后由 converge 判定收敛。
  - **T21 实现偏差（已修复，2026-10-18 同轮）**：`EspTcp::ReceiveTask` 在 `SO_RCVTIMEO` 到期分支只捕获了 `EAGAIN/EWOULDBLOCK`，但 **lwIP 下 `SO_RCVTIMEO` 超时 `recv` 返回的 `errno` 是 `ETIMEDOUT`**（非 `EAGAIN`）。结果把正常的接收空闲误判为致命错误 → `DoDisconnect` → 连接被断，导致 `HttpClient`（OTA 请求）在响应到达前的空闲期被误断、报 `Wait for HTTP content receive timeout` 且拿不到 WebSocket 地址。服务端侧经 curl 实测正常返回 `200` + 含 `websocket.url` 的 JSON，确认是设备侧回归。修复：非致命分支补 `ETIMEDOUT`（对应的 `esp_tcp.cc` 注释同步写明 lwIP errno 语义）。重编通过（0x1d54d0，app 剩 56%）。该修复同时坐实原目标——`ReceiveTask` 借 `ETIMEDOUT → continue → 检查 connected_` 可靠退出，不再依赖 `shutdown` 唤醒，与 `REQ-21` 资源释放目标一致。

#### 完成报告

见同目录报告（第七轮 VERIFY PARTIAL：构建 + 结构 6/6 PASS；运行段 BLOCKED 待补跑）。

## 20261020_websocket2 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_websocket2`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing，REQ-19/AC-19 未落地）
- 涉及子工程：specs（规格资产），**不动固件代码**
- 组件现状入口：全组件

#### 原始需求（用户指令原文要点）

「把旧四文件规格 `specs/websocket2/` 迁移并重写为新聚合根五件套 `specs/specs/websocket2/`，并按当前代码实现重新对齐」；明确约束：不改任何固件/服务端代码、不删除任何文件、不编辑任何共享索引文件；必读样板为 `specs/specs/ota/`（格式、口径、纪律完全照它）；点名核实项为 REQ-19 的 `Stop()` + `enabled_` 启停门控、`Start(net, cfg)` 注入契约、退避常量 1000/30000 的真源归属、AC-6「传输层不含业务语义」边界、第六轮 REQ-20/AC-20 与 AC-12 修订，以及**逐项核实旧 spec 声称的能力哪些在码、哪些不在**。范围裁定：结构迁移 + 实现对齐；AC/UT 编号全部保留旧号原号；未落地需求保留并标注；码里有而旧 spec 未承载的能力补录新 AC。

#### 业务影响面

- **规格资产重切**：四文件 → 聚合根五件套（`spec/` 三件 + `plan/` 五件 + `tasks/` + `review/` + `.loop-state.json`）+ 本台账；REQ-1~21 → F-1~F-5 + 基线 + 工程约束（映射表在组件 spec.md 开头）；AC-1~21 原号全保留，新增 AC-22~24；TP-1~22 为迁移新建号（旧设计测试计划为散文三条，无原号可沿）。
- **口径变更点（3 处漂移 + 4 处对齐）**：① vendor 目录名统一为 `components/78__esp-ml307/`；② 启动调用点判据路径 `main/services/` → `main/ota/`；③ 首轮日志文案（`WS client connecting` / `CloudUp posted`）废止、改锚 `FW-WS: *`；④ AC-2/AC-4 由换代口径改写为现状可观测判据（编号保留、下游不断链）；⑤ AC-12/AC-20 判据收敛为"投递调用点"，注释命中不作判据；⑥ 事件枚举四态 vs 投递三态如实登记；⑦ 退避常量 1000/30000 声明为**本组件单一真源**，ota 按值对齐；⑧ REQ-19 未落地如实标注、组件状态不得置 done。
- **补录入册**：AC-22（连接执行上下文 + 任务创建失败留痕）、AC-23（四类握手请求头 + 设备标识两级回退）、AC-24（诊断日志节流/截断/二进制不记录）——三项均为已落码、旧清单零承载的现状能力，入册后成为后续改动的回归判据（尤其 AC-22/AC-23 是任何启动入口或握手改动的守门项）。
- **跨组件影响**：本组件 REQ-19 未落地是 `specs/specs/ota/` F-5 门控（其 AC-8~11）的**阻塞依赖**，三者改动集（停止能力 + ota 门控 + wifi-provisioning 不自伤断网）仍不能拆；`specs/specs/transport/` 逻辑层 `Stop()` 仅注销订阅的现状与本组件无停止能力互为印证，其收口须等本条落地。
- **不动代码承诺**：本轮仅新增规格文件，未修改任何 `.cc/.h/CMakeLists/sdkconfig`，未删除旧目录，未编辑 `specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `components/framework/ws/` 现码（`include/ws_service.h` / `ws_config.h` / `ws_events.h` / `ws_service.cc`）为传输层行为事实源，逐项 grep 核实公开入口、私有成员、退避常量初值、任务栈深、握手头、日志节流。
- U-2：`WebSocketService` **无** `Stop()`、**无** `enabled_`（公开入口六项：`Start` / `TriggerConnect` / `SetOnData` / `Send` / `SendBinary` / `OnEvent`；私有状态位仅 `auto_reconnect_` / `started_` / `reconnect_delay_ms_`）——REQ-19 未落地与 ota F-5 阻塞依赖成立的核实依据。
- U-3：`ws_events.h` 事件枚举声明四态（`kConnecting`/`kConnected`/`kDisconnected`/`kError`），实现投递点仅覆盖后三类——`kConnecting` 无投递点，故不宣称四态可用（转 tasks V3）。
- U-4：`kWebSocketEventBase` 为 `inline esp_event_base_t`，断开/错误事件载荷 `WebSocketStatusEvent` 为 POD（值语义、多订阅者安全）。
- U-5：框架 ws 模块无应用域事件符号（`kAppEventBase` 扫描为空）；C 轴翻译点在 `main/xiaozhi/xiaozhi_protocol.cc`（4 个投递点 / 3 类事件），`main/application.cc` 仅有提及这些事件的**注释文本**、无投递语句。
- U-6：vendor 副本 `components/78__esp-ml307/` 与受管目录同名、经 `components/board_qemu/idf_component.yml` 的 `override_path` 生效（`78/esp-ml307 ^3.6.6`）；`managed_components/` 未就地改。
- U-7：失败路径参数事实：`esp_tcp.cc` 内 `shutdown` 行号 < `close` 行号（DoDisconnect 体内 110→111）、`SO_RCVTIMEO` 在位、接收任务栈 `8192`、非致命错误判定含 `EAGAIN||EWOULDBLOCK||ETIMEDOUT`；`web_socket.cc` 的 `CloseTransport` 命中 5 处（4 个失败分支调用点 + 1 处定义）。
- U-8：`specs/websocket2/` 下**无 `artifacts/` 目录**，故无附件复制动作；新文档不引用任何未核实存在的外部文件（悬空引用为零）。
- U-9：构建/运行状态一律沿用旧留档，本迁移轮**未执行任何构建或运行**；旧 T7 与 T23 运行段未勾即为未验证事实。
- U-10：`specs/specs/transport/`、`specs/specs/mcp/` 并行迁移中，指向它们的新路径引用为**预指**（若其最终落点目录名不同，需由索引收口轮一并校正）。
- U-11：REQ-19 的旧文档覆盖度核实——对旧 `design.md` 全篇扫描 `Stop` / `enabled_` / `REQ-19` **零命中**（其 §1~§12 止于第五轮 REQ-18），故本条的设计口径为迁移时**首次成文**（非转录旧设计），并在组件 spec F-4 引用块与 embedded2-api §2.3 标注为"目标·未落地"。

#### 完成报告

见同目录 `20261020_websocket2_report.md`。

## 验收标准原文留档（AC-1~21，旧 `spec.md` 逐条命令原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/websocket2/plan/quickstart.md`；本节保留旧文原始命令与原始判据作追溯。`xiaozhi-esp32-embedded2/` 为工程根前缀（相对该目录书写），旧命令中的 `main/services/ota_service.cc` 与 `components/esp_ml307/` 为历史路径写法（现分别记 `main/ota/ota_service.cc` 与 `components/78__esp-ml307/`）。

- **AC-1（REQ-1）**：`cd xiaozhi-esp32-embedded2 && idf.py build` 零错误通过；`framework::NetworkDevice` 新增 `GetNetworkInterface()` 虚方法（默认 `nullptr`），`board_qemu` 的 `QemuNetworkDevice` 覆写返回 `EspNetwork`，组件依赖含 `78/esp-ml307`。
- **AC-2（REQ-2）**：`main/services/websocket_client.{h,cc}` 存在，封装连接 / 断开 / 保活 / 重连；`app::App` 持有 `ws_client_` 并在 `Init()` 中 `Start(net)`。〔**原文已废止**：第二轮上提后该目录被移除；组件现判据改为"框架服务对象在位 + 全工程无自建传输客户端符号"，编号保留〕
- **AC-3（REQ-3）**：QEMU 网络 `kNetworkUp` 后日志出现 `WS client connecting` / `WS client connected`，且建连发生在事件循环外（daemon 任务）；`kNetworkDown` 后日志出现 `WS force close`（底层 `WebSocket` 被销毁）且 `auto_reconnect_=false`。〔文案锚点现改为 `FW-WS: connecting to` / `connected` / `force close`；运行段从未补跑〕
- **AC-4（REQ-4）**：连接成功日志后紧接 `CloudUp posted`（`kCloudUp` 经总线投递）；断开后 `CloudDown posted`（`kCloudDown`）；`app::NetStateMachine` 据此更新 C 轴。〔**原文已废止**：REQ-12/REQ-20 两轮取代；组件现判据改为"C 轴真实通路 + 参与派生"〕
- **AC-5（REQ-5）**：空闲 ≥ 30000ms 时发送 WebSocket Ping 控制帧（`Ping()`），`OnPong` 刷新 `last_incoming_time_`；断线后按 1000→2000→…≤30000ms 指数退避经 `ReconnectTimerCb` 重连，全程不在持有 `mtx_` 时阻塞。
- **AC-6（REQ-6）**：`OnData` 仅把原始字节透传给 `on_data_`（默认无消费者、仅调试日志），**不含** `GetHelloMessage`/`ParseServerHello`/`BinaryProtocol2/3`/表情逻辑；grep 确认本服务无 `BinaryProtocol` / `emote` / `hello` 业务语义。
- **AC-7（REQ-7；第四轮修订）**：`url` 由调用方经 `Start(net, cfg)` 注入（框架不读 NVS；第四轮起 `SetConfig` 已取消，见 AC-15）；`url` 为空时日志 `no websocket url configured, skip connect` 且不建连。
- **AC-8（REQ-8）**：`idf.py build` 退出码 0；QEMU 联网后自动建连、`kNetworkDown` 后自动断开，无主循环卡死、无 `ws_` 重入死锁（构建 + 运行日志核验）。
- **AC-9（REQ-9）**：`components/framework/ws/` 存在（声明头 `ws/include/`：`ws_config.h`/`ws_events.h`/`ws_service.h`；实现 `ws_service.cc` 留层目录），`framework::WebSocketService` 单例；`main` 无 `websocket_client`；framework `REQUIRES` 含 `esp-ml307`。
- **AC-10（REQ-10；第四轮修订）**：`WebSocketService::Instance()` 构造期不建连接、不订阅（grep 确认 `WebSocketService()` 构造体为空）；配置注入与启动统一经 `Start(net, cfg)` 完成，调用方为网络就绪且 url 已具备者（REQ-16 / AC-17）。原「应用 `Init()` 调 `SetConfig(...)` + `Start(net)`」表述**已失效**。
- **AC-11（REQ-11）**：连接/断开/错误经 `kWebSocketEventBase` 可观测（grep 确认框架 `ws_service.cc` 仅 Post `kWebSocketEventBase`、不 Post `kAppEventBase`）；数据经 `SetOnData` 透传；`main` 订阅 `kWebSocketEventBase` 处理业务。
- **AC-12（REQ-12；2026-09-22 修订，见 REQ-20 / AC-20）**：云端事件翻译由**应用侧服务**承担 —— 现由 `main/xiaozhi` 的小智会话服务订阅 `kWebSocketEventBase`：`kConnected` ⇒ 发 hello 协商并投「连接中」、协商成功投 `kCloudUp`、`kDisconnected/kError`/协商超时投 `kCloudDown`；`application.cc` 不再承担该翻译（原 `kNetworkUp→CloudUp` demo 桩已移除）；`app::NetStateMachine` 仍据 C 轴派生 `kNetConnected`。
- **AC-13（REQ-9/10/11/12）**：`idf.py build` 退出码 0（framework 含 ws 模块、main 已瘦身）。
- **AC-14（REQ-13）**：`ws_service.cc` 的 `Connect()` 失败分支在 `auto_reconnect_` 为真时调用 `ScheduleReconnect()` 并广播 `kError`（`WebSocketStatusEvent`）；为假时只广播、不重试。运行验证：首连失败（如 DNS 抖动）后日志出现按 1000→2000→4000…（封顶 `reconnect_max_delay_ms`）间隔的周期性 `connecting to …` 重试，不再一次性终止；`kNetworkDown` 后不再有重试日志。
- **AC-15（REQ-14）**：`WebSocketService` 对外**不再有** `SetConfig`，`Start` 签名为 `void Start(NetworkInterface* net, const WebSocketConfig& cfg)` 且实现末尾调用 `TriggerConnect()`。验证（结构断言 + 构建）：
  - `grep -nE "void Start\(NetworkInterface\* [a-z_]+, const WebSocketConfig&" xiaozhi-esp32-embedded2/components/framework/ws/include/ws_service.h` 命中；
  - `grep -rnE "SetConfig" xiaozhi-esp32-embedded2/components/framework/ws xiaozhi-esp32-embedded2/main` 返回空；
  - `grep -nE "TriggerConnect\(\);" xiaozhi-esp32-embedded2/components/framework/ws/ws_service.cc` 在 `Start` 实现体内命中（首次起连由 `Start` 触发）；
  - 幂等：`Start` 实现体内 `xTimerCreate` / `EventBus::Instance().Subscribe` / `xTaskCreate` 三处调用**全部**位于 `if (!started_)` 块内（grep + 代码审查确认，重复调用不重建资源）；
  - `cd xiaozhi-esp32-embedded2 && idf.py build` 退出码 0。
- **AC-16（REQ-15）**：`TriggerConnect()` 仍为 public 且与 `kNetworkUp` 自动起连、断线重连共用同一 `ConnectAsync()`。验证（结构断言）：
  - `grep -nE "void TriggerConnect\(\);" xiaozhi-esp32-embedded2/components/framework/ws/include/ws_service.h` 命中；
  - `grep -nE "ConnectAsync\(\)" xiaozhi-esp32-embedded2/components/framework/ws/ws_service.cc` 命中 ≥ 3 处（`TriggerConnect` / `kNetworkUp` 分支 / `ReconnectTimerCallback`）。
- **AC-17（REQ-16）**：`Start` 的调用点收敛为「网络就绪 + url 已具备」之后，启动期不再空跑。验证（结构断言 + 构建）：
  - `grep -nE "WebSocketService::Instance\(\)" xiaozhi-esp32-embedded2/main/application.cc` 返回空（`App::Init()` 不再调 `Start`）；
  - `grep -nE "ws\.Start\(net_if, cfg\)" xiaozhi-esp32-embedded2/main/services/ota_service.cc` 命中，且位于 `OtaTask` 内、在 `cfg.url` 非空分支之后；〔现路径 `main/ota/ota_service.cc:209`〕
  - `cd xiaozhi-esp32-embedded2 && idf.py build` 退出码 0。
- **AC-18（REQ-18）**：`board_waveshare_amoled_175c` 的 `WifiNetworkDevice` 覆写 `GetNetworkInterface()` 返回 `EspNetwork`（非 `nullptr`）；组件 `CMakeLists.txt` 的 `REQUIRES` 含 `esp-ml307`；`idf.py build`（BOARD=waveshare_amoled_175c）退出码 0；`waveshare_devices.h` 含 `#include "esp_network.h"`。运行验证（待联调）：WiFi 板联网后 `OtaService` 不再打印 `无可用网络接口`，`network up` 之后进入 OTA 取 url 流程、`WebSocketService::Start` 经其建连，日志出现连接 / 断开事件。
- **AC-19（REQ-19，未落地·原文保留）**：`framework::WebSocketService` 增显式 `Stop()` 与 `enabled_` 门控，且不销毁框架资源（定时器 / 总线订阅 / 常驻任务）。验证（结构断言 + 运行）：
  - `grep -nE "void Stop\(\)" xiaozhi-esp32-embedded2/components/framework/ws/include/ws_service.h` 命中；
  - `ws_service.cc` 命中 `Stop()` 内 `enabled_=false` + `ForceClose()`，且 `Stop` 内**不**重置 `started_`（定时器 / 订阅 / 任务保留、可经 `Start` 复用）；`OnEvent` 的 `kNetworkUp` 分支以 `enabled_` 守卫（Stop 后不自动连）；`Start` 内 `enabled_=true`；
  - `idf.py build` 退出码 0；运行验证：调用 `Stop` 后 WS 关闭、定时器停，再 `Start` 恢复连接。
  - 〔2026-10-20 核实：第一条 grep 实测**返回空**——未落地，本条不提供可跑判据〕
- **AC-20（REQ-20）**：C 轴由会话协商结果驱动、翻译点在 `main/xiaozhi`。验证（结构断言 + 构建）：
  - `grep -nE "kCloudConnecting|kCloudUp|kCloudDown" xiaozhi-esp32-embedded2/main/xiaozhi/xiaozhi_protocol.cc` 三处各命中 ≥1（发起协商 / 协商成功 / 回落）；
  - `grep -n "kCloudUp" xiaozhi-esp32-embedded2/main/application.cc` 返回空（本类不再翻译）；〔该文件含提及 `kCloudUp` 的**注释文本**，原命令会误命中 → 现判据改 `grep -nE "AppEventId::kCloud"`，实测空〕
  - `grep -rn "kAppEventBase" xiaozhi-esp32-embedded2/components/framework/ws` 返回空（框架仍不投应用域事件，REQ-11 边界不变）；
  - `idf.py build` 退出码 0。
- **AC-21（REQ-21；第七轮）**：建连失败后 socket 与接收任务确定性释放、连续失败不进入永久不可连。验证分两段——**结构断言（自动判定）** + **运行验证（QEMU）**：
  - 结构断言：`78/esp-ml307` 已 vendor 化为工程内组件 `xiaozhi-esp32-embedded2/components/esp_ml307/`（含 `src/esp/esp_tcp.cc`、`src/web_socket.cc`、`CMakeLists.txt`、`include/`）；`grep -n "override_path" .../components/board_qemu/idf_component.yml` 命中且指向该目录——**受管组件 `managed_components/78__esp-ml307` 一律就地不改**（reconfigure / 换机会覆盖）；`grep -n "shutdown" .../esp_tcp.cc` 命中且 `DoDisconnect()` 中 `shutdown(tcp_fd_, SHUT_RDWR)` 位于 `close(tcp_fd_)` **之前**（先唤醒阻塞中的 `recv()`，再关 fd）；`grep -n "SO_RCVTIMEO" .../esp_tcp.cc` 命中（接收任务设有限接收超时，使循环可周期性检查退出条件）；接收任务创建处栈深 ≥ `8192`（原 `4096`，跑 lwIP `recv` + `std::string` 有栈溢出风险）；`web_socket.cc` 的握手**超时**分支（原仅 `return Fail(Timeout())`）在返回前显式关闭 `tcp_`，不再只靠 `WebSocket` 析构兜底；`idf.py build` 退出码 0（`BOARD=qemu`）。〔现目录名 `components/78__esp-ml307/`；4 个失败分支均已补 `CloseTransport()`〕
  - 运行验证（QEMU + 本地 `xiaozhi-esp32-server`）：制造「服务端不可用」窗口令设备**连续建连失败 ≥ 5 次**（设备侧可见 ≥5 条 `FW-WS: connect failed`）；恢复服务端后设备须在 **≤ 60s** 内自动重连成功（服务端日志出现该 `device-id` 的 `conn - Headers` 与随后的 `hello`）；上述**全过程**设备日志中 `Failed to wait for receive task exit` 出现次数为 **0**；对照反例（修复前）：该错误每次握手超时必现，且连续失败后设备长时间（分钟级）完全建不上连接。

> 新增（20261020_websocket2 补录，原文无对应条目）：**AC-22** 连接/关闭串行在自有常驻任务内、回调只投递，任务创建失败须错误级留痕且不置已初始化标志；**AC-23** 握手请求携带鉴权头（无前缀自动补 Bearer）、协议版本头、设备 id 与客户端 id 两个头（MAC 优先有线、失败回退无线）；**AC-24** 下行文本仅 debug 级记录、二进制帧不逐帧入日志、超长内容固定缓冲截断（不用动态精度格式化）。判据见组件 `plan/quickstart.md` §3。
