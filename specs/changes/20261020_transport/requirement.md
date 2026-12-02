# 逻辑网络层（Transport）/ 消息通道需求台账（合并总工单 20261020_transport）

> 本工单聚合 transport 组件（`specs/specs/transport/`）2026-09-22 ~ 2026-10-20 共 5 个原始需求轮（含 1 个立项后撤销轮）+ 1 个在码无册修复轮（追认）+ 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/transport/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_transport_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/transport/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/transport/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；旧 spec.md 各 AC 内嵌的执行命令在本台账「验收标准原文留档」节**整段照搬**，组件 spec 正文不再承载命令（真源 `specs/specs/transport/plan/quickstart.md`）。旧文件 status 自相矛盾点（front-matter done vs 引言「置 review 待复盘核验」、AC-14 项数、首工单勾态、V14/V20 勾态）以组件 `.loop-state.json` migration_note 为真源，各节原文照搬不回改。

## 20260922_transport-backfill 逻辑网络层传输抽象（REQ-1~7）

- 需求 ID：`20260922_transport-backfill`
- 创建时间：2026-09-22
- 状态：done（回补类，实现先于 spec——D1 留痕；旧文件引言残留「置 review 待复盘核验」判为陈旧文案，见组件 checklist DEC-1）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：回补类 spec——`components/framework/transport/`（`Transport` + `WebsocketTransport` + `MqttTransport`）与 `components/framework/mqtt/` 已先于本 spec 落地，反向补写
- 组件现状入口：`specs/specs/transport/spec/spec.md`（F-1 / F-2）

#### 背景 / 目标（原文留档）

老固件 `xiaozhi-esp32-embedded` 的会话协议（`WebsocketProtocol` / `MqttProtocol`）与**具体传输**（WebSocket、4G / ML307 的 MQTT）紧耦合：协议类直连 `WebSocket` 实例并自行管理连接与重连，MQTT 场景需另写一套 `MqttProtocol`，会话语义被迫重复实现。

重构工程 `xiaozhi-esp32-embedded2` 已把 WS 真实传输上提为框架能力（`specs/specs/websocket2` 的 `framework::WebSocketService`），会话语义落在 `main/xiaozhi`（`specs/specs/xiaozhi-service`）。但两者之间仍缺一层：**上层会话服务仍然要「知道」自己跑在 WebSocket 上**。

本 feature 目标：在框架层补一层**逻辑网络层抽象**，把「真实传输（WS / MQTT）」与「会话语义」解耦 —— 上层只面向统一接口编程，切换传输通道时会话层零改动。

#### 范围（原文留档）

- 在范围内：逻辑网络层接口（启动/停止监听、文本与二进制发送、收数回调、状态变化回调）；传输状态上送（连接中/已连接/已断开/错误）；WebSocket 通道适配器；MQTT 通道适配器（可占位）；作为**框架能力**落地（板级无关），供应用侧会话服务注入使用。
- 不在范围内（非目标，防蔓延）：连接生命周期（建连/心跳控制帧保活/指数退避重连/网络耦合）——由既有真实网络层（`framework::WebSocketService` 等）承担；小智会话语义（hello 协商/音频帧编解码/业务 JSON 分发/表情）——属 `specs/specs/xiaozhi-service`；OTA 与连接参数获取（url/token）——属 `specs/specs/ota`；MQTT 真实服务的功能实现（连接/订阅/QoS）——本轮仅占位，待 4G 板落地。

#### 原始需求（原文留档）

- **REQ-1（传输通道可替换）**：会话服务须能通过**统一的逻辑网络层接口**收发数据，**不感知**底层是 WebSocket 还是 MQTT；切换传输通道时会话层代码零改动。
- **REQ-2（状态与数据上送）**：逻辑网络层须把真实网络层的连接状态（连接中 / 已连接 / 已断开 / 错误）与收到的原始数据（区分文本帧与二进制帧）上送给上层会话服务。
- **REQ-3（不负责连接生命周期）**：逻辑网络层**不得**自行建连、保活或重连 —— 真实连接生命周期由既有真实网络层服务管理；逻辑层只做「绑定真实传输 + 启动监听」。
- **REQ-4（WebSocket 适配器）**：须提供 WebSocket 通道的适配器，把 WS 真实服务的收数与连接事件翻译为逻辑网络层的数据回调与状态上送。
- **REQ-5（MQTT 适配器预留）**：须预留 MQTT 通道适配器（4G / ML307 场景），接口形态与 WebSocket 适配器对齐；本轮可为空实现占位，但接口须就位。
- **REQ-6（框架归属与解耦）**：该抽象属**框架层能力**（板级无关），**不含**任何小智业务语义（协商报文 / 音频帧 / 会话标识 / 表情等）；不依赖应用侧模块、不读 NVS、不依赖应用全局单例。
- **REQ-7（可构建且不破坏既有边界）**：引入本抽象后工程须零错误编译通过；既有真实传输层（`framework/ws`）与应用层（`main/xiaozhi`、`main/application.cc`）的边界不被破坏。

> 后续修订：REQ-6 的「不含 hello 语义」在 2026-10-18 边界修订中显式收窄——但收窄落点是**消息通道层**（REQ-17~22），传输抽象层（F-1）口径不变（AC-5 判据仍全量适用）。REQ-2 四态上送的目标口径与 WS 适配器两态翻译现状之差登记为观察项（embedded2-api 偏差⑧）。

#### 完成报告

见同目录 `20261020_transport_report.md`（回补轮结构断言 AC-1~7 全绿；2026-10-20 迁移轮 grep 复跑 PASS）。

## 20261016_envelope 固定信封消息通道 + 按 type 订阅分发（REQ-8~12）

- 需求 ID：`20261016_envelope`
- 创建时间：2026-10-16
- 状态：done（实现轮 VERIFY 全 PASS）
- 涉及子工程：xiaozhi-esp32-embedded2
- 配套同源追加：`specs/specs/xiaozhi-service` REQ-45~48、`specs/specs/ota` REQ-14、`specs/specs/clock-theme` F-11 / AC-16
- 组件现状入口：`specs/specs/transport/spec/spec.md`（F-3 / F-4 + 基线 AC-14/AC-15）

#### 触发意图（原文留档）

上行报文格式由「session_id + type + 业务字段平铺」重新规划为固定信封 `{session_id, type, payload}`，下行固定为「binary 或 `{type, payload}`」；收发改由**框架层统一承载**，传输装配点由小智应用移到 OTA，并支持**多个应用按 type 订阅**不同消息。

#### 原始需求（原文留档）

- **REQ-8（固定信封上行）**：系统须把发往服务端的**文本消息**统一封装为固定信封 `{session_id, type, payload}`：信封组装由框架层完成，发送方只提供消息类型与业务载荷（payload），不再自行拼接会话标识与信封字段；会话标识（session_id）由框架层统一持有，经显式设置后在每条上行报文中自动携带（未协商时为空串）。
- **REQ-9（固定格式下行与按 type 分发）**：系统须把收到的下行数据固定解释为两类：① **binary** —— 原样转交二进制消费者（音频等，不做业务解释）；② **文本 JSON** —— 解析出 `type` 与 `payload`，按 `type` 分发给该类型的订阅者。同一 `type` 须支持**多个订阅者**（各自均收到一份）；无订阅者的类型安全忽略（可观测）。订阅者收到的载荷即消息的 payload 部分；对不含 payload 字段的旧格式消息，须回退为整条消息透传（兼容既有服务端，不丢字段）。
- **REQ-10（传输装配点移至云端配置服务）**：逻辑传输实现（WebSocket 适配器等）的创建与注入须由 **OTA / 云端配置服务**完成（其取得连接参数后创建传输并注入消息通道、启动监听），成为传输生命周期的唯一装配点；小智会话应用**不得**再创建或持有传输实例，收发一律经消息通道。OTA 未取得连接参数（不建连）时，消息通道不得发起任何发送。
- **REQ-11（通道边界不含具体业务语义）**：消息通道层只承载「信封编解码 + 按 type 分发 + 会话标识持有」机制，**不得**包含具体小智消息类型名（listen / tts / hello 等）与音频帧编解码语义；二进制帧的解封与内部类型（hello / ping）消化仍归小智会话协议层。
- **REQ-12（通道可测）**：信封编解码与按 type 分发逻辑须为零依赖纯逻辑，可在宿主机环境以单元测试自动判定（信封字段完整 / 双模解析 / 多订阅者均收到 / 无订阅者忽略 / 会话标识自动携带），测试纳入工程既有宿主机自动化门禁。

> 后续修订：REQ-11 中「不得含 hello」与 REQ-6 同源条款在 2026-10-18 边界修订中显式收窄（保留类型例外，AC-12 判据两轮改写）；REQ-10 装配点上移实质取代首轮 AC-6「应用侧服务类装配」判据（迁移轮偏差⑦按现码对齐）。

#### 追加轮 changelog（原文留档）

- 2026-10-16：同源追加 REQ-8~REQ-12。用户拍板重新规划收发报文格式（详见触发意图）；边界裁定：通道层只做「信封编解码 + type 分发 + session_id 持有」机制，不含具体小智 type 名与音频帧编解码（REQ-11，音频帧解封与 hello/ping 消化仍归 xiaozhi-service）。status：review → implementing。
- 2026-10-16：实现轮 VERIFY（全 PASS）。host 门禁 `cmake -S test/message` 退出 0（AC-8/9/10，2 ctest 全绿）；`cmake -S test/clock` 退出 0；`idf.py build` 退出 0（AC-7/13）；grep 结构断言 AC-11/12 全绿（装配点唯一在 OTA、通道层零小智语义）；AC-14 L2 启动链路 11 项中 9 项 PASS（本次改动相关全 PASS），2 项数字人渲染断言 FAIL 经 `git diff --stat` 核证为**既有遗留缺陷**（关联已知 QEMU 渲染异常 + 堆损坏），非本轮回合回归，建议另开 spec 修复；既有 `test/xiaozhi`（2/2）、`test/digital_human`（13/13）不回归。status：implementing → done。

## 20261017_voice-channel-retraction 语音通道分发/仲裁（拟 REQ-13~19，撤销不采纳）

- 需求 ID：`20261017_voice-channel-retraction`
- 创建时间：2026-10-17
- 状态：已撤销（立项当日评审撤销，**无代码改动**，三分文件增量全部回撤）
- 组件现状入口：无（撤销内容不作为组件需求承载；裁定理由的**效力边界**由 F-5 非目标清单与 `specs/specs/xiaozhi-service` 互斥口径承载）

#### 撤销记录（原文留档）

曾提出「语音通道按类型分发 / 监听」（拟 REQ-13~19），意图解决多应用（对话/闹钟/睡眠播报）共用一套播放出口时的占用门控与通知归属问题。经评审**撤销**，最终结论（用户拍板）：**互斥由应用端承担，底层不引入通道 / 令牌 / 仲裁机制** —— `framework::CodecDevice` 保持纯粹的能力抽象，`Write` 来了就写，不认识调用者、不做占用门控；同一时刻是否只有一个应用在播由应用层自行协调（`AppManager` 的前台唯一性已提供互斥基础）。

撤销理由（评审要点，供后续复用，避免重复提出）：
1. **回调冗余** —— 谁调用 `Write` 谁就知道何时开始/播完，机制层把这些事件回传给调用者是凭空造的回环；调用者真正不可自察的只有「我的写入权没了」；
2. **纯串行不可行** —— 队首阻塞（一个流不释放则整队卡死），且语音有时效：晚播 ≠ 晚，是错（「现在 8 点整」晚 40 秒播出即为错误信息），紧急语音（闹钟/对话回应）无法接受排队；
3. **过度设计** —— 抢占优先级表、队列、过期清理都是为「尚未存在的第二个使用者」提前固化；
4. 落点争议未收敛 —— 机制放 `components/framework/voice/` 还是并进 `device/codec.h`（设备层纪律要求设备只表达硬件事实）两难，说明抽象尚未站稳。

本轮三分文件的增量（拟 REQ-13~19 / design §5 / AC-16~23）已全部回撤，无代码改动，spec 宣布恢复 2026-10-16 的 `done` 状态。若将来第二个使用者（如闹钟）真实落地且出现实际混叠，再按彼时的真实约束重新评估。

> 迁移注：该「恢复 done」宣布与随后 2026-10-18 重新立项（done→implementing→done）构成连贯轨迹而非状态矛盾（核实结论见组件 `.loop-state.json` migration_note ⑤ 邻近条目）。

## 20261018_audio-multicast 下行语音按类型多播分发（REQ-13~16）

- 需求 ID：`20261018_audio-multicast`
- 创建时间：2026-10-18
- 状态：done（V9~V13 PASS；V14 运行条件项 SKIPPED）
- 涉及子工程：xiaozhi-esp32-embedded2 + xiaozhi-esp32-server（本轮 `subprojects` 追加服务端，跨子工程）
- 组件现状入口：`specs/specs/transport/spec/spec.md`（F-5 + 基线 AC-21）

#### 触发意图与边界（原文留档）

下行语音目前**只有一个固定消费者**（小智协议层），其它应用（闹钟/睡眠播报等）无法接收属于自己的那路语音。需要把「下行语音给谁」从独占改为**按类型多播分发**：传输层收到语音后按类型交给对应监听者，由监听者自行决定如何播放。

边界（承接 2026-10-17 的撤销）：**只做分发，不做仲裁** —— 谁有权播放、能否两路并存、播完通知谁，均由应用端自行协调，不在本 spec 范围内；已撤销的令牌/抢占/回调机制不复辟。

#### 原始需求（原文留档）

- **REQ-13（下行语音按类型多播分发）**：系统须能把收到的下行语音（二进制音频帧）按类型分发给该类型的**多个监听者**（各自收到一份），使不同应用可分别接收属于自己的那路语音；不得再由单一固定消费者独占下行语音。
- **REQ-14（类型标识随帧携带 + 兼容回落）**：语音的归属类型须**随帧自携带**，使多路语音交错下行时仍能逐帧正确归位；对不含类型标识的既有帧格式（未协商/裸流），须回落到默认监听者，保证既有链路行为不退化。类型标识的取值由监听方注册声明，机制层**不内置**任何业务名称（对齐 REQ-11）。
- **REQ-15（无监听者安全丢弃 + 可测）**：类型未注册或无匹配监听者时，系统须安全丢弃并可观测，不崩溃、不阻塞、不产生错投；类型标识的提取与分发判定须为零依赖纯逻辑，可在宿主机环境以单元测试自动判定（对齐 REQ-12）。
- **REQ-16（跨子工程帧格式成对演进与版本协商）**：帧格式的构造方与解析方分属不同子工程，须**成对演进**并经版本协商启用；任一侧未协商/未升级时须按既有格式工作，保证单侧升级不断联、既有设备与既有服务端组合不受影响。

#### 范围补充（原文留档）

- 在范围内：下行语音的多播分发、类型标识的携带与提取、兼容回落、纯逻辑可测、两侧帧格式契约与版本协商。
- 不在范围内（非目标）：播放仲裁/互斥/优先级抢占/播放状态回调（**互斥由应用端承担**，2026-10-17 已撤销）；音频解码与硬件播放实现（归既有音频链路）；具体应用的业务规则（闹钟何时响、睡眠播什么）；多路语音并行混音（分发不等于混音）；语音内容的产生方式（本地合成/云端合成）。

#### 追加轮 changelog（原文留档）

- 2026-10-18：重新立项（**仅「分发」部分**，REQ-13~16）。承接撤销条目：撤销的是**仲裁/令牌/回调**（互斥归应用端），但「下行语音该给谁」的问题独立存在且未解决 —— 当前下行语音被单一固定消费者独占，其它应用接不进属于自己的语音，故分发需求重新成立。事实核查（修正前一轮的误判）：WS 路径服务端**当前直接发送裸 Opus 包**（`sendAudioHandle.py` 内 `websocket.send(opus_packet)`，仅 MQTT 网关路径另走带时间戳封装）；设备端已存在 v2/v3 帧头解析但 WS 路径未启用。故「帧内带类型」**不是改既有帧格式**，而是启用/新增一种带类型标识的帧格式 —— v2 有 4 字节、v3 有 1 字节 `reserved` 可直接承载类型标识（`type` 字段 0=OPUS / 1=JSON 语义不变），两侧（embedded2 + server）成对演进并经版本协商启用。`subprojects` 追加 `xiaozhi-esp32-server`。status：done → implementing。

## 20261018_hello-handover 会话协商握手下沉连接承载层（REQ-17~22）

- 需求 ID：`20261018_hello-handover`
- 创建时间：2026-10-18
- 状态：done（V15~V19 PASS；V20 运行条件项 SKIPPED）
- 涉及子工程：xiaozhi-esp32-embedded2 + xiaozhi-esp32-server
- 配套同源追加：`specs/specs/mcp` REQ-11~17（工具清单随握手上报 + 服务端按 device_id 缓存）；`specs/specs/xiaozhi-service` 边界回写（其 AC-6/12/45/46 于 `20261018_hello-handover` 变更日志改写——hello 职责移交）
- 组件现状入口：`specs/specs/transport/spec/spec.md`（F-6 + 基线 AC-27）

#### 触发意图与用户裁定（原文留档）

现行会话协商（hello）由上层会话应用在「开音频通道」时触发，等于把**连接层的握手**当成一个应用动作：每次会话都绕应用层兜一圈，且连接期的本机能力信息（如 MCP 工具清单）没有一个自然的承载点，只能在握手之后再单开一次请求-响应去索取。

用户裁定（2026-10-18）：**hello 属连接/传输握手，不属应用会话**；连接建立即发，由消息通道层（`framework/message`）承载；MCP 工具清单随该报文同步上报，不再另走一次索取往返。

**边界修订（重要）**：本增量**显式修订** REQ-6 / REQ-11 中「不得含 hello 语义」的既有条款 —— hello 的**触发时机、承载与封装**改归连接承载层，其各**业务字段的语义与取值**仍属各自归属方（音频参数属连接配置，工具清单内容属 `specs/specs/mcp/`）。随之，`spec.md` 中 AC-5 / AC-11 的「该目录内零 hello」grep 判据已失效，须在设计阶段同步改写（勿留自相矛盾的门禁）。

#### 原始需求（原文留档）

- **REQ-17（连接建立即握手）**：系统须在**传输连接建立之时**由承载连接的层自动发起会话协商报文，既不要求、也不允许上层应用再把发 hello 当作自己的动作来触发。
- **REQ-18（每条连接恰好一次）**：一条连接的生命周期内协商报文须恰好发出一次；重连即重新协商。既有「协商超时未获响应 ⇒ 会话回落」的兜底语义须继续保持且不退化。
- **REQ-19（载荷多源注入，组装归连接层）**：协商报文须能同时承载多个归属方提供的信息（连接层自持的传输/音频参数，以及由其它归属模块提供的能力清单等），由承载发信的层统一组装为**一条**报文发出；任一提供者缺席时报文仍须成立（缺项即不带），不得因此不发、错发或阻塞连接。
- **REQ-20（握手结果在连接层闭环）**：服务端的协商响应（会话标识、服务端侧参数）须由同一层接收、解析并持有，作为后续上行报文自动携带会话标识的前提；上层只消费「会话已就绪 / 已回落」的结果，不再直接接收 hello 类型的下行报文。
- **REQ-21（横向契约不变，对端未升级不断联）**：协商报文的**字段契约**（字段名、取值、层级）须与既有实现完全一致，使既有服务端在未做任何配套升级时仍能正常完成协商；承载方变化不构成改变线上报文格式的理由（对齐 REQ-16）。
- **REQ-22（纯逻辑可测）**：协商报文的组装（含多源注入与缺席容错）与响应解析（会话标识、服务端参数提取）须为零依赖纯逻辑，可在宿主机环境以单元测试自动判定（对齐 REQ-12）。

> 后续修订：REQ-18 于实现期精确化为「**一次协商发起恰好一条**」+ 按需重协商（D6-C：StopChat 再唤醒场景连接未断但需重协商，服务端只对新协商回 hello）；REQ-19 的异常容错口径改值防御（D6-A：固件 `-fno-exceptions`，provider 契约不得抛异常）。

#### 范围补充（原文留档）

- 在范围内：握手的触发时机与承载层变更、载荷多源注入机制、握手响应的解析与持有、超时回落语义保持、两端的字段契约不变、纯逻辑可测。
- 不在范围内（非目标）：协商字段本身的含义与取值如何决定（仍归既有会话语义 spec，本次只换承载方）；工具清单的内容、格式语义与服务端如何缓存复用（归 `specs/specs/mcp/`）；连接生命周期、心跳保活与重连退避（归既有真实网络层/websocket2）；MCP 服务的注册/激活/调用语义（归 `specs/specs/mcp/`）；下行按 type 分发与按 route 多播分发的既有机制改造（本轮另一增量 REQ-13~16，独立编号并行推进）。

#### 追加轮 changelog（原文留档）

- 2026-10-18：同源追加 REQ-17~REQ-22（见触发意图）。**边界修订**：原 2026-10-16 边界裁定（REQ-6/REQ-11「通道层不含 hello 语义」）在本增量范围内显式收窄；AC-5/AC-11 的「零 hello」grep 判据随之改写（落点为消息通道层的 AC-12 两轮修订）。排期：用户拍板与 REQ-13~16（下行语音多播）**并行同轮**推进，tasks.md 内分区编号、verify 分别出报告，不得共用一条判定链。配套同源追加见上。status 保持 implementing。
- 2026-10-18（VERIFY，REQ-17~22 实现轮）：host 门禁 `test/message` 4/4 ctest 全绿（13 用例，含 4 个新握手用例：AC-22 连接即发不经应用层 / AC-23 每协商一次一条 / AC-24 多源注入与缺席容错 / AC-25 握手响应通道层闭环）；`idf.py build` 退出 0；grep 结构断言全过（AC-12 修订判据三条 + 协议层零残留）；服务端 pytest 全量 141 passed（AC-26②）；回归：`test/xiaozhi` 2/2、`test/digital_human` 13/13、`test/message`、`test/mcp` 全绿；L2 启动链路 12 项断言 10 PASS，2 项渲染断言 FAIL 与 2026-10-16 记录同一两项、经 git diff 核证与本轮零交集 ⇒ 既有遗留（数字人渲染，建议另开 spec）；运行验证 `SKIPPED(server-unreachable)`。实现偏差 D6-A~D6-E 已回写 design §6.9。另：REQ-13~16（下行语音多播）本轮补齐 V13 回归（10/12 同上遗留口径）与 V14 `SKIPPED(server-unreachable)`，该增量验证闭环。status：implementing → **done**。下轮目标：① 服务端可达时补 QEMU 联调（V20/V14）；② 数字人渲染遗留 2 项另开 spec 修复。

## 「咔咔声」修复轮（在码无册 · 迁移轮追认补录，无原需求 ID）

- 需求 ID：（无——本轮立项时未走工单流程，2026-10-20 迁移对齐核实追认）
- 涉及子工程：xiaozhi-esp32-embedded2 + xiaozhi-esp32-server
- 组件现状入口：`specs/specs/transport/spec/spec.md`（F-5 / **AC-28**）、`plan/embedded2-api.md` §4.2 偏差⑨、`review/review.md` 修复轮节

#### 事实（按码与测试追认留档）

曾存在缺陷：设备端以数值意图探测服务端 hello 响应中的音频路由能力声明（数值 1 亦判真），未协商/畸形场景下 v3 帧头被当作 Opus 净荷解码、音频首字节被误读为帧头字段 ⇒ 播放「咔咔」噪声。修复：新建 `json_util`（字段**类型精确**提取，`JsonGetBool` 只认布尔字面量），设备端启用带类型头格式的**唯一依据**改为服务端 hello 响应的**布尔字面量声明**（`audio_route: true`），并新增第 5 个 host 测试程序 `json_and_frame`（6 用例回归链：布尔/数值判定差异 → 真实 hello 协商 → 剥头净荷 → OnBinary 协商 vs 裸流）。旧 requirements/spec/design/tasks/loop-state **均无该轮任何记载**（全 spec grep 零命中），修复日期以 git 史为准。

#### 处置

迁移轮以 **AC-28 / TP-9 / 偏差⑨** 补录承载；不虚构该轮 VERIFY 数字；历史 ctest 程序数演进（2→4→5）归因登记。

## 20261020_transport 结构迁移 + 实现对齐

- 需求 ID：`20261020_transport`
- 创建时间：2026-10-20
- 状态：done（迁移轮闭环；未闭环条件项转组件 tasks V-a~V-e）
- 涉及子工程：xiaozhi-esp32-embedded2 + xiaozhi-esp32-server
- 组件现状入口：`specs/specs/transport/` 五件套全量（本台账即其需求留档侧）

#### 用户指令（原文留档）

「按新spec规范，将ota、mcp、transport、websocket2重写」——范围裁定为**结构迁移 + 实现对齐**：正文=现状；spec 与代码漂移按代码修正并记入 api 文档「偏差与对齐记录」；spec 内有、代码无的需求保留并如实标注「未落地」；代码内有、spec 无的能力以新增 AC 补录（编号只前向追加）。旧 REQ/AC 编号一律保留原号，REQ→F 映射表置顶，正文按能力域重切、AC 就近挂载。

#### 业务影响面

| 影响对象 | 影响 | 处置 |
| --- | --- | --- |
| `specs/specs/ota/` | AC-15 装配点同源链（2026-10-16 同源 PASS） | 交叉引用改指 `specs/specs/transport/spec/spec.md` AC-11/F-4；不双写 |
| `specs/specs/xiaozhi-service/` | 其 AC-6/12/45/46 已随 `20261018_hello-handover` 回写；AC-47 与本报告 AC-11 同源 | 口径一致性核对完成；消费侧主册在其、承载侧主册在本组件 |
| `specs/specs/mcp/` | REQ-11~17 工具随握手上报，依赖本组件 provider 注入机制 | 内容语义归 mcp 主册；本组件只承载传输面 |
| `specs/specs/websocket2/` | 连接生命周期边界（REQ-3 非目标）；迁移并行进行中 | 引用预指 `specs/specs/websocket2/`（已核实在位） |
| `specs/specs/clock-theme/` | F-11/AC-16 按 type 订阅联动 | 引用改新路径 |
| `specs/specs/specs.md` / `changes.md` / `README.md` / 旧 `specs/transport/` | 索引与旧目录处置 | **主会话执行**（本迁移 agent 无该权限范围，登记 tasks T24） |

#### 假设与边界（U-x）

- **U-1 现码为事实源**：全部对齐结论以 2026-10-20 工作区代码 + grep 复跑为据；构建/测试不重跑、历史数字按轮归档。
- **U-2 在码无册按码补录**：修复轮与各现状能力（AC-28/29）按码与用例补录，日期归因以 git 史为准，不虚构轮次。
- **U-3 双记口径一致**：服务端拍平等跨册行为以对应主册为准（xiaozhi-service REQ-48 / mcp REQ-12~20），本台账仅归档 transport 视角。
- **U-4 并行迁移预指**：websocket2/mcp 迁移并行进行中，新路径已核实在位，引用有效；若其终态路径变化由主会话索引统一校订。
- **U-5 artifacts 复制核实**：`hello-envelope-example.json` 原文件存在性已核实，逐内容复制至 `specs/specs/transport/artifacts/`（仅 `_comment` 路径指向更新为新路径，样例数据未动）。

## 验收标准原文留档（AC-1~27，旧 spec.md 逐条含命令原文，按轮照搬）

> 以下为旧 `specs/transport/spec.md` 全文验收条目的**原文留档**（含验证命令——新结构中命令唯一真源为组件 `plan/quickstart.md`，本节仅作历史追溯，不作执行依据）。AC-28/29 为迁移轮新增，无「原文」可留，判据见组件 spec.md。

### 首轮（2026-09-22，AC-1~7）

- **AC-1（绑 REQ-1, REQ-2, REQ-6）**：`components/framework/transport/include/transport.h` 定义 `Transport` 抽象（`Start` / `Stop` / `SendText` / `SendBinary` / `SetOnData` / `SetOnStateChange`）与 `TransportState`（`kConnecting` / `kConnected` / `kDisconnected` / `kError`）。验证：`grep -nE "class Transport|SendText|SendBinary|kConnected" components/framework/transport/include/transport.h` 命中。
- **AC-2（绑 REQ-3）**：本层**不自建连接** —— `grep -rnE "xTimerCreate|esp_websocket|Connect\(|TriggerConnect" components/framework/transport` **返回空**（物理连接由真实网络层既有机制发起）。验证：该 grep 返回空；构建退出码 0。
- **AC-3（绑 REQ-4）**：`WebsocketTransport` 为 WS 适配器 —— `include/websocket_transport.h` 命中 `class WebsocketTransport` 与 `Subscriber`；`websocket_transport.cc` 订阅 `kWebSocketEventBase` 并转译 `TransportState`。验证：`grep -nE "WebsocketTransport|kWebSocketEventBase|TransportState" components/framework/transport/include/websocket_transport.h components/framework/transport/websocket_transport.cc` 命中。
- **AC-4（绑 REQ-5）**：`MqttTransport` 接口就位（可占位）—— `include/mqtt_transport.h` 命中 `class MqttTransport` 与收发覆写方法。验证：`grep -nE "class MqttTransport|SendText|SendBinary" components/framework/transport/include/mqtt_transport.h` 命中。
- **AC-5（绑 REQ-6）**：抽象**不含业务语义** —— `grep -rnE "hello|BinaryProtocol|session_id|emote|audio_params" components/framework/transport` **返回空**。验证：该 grep 返回空。
- **AC-6（绑 REQ-1）**：装配注入 —— 由**应用侧服务类**完成，`main/xiaozhi/xiaozhi_service.cc` 命中 `std::make_unique<framework::xiaozhi::WebsocketTransport>()`；`main/application.cc` 只做装配（`grep -n "xiaozhi_svc_.Start" main/application.cc` 命中），不直接出现 `WebsocketTransport`。验证：上述 grep 命中；构建退出码 0。
- **AC-7（绑 REQ-7）**：`cd xiaozhi-esp32-embedded2 && idf.py build` 退出码 0。验证：构建退出码 0。

### 2026-10-16 增量（AC-8~15）

> 验证方法（通用）：host 纯逻辑门禁（秒级，无需 IDF/QEMU）：`cmake -S test/message -B /tmp/msg_wire && cmake --build /tmp/msg_wire -j"$(nproc)" && ctest --test-dir /tmp/msg_wire --output-on-failure`（Unity 汇总行 FAIL 计数为 0 方判通过；断言一律指向**产出值**，禁止以过程日志作判据）；固件构建 `cd xiaozhi-esp32-embedded2 && idf.py build` 退出码 0；grep 结构断言相对工程根 `xiaozhi-esp32-embedded2/` 执行；运行验证（服务端可达时，条件项）：QEMU 自启实例用 5590–5599 段端口（禁占用户 5555/5557），或用户侧 5557 复核；服务端不可达记 `SKIPPED(server-unreachable)`，不判 FAIL。

- **AC-8（绑 REQ-8）**：信封构造字段完整且顺序固定 —— host 单测断言：`BuildEnvelope("sid-1", "listen", R"({"state":"start","mode":"auto"})")` 产出 `{"session_id":"sid-1","type":"listen","payload":{"state":"start","mode":"auto"}}`；session_id 为空串时输出 `"session_id":""`；type 含 `"` 时转义为 `\"`（如 `a"b` → `"a\"b"`）；payload 原样嵌入不二次转义（嵌套对象/中文逐字节保留）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-9（绑 REQ-9）**：下行双模解析 —— host 单测断言：① 新格式 `{"type":"tts","payload":{"state":"start"}}` ⇒ `type=="tts"` 且 `payload=={"state":"start"}`；② payload 嵌套括号（如 `{"payload":{"a":{"b":1}}}`）完整提取到配对闭括号，不多不少；③ 旧平铺 `{"type":"tts","state":"start","session_id":"x"}` ⇒ `type=="tts"` 且 payload 为整条消息；④ 空格变体 `{"type": "ping"}` ⇒ `type=="ping"`（容忍冒号/值两侧空格）；⑤ 无 type 且无 payload 的对象 ⇒ 返回 false（安全忽略，不崩溃）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-10（绑 REQ-9）**：按 type 多订阅者分发 —— host 单测（替身 Transport 驱动 `MessageChannel`）：① 同一 type 注册两个订阅者，收数后**两者均收到**同一 `IncomingMessage`（值拷贝，字段一致）；② 不同 type 的订阅者互不串扰；③ 无订阅者的 type 分发不崩溃、不回调；④ `Subscribe` 返回 id > 0，`Unsubscribe(id)` 后该订阅者不再收到；⑤ 未装配传输时 `Send` 返回 false（不崩溃）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-11（绑 REQ-10）**：传输装配点在 OTA —— `grep -nE "MessageChannel|WebsocketTransport" main/ota/ota_service.cc` 命中（OTA 创建传输并注入通道）；`grep -rnE "WebsocketTransport|MqttTransport|unique_ptr<framework::xiaozhi::Transport" main/xiaozhi main/application.cc` **返回空**（小智与应用入口不再创建/持有传输实例）。判据口径说明（实现期修正，见 design D3）：小智协议层仍引用状态枚举 `TransportState`（通道转发的四态，design §4.5），故判据须精确到"是否创建/持有传输实例"，不能用宽泛的 `xiaozhi::Transport`（会把 TransportState 误判为持有传输）。验证：上述 grep；`idf.py build` 退出码 0。
- **AC-12（绑 REQ-11；2026-10-18 修订）**：通道层不含小智业务语义 —— `grep -rnE "listen|tts|stt|\"llm\"|mcp|emote|BinaryProtocol" components/framework/message` **返回空**（`session_id` 为信封字段名，REQ-8 明确由框架持有，允许命中）；**`hello` 及其契约字段为显式例外**（REQ-17：会话握手下沉本层，成为保留类型；REQ-21：`audio_params` 是 hello 的必填契约字段，承载方变化不构成改字段名的理由）：`grep -rn "\"hello\"" components/framework/message` 仅命中保留类型常量定义一处（`kReservedHelloType`），不得出现第二处小智类型字面量；`grep -nE "BuildEnvelope|ParseEnvelope|Subscribe|Send\(|AddHelloProvider|SetOnHelloAck|SendHello" components/framework/message/include/message_channel.h` 命中（通道接口就位，含本增量新增握手接口）。验证：上述 grep；`idf.py build` 退出码 0。
- **AC-13（绑 REQ-12）**：host 门禁可自动判定 —— `test/message/` 存在且 `cmake -S test/message -B /tmp/msg_wire && cmake --build /tmp/msg_wire && ctest --test-dir /tmp/msg_wire` 退出码 0；`components/framework/message/message_envelope.cc` 零 ESP 依赖（`grep -nE "esp_log|esp_err|esp_timer|event_bus" components/framework/message/message_envelope.cc` 返回空）。验证：上述命令退出码 0 + grep 返回空。
- **AC-14（绑 基线（跨功能性））**：运行时稳定与不破坏既有链路 —— `idf.py build` 退出码 0；`test/boot/run_boot_test.sh` 退出码 0（L2 启动链路 12 项断言：零 abort / 零重启循环）；既有 `test/xiaozhi`、`test/digital_human` host ctest 不回归（退出码 0）。验证：上述命令退出码 0。本轮 VERIFY（2026-10-16）：`idf.py build` 退出 0；`test/boot/run_boot_test.sh` 经重建 flash 镜像后运行，12 项断言中 9 项 PASS（零 abort / 零重启循环 / 单轮启动 / 主轴迁移 / PSRAM / 主题加载 / 无子模块失败 / 无 ORGANS 失败 / emotion_organs 初始化 / OTA 未用不可达地址），2 项渲染断言（数字人接管画面、渲染循环首帧）FAIL——经 `git diff --stat` 核对**本次改动文件清单不含任何渲染/数字人渲染器/渲染状态机代码**，且运行日志零崩溃，判定为**既有遗留缺陷**（关联已知 QEMU 数字人渲染异常 + 堆损坏，非本轮回合回归）；既有 `test/xiaozhi`（2/2）、`test/digital_human`（13/13）host ctest 不回归。该 2 项建议另开 spec 修复，不在本轮回合范围内。（注：同轮 changelog 实录为「11 项中 9 PASS」，「12 项」口径出现于 2026-10-18 轮——不一致留档组件 `.loop-state.json`。）
- **AC-15（绑 REQ-8 / REQ-9 / REQ-10，运行验证，服务端可达时）**：QEMU 启动后日志出现 OTA 装配链路（ota 注入 ws 配置 → 创建传输 → 通道启动）→ `hello` 经信封发出（含 `session_id`/`type`/`payload` 三字段）→ 服务端 hello 回来 ⇒ 会话就绪；服务端下发一条业务消息时对应 type 的订阅者被驱动（应用日志可见）。验证：服务端可达时观察 QEMU 日志；不可达记 `SKIPPED(server-unreachable)`。

### 2026-10-18 增量 A · 语音多播（AC-16~21）

> 验证方法（本增量）：host 纯逻辑门禁（路由解析与分发用例并入既有 `test/message`）：`cmake -S test/message -B /tmp/msg_wire && cmake --build /tmp/msg_wire -j"$(nproc)" && ctest --test-dir /tmp/msg_wire --output-on-failure`（断言指向**产出值 / 分发记录**）；服务端门禁：`cd xiaozhi-esp32-server && python -m pytest -q` 退出码 0（帧头构造纯函数断言）；固件构建；grep 结构断言；回归门禁：既有 `test/xiaozhi`（2/2）、`test/digital_human`（13/13）host ctest 退出码 0，L2 启动链路 `test/boot/run_boot_test.sh`（12 项断言：零 abort / 零重启循环）；运行验证（条件项）：QEMU 自启用 5590–5599 段端口（禁占 5555/5557），服务端不可达记 `SKIPPED(server-unreachable)`，不判 FAIL。

- **AC-16（绑 REQ-13）**：下行语音按类型多播分发 —— host 单测断言：① 同一 `route_id` 注册两个监听者，收数后**两者均收到**同一帧（字节一致）；② 不同 `route_id` 的监听者互不串扰（各只收自己的帧）；③ 分发不再由单一消费者独占（同一 route 多监听者成立）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-17（绑 REQ-14）**：类型标识随帧携带且交错不串 —— host 单测断言：① 带 `route_id` 的帧按帧头归位，帧序列 A/B/A/B 交错到达时两个监听者各自收到**属于自己那两帧**（顺序与内容均正确）；② 裸流 / 未协商（无帧头）⇒ 回落 `route_id=0` 的默认监听者，行为与既有单一消费者等价；③ 帧头字段解析正确（`type` / `route_id` / `payload_size` 网络序，payload 边界准确）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-18（绑 REQ-14）**：机制层零业务字面量 —— `grep -rnE "alarm|sleep|clock|chat|tts|stt" components/framework/message` **返回空**（`route_id` 为抽象编号，业务名由监听方注册时自持；沿用 AC-12 / REQ-11 同源口径。判据**不含** `xiaozhi` 一词：本层合法使用 `framework::xiaozhi::Transport` 命名空间，宽判据会造成误伤，与 AC-11 的口径修正同理）。验证：上述 grep 空 + `idf.py build` 退出码 0。
- **AC-19（绑 REQ-15）**：无监听者安全丢弃与可测 —— host 单测断言：① 未注册 `route_id` 的帧被安全丢弃，不崩溃、不阻塞，且**不错投**给其它 route 的监听者；② 帧头长度不足 / 畸形帧 ⇒ 安全丢弃（不越界读）；③ `grep -nE "esp_log|esp_err|esp_timer|event_bus" components/framework/message/audio_route.cc` **返回空**（零 ESP 依赖，host 可编译）。验证：host 门禁命令退出码 0 + 上述 grep 空。
- **AC-20（绑 REQ-16）**：跨子工程帧格式成对演进 —— ① 服务端 `cd xiaozhi-esp32-server && python -m pytest -q` 退出码 0，其中帧头构造用例断言给定 Opus 帧与 `route_id` 产出的字节序列符合 §5.3 布局（`type` / `route_id` / `payload_size` 网络序），且未协商时输出裸流；② 设备端解析用例（AC-17③）与服务端构造用例的**字节布局一致**（同一契约，双向可解）；③ 未协商 / 裸流路径下既有行为不退化（AC-17② 覆盖）。验证：pytest 退出码 0 + host 门禁退出码 0。
- **AC-21（绑 基线（跨功能性））**：不破坏既有边界与运行时稳定 —— `cd xiaozhi-esp32-embedded2 && idf.py build` 退出码 0；`test/boot/run_boot_test.sh` 退出码 0（12 项断言：零 abort / 零重启循环 / 单轮启动）；既有 `test/xiaozhi`（2/2）、`test/digital_human`（13/13）不回归；对话语音链路（默认 route 0）行为与改动前等价。验证：上述命令退出码 0。

### 2026-10-18 增量 B · 握手下沉（AC-22~27）

> 验证方法（本增量，跨 AC 共享）：host 纯逻辑门禁（握手用例并入既有 `test/message` 替身传输驱动）：`cmake -S test/message -B /tmp/msg_wire && cmake --build /tmp/msg_wire -j"$(nproc)" && ctest --test-dir /tmp/msg_wire --output-on-failure`（断言指向**产出值**——替身传输收到的报文文本 / ack 回调记录 / `session_id()` 落值，禁止以过程日志作判据）；服务端门禁：`cd xiaozhi-esp32-server && python -m pytest -q` 退出码 0；固件构建；grep 结构断言；回归门禁同增量 A；运行验证（条件项）同上口径。

- **AC-22（绑 REQ-17）**：连接建立即发握手，不经应用层触发 —— host 单测（替身传输）：① 仅驱动 `kConnected`（**不注册任何应用层状态回调、不调用任何协议层方法**），替身传输 `SendText` 记录中恰好出现一条信封，`type=="hello"`，payload 含 `version` / `transport` / `audio_params`（format=opus / sample_rate / channels / frame_duration）且取值等于注入的 `HelloConfig`；② 未装配传输时 `SendHello()` 返回 false 且不崩溃。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-23（绑 REQ-18）**：每条连接恰好一次、重连即重协商 —— host 单测：① 单次 `kConnected` 后 `SendText` 记录中 hello 信封数量 == 1；② `kConnected → kDisconnected → kConnected` 后 hello 信封数量 == 2（重连重新协商）；③ 连续两次 `kConnected`（无断开）不产生第二条 hello（幂等，不重复协商）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-24（绑 REQ-19）**：载荷多源注入与缺席容错 —— host 单测（注册两个 provider：A 返回 `{"features":{"mcp":true}}`，B 返回 `{"mcp_tools":[{...}]}`）：① 两者均非空 ⇒ hello payload 同时含 `features` 与 `mcp_tools` 两组字段，且信封 JSON 可解析；② B 返回空串 ⇒ payload 仍成立（JSON 可解析）、含 A 的字段、**不含** `mcp_tools`；③ 无 provider ⇒ 仅基础字段；④ 某 provider 抛异常 ⇒ 该 provider 按空串处理，握手仍成功发出（异常不扩散）。验证：host 门禁命令退出码 0 + 上述用例 PASS。（实现期修正 D6-A：固件 `-fno-exceptions`，用例④改「产出非法片段（`not-a-json-fragment`）」，provider 契约改不得抛异常+值防御——修正前原文如上照搬，判据现值见组件 spec.md AC-24。）
- **AC-25（绑 REQ-20）**：握手响应在通道层闭环 —— host 单测：① 下行**旧平铺** hello（`{"type":"hello","session_id":"s-1","audio_params":{"sample_rate":24000,"frame_duration":60}}`）⇒ `SetOnHelloAck` 回调被触发一次且入参含 `s-1`，`channel.session_id()=="s-1"`；② 下行**新格式** hello（`{"type":"hello","payload":{"session_id":"s-2",...}}`）⇒ 同样落值 `s-2`；③ ack 触发后业务订阅者不再直接收到 `hello` 类型（保留类型语义，替代 `xiaozhi-service` REQ-46 的协议层自订阅）。验证：host 门禁命令退出码 0 + 上述用例 PASS。
- **AC-26（绑 REQ-21）**：横向字段契约不变 —— ① `specs/transport/artifacts/hello-envelope-example.json` 记录的字段集合（version / features / transport / audio_params 四组键名与取值类型）与 2026-10-16 前在线格式一致（`git log`/基线样例比对，键名零增删零改名，`mcp_tools` 为新增可选键并由服务端侧 AC 覆盖兼容）；② 服务端 pytest 断言：对含 `mcp_tools` 的 hello 拍平后既有 handler 取值路径不变（复用 `tests/test_text_message_processor.py` 既有口径）。验证：artifact 比对 + `python -m pytest -q` 退出码 0。
- **AC-27（绑 REQ-22 + 基线（跨功能性））**：握手逻辑可自动判定且不破坏既有链路 —— `test/message` host ctest 覆盖 AC-22~AC-25 全部用例（退出码 0）；`idf.py build` 退出码 0；既有 `test/xiaozhi`（2/2）、`test/digital_human`（13/13）不回归；`test/boot/run_boot_test.sh` 12 项断言中零 abort / 零重启循环 / 单轮启动 PASS（协商驱动点迁移不引发启动回归）；C 轴语义保持：kConnected ⇒ kCloudConnecting、ack ⇒ kCloudUp、超时 ⇒ kCloudDown（运行项，服务端可达时验证，否则记 `SKIPPED(server-unreachable)`）。验证：上述命令退出码 0 + 运行项日志/状态核验。
