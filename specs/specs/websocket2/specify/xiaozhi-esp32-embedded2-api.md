# 接口设计：xiaozhi-esp32-embedded2 子工程 · websocket2 组件（现状）

- 契约来源：本文件即 embedded2 侧 `framework::WebSocketService` 与板级网络接口扩展点的接口契约定义处（其余子工程文档只引用；字段口径看 `data-model.md`）。
- 落点：`xiaozhi-esp32-embedded2/components/framework/ws/`（声明头集中于 `ws/include/`：`ws_service.h` / `ws_config.h` / `ws_events.h`；实现 `ws_service.cc` 留模块根目录）。板级接入点：`components/framework/device/network.h`（扩展点）、`components/board_qemu/include/qemu_devices.h`、`components/board_waveshare_amoled_175c/include/waveshare_devices.h`。失败路径修复落点：`components/78__esp-ml307/src/{esp/esp_tcp.cc, web_socket.cc}`（vendor 副本）。
- 历史落点：首轮曾在应用侧 `main/services/websocket_client.{h,cc}`，第二轮整体上提为框架单例并删除该目录（旧 AC-2 判据路径以本现路径为准）。
- 分层：对外契约见 §1；跨接口/全局流程见 §2；内部模块边界见 §3（非对外契约，不触发跨子工程评审）。

## 1. 对外契约接口

### 1.1 框架传输服务（`framework::WebSocketService`，全局单例）

### `WebSocketService::Instance()` —— 单例入口  [覆盖 AC-9, AC-10]  [稳定性：契约不变]
- 入参：无；出参：服务单例引用
- 失败语义：无（构造期零副作用，永不失败）
- 兼容策略：入口形态跨轮次不变；构造私有、禁拷贝，析构仅回收定时器与连接对象（不投递事件）
- 处理逻辑：返回函数内静态实例；**构造体为空**——不建连接、不订阅、不创建任何运行资源（延迟初始化护栏由 `Start` 承担）
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-9/10 第二轮定稿；AC-10 判据"构造体为空"经复核成立）

### `WebSocketService::Start(NetworkInterface* net, const WebSocketConfig& cfg)` —— 唯一启动入口（配置注入 + 延迟初始化 + 首次起连三事合一）  [覆盖 AC-7, AC-10, AC-15, AC-16, AC-17, AC-22]  [稳定性：契约不变]
- 入参：`net` 板级底层网络接口（经 `board → GetNetwork()->GetNetworkInterface()` 取，可为空 ⇒ 不建连）；`cfg` 连接参数（来源完全由调用方决定，框架不读存储）
- 出参：无（`void`）
- 失败语义：常驻连接任务创建失败 ⇒ **错误级日志留痕且不置已初始化标志**（连接循环缺席即永不自愈，必须可见；下次 `Start` 可再试）；`net` 为空 ⇒ 告警"已启动但无网络接口，不会连接"，资源仍完成初始化；空地址在**连接动作**处才判定并跳过（不在入口拒绝，避免"配置未就绪即报错"的伪失败）
- 兼容策略：**第四轮起无独立配置入口**（原"经配置入口注入"表述全工程废止，`SetConfig` 符号零命中）；取消独立配置入口的代价＝不再支持"只改配置不起连"，若未来需换地址重连须先强制关闭再 `Start`（本轮未实现，见 §4 观察项）；签名跨轮次不变
- 处理逻辑：**先**锁内写配置（定时器周期取自配置，必须早于定时器创建）→ 记网络接口 → `if (!started_)` 护栏内创建保活定时器（自动重载）/ 重连定时器（一次性）/ 订阅链路事件 / 创建常驻连接任务 → 置已初始化 → 打印启动可观测信息 → 末尾 `TriggerConnect()`（握手不在本上下文执行）
- 幂等边界：第二次及以后仅更新配置与接口、再投递一次起连；不重建定时器、不重复订阅、不重复创建任务；重复起连无害（已连时连接动作自行跳过）
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-14/15/16 第四轮定稿并复跑；任务创建失败留痕为 2026-10-14 落地、旧清单未承载，本次补挂 AC-22）

### `WebSocketService::TriggerConnect()` —— 显式请求一次连接  [覆盖 AC-16, AC-22]  [稳定性：契约不变]
- 入参：无；出参：无
- 失败语义：常驻连接任务尚未创建时静默无效果（投递目标不存在）；已连接时由连接动作自行跳过，不产生新状态
- 兼容策略：与链路就绪自动起连、断线退避重连**共用同一投递动作**（`ConnectAsync`），语义恒为"请求一次连接"，不引入新连接状态或新的初始化副作用
- 处理逻辑：仅向常驻连接任务发通知（可从任意任务/回调安全调用，零阻塞）
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-15 为"既成实现补记"——该入口在第三轮前已存在并为取址流程所用）

### `WebSocketService::SetOnData(DataCallback cb)` —— 注册收数回调  [覆盖 AC-6, AC-11]  [稳定性：契约不变]
- 入参：`cb(data, len, binary)`——原始字节与帧类型标志
- 出参：无
- 失败语义：未注册时收到数据仅刷新活跃时刻并返回（无消费者安全）；回调在底层收数任务上下文**同步**执行，实现方须轻量、不得阻塞（阻塞即拖慢收数）
- 兼容策略：签名跨轮次不变；本组件**不解释任何字段**（AC-6 边界），业务解析由 `specs/specs/xiaozhi-service/` 承担
- 处理逻辑：保存回调对象；底层数据事件里先透传、再更新活跃时间戳
- 变更记录：
  - `20261020_websocket2` 迁移登记

### `WebSocketService::Send(const std::string&)` / `SendBinary(const void*, size_t)` —— 文本帧 / 二进制帧发送  [覆盖 AC-6, AC-24]  [稳定性：契约不变]
- 入参：文本串 / 数据指针 + 长度
- 出参：`bool`（是否成功送出）
- 失败语义：连接未就绪 ⇒ 返回 `false`（不排队、不重试、不崩溃）；由调用方决定后续处置
- 兼容策略：文本/二进制两形态跨轮次不变；二进制帧为会话音频通路（协议语义不属本组件）
- 处理逻辑：锁内取连接对象并判连接状态 → 送出；上行文本内容仅在调试级别记诊断日志（AC-24）
- 变更记录：
  - `20261020_websocket2` 迁移登记（上行诊断埋点为现码行为、旧清单未承载，归入 AC-24）

### `WebSocketService::OnEvent(base, id, payload)` —— 网络链路事件消费（`framework::Subscriber` 覆写）  [覆盖 AC-3, AC-5, AC-14]  [稳定性：契约不变]
- 入参：事件三元组（非链路事件 base 直接忽略）
- 出参：无
- 失败语义：链路就绪 ⇒ 使能自动重连、复位退避基数、投递连接；链路断开 ⇒ 锁内置禁重连、经定时器投递强制关闭（拆除与析构不在回调上下文）
- 兼容策略：本组件只消费链路事件、**不**投递应用域事件；配网期不投链路就绪事件这一板级既有约束，是"配网态不联网"语义的现状保证（REQ-19 未落地期间该保证不由本组件提供，见 §2.3）
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-3 首轮；REQ-19 拟在本分支加使能守卫——**未落地**，见偏差⑥）

### 1.2 板级网络接口扩展点（框架 → 板）

### `framework::NetworkDevice::GetNetworkInterface()` —— 底层网络接口上抛  [覆盖 AC-1, AC-18]  [稳定性：契约不变]
- 入参：无；出参：底层网络接口指针（可创建 WebSocket / TCP），**默认返回 `nullptr`**（不具备该栈的设备不覆写）
- 失败语义：返回空 ⇒ 上层（取址流程 / 本服务）据此不发起连接，并打印"无可用网络接口"类告警
- 兼容策略：框架侧仅前置声明该类型、**不引入传输栈头文件**（保持框架板级无关）；覆写点随板新增而扩展，已覆写板不受影响
- 处理逻辑：板级实现持有传输栈的网络对象并按同构方式返回其引用
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-1 首轮 QEMU 板 / REQ-18 第五轮 WiFi 板；STA 默认路由即默认 netif，故无需额外绑定接口句柄）

## 2. 跨接口/全局流程

### 2.1 连接与自愈主线（`Connect`，现状）  [覆盖 AC-5, AC-7, AC-11, AC-14, AC-16, AC-22, AC-23]

```
ConnectAsync() 通知 → 常驻连接任务 fw_ws_conn 串行执行 Connect():
锁内快照：已连 ⇒ 跳过；取 cfg 与 net 副本（cfg 可能被 Start 并发改写，须复制后脱锁使用）
if (url 空)      ⇒ 告警 "no websocket url configured, skip connect" ⇒ return（不重试）
if (net == null) ⇒ 告警 "no NetworkInterface, skip connect"        ⇒ return（不重试）
ws = net->CreateWebSocket(1);  失败 ⇒ ESP_LOGE "failed to create websocket" ⇒ return
握手头：Authorization（token 非空；无空格则补 "Bearer " 前缀）
        Protocol-Version（注入版本）
        Device-Id / Client-Id（设备 MAC 12 位小写十六进制；优先有线 MAC，失败回退无线 MAC）
注册回调：OnData（透传 + 刷新活跃）/ OnConnected / OnDisconnected / OnPong
ESP_LOGI "connecting to <url> (version N)"
result = ws->Connect(url)                      // 阻塞式握手，已在本任务内，不阻塞他人
if (!result) {
    ESP_LOGE "connect failed: <error name>"
    ① Post(kWebSocketEventBase, kError, WebSocketStatusEvent{code})     // REQ-13：esp-ml307 在 TCP/DNS 阶段不回调断开/错误
    ② 锁内读 auto_reconnect_ → 锁外 ScheduleReconnect()                 // 与断线路径同等处理，绝不一次性放弃
    return;   // 局部对象析构即关闭（底层失败路径的确定性释放见 §2.2 / AC-21）
}
锁外替换：锁内 move 出旧对象、换新对象；锁外析构旧对象（先摘全部回调）——避免与底层收数任务的断开回调重入死锁
OnConnected ⇒ 置连接可用、刷新活跃、退避复位为基数、停重连计时、重置保活计时、Post kConnected
OnDisconnected ⇒ 置不可用、Post kDisconnected{0}、允许时 ScheduleReconnect()
```

- **三种早退不重试**（无地址 / 无接口 / 已连）——`REQ-13` 的重试触发条件严格限于"连接动作返回失败"。
- **锁纪律**：状态读写在锁内，任何阻塞动作（握手、关闭、析构、排定重连）在锁外。
- 变更记录：
  - `20261020_websocket2` 迁移登记（旧 design §3/§8/§10.1 三处描述合并为现状单一流程；握手头契约与诊断日志埋点为补录项，见 §4）

### 2.2 失败路径的资源释放（第七轮 REQ-21，落点在 vendor 传输栈）  [覆盖 AC-21]

```
底层 Tcp::Connect：建 socket → 设 SO_RCVTIMEO（有限接收超时）→ 创建接收任务（栈 8192）
接收循环：recv 返回且 errno ∈ {EAGAIN, EWOULDBLOCK, ETIMEDOUT} ⇒ 视为空闲，回到循环顶部检查退出条件后 continue
          （★ lwIP 下 SO_RCVTIMEO 超时的 errno 是 ETIMEDOUT，不是 EAGAIN；漏判即把正常空闲误断为致命错误）
底层 Tcp::DoDisconnect：shutdown(fd, SHUT_RDWR) → close(fd) → 有限等待接收任务退出
          （先唤醒阻塞中的 recv，再关 fd；否则只能等接收超时，并出现 "Failed to wait for receive task exit"）
底层 WebSocket::Connect 握手失败/超时/建连失败/发送失败 4 个分支：返回前 CloseTransport() 显式释放，不靠析构兜底
```
- 与 §2.1 的分工：`REQ-13` 只约束"失败后要重试"，`REQ-21` 补的是"失败后要释放"——两条互不替代、口径互不影响。
- 副作用回归（实测）：该修复同时让接收任务借 `ETIMEDOUT → continue → 检查连接状态` 可靠退出，不再依赖 `shutdown` 唤醒；同时修复了 HTTP/OTA 响应接收期间被误断的问题（同一 `errno` 语义缺陷）。
- 边界护栏：`managed_components/` 一律不就地改；改动只落工程内 vendor 副本 `components/78__esp-ml307/`，由 `components/board_qemu/idf_component.yml` 的 `override_path: ../78__esp-ml307` 指入（目录名须与受管组件同名，否则 CMake 短名别名 `esp-ml307` 失配）。
- 变更记录：
  - `20261020_websocket2` 迁移登记（旧 requirements/spec 把该目录记作 `components/esp_ml307/`——与现码不符，见偏差⑤）

### 2.3 显式停止与恢复（目标 · **未落地**）  [对应 AC-19]

- 设计：新增 `void Stop()`——锁内置**使能标志**为假 + 强制关闭底层连接 + 停两个定时器，**不**重置已初始化标志（定时器 / 总线订阅 / 常驻连接任务保留，可经 `Start` 幂等复用）；`OnEvent` 的链路就绪分支加使能守卫（停止后 `kNetworkUp` 不再自动起连）；`Start` 内置使能为真。
- 配置复用注意：`Stop` 后再次 `Start` 若携带**新地址**，按 §1.1 现契约 `Start` 只更新配置并投递起连——本流程因 `Stop` 已完成拆除，故顺序须为「先 `Stop()` 再 `Start(net, new_cfg)`」，不得依赖 `Start` 自行换址重连（该能力本轮不提供）。
- 消费方与依赖：`specs/specs/ota/` F-5 生命周期门控（原 REQ-7~10 / AC-8~11）在"退出运行态"动作里调用本 `Stop()`；该门控另需 `specs/specs/wifi-provisioning/` 的"退出配网不自伤断网"（其 REQ-22，已闭环）。三者构成一个跨组件改动集，**本条未落地即 ota 门控的阻塞依赖**。
- 现状核实（2026-10-20 迁移对齐）：`ws_service.h` 无停止入口声明、`ws_service.cc` 无使能标志与守卫；逻辑传输层虽有 `Stop()`，但其实现只注销总线订阅、不拆底层连接、不禁自动重连（`specs/specs/transport/` 口径）。
- 变更记录：
  - `20261020_websocket2` 迁移登记（REQ-19 / AC-19 为 2026-09-21 第五轮设计定稿，从未落地；checklist DEC-1 人工裁定保留需求、如实标注）

### 2.4 线程与执行上下文模型（正确性护栏）  [覆盖 AC-8, AC-22]

| 执行上下文 | 承担什么 | 禁止什么 |
| --- | --- | --- |
| 框架事件循环任务（`OnEvent`） | 改标志 + 投递（通知常驻任务 / 经定时器投递强制关闭） | 任何阻塞网络动作 |
| 常驻连接任务 `fw_ws_conn`（栈 16384） | 串行执行 `Connect`（阻塞握手 / TLS）、局部对象析构 | 被并发调用（单一消费通知） |
| 定时器守护任务（`Tmr Svc`，栈小） | 保活判定（发 Ping）、重连退避翻倍 + 投递连接 | 在栈内做握手（曾致栈溢出，为常驻任务化的直接原因） |
| 底层收数任务（传输栈内） | 透传数据 / 刷新活跃时间戳 / 轻日志 | 调用方在此上下文执行重活 |
| 调用方线程（取址任务等） | `Start` / `TriggerConnect` / `Send` | 期望 `Start` 同步完成握手 |

- 共享状态由单一互斥锁保护；**阻塞操作与对象析构一律移出锁外**（锁内 move 出、锁外销毁），避免与传输栈收数任务的断开回调重入死锁（AC-8 运行段判据）。
- 变更记录：
  - `20261020_websocket2` 迁移登记（旧 design §4 的"定时器回调内直接执行连接"已被常驻任务模型取代，为偏差①的一部分现况修正；本表按现码重写）

## 3. 内部模块边界说明（非对外契约）

- `ws/` 模块内私有成员函数：`Connect` / `ForceClose` / `KeepAlive` / `ScheduleReconnect` / `ConnectAsync` / 任务体 `ConnectTaskLoop` / 两个定时器静态回调 / 强制关闭投递桩 `PendClose`——变更不触发跨子工程评审；对外仅 §1.1 六个公开入口。
- 事件 base 的定义形态（内联变量而非集中定义）属链接层面内部决策，唯一理由是规避静态库链接顺序导致的未定义引用（见 `data-model.md` §2.1）；对订阅者语义无影响。
- 与相邻层的边界：`components/framework/transport/`（逻辑传输适配器，订阅本组件事件并转译为传输状态）与 `components/framework/message/`（消息通道）归 `specs/specs/transport/`；本组件不感知其存在。
- 可测性：本模块与 FreeRTOS / 互斥锁 / 传输栈类型强耦合，无 host 可编译纯逻辑单元（改进候选见 plan.md §4 说明项）。

## 4. 偏差与对齐记录

- **偏差①（首轮 2026-09，心跳形态）**：心跳采用 WebSocket **Ping 控制帧**（传输层原生），而非既有工程的会话层 JSON `ping/pong`——后者属聊天协议语义，按 REQ-6 不迁。不改契约、不新增 AC。
- **偏差②（2026-10-20，迁移对齐 · C 轴翻译判据的注释命中误读）**：旧 AC-12/AC-20 以"应用主入口文件内扫描 `kCloudUp` 关键词返回空"为判据。现码该文件含**多处提及这些事件的注释文本**（说明默认状态机如何识别 C 轴、绑定兜底路径等），该扫描已不成立；但**投递语句确已不存在**（实测仅命中 `kBindOk` 投递），即原判定意图成立、判据表述失效。处置：判据收敛为"无云端上线/回落**投递**"（quickstart 已给可用命令，AC-12/AC-20 括注同步修正），不改需求语义、不新增 AC。
- **偏差③（2026-10-20，迁移对齐 · 首轮日志文案与状态翻译归属废止）**：旧 AC-3/AC-4 的运行判据写的是首轮实现形态的日志文案（应用侧客户端形态的 `WS client connecting/connected`、`WS force close`）与"框架直投 `kCloudUp`/`CloudUp posted`"。现码：框架侧标签为 `FW-WS`，文案为 `connecting to …` / `connected` / `force close (real disconnect)`；`kCloudUp` 投递点已随第二/第六轮上移至应用侧会话服务。处置：AC-3 运行段改按现文案锚点（真源 `data-model.md` §3 日志标签），AC-4 本体改写为现状通路判据、原口径标注废止（编号保留）。
- **偏差④（2026-10-20，迁移对齐 · 启动调用点路径）**：旧 AC-17/AC-15 判据路径记为 `main/services/ota_service.cc`；该模块后按"每功能模块独立建目录"迁至 `main/ota/`（同 ota 组件同源记录）。处置：判据路径以现码为准（`main/ota/`，真源见 quickstart），AC 判据语义不变。
- **偏差⑤（2026-10-20，迁移对齐 · vendor 目录名）**：旧 AC-21 与旧 `tasks.md` T20 把工程内 vendor 副本记作 `components/esp_ml307/`，而同一轮 T21/T22 与 `.loop-state.json` 记作 `components/78__esp-ml307/`；现码实为 **`components/78__esp-ml307/`**，被板组件依赖声明 `override_path: ../78__esp-ml307`（目录名必须与受管组件同名，否则 CMake 短名别名失配——该约束在实现轮已被踩到并修正）。处置：AC-21 判据与 `data-model.md` §4、`quickstart.md` 命令全部按现码路径修正；旧文档内部两处路径互斥的事实记入台账与本组件 review 留档。
- **偏差⑥（2026-10-20，迁移对齐 · REQ-19 未落地）**：核实 `ws_service.h/.cc` **无停止入口、无使能标志、链路就绪分支无守卫**，逻辑传输层的 `Stop()` 只注销订阅——REQ-19 / AC-19 为 2026-09-21 设计定稿但从未落地。处置：spec F-4 如实标注"未落地·保留"，正文保留目标设计口径（§2.3），tasks 入「未闭环与下轮目标」；**不选**"删除条目视为需求消失"（门控动机仍在），**也不选**"本次迁移顺带实现"（跨组件改动集，超出迁移范围）——人工裁定见 `checklist.md` DEC-1。本条直接导致 `specs/specs/ota/` F-5 门控（其 AC-10）无法落地。
- **偏差⑦（2026-10-20，迁移对齐 · 事件四态与三投递点）**：旧 REQ-11 表述为广播"Connecting/Connected/Disconnected/Error"四态；现码枚举四态齐备但**实际投递三处**（无"开始建连"投递点）。处置：`data-model.md` §2.1 如实标注；AC-11 判据本就只要求"连接/断开/错误可观测"，故不改判据、不新增未落地条目，仅禁止文档声称四态均已广播。"开始建连事件是否补投或从枚举删除"记入 tasks 未闭环候选（属实现细节，不动 AC）。
- **偏差⑧（2026-10-18 实现轮，收数超时 errno 语义回归 + 修复）**：`REQ-21` 的接收超时改造引入回归——非致命分支只捕 `EAGAIN/EWOULDBLOCK`，而 **lwIP 下 `SO_RCVTIMEO` 超时的 errno 是 `ETIMEDOUT`**，导致正常接收空闲被误判为致命错误并断开：HTTP/OTA 在响应到达前被误断（报"等待 HTTP 内容接收超时"）、拿不到地址；服务端侧经外部客户端实测 `200` + 含 `websocket.url` 的 JSON，确认为设备侧回归。修复：非致命判定补入 `ETIMEDOUT`（并同步注释说明 lwIP errno 语义），重编通过（`embedded2.bin` 0x1d54d0，app 剩余 56%）。该修复同时坐实 REQ-21 的退出目标（不再依赖 `shutdown` 唤醒接收任务）。登记口径：AC-21 结构断言段含此项（`data-model.md` §4）。
- **补录（2026-10-20）**：三项现码已落地、旧清单零承载的现状能力入册——① 连接动作的执行上下文约束与任务创建失败留痕（→ AC-22）；② 握手请求头契约（鉴权头 + 前缀补全 / 协议版本头 / 设备标识两头 / MAC 优先回退，→ AC-23）；③ 收发诊断日志节流（调试级别、二进制帧不记录、固定缓冲截断 512，→ AC-24）。
- **观察（未改口径，留待核对）**：`is_open_` 为连接状态的本地镜像但发送判定实际依赖底层对象的连接状态（存在冗余状态，非缺陷）；取消独立配置入口后"只改配置不起连"不再可用（§1.1 兼容策略已记），若未来出现换地址重连需求须先补强制关闭再启动。
- 20261028_specs-rewrite 结构重写（续跑补正）：本文件自 `plan/embedded2-api.md` 改名迁入（前缀=子工程目录全名）并完成路径改写；上一轮重写版按方法分组压缩了逐方法契约（Instance/Start/TriggerConnect/SetOnData/Send/SendBinary/OnEvent/GetNetworkInterface 的入参/出参/覆盖 AC 标注）与符号级细节，本版按内容零变更约束恢复原文（上轮重写版看 git 历史）。
