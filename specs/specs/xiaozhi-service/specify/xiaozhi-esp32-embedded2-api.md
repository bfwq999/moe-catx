# 接口设计：xiaozhi-esp32-embedded2 子工程（现状）

- 契约来源：本文件即 embedded2 小智会话服务接口契约的定义处（服务端只引用；报文结构与 NVS 看 `../data-model.md`；消息通道对端契约见 `specs/specs/` 中 transport 组件的对应 api 文档）
- 分层：对外契约见 §1（逐个接口展开，每条带稳定性标注 + 变更记录）；跨接口/全局流程见 §2；内部模块边界见 §3（非对外契约，不触发跨子工程评审）；实现偏差过程审计见 §4（D 段，被 `plan.md` §3 引用）；风险留档见 §5
- 变更回链：接口条目末尾逐条追加变更记录行（`<需求ID> 变更描述`，不覆盖）；无记录行的为存量现状
- 宪法符合性：通过（核对宪法 §2 spec/plan 职责边界与 §3 架构原则：纯接口契约「怎么做」、落点 `main/xiaozhi` 符合 `main → board_<x> → framework` 依赖方向、业务语义未沉框架/传输层；2026-10-20 重写补记）

## 1. 对外契约接口

### 1.1 `app::XiaozhiProtocol::Start(const XiaozhiConfig&)` —— 协议层装配（仅注册订阅，不建连）  [覆盖 AC-3]  [稳定性：契约不变]

- 用途：装配协议层，向消息通道注册订阅并设置 hello 协商字段注入点；仅做注册与订阅，**不发起建连**（REQ-2）。
- 入参：`config:const XiaozhiConfig&`（协议层注入配置，字段清单见 `../data-model.md` §2，来源 F-2/F-6/F-9）
- 出参：无
- 错误·失败语义：无（纯注册；订阅/注入失败由通道层在运行期回报，本方法不抛错）
- 兼容策略：方法签名与"只注册不建连"语义跨轮次不变（REQ-2）；改名须重走评审并同步 tasks
- 处理逻辑：保存配置 → 经 `SetHelloConfig`/`AddHelloProvider` 注入协商字段 → 自订阅 `ping`/`hello(ack)`/`binary` → 注册 `SetOnHelloAck`/`SetOnBinary` 回调；**不调用任何建连 API**
- 覆盖 AC：[AC-3]
- 变更记录：
  - 20260922_migration 新增协议层（`protocol.{h,cc}` 抽象 + `xiaozhi_protocol.{h,cc}` 实现，REQ-1~5/7/8）
  - 20261017_single-file 修改——抽象层并入 `xiaozhi_protocol`（去 virtual/override，REQ-49）

### 1.2 `app::XiaozhiProtocol::OpenAudioChannel()` —— 会话可达性判定与按需重协商  [覆盖 AC-6、AC-7、AC-8]  [稳定性：契约不变]

- 用途：判定会话可达性，并在"连接仍在、但会话需重新协商"时按需发起重协商。**常规协商不由本方法触发**——连接建立（`kConnected`）即由消息通道层自动组包发出 hello（REQ-17，见 transport `./xiaozhi-esp32-embedded2-api.md` §2.2），本层只在 `OnTransportState(kConnected)` 中跟踪协商态：复位 `session_opened_`、置 `connecting_`、投 `kCloudConnecting`、起超时定时器（D1：老工程阻塞等 10s，重构改为异步 + 定时器回落）。
- 入参：无
- 出参：`bool`（会话已就绪或协商已发起为 true；传输未装配 ⇒ false）
- 错误·失败语义：传输未装配（OTA 未取得连接参数 / 未起连）⇒ 记日志返回 false 且不改内部协商态（换起路径据此判离线）；已就绪 ⇒ 短路返回 true 不重发；协商超时（一次性 `esp_timer`，`hello_timeout_ms`）⇒ 置错误 + 投 `kCloudDown`；`kDisconnected`/`kError` ⇒ 关会话 + 停定时器 + 投 `kCloudDown`
- 兼容策略：对外"可达性判定 + 已就绪短路 + 按需重协商"语义跨轮次不变（D6-D）；异步 + 回调驱动解析（发后即返）跨轮次不变（D1，REQ-2）
- 处理逻辑：`HasTransport()` 判定（否 ⇒ 返回 false）→ `session_opened_` 短路（是 ⇒ 返回 true，不重发）→ 投 `kCloudConnecting` → 经通道 `SendHello()` 发起按需重协商 → 起一次性 `esp_timer` 协商超时定时器 → 立即返回；握手结果一律由 `SetOnHelloAck` 回调异步消化（本层不再自订阅 hello、不再自行组包，REQ-17）
- 覆盖 AC：[AC-6、AC-7、AC-8]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-6/7/8）
  - 20261018_hello-handover 修改——hello 触发/组包/响应消化移交消息通道层（边界回写，不引入新能力）
  - 20261020_hello-autonomy 修改——正文口径按现状对齐：常规 hello 由通道 `kConnected` 自动驱动，本方法退化为可达性判定 + 按需重协商（D6-D）；与 §2.1 及 `xiaozhi_protocol.cc` 实现注释一致，**行为零变更**

### 1.3 `app::XiaozhiProtocol::CloseAudioChannel()` —— 关闭会话（不发 goodbye）  [覆盖 AC-7]  [稳定性：契约不变]

- 用途：关闭音频会话，释放协商态与定时器，**不发 goodbye**、保留传输层连接。
- 入参：无
- 出参：无
- 错误·失败语义：会话未开启 ⇒ 幂等返回不动作；关闭过程异常 ⇒ 记日志不向上传播
- 兼容策略：方法语义（不主动下发 goodbye）跨轮次不变（REQ-7）
- 处理逻辑：停协商超时定时器 → 清 `kCloudUp` 就绪态 → 复位内部协商产物（保留传输层句柄）
- 覆盖 AC：[AC-7]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-7）

### 1.4 `app::XiaozhiProtocol::IsAudioChannelOpened()` —— 会话就绪查询  [覆盖 AC-7]  [稳定性：契约不变]

- 用途：查询音频会话是否协商成功（就绪）。
- 入参：无
- 出参：`bool`（已就绪为 true）
- 错误·失败语义：无
- 兼容策略：方法签名与语义跨轮次不变
- 处理逻辑：返回内部协商就绪标志（由 `SetOnHelloAck` 成功解析后置位）
- 覆盖 AC：[AC-7]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-7）

### 1.5 `app::XiaozhiProtocol::SendAudio(std::unique_ptr<AudioStreamPacket>)` —— 上行音频封装发送  [覆盖 AC-11、AC-29]  [稳定性：契约不变]

- 用途：将编码后的音频包按协商版本（v2/v3/裸流）封装并经 `MessageChannel::SendBinary` 上行；未就绪返回 false。
- 入参：`packet:std::unique_ptr<AudioStreamPacket>`（解封产物，字段见 `../data-model.md` §3.3，来源 REQ-28/29）
- 出参：`bool`（已发出为 true；会话未就绪返回 false）
- 错误·失败语义：会话未就绪 ⇒ 返回 false 且不发送；封装/发送异常 ⇒ 返回 false 不崩溃
- 兼容策略：封装版本（v2/v3/裸流）与 `SendBinary` 调用契约跨轮次不变（REQ-29/49.1）；修改须重走评审
- 处理逻辑：`IsAudioChannelOpened()` 守卫 → 按协商版本调 `xiaozhi_wire::EncodeUplinkAudio` 封装 → `MessageChannel::SendBinary` 下发 → 返回结果
- 覆盖 AC：[AC-11、AC-29]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-11）
  - 20261014_wire-testability 修改——封装改委托 `xiaozhi_wire`（结构体复用防漂移，REQ-44）
  - 20261016_envelope 修改——封包经由通道（REQ-45）

### 1.6 `app::XiaozhiProtocol::OnIncomingAudio(cb)` —— 注册下行解码回调  [覆盖 AC-12、AC-29]  [稳定性：契约不变]

- 用途：注册下行音频解码回调，由 `SetOnBinary` 在收到二进制帧时调用（REQ-29）。
- 入参：`cb`（`AudioStreamPacket` 回调，由服务层提供消费逻辑）
- 出参：无
- 错误·失败语义：回调为空 ⇒ 不注册；下行帧长度不足/版本未知 ⇒ 忽略该帧不崩溃
- 兼容策略：回调签名与注册语义跨轮次不变（REQ-29）
- 处理逻辑：保存 `cb` → 经 `SetOnBinary` 接入通道二进制分支 → 帧到达时按协商版本调 `xiaozhi_wire::DecodeDownlinkAudio` 解封为 `AudioStreamPacket` → 调用 `cb`
- 覆盖 AC：[AC-12、AC-29]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-12）
  - 20261018_hello-handover 修改——二进制解封经通道 `SetOnBinary`（边界回写）

### 1.7 业务消息族 `SendWakeWordDetected` / `SendStartListening` / `SendStopListening` / `SendAbortSpeaking` / `SendMcpMessage` / `SendUserText` —— 构造 payload 上行  [覆盖 AC-12、AC-45]  [稳定性：契约不变]

- 用途：六个方法统一经 `SendTyped(type, payload)` 走 `framework::message::MessageChannel::Instance()` 构造并上行业务消息（REQ-45），构造仅产出 payload 段、信封化归通道。
- 入参（逐方法）：

  | 方法 | 入参 | 来源 |
  | --- | --- | --- |
  | `SendWakeWordDetected(w)` | `w:唤醒词文本` | F-4 |
  | `SendStartListening(mode)` | `mode:ListeningMode`（auto/manual/realtime） | F-4/AC-17 |
  | `SendStopListening()` | 无 | F-4 |
  | `SendAbortSpeaking(reason)` | `reason:AbortReason`（可缺） | F-4 |
  | `SendMcpMessage(payload)` | `payload:JSON 透传体` | F-4/F-9 |
  | `SendUserText(text)` | `text:用户文本` | F-4 |

- 出参：无（异步经通道发送）
- 错误·失败语义：会话未就绪 ⇒ 上行跳过不崩溃；payload 构造异常 ⇒ 忽略该条不崩溃
- 兼容策略：消息 `type` 枚举与 payload 形状跨轮次不变（REQ-45/49.1）；信封化交由通道后本层只构造 payload
- 处理逻辑：各方法构造对应 payload → 调 `SendTyped(type, payload)` → 经 `MessageChannel::Instance()` 上行（信封封装在通道层完成）
- 覆盖 AC：[AC-12、AC-45]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-12）
  - 20261016_envelope 修改——业务消息改 `SendTyped`、删 `SendText` 纯虚与 `session_id_` 拼接、传输注入删除（REQ-45/46/47）

### 1.8 协商对接点 `SetHelloConfig` / `AddHelloProvider` / `SetOnHelloAck` —— hello 协商字段注入与结果消费  [覆盖 AC-6、AC-41]  [稳定性：契约不变]

- 用途：三个方法组成协议层与消息通道的协商对接边界（2026-10-18 移交）：`SetHelloConfig`+`AddHelloProvider` 注入协商字段、组包归通道；`SetOnHelloAck` 消费握手结果（边界回写，不引入新能力）。
- 入参：`SetHelloConfig`（协商参数集，来源 `XiaozhiConfig`）、`AddHelloProvider`（hello 字段提供者）、`SetOnHelloAck`（握手结果回调，入参为解析后的 `HelloResult`）
- 出参：`SetOnHelloAck` 回调内产出 `session_id`/`audio_params` 解析结果供协议层置就绪
- 错误·失败语义：hello 响应非 JSON/畸形 ⇒ 忽略或走默认分支；`session_id`/`audio_params` 缺失 ⇒ 保持默认 24000/60
- 兼容策略：三个方法签名与"协商归通道"边界跨轮次不变（REQ-47）；`HelloParams`/`HelloResult` 为纯 POD 不复用 `XiaozhiConfig`
- 处理逻辑：`AddHelloProvider` 提供字段 → 通道组包发出 → 响应到达经 `SetOnHelloAck` 解析（双模：顶层优先、子对象回退、皆缺失保持默认）→ 置就绪、停定时器、投 `kCloudUp`
- 覆盖 AC：[AC-6、AC-41]
- 变更记录：
  - 20261018_hello-handover 修改——hello 触发/组包/响应消化移交消息通道层（REQ-47 边界回写）

### 1.9 自订阅 `ping` → 回 `pong`  [覆盖 AC-9]  [稳定性：契约不变]

- 用途：协议层自订阅 `ping`，收到后回 `{"type":"pong","transport":"websocket"}`。
- 入参：无（订阅自动触发）
- 出参：无
- 错误·失败语义：非 `ping` 或非 JSON ⇒ 不处理；发送异常 ⇒ 记日志不中断
- 兼容策略：`pong` 消息体形状跨轮次不变（REQ-9/F-3）
- 处理逻辑：订阅 `ping` → 收到即经 `xiaozhi_wire::BuildPongJson` 构造并 `SendTyped` 回 `pong`
- 覆盖 AC：[AC-9]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-9）
  - 20261014_wire-testability 修改——pong 构造改委托 `xiaozhi_wire`

### 1.10 读接口族 `server_sample_rate()` / `server_frame_duration()` / `session_id()`  [覆盖 AC-7]  [稳定性：契约不变]

- 用途：对外暴露协商产物读接口；`session_id()` 自通道 `channel.session_id()` 读，本层不持有 `session_id_`。
- 入参：无
- 出参：`server_sample_rate():int`（默认 24000，仅 >0 覆盖）、`server_frame_duration():int`（默认 60）、`session_id():string`（自通道读取）
- 错误·失败语义：无
- 兼容策略：三个读接口签名与语义跨轮次不变（REQ-49.1）
- 处理逻辑：直接返回内部协商产物 / 转发通道 `session_id`
- 覆盖 AC：[AC-7]
- 变更记录：
  - 20260922_migration 新增协议层（REQ-7）
  - 20261016_envelope 修改——`session_id` 持有由协议层迁通道层

### 1.11 `app::XiaozhiService::Start(App*)` —— 服务装配  [覆盖 AC-14]  [稳定性：契约不变]

- 用途：与 `OtaService`/`ClockView` 兄弟服务同构范式（D8/D12：装配 `Start(this)` 与运行态 `StartChat/StopChat` 分离，避免重载撞名）；由 `app::App::SetupEventListeners()` 调用。
- 入参：`app:App*`（应用入口，访问派生取用点，D13 由 `framework::App*` 改 `app::App*`）
- 出参：无
- 错误·失败语义：无
- 兼容策略：装配签名与兄弟同构范式跨轮次不变（D8/D12）
- 处理逻辑：保存 `app_` → 注册下行按类型订阅 → 注册 `kCloudUp` 监听（MCP 预取）→ 注册空闲超时 `esp_timer`
- 覆盖 AC：[AC-14]
- 变更记录：
  - 20260922_downlink-split 新增服务类（从应用入口抽出，REQ-11/12，D8）
  - 20260925_run-loop 修改——装配与运行态分离（D12）
  - 20260926_binding-gate 修改——`app_` 类型改 `app::App*`（D13）

### 1.12 `app::XiaozhiService::StartChat()` —— 进入会话运行态  [覆盖 AC-17、AC-19、AC-20、AC-33、AC-34]  [稳定性：契约不变]

- 用途：绑定守卫通过后进入 `kRunning`，打开会话与监听、使能采集；会话未就绪则挂起 `pending_listen_`、`kCloudUp` 兑现时补发。
- 入参：无
- 出参：`esp_err_t`（`!Binding::IsBound()` ⇒ `ESP_FAIL`；否则 `ESP_OK`）
- 错误·失败语义：未绑定 ⇒ `PlayPrompt(PromptId::kNeedBinding)` + 返回 `ESP_FAIL`，无任何会话副作用（AC-33）；会话未就绪 ⇒ 挂起监听、不崩溃
- 兼容策略：绑定守卫前置（D20）与"未绑定零副作用"语义跨轮次不变（REQ-30）
- 处理逻辑：判 `Binding::IsBound()`（否⇒提示并返回 `ESP_FAIL`）→ 置 `kRunning` → 若会话已就绪则 `OpenSession` + `SendStartListening(kAutoStop)`（AC-17，**会话内首次开启监听**；后续每轮续听归 §1.22）+ 使能采集；否则挂 `pending_listen_` → 起/复位空闲超时定时器
- 覆盖 AC：[AC-17、AC-19、AC-20、AC-33、AC-34、AC-53]
- 变更记录：
  - 20260925_run-loop 新增运行态（REQ-13~22）
  - 20260926_binding-gate 新增绑定守卫（REQ-30/D20）
  - 20261016_envelope 修改——全量回调改按类型订阅（REQ-46）
  - 20261108_multi-turn-chat 修改——明确本接口只承担会话内首次开启监听，每轮续听归 §1.22（受影响 AC-53、AC-55）

### 1.13 `app::XiaozhiService::StopChat()` —— 退出会话运行态  [覆盖 AC-19、AC-35]  [稳定性：契约不变]

- 用途：置 `kStopped`，关闭会话、关监听、停输入。
- 入参：无
- 出参：无
- 错误·失败语义：无
- 兼容策略：停会话"不发 goodbye"语义跨轮次不变（REQ-7）
- 处理逻辑：置 `kStopped` → `CloseSession` → 关监听/停输入 → 清 `pending_listen_`
- 覆盖 AC：[AC-19、AC-35]
- 变更记录：
  - 20260925_run-loop 新增运行态（REQ-13~22）

### 1.14 下行按类型订阅消费（`llm`/`emote`/`xiaozhi`/`tts`/`stt`/`mcp`）  [覆盖 AC-14、AC-23、AC-46]  [稳定性：内部可变]

- 用途：替代单一全量回调，按消息 `type` 订阅分发消费（AC-46）。
- 入参：通道下行消息（已拍平，见 `../data-model.md` §3.2）
- 出参：无
- 错误·失败语义：未知 type ⇒ 忽略；字段缺失 ⇒ 走默认分支不崩溃
- 兼容策略：分发机制为内部可变（不属对外稳定契约）；各 type 语义见下表
- 处理逻辑：按 type 查订阅表分发：

  | type | 处理 |
  | --- | --- |
  | `llm` | `emotion` 字段提取 ⇒ `ShowEmote` + `PushServerEmotion`（表情呈现接口空实现承接数字人组件，AC-14） |
  | `emote` | `PushServerEmotion`（服务端主动通道，AC-23） |
  | `xiaozhi` | `UpdateDigitalHumanTheme(url)`（原 `dh_theme` 类型更名，数字人组件消费） |
  | `tts` | `state=start/stop` ⇒ `CodecDevice::StartOutput/StopOutput` + `speaking_` 上行暂停/恢复 |
  | `stt` / `mcp` | 日志占位 / 透传本地 MCP 执行器 |

  订阅 id 存成员，析构/`Stop` 退订（防悬垂）；字段提取沿用按 key 查找头（`json_type_match.h`/`emotion_field.h`），双模解析下新旧 payload 形状均可取值。
- 覆盖 AC：[AC-14、AC-23、AC-46]
- 变更记录：
  - 20260925_run-loop 新增订阅消费（REQ-14/23）
  - 20261016_envelope 修改——全量回调改按类型订阅（REQ-46）
  - 20261018_spec-migration 修改——`dh_theme` 类型更名 `xiaozhi` 判据同步

### 1.15 `app::XiaozhiService::ShowEmote` / `PushServerEmotion` —— 表情呈现（空实现承接）  [覆盖 AC-14、AC-23]  [稳定性：内部可变]

- 用途：应用侧表情呈现接口；当前为空实现，由数字人组件消费承接。
- 入参：`ShowEmote(emotion)`（`emotion`：情绪名，来源 AC-14）、`PushServerEmotion(emotion)`（服务端主动通道，来源 AC-23）
- 出参：无
- 错误·失败语义：主题/表情未加载 ⇒ 空实现不动作不报错
- 兼容策略：接口为内部可变（承接数字人组件前为空实现）
- 处理逻辑：`llm.emotion`/`emote.emotion` → 调 `ShowEmote` + `PushServerEmotion` → 当前空实现（数字人组件接入点）
- 覆盖 AC：[AC-14、AC-23]
- 变更记录：
  - 20260925_run-loop 新增表情呈现接口（REQ-14）
  - 20261018_spec-migration 修改——`dh_theme` 更名 `xiaozhi` 后 `PushServerEmotion` 承接通道不变

### 1.16 `app::XiaozhiService::UpdateDigitalHumanTheme(url)` —— 数字人主题更新  [覆盖 AC-23]  [稳定性：内部可变]

- 用途：消费 `xiaozhi` 类型消息，触发数字人主题更新（原 `dh_theme` 类型更名）。
- 入参：`url`（主题资源地址，来源服务端 `xiaozhi` 消息）
- 出参：无
- 错误·失败语义：URL 非法/下载失败 ⇒ 记日志不中断；重活转 `theme_updater` 任务（见 §2.3）
- 兼容策略：消费 type 由 `dh_theme` 更名 `xiaozhi`（2026-10-18，REQ-47 边界回写）
- 处理逻辑：`xiaozhi` 消息 → 取 url → 投 `theme_updater` 任务异步下载/更新主题（非 WS 接收任务上下文执行）
- 覆盖 AC：[AC-23]
- 变更记录：
  - 20260925_run-loop 新增主题消费（REQ-23）
  - 20261018_spec-migration 修改——`dh_theme` 更名 `xiaozhi`

### 1.17 `app::XiaozhiService::GetMcpTools()` + MCP 预取下发  [覆盖 AC-24]  [稳定性：内部可变]

- 用途：监听 `kCloudUp` 后预取 MCP 工具并下发（占位注册表 D9）。
- 入参：无（触发自 `kCloudUp` 事件）
- 出参：无
- 错误·失败语义：注册表为空 ⇒ 仅打通发送链路不报错；真实工具注册归 mcp 组件
- 兼容策略：预取时机（kCloudUp 后）跨轮次不变；注册表内容为内部可变
- 处理逻辑：`kCloudUp` 监听 → `GetMcpTools()`（占位注册表，D9）⇒ `SendMcpMessage` 下发（AC-24）
- 覆盖 AC：[AC-24]
- 变更记录：
  - 20260925_run-loop 新增 MCP 预取（REQ-24/D9）

### 1.18 音频采集与 OPUS 双任务链路  [覆盖 AC-28、AC-29]  [稳定性：内部可变]

- 用途：采集 PCM → OPUS 编码 → `SendAudio`；下行解码经双任务与 `esp_opus_dec_*` 解封播放（D16：无 AudioService 间接层，直连 `app_->GetBoard()->GetCodec()`）。
- 入参：采集定时器周期触发；下行包经 `OnIncomingAudio` 回调入队
- 出参：无
- 错误·失败语义：编码/解码未就绪 ⇒ 跳过该帧不崩溃；重活（OPUS）只许在专用大栈音频任务内跑（见 §2.2）
- 兼容策略：直连 `CodecDevice`（D16）替代 AudioService；双任务设计为内部可变
- 处理逻辑：`codec_->Read()` 采集 → `esp_opus_enc_process` 编码 → 填 `AudioStreamPacket` → `SendAudio()`；下行 `esp_opus_dec_decode` → 入 `playback_queue_` → `codec_->Write()` 播放；采集侧语音活动跃变经**上行出口**、播出侧能量跃变经**下行出口**（两出口分离，见 §1.21）
- 覆盖 AC：[AC-28、AC-29]
- 变更记录：
  - 20260925_audio-codec 修改——删 AudioService、直连 CodecDevice（D16）
  - 20260926_audio-codec 新增 OPUS 双任务设计（REQ-28/29，**[T31~T34 未实现，本节为设计就位口径]**）

### 1.19 `app::XiaozhiService::PlayPrompt(PromptId::kNeedBinding)` —— 绑定提示  [覆盖 AC-33]  [稳定性：内部可变]

- 用途：`StartChat` 绑定守卫失败时提示用户需绑定。
- 入参：`PromptId::kNeedBinding`（绑定提示枚举）
- 出参：无
- 错误·失败语义：提示资源缺失 ⇒ 记日志不中断
- 兼容策略：提示语义内部可变
- 处理逻辑：`!Binding::IsBound()` ⇒ 调 `PlayPrompt(PromptId::kNeedBinding)` 后返回 `ESP_FAIL`
- 覆盖 AC：[AC-33]
- 变更记录：
  - 20260926_binding-gate 新增绑定守卫提示（REQ-30/D20）

### 1.20 协作契约（本组件消费、由对端子文档定义，非本文件契约定义处）

- `OtaService::GetVoiceTimeoutMs()`（OTA 超时字段，REQ-15/AC-20）与 `binding.bound` 解析 ⇒ `Binding::SetBound` + 投 `kBindStateSynced`（REQ-30/AC-34）——落点 `main/ota/`，属 ota 组件现状，本组件只声明消费。
- 消息通道（`specs/specs/transport/` REQ-8~12/17~22 主 spec）：信封封装、session_id 持有、hello 组包与保留类型消化、传输装配点（OTA 注入）——本组件经 §1.8 对接点消费。
- 状态机（`main/state/app_state_machine.cc`）：`WakeTargetState` 运行态分支先判绑定（未绑定⇒`kDeviceBindingMode`）；`kBindStateSynced` 重判分支；`kXiaozhiIdleTimeout` 迁移 `kAiChatting→kClock/kSleepMode`（AC-32/21）。
- `app::App::OnEvent` 的 `kMainStateChanged` entry/exit action：进入 `kAiChatting`⇒`StartChat`、离开⇒`StopChat`；`to==kDeviceBindingMode`⇒提示；`from==kDeviceBindingMode && to==kAiChatting`⇒恢复 `StartChat`（AC-19/35/28；D15 编排归状态机，wake 模块不直接拉起）。

### 1.21 语音活动事件出口 `SetUplinkSpeechListener` / `SetDownlinkSpeechListener` —— 上行/下行分离  [覆盖 AC-50、AC-51]  [稳定性：契约不变]

- 用途：把音频链路产出的语音活动**按来源**分别上送呈现层——上行="用户在说话"（⇒ 数字人聆听）、下行="播出有声"（⇒ 数字人口型）；替代原单一无来源出口。
- 入参：`cb`（`SpeechListener = std::function<void(bool)>`；true=开始、false=结束，仅在跃变时回调）
- 出参：无
- 错误·失败语义：回调为空 ⇒ 该方向无消费者，音频链路照常运行不中断；上行采集未启动/下行未装配 ⇒ 不产出事件
- 兼容策略：两个出口的签名与"来源可判别"语义跨轮次不变（AC-50）；原合流出口 `SetSpeechListener` **删除**，调用方须显式装配两个方向
- 处理逻辑：
  - 上行：采集任务内帧 RMS 经语音活动判定（包络 + 滞回 + 最小驻留），起止跃变时调上行出口；会话结束/停止采集时若仍判定在说话，**补发一次 false** 防悬挂。
  - 下行：播放任务写播放通路前按本块 PCM 峰值判定——超过阈值调 true（有声块持续续喂，避免中途收尾）、有声转静音下降沿调 false、队列取空时补发 false；服务端播报消息**不参与**呈现驱动（只做播放通路门控与上行抑制，见 §1.14）。
- 覆盖 AC：[AC-50、AC-51]
- 变更记录：
  - `20261020_listen-on-uplink` 新增两个带来源的语音活动出口（原单一合流出口 `SetSpeechListener` 删除；数字人侧消费见 digital-human 组件 `./xiaozhi-esp32-embedded2-api.md`）
- 开机入口：`main/include/boot_config.h` 的 `app::kBootEntryAiChat = false`（硬编码 constexpr，无 Kconfig/sdkconfig，D14→D17 现状；AC-26）。

### 1.22 每轮播报结束续听（`app::XiaozhiService::OnTtsMessage(state=stop)` 分支）  [覆盖 AC-53、AC-55、AC-56、AC-57]  [稳定性：契约不变]

- 用途：一轮播报结束后，在既有下行消费分支内自动开启下一轮聆听；会话内无需再次唤醒。与 §1.12 的「会话首次开启监听」共同构成完整轮次口径。
- 入参：下行 `tts` 报文（`state=stop`）
- 出参：无
- 错误·失败语义：会话未在运行态 ⇒ 不动作；会话已由服务端请求结束 ⇒ 按既有收尾路径结束、不续听；重发失败仅记日志、不改变会话态。
- 兼容策略：播报期间上行抑制（无 AEC 回声防护）与语音活动双出口（AC-50/51）语义跨轮次不变；服务端协议零变更，仅复用既有 `listen start`（`auto`）与 `listen stop`（结束会话）报文。
- 处理逻辑：`tts stop` 到达 → 关闭播放通路 → 恢复上行、排空采集残留 → 重发 `SendStartListening(kAutoStop)` → 复位本地语音活动判定 → 保持上行推流；本地语音活动结束跃变**不**触发 `SendStopListening()`、**不**置上行暂停标志。
- 覆盖 AC：[AC-53、AC-55、AC-56、AC-57]
- 变更记录：
  - 20261108_multi-turn-chat 新增每轮播报结束续听契约（受影响 AC-53、AC-55、AC-56、AC-57）
  - API-CHA-03（20261108_multi-turn-chat/SPEC 增量日志）状态 `done` · 方向 需求→接口契约 · 变更项：新增 §1.22 + §1.12 处理逻辑收窄为「首次开启监听」 · 原因：既有规格只覆盖会话首次开启监听 · 关联 AC-53~AC-57 · batchId `20261108_multi-turn-chat-01` · 对端需求份回写：`spec.md` F-11。

### 1.23 交互记忆接入唤醒上报  [覆盖 AC-58、AC-59、AC-60、AC-61、AC-62、AC-63]  [稳定性：新增可选字段向后兼容]

- 用途：在唤醒链路读回并上报本机交互记忆，并把「上一次成功交互」时刻随唤醒送达云端；在成功响应后更新记忆。
- 入参：本机两个非易失键（键定义单点真源见 `../data-model.md` §1.2 / §1.3）、设备当前秒级时刻、下行情绪名、上行报文是否成功送达 / 收到成功响应。
- 出参：`listen.detect` 载荷在既有 `{"state":"detect","text":…}` 基础上追加可选 `last_interaction`；无有效旧值时该键不出现。
- 错误·失败语义：存储读写失败仅跳过本次记忆更新，不得中断唤醒与既有报文发送；未校时（时刻低于可校准门槛）不写、不上报；网络不可达 / 未收到成功响应**不写入**（用户 DEC-1）。
- 兼容策略：新增字段可选，旧服务端忽略未知字段；既有 `listen.detect` 字段与 F-4/AC-43 报文判据不变；心情键只本机留档，不进任何上行载荷。
- 处理逻辑：拆为零依赖纯函数——① 唤醒时读旧值产出上报片段；② 成功响应后产出新值写入（仅成功才写）；心情键仅值变化时触发写入；由 host 单测锁死「读旧 / 上报 / 成功后才写」次序。实际存储写入安排在片内栈任务上下文执行（写 flash 会关 cache，栈不得放 PSRAM，见 embedded2 `AGENTS.md`）。
- 键长约束：两个键名均须 `static_assert` 长度 ≤15 字符（NVS 硬约束，超限真机静默失败）。
- 变更记录：
  - 20261110_record-interaction-memory 新增（受影响 AC-58、AC-59、AC-60、AC-61、AC-62、AC-63）；裁定回写（2026-11-10）：写入时机改为成功响应后（CHK-2/DEC-1/DEC-2）

### 1.24 播放期全双工上行与 barge-in 打断（`app::XiaozhiService` 上行门控 + abort 触发）  [覆盖 AC-100、AC-101、AC-103]  [稳定性：既有半双工默认路径不变，AEC 可用时新增上行能力]

- `OnTtsMessage(state=start)` 的「暂停上行」改为 AEC 可用门控：AEC 可用（板载 esp-sr AFE `AFE_TYPE_FD`，`aec_init = codec_->input_reference()`）→ 播放期不暂停上行，采集经 AFE 消回声后持续 OPUS 编码上送；AEC 不可用（QEMU codec 无 `input_reference`）→ 维持既有暂停（AC-100、AC-103）。
- 播放期 VAD 命中（用户起音，消回声后）→ 走既有 `SendAbortSpeaking()` 发 `abort`（零新增帧类型，CHK-3）；服务端既有 `handleAbortMessage` 受理（AC-101）。
- 验证：设备侧源文件 grep（播放期上行分支以 AEC 可用为门控、`SendAbortSpeaking` 在播放期 VAD 命中路径调用）+ QEMU 日志（无 AEC 时上行静默回归，AC-31）。
- 〔20261123_bargein-echo-gate 增量〕barge-in 触发判定加三道门（AC-144~146、AC-149）：
  - **起音时效**：`playing_` false→true 翻转处清除 `barge_in_pending_`——起音必须发生在播放期间；先于播放置起的残留起音不触发 abort。
  - **AEC 收敛静默窗**：播放开始后窗内（常量初值 1500ms）不触发打断，窗满恢复既有判定。
  - **feed 超限禁打断**：监测窗内 `AfeAudioEngine` feed 超限丢旧计数增长 ⇒ AEC 对齐不可信，丢弃当次起音并记诊断日志。
  - **饱和守卫收紧**（AC-147）：`BargeInBlockedByMicSaturation` 改单条件——近批 mic 峰值 ≥30000 即拦截（削波占比不再是必要条件）。
  - 判定逻辑扩展仍收敛在门控纯函数（`barge_in_gate.h`）+ 应用层喂入点，host 单测同文件纪律不变；协议、abort 帧形态、AC-100/101/103 上行门控口径零变更。
- 变更记录（20261123_bargein-echo-gate）：§1.24 增量——起音时效门 + 静默窗 + feed 超限禁打断 + 饱和守卫单条件化（受影响 AC-144、AC-145、AC-146、AC-147、AC-149）；fetch 任务优先级提升（AC-148）落 `main/audio/afe_audio_engine.cc`。

## 2. 跨接口/全局流程

### 2.1 会话行为契约表（触发→动作）

| 触发 | 动作 | 覆盖 |
| --- | --- | --- |
| 通道会话就绪结果（原 kConnected⇒协商 序列自 2026-10-18 归通道层驱动） | 投 `kCloudConnecting` → 开通道 → 起协商超时定时器 | AC-6/7/8 |
| 握手响应（通道保留类型经 `SetOnHelloAck`） | 解析 `session_id`/`audio_params`（双模：顶层优先、子对象回退、皆缺失保持默认 24000/60）→ 置就绪 → 停定时器 → 投 `kCloudUp` → `on_session_opened_` | AC-6/7/41 |
| 协商超时 | 置错误 → 投 `kCloudDown` | AC-8 |
| 断开/错误 | 关会话（不发 goodbye）→ 停定时器 → 投 `kCloudDown` → `on_session_closed_` | AC-7 |
| `type:ping` | 回 `{"type":"pong","transport":"websocket"}` | AC-9 |
| 其余 JSON | 按类型订阅分发（本层不再全量上送） | AC-12/46 |
| 二进制帧 | 按协商版本解封（v2/v3/裸流）→ `AudioStreamPacket` → 解码回调 | AC-11/12 |
| `SendAudio` | 按版本封装 → `MessageChannel::SendBinary`；未就绪返回 false | AC-11 |

### 2.2 任务模型（音频双任务，设计就位/[T31~T34 未实现]）

- `AudioInputTask`：循环 `codec_->Read(buf, 960)`（960 = 60ms×16kHz）；QEMU REC FIFO 空短读不阻塞 ⇒ 任务内 `vTaskDelay(10ms)` 节流；取到 PCM 且 encoder 就绪且 `running_` ⇒ `esp_opus_enc_process` → 填 `AudioStreamPacket` → `SendAudio()`。
- `AudioOutputTask`：等待 `playback_queue_` 非空 → `codec_->Write(pcm)`；ring 满 `vTaskDelay(1)` 重试；`tts start/stop` 置/清 PLAY 使能。
- 解码回调在传输层收数上下文：仅 `esp_opus_dec_decode` → 入队，不直接 Write；服务端帧率变化时重建 decoder。
- 链路收口：唤醒⇒`StartChat`⇒监听报文 + `StartInput`；首个 tts⇒`StartOutput`；退出⇒`StopInput/StopOutput` + 清队列。
- **语音活动来源分离**（AC-50）：上行采集与下行播出各走独立出口（§1.21），呈现层据此分辨"谁在说话"——上行⇒聆听、下行⇒口型；两向互斥（tts 期间上行采集暂停）。

### 2.3 订阅回调上下文约束

回调在 WS 接收任务上下文执行，重活（下载/渲染）须转应用自有任务（`UpdateDigitalHumanTheme` 已走 theme_updater 任务）。

## 3. 内部模块边界说明（非对外契约，变更不触发跨子工程评审）

- **`xiaozhi_wire` 纯逻辑单元**（`main/xiaozhi/include/xiaozhi_wire.h` + `xiaozhi_wire.cc`，REQ-44.1）：报文构造/解析的零依赖纯函数集，命名空间 `app`，只允许依赖 C/C++ 标准库与零 ESP 依赖头。

  | 纯函数 | 输入→产出 | 委托自 |
  |---|---|---|
  | `JsonGetString` / `JsonGetInt` | 报文/键→字符串/整数（缺失或非法→默认） | 协议层匿名 namespace |
  | `EscapeJsonString` | 文本→最小转义文本 | 原 protocol.cc |
  | `BuildHelloJson(HelloParams)` | 版本/MCP/AEC/采样率/声道/帧长→hello 报文 | 原 `BuildHelloMessage`（组包现归通道，函数供 host 断言字段契约保留） |
  | `ParseServerHelloJson(json)` | 服务端 hello→`HelloResult{session_id, sample_rate, frame_duration}`（未取到记 -1） | `ParseServerHello` 解析段 |
  | `BuildPongJson()` | —→pong 报文 | `SendPong` |
  | `BuildListenDetectJson` / `BuildListenStartJson` / `BuildListenStopJson` / `BuildAbortJson` / `BuildMcpJson` | 会话标识/业务参数→对应报文 | 各 `Send*`（信封化后仅构造 payload 段；带 sid 版本供回归断言） |
  | `EncodeUplinkAudio(payload, ts, ver)` | 载荷/时间戳/版本→二进制帧（v2/v3/裸流） | `SendAudio` |
  | `DecodeDownlinkAudio(data, len, ver, sr, fd)` | 下行帧→`AudioStreamPacket`（长度不足→失败） | `OnData` 二进制分支 |

  约束：`HelloParams`/`HelloResult` 为纯 POD（不复用 `XiaozhiConfig`——其定义头含 ESP 依赖）；字节序与 packed 布局**复用**固件真实结构体，禁第二份实现；语义逐条沿用（回退解析、仅 >0 覆盖）。协议层各构造/解析点改为委托调用，**副作用段保留在对象内**（定时器、状态迁移、事件投递、回调）。
- **表情/主题字段提取头**（`json_type_match.h`/`emotion_field.h`/`xiaozhi_theme_field.h`）：按 key 查找的纯逻辑，双模解析共用。
- **渲染/呈现**：表情上屏属 digital-human 组件；本组件只交付 `ShowEmote`/`PushServerEmotion` 调用点。

## 4. 实现偏差记录（D 段，过程审计留档；正文现状已合入者不再重复）

- **D1 协商由阻塞改异步**：老工程发出 hello 后阻塞等待 10s；重构工程事件循环线程阻塞会卡死总线⇒发后即返、回调驱动解析、超时 `esp_timer` 回落；`OpenAudioChannel()` 返回值语义改"hello 是否发出"。
- **D2 确认 IDF v6.0.2 无 cJSON**：核实成立（v5.5.4 才有）；JSON 载荷定为**文本**，轻量提取（见 plan.md §4 自研举证）。
- **D3 AC-9 判据措辞修订**：转义引号使原 grep 模式不成立⇒改 `ping|pong` 命中 ≥3，语义不变。
- **D4 AC-13 运行验证 SKIPPED**：服务端 `192.168.1.3:8003` 不可达（curl 退出码 7），记条件项不判 FAIL。
- **D5 C 轴语义变更已回写 transport**：云端会话轴触发条件"传输连通"改"协商成功"、翻译点上移；已在 transport 追加 REQ-20/AC-20 并修订 AC-12。
- **D6 表情归应用层回退**：首版误把 `OnEmote` 下沉协议层（违反 REQ-8/9）⇒回退；协议层只上送，应用侧服务类解释 `llm.emotion`。
- **D7 `XiaozhiConfig` 定义缺失补回**：改造注入方式时遗漏结构定义致编译错⇒按 §1.1 字段补回，属既有缺口修复非需求变更。
- **D8 业务从应用入口抽到服务类**：首版 `OnIncomingJson`/`SetEmote` 写在 `application.cc`⇒抽为 `XiaozhiService`（与兄弟服务同构）；连带修订 transport 装配点判据。
- **D9 MCP 注册表占位**：本地注册表缺位，`GetMcpTools()` 返回空/样例仅打通发送链路；真实工具注册归 mcp 组件。
- **D10 QEMU 音频虚拟实现**：无真实硬件时采集静音/播放空接收，链路可编译可观测；真实 codec 待 QEMU MMIO 与真机板（后被 D16 取代）。
- **D11 启动触发点修正**：首版靠主状态联动隐式启动⇒用户纠正为 wake 显式调 `StartChat`（后被 D15 再修正，现状以 D15 为准）。
- **D12 启停命名**：`EnterXiaozhi/ExitXiaozhi`→`StartChat/StopChat`；装配 `Start(App*)` 保持兄弟同构，避免重载撞名。
- **D13 实现修正**：服务层 `app_` 由 `framework::App*` 改 `app::App*`（访问派生取用点）；空闲超时投递改 `EventBus::Instance()` 公共单例（绕 protected 限制）。
- **D14→D17 默认入口两轮往返**：可配置 Kconfig⇒硬编码 `true`（会话态+自动 StartChat）⇒再纠正回硬编码 `false`（钟表态）+ 删 "hello world" 演示桩与 `rendered_once_`；现状=REQ-26 正文。
- **D15 启动编排归状态机 entry/exit**：删除 `WakeService::MaybeAutoStartSession` 与 `boot_auto_wake_pending_`；wake/repl 只触发状态迁移；idle timer 留服务内部（业务协调）。
- **D16 删 AudioService 直连 CodecDevice**：多余间接层+QEMU 造假静音泵⇒删 `main/audio/`，直连 `GetBoard()->GetCodec()`；`CodecDevice` 增补同步 `Read/Write` 虚函数（默认 -1），`QemuCodecDevice` 实现 MMIO `0x6000F000` REC/PLAY FIFO + CTRL 使能位（寄存器与 QEMU `esp32s3_qemu_audio.h` 同步）；TTS 开关映射 `StartOutput/StopOutput`。
- **D18**（=REQ-27 落地）绑定弹回恢复 + 演示桩写缓存。
- **D19**（=REQ-28/29 动因）op 缺口：无 opus/无双任务/未注册下行回调⇒下行无声根因（`on_incoming_audio_ == nullptr` 时 `OnData` 直接 return）；补齐属 D16④ 既定后续任务兑现。
- **D20**（=REQ-30）绑定判定从"云端就绪后"前移至"进入会话第一步"；绑定事实改 OTA 通道下发。
- **D21 协议层单文件化**（2026-10-17）：抽象层自建成起无第二派生（不迁 MQTT）⇒并处于 `xiaozhi_protocol.{h,cc}`；类型/接口签名语义不变、调用点零改动、行为零变更；连带修订 AC-1/10/45 判据路径。
- **D22 绑定注入开发桩**（2026-09-26 用户指定）：开发环境 NVS 无绑定缓存致启动即弹绑定模式打断调试⇒`App::Init()`（Storage::Init 之后、任何云端事件前）`Binding::SetBound(true)` 模拟注入；真实绑定服务落地后移除。
- **D23 判据口径修正**：`xiaozhi::Transport` 宽判据会误伤 `TransportState` 枚举⇒AC-47 判据排除状态枚举（口径记 transport design D3）。
- （REQ-44 路线取舍）弃用"QEMU 侧注入替身"路线 A 的实测依据：工程无 `ut` 自定义目标、`idf.py ut` 非 IDF 内建 action、违背 AGENTS"能 host 就不 QEMU"；方案 b（纯逻辑抽取 + host ctest）行为零变更、秒级反馈——2026-10-14 拍板。

## 5. 风险留档

- 无 JSON 库⇒服务端复杂报文后续解析成本高（缓解见 plan.md §4）。
- 通道单点订阅/多消费者：已由 MessageChannel 订阅制解决（transport 主 spec）。
- 协商异步化后 C 轴就绪晚于传输连通：以 `kCloudConnecting` 中间态表达。
- 运行验证依赖服务端可达：结构断言+构建为主闸，运行项记条件项 SKIPPED（quickstart §4）。

## 变更记录（本文件）

- 20261020_spec-migration 自旧 `design.md` §0~§8.15 拆分迁入（契约逐条保留稳定性标注与变更记录），设计口径零变更。
- 20261020_spec-conformance 重写——§1 各对外契约方法按 plan skill「产出物 C / C-1」逐接口展开，补全 用途/入参/出参/错误·失败语义/兼容策略/处理逻辑/覆盖 AC/变更记录 八项必填字段；D 段与风险段保留。
- 20261110_record-interaction-memory 新增 §1.23 交互记忆接入唤醒上报（受影响 AC-58、AC-59、AC-60、AC-61、AC-62、AC-63）
- API-CHA-01（20261110_record-interaction-memory/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §1.23（读旧 → 上报 → 写新三次序、可选字段、写栈片内约束、键长静态断言）· 原因：既有唤醒上报不携带历史交互时刻，设备端无交互记忆 · 关联 AC-58~AC-63 · batchId `20261110_record-interaction-memory-01` · 对端需求份回写：`spec.md` F-12。
- 20261114_full-duplex-voice 新增 §1.24 播放期全双工上行与 barge-in 打断（AC-100、AC-101、AC-103）；既有半双工默认路径不变、协议零新增帧。
- API-CHA-01（20261123_bargein-echo-gate/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：§1.24 增量——barge-in 触发判定三道门（起音时效 / 收敛静默窗 / feed 超限禁打断）+ 饱和守卫单条件化 · 原因：真机误打断根因链（起音先于播放、AEC 对齐被破坏、守卫双条件被近饱和残留溜过） · 关联 AC-144~AC-147、AC-149 · batchId `20261123_bargein-echo-gate-01` · 对端需求份回写：`spec.md` F-18（F-CHA-01）；机制细节真源：`design.md` §3.10。

## 20261121_ai-settings-relocate 设备端契约增量（SPEC 步骤 4 · CHK 待裁定）

### §1.25 聊天输出语言的 NVS 存取、MCP 工具与上报

> 语言值**只在设备端持久化**（与音量/亮度共用 NVS 真源模式），服务端零存储。链路套 `sound_volume` 同构（MCP 工具 → NVS 键 → 开机恢复 → 上报）。

- **NVS 键**：新增 `language` 键（字符串，取值 `zh`/`en`），与既有音量/亮度键同域；开机恢复时读取并装载为设备当前语言。
- **MCP 工具**：新增 `device.set_language`（入参 `language`，校验 `zh`/`en`，写入 NVS 并返回确认值），由服务端在移动端设置语言时经工具调用下发（路径：移动端 AI 页 → 服务端 → 设备工具调用 → NVS 写入 → 确认值响应回填移动端，同 `device.set_volume`）。
- **上报**：设备在 hello 协商帧携带当前 `language`（CHK-1 落定：握手即定、与会话同步、零额外帧）；服务端据此渲染 `{{language}}`。
- **读取**：移动端进 AI 页时经既有 `GET /xiaozhi/ai/settings` 聚合取值（CHK-2 落定：响应增 `language` 字段，不新增端点），服务端从 hello 帧已建立的连接上下文读取设备语言值聚合返回。

- API-CHA-02（20261121_ai-settings-relocate/SPEC 增量日志 · 状态 `pending-sync`） · 方向 需求→设计 · 变更项：新增 §1.25（NVS `language` 键、`device.set_language` MCP 工具、上报承载、聚合读取） · 关联 AC-139、AC-143 · batchId `20261121_ai-settings-relocate-01` · 对端需求份：`spec.md` F-24。

## 20261123_interrupt-audio-continuity 设备端契约增量（SPEC 出口冻结）

### §1.26 上行采集流连续性（tts stop 门控修订）（API-CHA-04）

- 具 AEC 能力板（真机 AEC 板 / QEMU 具参考通道）：`tts stop` 不执行 `input_flush_` 排空与 AFE Reset——上行采集流全程连续，用户实时帧零丢失（AC-161）。
- 非 AEC 板：维持既有 flush + Reset（防上行抑制期回声残留）。
- 对服务端帧行为零变更：打断后仍补发 `listen start`（处置语义见 `xiaozhi-esp32-server-api.md` §1.16）、打断期语音帧照常上行。

- API-CHA-04（20261123_interrupt-audio-continuity/SPEC 增量日志 · 状态 `done`（实现已同步：uplink_flush_gate.h AEC 门控落地，moe 板 build EXIT=0）） · 方向 需求→设计 · 变更项：新增 §1.26（AEC 门控 flush/Reset、帧行为零变更声明） · 原因：打断丢音根因链治本 · 关联 AC-161 · batchId `20261123_interrupt-audio-continuity-01` · 对端需求份回写：`spec.md` F-26（F-CHA-01）。

## 20261130_offline-wake-prompt 设备端契约增量（SPEC 步骤 4 落盘 · 待裁定）

### §1.24 离线唤起本地播报与定时回钟表（API-CHA-15）

- **触发点**：仅 `StartChat` 的 `kCloudDown && !OpenSession() && is_wake` 失效分支（现 `xiaozhi_app.cc:918-928`）；其余 C 轴分支契约零变更。
- **本地播报端口**：`PlayPrompt(PromptId::kNetworkUnavailable)` 由日志升级为本地预置 **Opus** 播放；资源为 `assets` 分区内构建期离线生成的 **24kbps/16kHz/mono/60ms `.ogg` 文件**（设备路径 `/assets/xiaozhi/network_unavailable.ogg`，约 6.8KB，随 `assets.bin` 烤入），可仅替换同名文件更换内容、无需重编 C 源码；设备运行时零联网、零密钥、零新增第三方解码器依赖。播报触发时先在**片内栈上下文**用 `Storage::file().Open(path,"rb")` 整段预读入内存（<8KB），再交独立 PSRAM 栈播报任务做纯内存 Ogg 解析 + Opus 解码成 16kHz PCM，经 `EnsureCodec()` → `StartOutput()`（幂等）→ `framework::DeliverPcm()` 背压循环 → 播完 `StopOutput()` 并关解码器；**禁在 PSRAM 栈任务内读 flash**（断言复位红线）。解码路径复用组件自带 OGG simple decoder（`CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT=y`），`pre_skip` 与尾部 DTX 静音按 20261201 口径处理（收尾 ≤100ms）。与服务端下行 TTS 播报互斥（同一时刻 codec 输出仅一路占用，不与会话解码器/解码任务共用）。其余 `PromptId` 端口语义零变更。
- **定时回钟表**：播报结束回调内启动独立一次性 esp_timer（10s 固件常量），到点 `StopChat()` + 投 `kAppEventBase::kXiaozhiIdleTimeout`；状态机 `kAiChatting + kXiaozhiIdleTimeout → kClock` 与 AppManager `Resume(clock)` 复用既有链路，零新增迁移、零协议帧变更。
- **取消/降级**：播报期间再次唤醒 / 主动退出 → 停播 + 取消定时器，走既有打断 / 退出语义；资源不可读 / 播放失败 → 降级日志 + 表情提示，定时器仍装载保证回钟表。
- **不变量**：C 轴三态语义、`idle_two_stage_gate` 两档计时、状态机迁移表、协议帧格式、server / mobile 子工程均零变更。
- **解码器生命周期互斥（API-CHA-18，20261201_opus-dec-lifecycle bugfix）**：离线提示重复唤起须先置 cancel 并有界等待旧播报任务退出（`offline_hint_exited_`）再拉新任务，超时仅装 10s 定时器降级；`offline_decoder_` 的 open/decode/close 收敛在播报任务栈内；会话解码器 `opus_decoder_` 的 close-重建与 decode 收敛同一专用互斥（不复用播放队列互斥），杜绝跨任务悬空句柄致 `esp_opus_dec_decode` 报 `handle(0)`（AC-202；AC-199 codec 输出互斥语义不变）。

- API-CHA-15 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §1.24（本地播报端口、独立 10s 定时器、复用 kXiaozhiIdleTimeout 回钟表、互斥与取消/降级、协议零变更声明） · 原因：用户「唤起但服务器未连接须提示、提示完 10s 回钟表」拍板 B 本地语音 · 关联 AC-196、AC-197、AC-198、AC-199、AC-200 · batchId `20261130_offline-wake-prompt-01` · 对端需求份回写：`spec.md` F-CHA-19。
- API-CHA-16 状态 `pending-impl-sync` · 方向 用户纠偏→设计（DEC-9 重裁） · 变更项：§1.24 本地播报端口由裸 PCM 90KB 改为 Opus 裸帧约 4.6KB + 独立解码器/充裕栈播放任务；协议帧与 C 轴契约零变更声明不变 · 原因：用户纠偏体积太大、改 Opus 方案 · 关联 AC-196 · batchId `20261130_offline-wake-prompt-01` · 对端回写：`spec.md` F-CHA-20、`design.md` D-CHA-29。
- API-CHA-17 状态 `pending-impl-sync` · 方向 用户纠偏→设计 · 变更项：§1.24 本地播报端口由内嵌裸帧常量改为 assets 分区 `.ogg` 文件（24kbps/16kHz/mono/60ms、约 6.8KB、可独立替换）+ 片内栈整段预读 + 内存 Ogg 解析/Opus 解码（复用 OGG simple decoder、pre-skip 与尾部 DTX 处理、禁 PSRAM 栈读 flash）；协议帧、C 轴三态、idle 两档计时、状态机迁移、server/mobile 零变更声明不变 · 原因：用户真机反馈"拖音、不清晰"+ 拍板 assets ogg 方案 · 关联 AC-196、AC-201 · batchId `20261201_offline-prompt-asset-ogg-01` · 对端回写：`spec.md` F-CHA-21、`design.md` D-CHA-30。
- API-CHA-18 状态 `done` · 方向 实现暴露缺陷→设计（bugfix 边界补全） · 变更项：§1.24 新增解码器生命周期互斥段——离线提示重复唤起先等旧播报任务退出（`offline_hint_exited_` 有界等待、超时降级仅装定时器）、`offline_decoder_` open/decode/close 收敛播报任务栈内、会话解码器 close-重建与 decode 同一专用互斥；协议帧与 C 轴契约零变更声明不变 · 原因：真机 `ESP_OPUS_DEC: Invalid parameter, handle(0)` 竞态复盘 · 关联 AC-199、AC-202 · batchId `20261201_opus-dec-lifecycle-01` · 对端回写：`spec.md` F-CHA-22、`design.md` D-CHA-31、`integration-test.md` TC-CHA-25。
