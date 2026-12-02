# 接口设计：xiaozhi-esp32-embedded2 子工程 · transport 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件即 embedded2 侧 `framework::xiaozhi`（逻辑网络层传输抽象）与 `framework::message`（消息通道/路由/协商承载）接口契约的定义处（其余子工程文档只引用；线上字段与字节口径看 `data-model.md`，命令看 `quickstart.md`）。
- 落点：`xiaozhi-esp32-embedded2/components/framework/transport/`（抽象 + WS/MQTT 适配器，`.h` 入 `include/`、`.cc` 留模块根）与 `components/framework/message/`（`message_channel` / `message_envelope` / `audio_route` / `json_util`）。历史：message/ 于 2026-10-16 增量新建；握手接口于 2026-10-18 增量落位于此（用户裁定落点 framework/message）。
- 分层：§1 对外契约；§2 跨接口流程；§3 内部模块边界（非对外契约）；§4 偏差与对齐记录。

## 1. 对外契约接口

### 组 A · 传输抽象与适配器（F-1 / F-2）

#### `framework::xiaozhi::Transport`（抽象基类）  [覆盖 AC-1, AC-2]  [稳定性：契约不变]
- 接口要素：`Start()` / `Stop()` / `SendText(text)→bool` / `SendBinary(data,len)→bool` / `SetOnData(cb(data,len,binary))` / `SetOnStateChange(cb(state))`
- 关键语义：`Start()` **只绑定真实传输并启动监听**，不发起物理连接（REQ-3——建连/心跳/重连归真实网络层，websocket2 契约）；收数回调带 `binary` 标志区分文本帧与二进制帧（REQ-2）
- 状态枚举：`TransportState { kConnecting, kConnected, kDisconnected, kError }` 四态定义 + `TransportType { kWebsocket, kMqtt }`
- 失败语义：未连接/未就绪时发送返回 false，不崩溃
- 变更记录：
  - `20260922_transport-backfill` 回补轮登记（先码后 spec，D1）
  - `20261020_transport` 迁移登记（四态枚举语义保留；适配器实际翻译两态——偏差⑧，观察项交裁定）

#### `framework::xiaozhi::WebsocketTransport`（WS 适配器，已实现）  [覆盖 AC-3]  [稳定性：契约不变]
- 构造：包装 `framework::WebSocketService`（真实层单例），自身实现 `framework::Subscriber` 订阅 `kWebSocketEventBase`
- 状态翻译（现状）：事件 Connecting/Connected/Disconnected/Error 到 `TransportState` 的映射当前仅产出 **kConnected 与 kDisconnected 两态**（kError 折入断开、kConnecting 不上送）——上层按断开处理是安全口径；补齐四态上送为可选项、交裁定（tasks V-b，偏差⑧）
- 收数翻译：真实层收到文本/二进制帧 → `OnData(..., binary)` 原样转发
- 兼容策略：翻译映射扩表属适配器内部，接口零改动
- 变更记录：
  - `20260922_transport-backfill` 回补轮登记
  - `20261020_transport` 迁移登记（两态翻译现状首次成文）

#### `framework::xiaozhi::MqttTransport`（MQTT 适配器，占位）  [覆盖 AC-4]  [稳定性：接口就位、实现预留]
- 接口形态与 WS 适配器对齐（同一抽象覆写）；当前**空实现占位**，包装 `framework::MqttService` 骨架（`components/framework/mqtt/`，同为预留）
- 兼容策略：4G/ML307 板落地时按**同源增量**回本组件追加真实实现与 AC，不新建 spec（D2）
- 变更记录：
  - `20260922_transport-backfill` 回补轮登记（占位决策 D2）

### 组 B · 消息通道核心（F-3 / F-4）

#### `framework::message::MessageChannel::Instance()`  [覆盖 AC-10, AC-11]  [稳定性：契约不变]
- 进程内唯一通道单例（对齐 WebSocketService 单例模式），惰性创建、无构造期副作用

#### `Start(std::unique_ptr<Transport>)` —— 装配（幂等）  [覆盖 AC-11, AC-29]  [稳定性：契约不变]
- 入参：传输实例所有权（生产唯一调用点=OTA 装配，F-4）
- 处理逻辑：已有旧传输 ⇒ **先 Stop 旧再装新**（不泄漏监听）；对新传输注册 `SetOnData`/`SetOnStateChange` 后 `Start()`
- 失败语义：无（所有权移交即接管）
- 变更记录：
  - `20261016_envelope` 装配点上移随 REQ-10 落地
  - `20261020_transport` 幂等语义补录进 AC-29（在码在测、旧册未承载）

#### `Stop()` —— 显式停止  [覆盖 AC-29]  [稳定性：契约预留]
- 处理逻辑：停传输监听并释放传输、复位「已协商」标志（`hello_sent_`）；停止后可再 `Start` 装配
- **现状如实标注**：已实现且 host 验证，**生产无调用点**——退出运行态的统一停止挂在 ota 生命周期门控改动集（ota F-5 / websocket2 显式停止依赖），见 §4 偏差⑩ 与 tasks V-c
- 变更记录：
  - `20261016_envelope` 随通道首立
  - `20261020_transport` 补录为 AC-29 判据面并登记挂接未落地

#### `HasTransport() const → bool`  [覆盖 AC-11 可达性语义]  [稳定性：契约不变]
- 纯查询：传输是否已装配（协议层「连接中 vs 不可用」反馈分支依赖，D6-B：设计未列、实现期新增）
- 变更记录：
  - `20261018_hello-handover` 随 D6-B 新增
  - `20261020_transport` 迁移登记

#### `SetSessionId(id)` / `session_id() const`  [覆盖 AC-8, AC-25]  [稳定性：契约不变]
- 会话标识由通道统一持有：协商响应内部消化时先行落值（REQ-20）；此后每条上行信封自动携带；未协商为空串（服务端按新会话处理）
- 变更记录：
  - `20261016_envelope` 随 REQ-8 落地

#### `Send(type, payload_json) → bool` / `SendBinary(data, len) → bool`  [覆盖 AC-8, AC-10⑤]  [稳定性：契约不变]
- 入参：发送方**只提供类型与载荷**，不拼信封；出参：信封 `{session_id,type,payload}` 经传输文本帧发送
- 失败语义：未装配传输 ⇒ false、不崩溃、不发起任何发送（REQ-10 回落口径）；`SendBinary` 二进制直发不封信封、不做业务解释（REQ-11）
- 变更记录：
  - `20261016_envelope` 随 REQ-8 落地

#### `Subscribe(type, handler) → int` / `Unsubscribe(sub_id)`  [覆盖 AC-10]  [稳定性：契约不变]
- 同 type 多订阅者各自收到一份 `IncomingMessage`（值拷贝）；返回订阅 id（>0，失败 0）；退订后不再收到
- 线程纪律：分发在传输收数上下文**串行**；回调不得阻塞、可在回调内安全订阅/退订（锁内快照、锁外回调）
- 无订阅者的 type：安全忽略 + debug 级日志（不刷屏、不作判据）
- 变更记录：
  - `20261016_envelope` 随 REQ-9 落地

#### `SetOnStateChange(handler)` / `SetOnBinary(handler)`  [覆盖 AC-1, AC-17②]  [稳定性：契约不变（Binary 为兼容入口）]
- 状态转发：真实连接状态经通道转发给会话应用（时序上**先于**通道自动协商，见 §2.2）
- `SetOnBinary`：旧单一二进制消费者语义的**兼容入口**——收敛为「默认路由（route 0）的回落链」：路由监听者缺席时按 route 0 交付该回调（既有链路行为不退化）；协议层现注册 route 0 显式监听并清空本回调（消费侧口径归 xiaozhi-service）
- 变更记录：
  - `20261016_envelope` 随通道首立
  - `20261018_audio-multicast` SetOnBinary 语义收敛为兼容回落（REQ-14）

### 组 C · 语音路由分发（F-5）

#### `SubscribeAudio(route_id, cb(data,len,route_id)) → int` / `UnsubscribeAudio(id)`  [覆盖 AC-16, AC-17, AC-19]  [稳定性：契约不变]
- 按路由标识注册多播监听；同 route 多监听者各投一份、交付**整帧字节**（不剥头，偏差 D4）；取值由监听方注册声明、机制层零业务名（AC-18）
- 失败语义：未注册 route ⇒ 安全丢弃 + debug 日志，不崩溃不阻塞不错投（AC-19①）
- 变更记录：
  - `20261018_audio-multicast` 随 REQ-13 落地

#### `SetAudioFrameVersion(version)`  [覆盖 AC-20, AC-28]  [稳定性：契约不变]
- 入参：`AudioFrameVersion { kRaw, kV2, kV3 }`（默认 kRaw）——收数侧格式判定**唯一依据**（禁止猜测，spec 不变量）
- 生产口径：仅当协商响应携带 **`audio_route: true` 布尔字面量**时由应用层置 kV3；布尔假/键缺失/数值形态一律保持 kRaw（修复轮口径，AC-28；提取判定真源 `json_util`，见 §3）；应用停止时复位 kRaw
- 变更记录：
  - `20261018_audio-multicast` 随 REQ-16 落地
  - `20261020_transport` 迁移登记：布尔门控唯一依据补录为 AC-28（修复轮在码无册，偏差⑨）

### 组 D · 协商握手承载（F-6）

#### `struct HelloConfig { protocol_version=1; sample_rate=16000; channels=1; frame_duration=60; }` + `SetHelloConfig(cfg)`  [覆盖 AC-22]  [稳定性：契约不变]
- 基础协商字段由会话应用注入（配置源仍在应用侧，通道不读 NVS）；重复注入以最后一次为准
- 变更记录：
  - `20261018_hello-handover` 随 REQ-19 落地

#### `AddHelloProvider(fn → string) → token(>0)` / `RemoveHelloProvider(token)`  [覆盖 AC-24]  [稳定性：契约不变]
- 提供者返回**完整 JSON 对象片段**（如 `{"features":{...}}` / `{"mcp_tools":[...]}`）或空串（本次不带）；组包时逐字段合并（非字符串裸拼）
- **契约红线：不得抛异常**（固件 `-fno-exceptions`，D6-A）；非法片段/空串按缺席值防御处理，报文仍成立、不阻塞连接
- 变更记录：
  - `20261018_hello-handover` 随 REQ-19 落地（D6-A 修正「抛异常容错」为值防御）

#### `SetOnHelloAck(cb(hello_json))`  [覆盖 AC-25]  [稳定性：契约不变]
- 下行协商类型为通道**保留类型**：内部双模解析（顶层优先、`audio_params` 子对象回退）→ 先行 `SetSessionId` → 再触发应答回调（入参整条报文文本）；业务订阅者不再收到该类型
- 变更记录：
  - `20261018_hello-handover` 随 REQ-20 落地

#### `SendHello() → bool`  [覆盖 AC-22②, AC-23]  [稳定性：契约不变]
- 组装（基础字段 + provider 合并）并发送一条协商信封；`kConnected` 时通道自动调用；未装配传输 ⇒ false 不崩溃
- 幂等：`hello_sent_` 标志保证**一次协商发起恰好一条**（D6-C 口径）；非连接态事件与 `Stop()` 复位（重连/重装配可再协商）
- 变更记录：
  - `20261018_hello-handover` 随 REQ-17/18 落地

#### 保留类型常量 `kReservedHelloType`（"hello"）  [覆盖 AC-12②]  [稳定性：常量唯一]
- 通道目录内**唯一**业务类型字面量；REQ-11 显式例外登记于 `message_channel.h` 头注释与 AC-12 判据；grep 判据「仅命中常量定义一处」

## 2. 跨接口/全局流程

### 2.1 装配链（生产现状）  [覆盖 AC-11, AC-15(运行)]
```
OtaService::OtaTask 交棒点（ota 组件 F-4）：
  MessageChannel::Instance().Start(make_unique<WebsocketTransport>())   // 先装配
  WebSocketService::Instance().Start(net_if, cfg)                        // 再起连
```
- **顺序约束（契约级，真源 ota plan §2.1）**：装配先于真实层起连——传输 Start 内部注册收数/状态回调，颠倒会丢早期连接事件与首批数据（2026-10-16 与 ota AC-15 同源 PASS）。
- 未取得连接参数 ⇒ 不建连、不装配 ⇒ 通道各发送入口恒 false。

### 2.2 连接状态与自动协商时序  [覆盖 AC-22, AC-23]
```
OnState(kConnected):
  ① 锁内快照 on_state_ → 锁外回调转发（应用层：状态上送、能力 provider 注册、超时表启动）
  ② 后：hello_sent_ 守卫下组包 SendHello()（provider 此时必已注册完毕——D6.1 时序前提）
OnState(非连接态): 复位 hello_sent_（重连即重协商）
Stop(): 释放传输 + 复位 hello_sent_（再装配可再协商）
```
- 重复 kConnected（无断开）不重发（幂等）；应用层按需重协商经 `OpenAudioChannel()⇒SendHello()` 再发起，同样「一次发起恰好一条」（D6-C/D6-D 可达性语义归 xiaozhi-service 消费侧）。

### 2.3 收数分流（OnData）  [覆盖 AC-9, AC-10, AC-16, AC-17, AC-19, AC-25, AC-28]
```
binary 帧:
  frame_version_ == kRaw ⇒ 整帧按 route 0 交付（路由监听者缺席时 SetOnBinary 兼容回落）
  否则 ⇒ ParseAudioFrame 提取 route_id（长度不足/畸形 ⇒ 丢弃）→ 该 route 多播（整帧+route 交付）
         route 0 无监听者 ⇒ on_binary_ 兼容回落；其余 route 无监听者 ⇒ 安全丢弃
文本帧:
  ParseEnvelope 双模解析（失败 ⇒ 安全忽略）
  type == kReservedHelloType ⇒ 内部消化：提取 session_id → SetSessionId → SetOnHelloAck 回调
  否则 ⇒ 按 type 分发 subs_ 快照（无订阅者 debug 忽略）
```

### 2.4 线程模型与锁纪律
- 分发在 WS 接收任务上下文串行执行；订阅回调**只入队**，解码等重活在监听者自有大栈任务（音频栈纪律）。
- 锁内快照订阅/路由表 → **锁外**逐个回调（回调内订阅/退订不死锁）；`Send`/`SendHello` 与 `transport_->SendText` 持锁调用，锁序恒为 `mtx_ → ws.mtx_`（WebSocketService 内部锁，无死锁环）。

## 3. 内部模块边界说明（非对外契约）

| 单元 | 职责 | 可测性 |
| --- | --- | --- |
| `message_envelope.{h,cc}` | 信封构造/双模解析纯逻辑（§1 组 B 底层） | **零 ESP 依赖**（AC-13 grep 判据）；host 直测 |
| `json_util.{h,cc}` | 字段**类型精确**提取（`JsonGetBool` 只认布尔字面量、`JsonGetInt` 只认数值……），修复轮新建（AC-28 判定底座；注释登记服务端 hello `audio_route` 为布尔字面量与误判噪声教训） | 零 ESP 依赖；host 直测 |
| `audio_route.{h,cc}` | 帧头解析（kRaw/kV2/kV3 布局、route 提取、完整性校验），纯逻辑 | 零 ESP 依赖（AC-19③ grep 判据）；host 直测 |
| `message_channel.{h,cc}` | 单例、分发、装配、握手承载；ESP 依赖仅日志宏，经 `MSG_CHANNEL_HOST_BUILD` 开关隔离宿主编译 | host 以替身 Transport 驱动全链路 |
| 诊断日志 | tag `FW-MSG`（D5：不新建 FW-AUDIO），debug 级、仅定位用、**不作判据** | — |
| host 门禁 `test/message/` | 现 5 程序：`message_envelope`(9)→AC-8/9；`message_channel`(13)→AC-10/22~25/29；`audio_route`(8)→AC-17③/19②；`audio_route_dispatch`(6)→AC-16/17；`json_and_frame`(6)→AC-28 回归链（「咔咔声修复链路」） | 合计 42 RUN_TEST；命令见 quickstart |

## 4. 偏差与对齐记录

### 4.1 历史偏差（旧 design §3/§4.7/§6.9 原样迁入）

- **①（D1 回补类）**：`components/framework/transport/` 与 `framework/mqtt/` 先于 spec 落地（先码后 spec，违反顺序铁律），2026-09-22 反向补写；后续改本层**先改 spec 再改码**。
- **②（D2 MQTT 占位）**：工程无 4G/ML307 板，适配器接口就位、实现为空；真实实现按同源增量回本组件。
- **③（D3 判据过宽修正）**：「会话应用不持有传输」grep 判据精确到「创建/持有传输实例」符号组——状态枚举 `TransportState` 为通道转发依赖，合法引用不算持有（宽判据误伤）；同源口径用于 AC-11/AC-18（不判 `xiaozhi` 一词）。
- **④（D4 交付形态）**：路由分发交付**整帧字节+route_id** 而非剥头净荷（协议层按协商版本自行解封，通道先剥头将致二次解析损坏音频）；`AudioFrameView.payload` 暂不用于交付。
- **⑤（D5 日志 tag）**：语音相关诊断沿用 `FW-MSG`，不分裂新 tag；判据不以日志为准。
- **⑥（D6-A~D6-E，2026-10-18 实现轮偏差组）**：
  - D6-A：固件 `-fno-exceptions` ⇒ provider/ack 契约改「不得抛异常 + 值防御」；AC-24④ 判据由「抛异常」改「非法片段」。
  - D6-B：新增 `HasTransport()`（设计未列，可达性判定需要）。
  - D6-C：REQ-18 精确化为「**一次协商发起恰好一条**」+ 按需重协商（StopChat 再唤醒场景连接未断需重协商，服务端只对新协商回 hello）。
  - D6-D：`OpenAudioChannel()` 改「可达性判定 + 按需重协商」语义（未装配 false / 已就绪短路 true / 否则起表重发），离线反馈零回归。
  - D6-E：AC-12 二次修订——`audio_params` 列 hello 契约字段豁免（承载方必含、原判据必然误伤）；帧头注释中旧协议类名字面量改写为 v2/v3 表述。

### 4.2 迁移轮新记录（20261020_transport，按现码对齐）

- **⑦ AC-6 装配点口径漂移**：AC-6 原文判据「应用侧服务类 `xiaozhi_service.cc` 创建 WebsocketTransport」为 2026-09-22 首轮现状，**已被 2026-10-16 REQ-10/AC-11 取代**（装配点上移至 OTA；该文件亦不在现树）。处置：编号保留、正文按现状改写（上层不感知传输、统一经通道），判定并入 AC-11 同源判据链；2026-10-20 以替代判据复跑（`main/xiaozhi` + `main/application.cc` 传输实例化符号扫描空）PASS。
- **⑧ 四态定义 vs 两态上送**：REQ-2/AC-1 的四态枚举与「上送」语义为目标口径；WS 适配器现状仅翻译两态（kConnecting 不上送、kError 折入断开），既有 AC 只断言枚举定义与订阅转译点在位（均真），不构成违规——现状登记于 §1 组 A，裁定挂 tasks V-b（补翻译或修订口径，届时新增 AC 号追加）。
- **⑨ 「咔咔声」修复轮补录（在码无册）**：`json_util` 类型精确提取 + `audio_route` **布尔字面量**协商门控 + 第五 host 测试程序（回归链 6 用例）已落地，但无任何旧 REQ/AC/工单/台账承载（grep 全 spec 无记录，修复日期以 git 史为准）。迁移对齐**新增 AC-28 + UT-12** 承载，历史轮 ctest 数字（2→4→5 程序）差异归因于此轮与 2026-10-18 双增量，逐轮归档于 review。
- **⑩ 显式停止生产挂接未落地**：`MessageChannel::Stop()` 在码且 host 验证（AC-29），生产路径无调用点——退出运行态统一停止依赖 ota F-5 生命周期门控改动集（其又依赖 websocket2 显式停止能力，ota 台账 V-1）。契约已预留；AC-29 状态按「host 面 PASS / 生产挂接未落地」如实标注。

### 4.3 观察项（不构成偏差、不阻断）

- 协商 payload 的 `transport` 字段由通道组包**固定写入 `"websocket"`**（snprintf 模板硬编码）：现单传输现实下取值恒正确；P-2 切换传输（MQTT 同源增量）时该字段供值须改由装配方/配置注入，届时随 REQ-5 真实化一并处理，不在本轮扩权。
- `hello_sent_` 在 OnState 流程中的置位/复位细节（含锁边界）为实现内部时序，幂等与重协商语义已由用例锚定，无须成文契约。
- 历史工单与台账中的测试数字（如「4/4 ctest 13 用例」）为各轮时点快照；**现值 5 程序 42 用例**——汇总以本文件 §3 为准，历史按轮归档，不追改原文。

## 5. 变更记录

- `20260922_transport-backfill` 抽象/适配器契约首立（回补）
- `20261016_envelope` 通道核心契约（组 B）+ 装配链 + 线程模型（原 design §4）
- `20261018_audio-multicast` 路由分发契约（组 C）+ OnData 分流（原 design §5；D4/D5）
- `20261018_hello-handover` 协商承载契约（组 D）+ 时序（原 design §6；D6.1~D6.6、D6-A~E）
- `20261020_transport` 结构迁入并按现码对齐：AC-6 口径修正（⑦）、两态翻译成文（⑧）、AC-28/29 补录（⑨⑩）、Stop/幂等/复位路径登记；§4 偏差史完整迁入
