# 接口设计：xiaozhi-esp32-embedded2 子工程（sleep 组件 · 现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件即 embedded2 侧 sleep 相关接口契约的定义处（其它组件只引用；资产/分区/状态机数据口径见 `../data-model.md`）
- 分层：对外契约见 §1；跨接口流程与任务模型见 §2；内部模块边界与**代码目录**见 §3（非对外契约，不触发跨子工程评审）
- 宪法符合性：通过（契约落点均在 `main/` 应用侧与板级组件内，依赖方向 `main → board_moe → framework`；业务语义不沉框架/传输层；纯逻辑引擎 host 可编译）

## C-0 契约分层

- **对外契约（§1）**：被跨模块/跨组件消费的面——SleepApp 应用接口、命令执行入口、手势等价输入入口、MCP 睡眠工具、sleep-state-changed 上报报文、XiaozhiApp 两项门控增量、应用域睡眠事件、`music` 信令订阅。逐条带稳定性标注与变更记录。
- **内部模块边界（§3）**：动画引擎 `sleep_fx.c`、表盘管理器 `sleep_dial`、串口控制台 `sleep_console`、主题管理器 `sleep_themes`、配置 `sleep_config`、定时进入 `sleep_sched`、独立睡眠音频管线 `sleep_audio`——内部实现，非对外契约（代码目录见 §3.1）。

## 1. 对外契约接口

### 1.1 `app::SleepApp` —— 睡眠模式前台应用  [覆盖 AC-1~AC-7（F-4）、AC-1~AC-8（F-1）]  [稳定性：契约不变（本需求首版）]

- 用途：实现应用管理器 `Application` 接口的睡眠态前台应用；持有表盘管理器、命令入口、协议 glue；`State()` 返回睡眠二级态。
- 入参（生命周期，由 `AppManager` 驱动）：`Init()`（一次性：建表盘管理器、注册 MCP 工具、订阅事件与 `music` 消息、起串口控制台任务（非 qemu 板）、建睡眠定时器）；`Start()`（进入前台：加载场景资源→表盘上屏→上报 playing）；`Pause()`（离开前台：表盘隐藏、停动画、清音频队列请求）；`Resume()`（回前台：表盘重新上屏）；`Stop()`（同 Pause，释放性收摊）；`SetApp(framework::App*)`（注入入口基类，取 `GetBoard()` 得显示/编解码设备）。
- 出参：`State()` 返回睡眠二级态常量；`Execute()`/输入处理方法见 1.2/1.3。
- 失败语义：场景资源缺失/损坏 → 该场景呈现失败、保持进入前界面并上报 stopped(error)（F-1 AC-5）；资源加载中不阻塞 `Start`（后台任务加载，首帧就绪即上屏）。
- 兼容策略：应用接口方法集沿用 `Application` 抽象（app-manager 契约），不新增虚方法。
- 处理逻辑：`Start` → `EnsureResources(scene)`（JPEG 解码 base + `.fxz` 解压，PSRAM）→ 首帧合成上屏 → 起渲染任务 → 上报；`Pause` → 通知渲染任务休眠 → 表盘隐藏 → 恢复进入前界面由 AppManager 完成。
- 变更记录：
  - 20261021_sleep-mode 新增该应用（首次引入）

### 1.2 `SleepApp::Execute(const std::string& line) -> std::string` —— 命令执行入口  [覆盖 AC-1/AC-4/AC-7（F-3）]  [稳定性：契约不变]

- 用途：睡眠命令接口唯一执行入口；USB 串口控制台与虚拟板 REPL 两个物理通道共用。
- 入参：`line`（一行命令；JSON 对象 `{"cmd":...}` 或文本短形式 `volume 40`；行长上限 512，超出截断）。
- 出参：JSON 应答字符串（`{"ok":true}` / `{"ok":false,"error":"bad_cmd|bad_json|bad_value","detail":"..."}`）。
- 命令 schema（与 spec F-3 命令集一致）：

  | cmd | 参数 | JSON 字段 | 短形式 | 取值范围 | 行为 |
  | --- | --- | --- | --- | --- | --- |
  | volume | value | `{"cmd":"volume","value":40}` | `volume 40` | 0..100 | 设置播放音量（落编解码设备） |
  | brightness | value | `{"cmd":"brightness","value":50}` | `brightness 50` | 0..100 | 设置背光亮度（PWM 占空比，见 DEC-4） |
  | timer | minutes | `{"cmd":"timer","minutes":30}` | `timer 30` | 0..1440 | 设置睡眠定时（0=取消；到点走退出路径） |
  | screen | on | `{"cmd":"screen","on":false}` | `screen off` | true/false | 亮屏/熄屏（熄屏停动画、存恢复亮度） |

- 失败语义：坏 JSON → `bad_json`；未知 cmd → `bad_cmd`；参数缺失/越界/类型错 → `bad_value`；命令在睡眠态外调用 → 仅 screen/brightness/volume 可作用于全局（表盘未呈现时不报错），timer 在睡眠态外设置亦允许（进入睡眠态时生效）。
- 兼容策略：命令集以 spec F-3 冻结为准；新增命令须先改 spec 再扩展本入口。
- 处理逻辑：解析（JSON/短形式归一为 cmd+字段）→ 参数校验 → 分发（volume/brightness→设备；timer→定时器；screen→背光+动画开关）→ 组装应答。
- 变更记录：
  - 20261021_sleep-mode 新增该入口（首次引入；命令集经 CHK-1 与人工裁剪后为 4 条）

### 1.3 手势等价输入入口 `SleepApp::ToggleFromInput()` / `SleepApp::NextSceneFromInput()`  [覆盖 AC-1/AC-2（F-6）、AC-5（F-6）]  [稳定性：契约不变]

- 用途：把「板级长按（睡眠切换）」与「板级单击（下一场景）」的行为方向收敛为一组方法；板级事件处理器与虚拟板 REPL 等价输入共用同一实现，保证两通道行为一致。
- 入参：无（`ToggleFromInput` = 睡眠切换意图；`NextSceneFromInput` = 下一场景意图）。
- 出参：无。
- 失败语义：启动态/配网态下忽略（启动态优先级由状态机守卫，F-6 AC-4）；非睡眠态 `NextSceneFromInput` 忽略。
- 处理逻辑：`ToggleFromInput` → 运行态：投应用域进入事件（kSleepEnter）；睡眠态：走退出路径（同 1.6 kSleepExit 语义 + 上报 stopped/button）。`NextSceneFromInput` → 睡眠态：切下一场景（末个回首个）+ 上报 playing（scene_id 更新）。
- 变更记录：
  - 20261021_sleep-mode 新增（首次引入）

### 1.4 MCP 工具 `self.sleep.start` / `self.sleep.stop`  [覆盖 AC-1~AC-4、AC-8（F-5）]  [稳定性：协议增量（20261105 新增可选 theme_pack_url/list_url）]

- 用途：兼容服务端既有睡眠协议入口（20261105 增量：服务端随调下发可选 `theme_pack_url`/`list_url`）；user_only 工具（不进 tools/list，服务端直调）。
- 入参：
  - `self.sleep.start`：`url`（string，场景 manifest 的 HTTP(S) 地址，必填）；`theme_pack_url`（string，本次要下载的 `.sltp` 容器**绝对直链**，可选，作为下载地址权威）；`list_url`（string，服务端主题清单**绝对地址**，可选，用于动态枚举）；`duration`（integer，0..1440，默认 0）。
  - `self.sleep.stop`：无参数。
- 出参：受理即返回 `{"accepted":true,"message":"睡眠模式受理，资源准备中"}`（start）/ `{"accepted":true}`（stop）；参数非法抛工具错误（url 空或非 http(s) 开头）。
- 失败语义：url 非法 → 工具错误 `invalid sleep manifest url`；设备处于非运行态（配网/绑定/启动）→ 受理拒绝并异步上报 stopped(error)；场景标识无法映射 → 回落默认场景（雨夜）不拒绝（F-5 AC-2）。
- 兼容策略：工具名、参数名、取值范围、应答结构与原协议逐字一致（服务端 `sleep_handler`/`handle_stop_sleep` 直调，`MCP_SLEEP_CALL_TIMEOUT=15s`）；`url` 必填与应答不变，20261105 新增可选 `theme_pack_url`/`list_url`，旧服务端不下发两字段时设备纯时钟兜底、无副作用（协议增量而非破坏）。
- 处理逻辑：start → 参数校验 → 从 url 推导场景标识（`/download/<id>/manifest.json` 段）→ 记录 duration → 投 kSleepEnter（受理态守卫：运行二级态外拒绝）→ 状态机迁睡眠态后由 1.1 Start 完成呈现与上报；stop → 投 kSleepExit。
- 变更记录：
  - 20261021_sleep-mode 新增（协议兼容面，原样承接旧工程 self.sleep.* 契约）

### 1.5 上报报文 `notifications/sleep-state-changed`  [覆盖 AC-8（F-5）、UT-10]  [稳定性：契约不变（服务端协议）]

- 用途：设备→服务端睡眠状态通知（JSON-RPC，经既有 MCP 消息通路发送）。
- 报文（与旧工程逐字一致）：

  ```json
  {"jsonrpc":"2.0","method":"notifications/sleep-state-changed","params":{"state":"playing|paused|stopped|resume","scene_id":"rain","reason":"start|resume|button|voice|timeout|error|wake|manual"}}
  ```

- 入参/出参：`SendSleepNotification(state, scene_id, reason)`（SleepApp 内部组装，发送出口为 1.6 注入的 sender）。
- 失败语义：发送出口未就绪（会话未建）→ 丢弃并记日志（不重排、不阻塞状态迁移）。
- 触发口径（CHK-6 定稿，本地状态自动同步）：
  - 进入睡眠态（任入口）→ `playing`/`start`；本地长按退出 → `stopped`/`button`；定时到点（服务端 duration 或本端 timer）→ `stopped`/`timeout`；`self.sleep.stop` → `stopped`/`manual`；唤醒词打断 → `paused`/`wake`；对话结束回睡眠态 → `playing`/`resume`；本地切场景 → `playing`/`start`（scene_id 更新）；通道断开退出 → `stopped`/`error`；受理拒绝/资源失败 → `stopped`/`error`。
- 变更记录：
  - 20261021_sleep-mode 新增（报文格式原样承接旧工程；触发口径按 CHK-6 扩展到本地全入口）

### 1.6 发送出口注入 `SleepApp::SetSender(std::function<void(const std::string&)>)`  [覆盖 AC-8（F-5）]  [稳定性：内部可变]

- 用途：解耦上报通路；装配时由应用入口绑定到 `XiaozhiApp` 的 MCP 消息发送封装（`protocol_->SendMcpMessage`）。
- 入参：sender（接收完整 JSON-RPC 文本）。
- 出参/失败语义：无（注入失败即上报不可达，按 1.5 失败语义处理）。
- 变更记录：
  - 20261021_sleep-mode 新增（首次引入）

### 1.7 睡眠音频按 route 分流（transport 层，独立睡眠音频管线）  [覆盖 AC-1~AC-6（F-2）]  [稳定性：契约不变]

- 用途：睡眠音乐帧与小智对话音频在 transport 层**按路由（route_id）分流**，复用既有 `SubscribeAudio(route_id, handler)` 按 route 分发机制（REQ-13/14/15，与 Xiaozhi 语音路由同源——即用户要求的"跟小智一样，从 transport 中按 type 分"）。约定：`kAudioRouteSleepMusic`（拟定值 2，设备 `components/framework/message/include/audio_route.h` 新增常量）承载睡眠音乐；`route 0` 仍为 Xiaozhi 对话/语音默认监听者（`xiaozhi_protocol.cc` 的 `SubscribeAudio(0, …)`）。设备 `SleepApp::Start` 时 `SubscribeAudio(kAudioRouteSleepMusic, sink)` 注册独立睡眠管线；`route 0` 帧仍走既有 Xiaozhi 对话下行解码/播放。两条管线共享同一 DAC，但由 route 分发天然隔离；离开睡眠态（或 `music stop`）时 `UnsubscribeAudio` 退订该 route，睡眠管线无输入即 duck 静默，对话 route 0 不受影响。
- 入参：`SleepAudioSink` 以 `SubscribeAudio(kAudioRouteSleepMusic, handler)` 注册；handler 收到**整帧**（含 v3 帧头，design D4 通道不剥头）后自行 `ParseAudioFrame` 取净荷入解码队列。
- 出参：无。
- 失败语义：无（route 分发/解码失败按 F-2 AC-4/AC-5 处理）；route>0 无人订阅时通道自动丢弃（设计如此，睡眠未激活时即静默）。
- 处理逻辑：服务端 `sleepMusicPump` 必须用 `build_audio_frame(pkt, kAudioRouteSleepMusic)` 发带路由的 v3 帧（见 xiaozhi-server F-2）；设备侧 `message_channel.cc::OnData` 按 route 匹配分发（既有机制，无需改通道）。`SleepAudioSink` 自有解码队列 + Opus 解码 + 播放循环，仅当有该 route 订阅时向 `codec_` 写出 PCM（与 Xiaozhi route-0 播放任务互斥写同一 codec 由订阅状态保证）。
- 变更记录：
  - 20261021_sleep-mode 新增 `SetDownlinkAudioAccepted`（CHK-1 回写：服务端音乐流唯一音源）
  - 20261022_sleep-mode 增轮（用户纠偏回流）：由「状态门控」改为「transport 分流路由到独立睡眠音频管线」，与小智对话下行（route 0）解耦、对话态 duck（F-2 AC-6 新增）
  - 20261022_sleep-mode 二次回流（用户明确要求"transport 中按 type 分，跟小智一样"）：明确为 **route_id 路由分发**（非状态判定）；服务端须以 `build_audio_frame` 给音乐帧打 `kAudioRouteSleepMusic` 路由（同时修复裸帧在 `audio_route=True` 协商下被设备 `ParseAudioFrame` 丢弃的潜在 bug）
  - 20261030_sleep-delivery-gap（用户拍板）：`kAudioRouteSleepMusic` 常量落点由本节原述「设备 `components/framework/message/include/audio_route.h` 新增常量」改为**定义在 main/sleep 内**（拟 `sleep_audio.h`，值 2）——框架通道层注释明确「本层不内置任何业务名称（REQ-11）」，常量置入框架层与该口径冲突。本条只改常量归属，route 分发机制与取值（2）不变。

### 1.8 `XiaozhiApp::SetSleepStateQuery(std::function<bool()>)` —— 睡眠态 TTS 守卫查询  [覆盖 AC-7（F-5）]  [稳定性：内部可变]

- 用途：`OnTtsMessage` 在睡眠态忽略遗留起播信令（不切换会话态、不开播放门控）；查询回调由应用入口绑定到 SleepApp 的激活查询。
- 入参：query（返回当前是否睡眠态激活）。
- 出参：无。
- 失败语义：query 未注入时按 false（既有行为）处理。
- 变更记录：
  - 20261021_sleep-mode 新增（首次引入）

### 1.9 应用域事件 `AppEventId::kSleepEnter` / `kSleepExit`  [覆盖 AC-1（F-4）、AC-3/AC-4/AC-9（F-5）]  [稳定性：契约不变]

- 用途：服务端工具、定时到点、通道断开等服务语义路径经应用域事件驱动状态机迁移（输入语义走板级域 kSleepToggle，二者在状态机汇合）。
- 入参：无载荷（退出原因由 SleepApp 本地记录用于上报）。
- 出参：无。
- 失败语义：状态机对非合法源态忽略（如已在睡眠态再收 kSleepEnter 保持并复位定时/场景——CHK-6「退出优先、进入复位」口径：进入意图在睡眠态=按新 duration/场景刷新会话，不重复上报 playing）。
- 兼容策略：`ToString()` 同步覆盖（事件名映射，框架既有纪律）。
- 变更记录：
  - 20261021_sleep-mode 新增两个应用域事件（首次引入）

### 1.10 `music` 类型消息订阅  [覆盖 AC-1/AC-2（F-2）]  [稳定性：契约不变（服务端协议）]

- 用途：SleepApp 经消息通道按 type 订阅服务端 `music` 信令（协议层只做分发，业务消费归应用，既有 F-5 口径）。
- 入参（报文）：`{"type":"music","state":"start|stop","scene_id":"..."}`（新信封取 payload 子对象，既有双模解析口径）。
- 出参：无。
- 失败语义：字段缺失按忽略处理并记日志；非睡眠态到达不驱动表盘、不意外播出（UT-15 协议守卫：仅睡眠态且下行音频门控置位时生效）。
- 处理逻辑：`music start` → 记录音乐流激活（音频帧随即经既有下行通路播出）；`music stop` → 清解码/播放队列（F-2 AC-2）。
- 变更记录：
  - 20261021_sleep-mode 新增订阅（报文格式原样承接旧工程）

### 1.11 板级输入语义 `framework::Board::kSleepToggle`  [覆盖 AC-1（F-6）]  [稳定性：契约不变]

- 用途：board_moe BOOT 长按归一为睡眠切换意图（框架 AC-73）；单击仍为既有唤起聆听语义。
- 入参/出参：无载荷语义事件。
- 失败语义：启动态/配网态由状态机守卫忽略。
- 处理逻辑：状态机消费（迁移表见 §2.4）；SleepApp 同步做进入/退出的呈现与上报副动作（进入=资源加载+上屏+上报；退出=清队列+隐藏+上报——退出上报由状态迁移observers统一走，避免双路）。
- 变更记录：
  - 20261021_sleep-mode 新增语义消费（框架侧定义见 framework 组件 AC-73）

### 1.12 MCP 工具 `self.sleep.config` —— 睡眠配置读写  [覆盖 AC-11（F-5）、AC-1（F-7）]  [稳定性：契约不变]

- 用途：移动端/云端下发睡眠配置（主题、时长、光度、自动进入时刻与开关），参数全可选。
- 入参（均可选）：`theme`（string，主题清单枚举值）、`duration`（integer 0..1440）、`brightness`（integer 0..100）、`auto_enter`（bool）、`auto_enter_hhmm`（string `HH:MM`）。
- 出参：`{"accepted":true, ...生效值快照...}`；参数非法 → 工具错误（对应字段不生效）。
- 失败语义：未知主题标识/越界时长或亮度/时刻格式错 → 该字段拒绝并保留原值，其余字段照常生效（逐字段校验，非全有全无）。
- 兼容策略：工具名为新增（原协议 `self.sleep.start/stop` 逐字不变）；旧服务端不调用即无副作用。
- 处理逻辑：逐字段校验 → 写入 NVS（data-model §4）→ 即时应用到当前会话（主题切换/亮度/退出定时）→ 返回生效值快照。
- 变更记录：
  - 20261022_sleep-mode 增轮新增该工具（首次引入）

### 1.13 云端可调用睡眠工具（进工具清单）  [覆盖 AC-10（F-5）、AC-12（F-5）]  [稳定性：契约不变]

- 用途：使语音/大模型与小智链路可发现并调用睡眠进入/退出/切主题（切音乐）。
- 入参：`self.sleep.enter`（可选 `theme`/`duration`；无参走配置默认）、`self.sleep.exit`（无参）、`self.sleep.scene`（可选 `id` 或 `step`；相对步进，末个回首个）。
- 出参：`{"accepted":true,...}`。
- 失败语义：非运行态 → 受理拒绝（不进睡眠）；切主题时未知标识 → 拒绝并保留当前主题。
- 兼容策略：以普通工具注册（随连接上报/清单索取可被云端发现）；与 user_only 的 `self.sleep.start/stop` 并存，二者语义不冲突（前者供云端调用、后者供服务端直调）。
- 处理逻辑：enter → 同 1.3 `ToggleFromInput` 的进入分支 + 可选参数覆盖；exit → 退出路径（§2.5）；scene → 切主题 + 上报 scene_id 变化（换曲由服务端泵决定，服务端不动时音乐不变）。
- 变更记录：
  - 20261022_sleep-mode 增轮新增（首次引入）

### 1.14 主题动态发现/下载/热替换 `SleepThemeManager`  [覆盖 AC-9/AC-10/AC-11/AC-12/AC-13（F-1）]  [稳定性：契约不变（下载落地形态按 20261103 重设计替换）]

- 用途：主题集合唯一发现与生命周期入口（不预制、不硬编码）：从服务端清单发现可用主题、按需下载主题包到 assets 双槽、按 NVS 翻槽热替换生效。
- 入参：`Discover()`（无参，拉取 `/xiaozhi/sleep/list`）；`DownloadAndApply(id/url)`（下载主题包到 standby 槽、校验、`rename`、翻 `sleep_slot`（SLEEP-CHA-1 键名）、重新加载渲染）；`Select(id)`（若已下载则切活动主题，否则触发下载后应用）；`ApplyPushed(url,id)`（服务端 `update_sleep_theme` 推送入口）。
- 出参：主题列表（含已下载/可下载）+ 默认主题标识；`Find(id)`、`Next(id, step)`、活动槽资源路径解析（底图/动画）。
- 失败语义：服务端清单不可达 → 仅用已下载主题；下载/校验失败 → 保留旧活动槽、记警告、不中断睡眠态；无任何主题包 → 纯时钟呈现兜底（F-1 AC-11）；单主题资源缺失 → 退化为静态底图（F-1 AC-5）。
- 兼容策略：双槽目录与 NVS 键以 data-model §1/§4 冻结；下载/校验/翻槽仿数字人 `theme_updater`。
- 处理逻辑：`Discover` 拉清单缓存 → `DownloadAndApply` 写 standby 槽 + 校验 + 翻槽 + 重载 → `Select` 切换（场景切换口径见 F-6/F-1）；推送等同 `DownloadAndApply`。
- **下载落地形态（20261101 落地，与既有 §1.14 契约对齐）**：
  - 触发点：睡眠态呈现时若**活动槽缺该场景底图** → 后台触发下载（**不阻塞睡眠态进入**，期间以纯时钟兜底呈现）；到货后翻槽并**热替换重绘**（不重启、不重建会话）。若资源已存在但呈现仍失败（疑似损坏），不重复下载、记警告等待下次进入。
  - 下载形态（**20261103 重设计，唯一形态；20261105 纠正下载基址来源**）：**单次 GET 容器文件** `sleep_<scene>.sltp`，地址**一律由睡眠下发 URL 权威给出**——`self.sleep.start` 随调下发的 `theme_pack_url`（`<base>/<scene>/sleep_<scene>.sltp` 绝对直链）或服务端主动推送的完整直链；设备端**不再按 OTA 基址拼装 `origin`**，亦移除 `CONFIG_OTA_URL` 固定基址依赖。容器字节布局与判据见 `../data-model.md` §5.1（`SLTP` v1）。服务端既有 download 路由按「场景 + 文件名」直出，**服务端路由零改动**。旧「底图 + 动画两文件分别下载」形态与 `.stpk` 归档形态**一并作废**（不再保留双形态，避免口径分叉）。
  - 校验（容器级，一次判完，判据与 §5.1 十一条一一对应）：magic `SLTP` / `version==1` / `entry_count>=1` / `total_size` 自洽 / 索引不越界 / 每条目 CRC32 / 整包 CRC32 / 必需条目 `bg.jpg` 齐备；再叠加**条目内容级**校验：底图**严格 360×360 且色度采样 4:4:4**（设备解码器 esp_new_jpeg 只接受 4:4:4，实测 4:2:0 底图解析失败、宽高读出 0×0 → 属「下载成功但呈现不出图」的隐性损坏，下载侧直接拒收）、动画资源 SFXZ 头合法（magic + 解压后长度）、场景定义 JSON 可解析（否则按回落链降级，不拒绝整包）。
  - 解包落地：条目写入 standby 槽 `/assets/sleep/<standby>/`（`bg.jpg` → `sleep_<id>.jpg`、`fx.fxz` → `sleep_<id>.fxz`、`scene.json` → `sleep_<id>.scene.json`），先写 `.tmp` 再 `rename` 落正式名；**禁 `mkdir`**（littlefs VFS 会 assert），槽目录由出厂镜像预置（仅 `KEEP.md` 占位）。
  - 失败语义：任一校验/传输失败 → 删除临时文件、**不翻槽**，活动槽与旧主题保持不变，睡眠态继续以纯时钟呈现（沿用本节既有失败语义，不新增退出路径）。
- 变更记录：
  - 20261022_sleep-mode 增轮新增 `SleepThemeRegistry`（替代原硬编码六场景）
  - 20261022_sleep-mode 增轮（用户纠偏回流）：由「读烤入 themes.json 的清单」改为「服务端清单发现 + 运行期下载 + 双槽热替换 + 动态枚举」，不预制不硬编码；新增 AC-10/AC-11 覆盖
  - 20261101 增轮（实现缺口回流，关联 20261021_sleep-mode）：补齐「睡眠态发现资源缺失 → 后台下载 → 到货热替换」触发点与下载落地形态（成对文件逐文件下载 + 4:4:4/360×360 校验 + 失败不翻槽）；契约方向不变（仍为「服务端下发、设备运行期下载、双槽热替换」），仅固化实现口径
  - 20261103_sleep-theme-package（需求 20261103_sleep-theme-package）：下载落地形态由「两文件分别下载」改为「**单文件容器 `.sltp`**」（容器级校验 + 解包落 standby 槽 + 翻槽原子生效，覆盖新增 AC-12）；新增**场景定义随包下发**（覆盖新增 AC-13，见 1.17）；设备端出厂**零主题资源**（仅双槽占位）

### 1.15 定时进入服务 `SleepScheduler`  [覆盖 AC-2/AC-3/AC-4（F-7）]  [稳定性：契约不变]

- 用途：按 NVS 配置（开关 + HH:MM）在每日固定时刻自动进入睡眠。
- 入参：配置（1.12 写入 / 默认值）；触发判定输入 = 系统时间（分钟粒度）+ 当前状态。
- 出参：无（触发后投 `kSleepEnter`）。
- 失败语义：系统时间未校时 → 不触发；会话进行中（kAiChatting）→ 跳过本次并记日志（不打断）；已在睡眠态 → 忽略。
- 兼容策略：与既有「定时退出（duration/1.2 timer）」相互独立、可同时生效。
- 处理逻辑：每分钟判定（复用钟表格刷新节拍或独立低频定时器）→ 时刻匹配且开关启用 → 状态守卫（非会话运行态）→ 投 `kSleepEnter` → 后续同 §2.2。
- 变更记录：
  - 20261022_sleep-mode 增轮新增（首次引入）

### 1.16 服务端 `xiaozhi` 消息 `update_sleep_theme` 处理  [覆盖 AC-13（F-5）、AC-10（F-1）]  [稳定性：契约不变]

- 用途：接收服务端主动推送的睡眠主题包更新（`{"type":"xiaozhi","action":"update_sleep_theme","url":...,"id":...}`），触发下载 + 校验 + 翻槽 + 热替换（不重启）。
- 入参：消息 `url`（**主题包容器**下载地址，指向 `.sltp`；口径与 1.14 下载形态一致）、`id`（主题标识，可选）。
- 出参：无（内部调用 1.14 `ApplyPushed`）。
- 失败语义：url 非法/下载失败 → 记警告、保持当前主题、不中断睡眠态；发送方（服务端）沿用 `textUtils.send_xiaozhi` 同款报文结构（仿数字人 `action=update`）。
- 处理逻辑：`XiaozhiApp::OnXiaozhiThemeMessage` 在既有数字人 `action=update` 分支之外，新增 `action==update_sleep_theme` 分支 → `sleep->UpdateTheme(url)`（= 1.14 `ApplyPushed`）；热替换后若处于睡眠态则对应主题即时生效。
- 变更记录：
  - 20261022_sleep-mode 增轮（用户纠偏回流）：新增服务端主题包主动推送处理（小幅服务端改动，新增受影响组件 xiaozhi-server）

#### 1.18 `xiaozhi` 消息 `action=update_sleep_theme`（服务端/移动端主动下发主题包） [覆盖 AC-10（F-1）、AC-13（F-5）] [稳定性：新增]

- **用途**：服务端（或移动端经服务端）主动把某个睡眠主题包下发给设备，设备下载-校验-解包-翻槽后热替换生效（无需重启）。
- **入参**：`{"type":"xiaozhi","action":"update_sleep_theme","url":"<容器直链>","session_id":...}`；`url` 形如 `<base>/xiaozhi/sleep/download/<scene_id>/sleep_<scene_id>.sltp`（单主题单文件容器 SLTP v1，data-model §5.1）。
- **设备处理**（`main/xiaozhi/xiaozhi_app.cc::OnXiaozhiThemeMessage` 的 `update_sleep_theme` 分支 → `app::App::UpdateSleepTheme` → `app::SleepApp::UpdateThemeFromUrl`）：
  1. **受理校验**：`url` 须以 `http` 开头且含 `/download/` 段（否则拒绝受理，保持当前主题）；
  2. **主题标识推导**：自 `/download/<id>/` 取首段作为场景 id（落盘文件名与翻槽后枚举依据）；
  3. **下载**：经 `SleepThemeDownloader::EnsureSceneFromUrl` 后台下载该**完整地址**（推送地址为权威，不再按 OTA 基址拼装）；
  4. **校验与落地**：容器级判据（§5.1 ①~⑧⑪）+ 条目内容级判据（底图 360×360·4:4:4 / SFXZ 头）→ 解包写备用槽（`.tmp`→`rename`）；
  5. **翻槽与生效**：底图就位才翻 NVS `sleep_slot`（SLEEP-CHA-1 键名）；睡眠态中则立即热替换重绘（切到该场景），非睡眠态则仅落盘（下次进入生效）。
- **失败语义**：地址非法 → 拒绝受理；下载/校验失败 → **不翻槽**、保留旧主题、记警告（不崩溃、不阻断睡眠态）。
- **不变量**：与数字人 / 时钟推送通道同款（受理即返回、不阻塞、不重启即生效）；运行期禁 `mkdir`。
- **变更记录**：20261103_sleep-theme-package 新增（设备端此前无该 action 分支，消息落到「未知 action，忽略」）。

### 1.19 清单发现与下载地址权威（T-9） [覆盖 AC-9（F-1）、AC-12（F-1）] [稳定性：新增]

- **用途**：设备端主动拉取路径的**下载地址以服务端清单为权威**（避免按本地基址拼错 host/端口）。
- **清单接口**：`GET <list_url>`（`<list_url>` 为 `self.sleep.start` 随调下发的绝对地址；缺省则由推送/已下载主题枚举），**不要求用户鉴权**：未登录时仍返回 `data[]`，仅缺 `playing` 字段）→ 设备端解析入运行时清单缓存（`SleepThemeRegistry`）。
- **地址权威顺序（20261105 纠正）**：① 推送路径 → 服务端随消息下发的完整地址（最高优先）；② `self.sleep.start` 随调下发的 `theme_pack_url`（绝对直链，权威）；③ 清单内该场景的 `theme_pack_url`（含真实 host/端口与容器文件名）；④ 清单不可达 / 该场景未登记 / 无下发直链 → **纯时钟兜底，不发起任何下载（不再按 OTA 基址拼装回落）**。
- **触发时机**：需要下载某场景且清单中无该场景时，先同步拉一次清单（失败静默回落，不阻断睡眠态进入）。
- **失败语义**：清单不可达 / 体积超限（256 KB）/ JSON 非法 → 回落拼装地址并记警告；睡眠态进入与既有下载流程不受影响。
- **变更记录**：20261103_sleep-theme-package 新增（此前设备端从未拉取清单，下载地址一律本地拼装）。

## 1.17 主题包容器解析与场景定义加载  [覆盖 AC-12/AC-13（F-1）]  [稳定性：新增（内部模块边界，非对外协议）]

- 用途：把下载所得 `.sltp` 容器按 `../data-model.md` §5.1 判据校验并解包到备用槽；把包内 `scene.json` 场景定义解析为引擎可消费的动态场景。
- 入参：容器字节（下载所得 `.sltp` 文件内容）；场景 id（来自清单 / URL 推导）。
- 出参：解包落地结果（备用槽内 `sleep_<id>.jpg` / `.fxz` / `.scene.json`）；动态场景句柄（供渲染消费）。
- 失败语义：容器判据任一不满足 → 拒绝整包（不落正式名、不翻槽）；场景定义缺失 / 非法 → **回落链**：引擎内置同名场景 → 静态底图（三级回落均不崩溃、不中断睡眠态）。
- 处理逻辑：容器解析为**纯逻辑**（零板级依赖，host 可单测）；解包写盘为 IO 层（littlefs 文件锁 + `.tmp` → `rename`）；场景定义解析复用框架 `cJSON`，在 PSRAM 构造动态 `sfx_scene_t`（effects + stars/keys 附属数组），生命周期随主题加载 / 卸载释放。
- 兼容策略：引擎**内置六场景编译期表保留为兜底**（包内无场景定义时使用），既有渲染链路语义不变。
- 变更记录：20261103_sleep-theme-package 新增（随 `SLTP` v1 容器与场景定义数据化落地）。

## 2. 跨接口/全局流程

### 2.1 服务端发起睡眠主流程（P-1）

触发源：服务端 MCP 工具调用 `self.sleep.start`（经消息通道 mcp 类型 → `McpServer::DoToolCall` → 1.4 回调）。
入口方法：1.4 工具回调。
关键调用链：参数校验（url/duration）→ 场景标识推导（1.4）→ 受理应答 accepted（立即）→ `EventBus::Post(kAppEventBase, kSleepEnter)` → 状态机 `NextState`：运行二级态 → 睡眠态（记录 saved_running，kAiChatting→kClock）→ `AppManager::OnStateChange`：原前台 `Pause`（会话态即 StopChat，满足 F-4 AC-5）+ `SleepApp::Start` → `SleepApp::Start` 内 `SubscribeAudio(kAudioRouteSleepMusic, sink)` 注册独立睡眠音频管线（1.7，随进入 kSleepMode 同批驱动；route 0 对话下行由 `xiaozhi_protocol.cc` 照常监听）→ `EnsureResources(scene)` → 表盘首帧上屏 → 起渲染任务 → 上报 playing/start（1.5）→ 服务端 `music start`（1.10）→ 服务端 `sleepMusicPump` 以 `build_audio_frame(pkt, kAudioRouteSleepMusic)` 发带路由帧 → 设备 transport 按 route 分发至睡眠管线解码播放（1.7）。
终态/交棒：睡眠态表盘呈现 + 音乐流播放中。

### 2.2 本地发起睡眠主流程（P-2）

触发源：BOOT 长按（board_moe 归一 → kSleepToggle）。
入口方法：状态机 `NextState`（kSleepToggle 分支）→ 同 2.1 的状态机后段（SleepApp::Start → 表盘上屏 → 上报 playing/start）。
差异：本地入口不起播音频（无本地音源）；若服务端音乐流在睡眠态到达则照常播放。
退出：长按（kSleepToggle 睡眠态分支）→ saved_running 恢复 + SleepApp 收摊 + 上报 stopped/button；定时到点 → stopped/timeout；切场景（单击）→ 表盘切换 + 上报 playing（scene_id 更新）。

### 2.2.5 定时进入与云端（语音）入口主流程（P-2.5 / 语音入口）

- 定时进入：触发源 = `SleepScheduler` 每分钟判定（NVS 配置开关 + HH:MM）；入口方法 = 1.15 → 状态守卫（非会话运行态、未校时不触发）→ `EventBus::Post(kAppEventBase, kSleepEnter)` → 同 2.2 后段（SleepApp::Start → 表盘上屏 → 上报 playing/start）。终态：睡眠态表盘 + 等音乐流。
- 云端/语音入口：触发源 = 云端工具调用（1.13 enter/scene）经 MCP 消息 → 入口方法 = 1.13 → enter 同 2.1/2.2 后段；scene 在睡眠态内切主题（1.14 枚举/步进）+ 上报 scene_id 变化（换曲由服务端泵决定，服务端不重泵则音乐不变，已知限制）。
- 顺序约束：定时进入不得打断会话（会话态直接跳过）；语音切主题不重建睡眠会话（不重置定时、不重新上报 playing/start，只上报 scene 变化）。

### 2.3 唤醒 duck / 恢复流程（P-4）

触发源：唤醒词事件（既有唤醒链路）。
关键调用链：`kWakeWordDetected`（睡眠态）→ 状态机 → kClock（既有 WakeTargetState 不改）→ `AppManager`：SleepApp::Pause（表盘隐藏 + `UnsubscribeAudio(kAudioRouteSleepMusic)` 退订睡眠音频 route、睡眠管线无输入即 duck 静默 + 清睡眠管线解码队列）+ ClockApp::Resume → SleepApp 上报 paused/wake（1.5）→ 会话进行（助手语音走 Xiaozhi 对话下行 route 0，与睡眠 route 解耦，互不争用）→ 对话结束回睡眠态（kSleepEnter 或会话结束恢复路径）→ `SleepApp::Start` 重新 `SubscribeAudio(kAudioRouteSleepMusic, sink)` + 上报 playing/resume → 服务端续泵 → 带路由帧重新经 transport 分发进睡眠管线、音乐流恢复（1.10 + 1.7）。
**续播续时不变量**：回睡眠态后睡眠会话**不重置**——duration 剩余与时钟继续计时（不回零），服务端续泵后从原场景恢复音乐（继续上次音乐与时间，F-4 AC-8）；仅上报 playing/resume，不重复上报 playing/start。
顺序约束：清睡眠管线队列先于上报；状态离开 kSleepMode 先于会话收音（睡眠管线 duck 由状态保证，无需显式门控）。

### 2.4 状态机迁移表增量（`main/state/app_state_machine.cc`）

| 事件 | 源态 | 目标态 | 副动作 |
| --- | --- | --- | --- |
| `kBoardEventBase::kSleepToggle` | kClock / kIdle / kAiChatting | kSleepMode | saved_running = from（kAiChatting 记 kClock） |
| `kBoardEventBase::kSleepToggle` | kSleepMode | saved_running | SleepApp 收摊 + stopped/button |
| `kAppEventBase::kSleepEnter` | kClock / kIdle / kAiChatting | kSleepMode | saved_running 同上 |
| `kAppEventBase::kSleepEnter` | kSleepMode | kSleepMode（保持） | 按新 duration/场景刷新会话，不重复上报 playing |
| `kAppEventBase::kSleepExit` | kSleepMode | saved_running | SleepApp 收摊 + stopped（原因本地记录） |
| `kBoardEventBase::kVoiceListening` | kSleepMode | kSleepMode（**保持，改判**） | SleepApp 转译 = 下一场景（原 WakeTargetState→kClock 分支在睡眠态废除） |
| 定时进入投 `kAppEventBase::kSleepEnter` | kClock / kIdle（非会话） | kSleepMode | saved_running 同上；kAiChatting 到点由 1.15 守卫跳过 |
| `kBoardEventBase::kScreenToggle` | kSleepMode | kSleepMode（保持，新增守卫） | SleepApp 转译 = 熄屏/亮屏（动画暂停/恢复），不迁一级熄屏态 |
| `kWakeEventBase::kWakeWordDetected` | kSleepMode | kClock | 既有规则不改；duck 副动作见 2.3 |
| 非运行一级态（配网/绑定/启动/熄屏）收 kSleepToggle/kSleepEnter | — | 忽略 | 状态机守卫（F-6 AC-4） |

saved_running 为 `AppStateMachine` 新增成员（进入睡眠态时写、退出时消费后清）；唤醒词与断连退出走 saved_running（断连例外：回 kClock，F-5 AC-9「回运行态」按 saved_running 执行，session 态进入的等价 kClock）。

### 2.5 退出路径汇总（幂等）

所有退出（长按 / self.sleep.stop / 定时到点 / 唤醒词 / 通道断开）汇入同一 `ExitSleep(reason)`：幂等守卫（已在退出中或未进入 → 直接返回）→ 停睡眠定时 → `SetDownlinkAudioAccepted(false)` → 清解码/播放队列 → 表盘隐藏 → 状态迁移（saved_running）→ 上报 stopped(reason)。重复调用不重复上报、不二次迁移（F-4 AC-6）。

### 2.6 任务模型与通道

| 任务 | 优先级/核心/栈 | 职责 | 休眠 |
| --- | --- | --- | --- |
| `sleep_fx`（表盘渲染） | 2 / 0 / 8192 | 帧节拍（默认 66ms）→ 引擎合成 → 脏矩形 union → BlitStrip+FlushFrameRect → 时间文字按需重绘 | 不可见/熄屏时 `ulTaskNotifyTake(1000ms)` |
| `sleep_dc`（串口控制台，非 qemu 板） | 2 / 0 / 4096 | 非阻塞读 stdin 整行 → `Execute` → 打印 `@DC {json}` | 常驻轮询（30ms） |
| 睡眠定时（退出） | esp_timer（一次性） | duration 到点 → `ExitSleep("timeout")` | — |
| `sleep_sched`（定时进入判定） | 复用钟表格刷新节拍 / 独立 1s 或 60s 定时（低频，分钟粒度判定） | 配置到点且非会话运行态 → 投 kSleepEnter | 无配置或开关关闭时不注册 |
| 音频解码/播放（Xiaozhi 对话下行） | 既有 XiaozhiApp 任务（4 / 8 优先级） | 对话下行 OPUS 解码与播出（不变） | — |
| 睡眠音频管线（独立通道，route=kAudioRouteSleepMusic） | 新增 `sleep_audio` 任务（与音频任务同级或更低优先级，栈 ≥24KB） | 睡眠音乐帧解码 + 写 `codec_`（仅当 `SubscribeAudio(kAudioRouteSleepMusic)` 已订阅且 SleepApp 活动时）；对话态退订该 route 即无输入 duck | 与 Xiaozhi route-0 播放互斥（订阅状态保证，不并发写同一 codec） |
| 主题包下载/热替换 | 复用 HTTP 下载 + 独立常驻任务（`sleep_theme_dl`：优先级 5 / 核心 0 / **片内栈 20480**） | `SleepThemeDownloader`：下载到 standby 槽临时文件 → 校验（360×360 + 4:4:4 / SFXZ 头）→ `rename` 落名 → 翻 `sleep_slot`（SLEEP-CHA-1 键名） → 热替换重绘 | 下载中不阻塞睡眠态呈现（期间纯时钟兜底）；下载任务走片内栈（PSRAM 栈任务写 littlefs 会 assert，结论与数字人 `theme_updater` 一致） |

虚拟板 REPL 通道（qemu）：`sleep` 前缀扩展——`sleep long`（ToggleFromInput）、`sleep click`（NextSceneFromInput）、`sleep volume 40` / `sleep brightness 50` / `sleep timer 30` / `sleep screen off`（转 1.2 Execute）；注册于 `main/CMakeLists.txt` 的 qemu 条件源清单（既有 `MAIN_REPL_SRCS` 模式）。

### 2.7 表盘渲染管线（Dial 内部流程，跨 1.1/1.2）

加载：`/assets/sleep/<活动槽>/<scene>.jpg`（活动槽由 1.14 按 NVS `sleep_slot`（SLEEP-CHA-1 键名）解析）→ JPEG 解码（esp_new_jpeg，输出 16 字节对齐 PSRAM base_，360×360 RGB565）；`/assets/sleep/<活动槽>/<scene>.fxz` → ROM tinfl 解压（PSRAM res_buf_，≤0.5MB）→ `sfx_res_parse`。无已下载主题包时退化为纯时钟呈现（仅时间文字 + 占位底图，F-1 AC-11）：实现落点为 `SleepDial::ShowClockOnly()`（铺占位底图 + 叠加时间文字、不起动画），由 `SleepApp::ShowDial()` 在 `Show()` 失败后转调 —— 睡眠态照常进入与计时，不停留在进入前界面；`Show()` 自身的失败语义（F-1 AC-5：返回 false、不切场景、已呈现内容不受影响）保持不变，两个 AC 分层归位。每帧：引擎 `sfx_render(base_, fb_, t_ms, &dirty)`（先恢复上帧脏区再按序合成）→ 脏矩形并集（相邻矩形合并）→ `PushInFlight()` 避让（qemu 异步送显）→ `BlitStrip(union)` + `FlushFrameRect(union)` → 若干脏区与文字带相交时重绘时间文字并入脏集。
时间文字渲染参数（实现取值，可调）：文字带 y ∈ [10, 58]（顶部居中留白区，`20261202_sleep-dial-top-band` 自底部 292~340 上移——PAOPAO 场景底图顶部暗色留白、白字可读且避开猫/桌面主体）；矢量字体（display_font，数字取自既有拉丁字体资产）字号 32px；内容 `HH:MM`（24 小时制，未校时按既有占位口径）；水平居中；描底/对比度由实现保证可读（F-1 AC-8）。

## 3. 内部模块边界说明（非对外契约）

> 本节仅说明本子工程内部模块职责、分层与**代码落点目录**；非对外契约、变更不触发跨子工程评审，**不逐接口当契约**（目录树中的 §1.x 仅作回链，不复制契约内容）。

### 3.1 代码目录（embedded2 落点）

```text
xiaozhi-esp32-embedded2/
├── main/
│   ├── sleep/                       # ★ 睡眠组件主落点（新增目录，惯例同 clock/digital_human）
│   │   ├── include/                 #   声明头（裸名引用）
│   │   │   ├── sleep_app.h          #     SleepApp 应用声明（§1.1）
│   │   │   ├── sleep_dial.h         #     表盘管理器（§3.2）
│   │   │   ├── sleep_fx.h           #     动画引擎（纯 C，extern "C" 边界）
│   │   │   ├── sleep_themes.h       #     SleepThemeManager 主题发现/下载/热替换（§1.14）
│   │   │   ├── sleep_config.h       #     NVS 配置读写（§1.12 / data-model §4）
│   │   │   ├── sleep_sched.h        #     定时进入判定（§1.15）
│   │   │   ├── sleep_audio.h        #     SleepAudioSink 独立睡眠音频管线（§1.7）
│   │   │   ├── sleep_theme_download.h #    SleepThemeDownloader 主题资源运行期下载（§1.14 下载落地形态）
│   │   │   └── sleep_console.h      #     串口通道 IO（§3.2）
│   │   ├── sleep_app.cc             #     应用实现 + MCP 工具 + music 订阅（§1.1/1.4/1.10）
│   │   ├── sleep_dial.cc            #     表盘：资源加载/双缓冲/渲染任务/送显/时间文字
│   │   ├── sleep_fx.c               #     动画引擎（纯 C 整数、零 IDF 依赖、host 可测）
│   │   ├── sleep_themes.cc          #     主题动态发现/下载/双槽翻槽热替换（含纯逻辑判定：基址推导/地址拼装/底图解析）
│   │   ├── sleep_theme_download.cc  #     主题资源下载 IO（HTTP 下载/校验/落名/翻槽）
│   │   ├── sleep_config.cc          #     NVS 持久化
│   │   ├── sleep_sched.cc           #     定时进入判定
│   │   ├── sleep_audio.cc           #     独立睡眠音频管线（route 订阅/解码/播放）
│   │   └── sleep_console.cc         #     串口控制台（仅封装 IO，逻辑全在 §1.2）
│   ├── xiaozhi/xiaozhi_app.{h,cc}   #   增量：TTS 守卫查询注入 + update_sleep_theme 分支（§1.16）
│   ├── application.cc               #   增量：SleepApp 装配与状态迁移同批驱动
│   ├── app_events.cc                #   增量：应用域事件 kSleepEnter / kSleepExit（§1.9）
│   ├── assets/sleep/                #   主题包资源双槽（构建期仅占位，见 data-model §1）
│   │   ├── 0/                       #     槽 0
│   │   └── 1/                       #     槽 1（活动槽由 NVS sleep_slot 指向）
│   └── CMakeLists.txt               #   增量：源文件登记 + qemu REPL 扩展源（MAIN_REPL_SRCS）
├── components/
│   ├── framework/message/include/
│   │   └── audio_route.h            #   增量：kAudioRouteSleepMusic 常量（跨组件，framework）
│   └── board_moe/                   #   增量：BOOT 手势归一为睡眠切换语义（跨组件，板级输入源）
└── test/sleep/                      # host 纯逻辑单测（渲染确定性/主题枚举/命令解析/配置持久化）
```

- **落点纪律**：声明 `include/` 与实现就近聚合（同 `main/clock/`、`main/digital_human/` 惯例，非顶层 `main/include/`）；依赖方向恒为 `main → board_moe → framework`，业务语义不沉框架/传输层；`framework/message` 仅新增常量、不改既有 route 分发逻辑（复用 §1.7 既有机制）。
- **构建登记**：`main/CMakeLists.txt` 源文件清单 + qemu 条件源清单（`MAIN_REPL_SRCS`）登记 `sleep` REPL 扩展；host 单测落 `test/sleep/` 并以 CTest 登记（见 tasks）。
- **资产落点**：`main/assets/sleep/{0,1}/` 仅构建期占位（`KEEP.md`），主题包运行期下载写入；槽目录出厂预置，运行期禁止创建目录（见 data-model §1）。

### 3.2 模块职责（内部，非对外契约）

- `sleep_fx.c/.h`：参考工程原样移植的纯 C 整数动画引擎（26 效果类型/场景表/脏矩形协议），零 IDF 依赖，host 可编译单测（渲染确定性：同 t_ms 同帧输出）。
- `sleep_dial.{h,cc}`：表盘管理器（资源加载/双缓冲/渲染任务/送显/时间文字）；经 `DisplayDevice` 原语输出，不持面板句柄。
- `sleep_console.{h,cc}`：串口通道（行长累积/截断/应答打印），仅封装 IO，逻辑全在 §1.2。
- `sleep_themes.{h,cc}`：主题动态发现/下载/双槽热替换管理器（§1.14）；`sleep_theme_download.{h,cc}`：主题资源下载 IO 与呈现侧触发（HTTP 下载/校验/落名/翻槽/热替换回调，§1.14 下载落地形态）；`sleep_config.{h,cc}`：NVS 配置（§1.12 / data-model §4）；`sleep_sched.{h,cc}`：定时进入（§1.15）；`sleep_audio.{h,cc}`：独立睡眠音频管线（§1.7 / T-19）。
- 变更记录：
  - 20261022_sleep-mode 增轮（用户要求按规范补代码目录）：§3 增「3.1 代码目录」落点树 + 落点/构建/资产纪律，原模块职责条目收敛为 §3.2
  - 20261101 增轮（实现缺口回流，关联 20261021_sleep-mode）：§3.1/§3.2 增补 `sleep_theme_download.{h,cc}` 落点（下载 IO 与呈现侧触发分离，纯逻辑判定留在 `sleep_themes` 以保 host 可测）

## 4. 三端真实联调接入契约（QEMU · 20261108_sleep-real-e2e）

- **接入需改三处固件出口（2026-11-08 实现暴露缺口回改）**：原「业务代码零改动」结论作废。用户 CHK-5「打通登录、不加白名单」要求设备侧清单 / 下载携带真实登录态，而 `sleep_theme_download.cc` 的 `FetchThemeList` / `DownloadToTmp` 是裸 GET、`ws_service.cc` 的 `Authorization` 是 HMAC token（≠ 用户 JWT）。须：① `ota_service.cc` 解析 OTA `websocket` 对象的 `user_token` 字段（服务端按绑定用户签发的真实用户 JWT，见 `xiaozhi-esp32-server-api.md` §1.8）；② `sleep_theme_download.cc` 两处 HTTP 请求加 `Authorization: Bearer`；③ WS HMAC token 保持不变（双凭据并存）。协议帧、状态机、渲染逻辑仍零改动。
- **网络前置**：QEMU 板 `CONFIG_OTA_URL=http://10.0.2.2:8003/xiaozhi/ota/` 为既有取值；服务端运行配置的 `websocket` 与 `vision_explain` 须同 host（`10.0.2.2`），否则设备 WS 与 `theme_pack_url` 直链不可达（DEC-4 按推荐定稿）。依据 `embedded2/docs/qemu.md` §6 slirp 拓扑。
- **端口纪律**：QEMU console / REPL / VNC 用 5590–5599 段与 5902，严禁占用使用者日常的 5555 / 5557 / 5901。
- **设备身份**：以固件真实上报的 `Device-Id` 与业务库绑定记录一致，经服务端既有 `/xiaozhi/device/bind` + `/xiaozhi/device/default` 设为默认（DEC-5 按推荐定稿）；不硬编码设备号、不伪造连接。
- **登录态（用户 CHK-5 改判）**：设备侧清单与资源下载必须携带真实登录态，服务端统一鉴权中间件**不加白名单**；凭证由服务端在下发 `self.sleep.start` 时随调提供，设备不硬编码账号 / 口令。睡眠清单**只登记两个各有真实 `manifest.json` 的场景**，其余四场景不登记（用户 CHK-3）；服务端计时控制睡眠时间、到点下发 `self.sleep.stop`，设备不自行计时（用户 CHK-1）。
- **真实证据**：`sleep-state-changed{state,reason}` 上行帧 / 串口日志、睡眠态迁移与送显计数；**不接受构造报文、契约对拍或固件构建成功顶替设备执行证据**（F-9/AC-2~4、AC-8）。
- **条件项不变**：物理真机、真机音频出声、真机手势仍归条件项（本期设备端按用户拍板用 QEMU）。

### 变更记录

- 2026-11-08（`20261108_sleep-real-e2e`）：新增 §4 接入契约（网络 / 端口 / 身份 / 证据），业务契约零变更；关联设计增量 `API-CHA-01`。

### 变更记录补充（2026-11-08）

- 按 CHK-1 / CHK-3 / CHK-5 补登录态、两真实场景与服务端定时口径；DEC-4 / DEC-5 按推荐定稿。业务契约仍为零改动。

## §1.20 用户暂停/恢复工具（20261127_sync-sleep-pause · 待 7a 裁定）  [覆盖 F-10/AC-1、AC-2、AC-5、AC-6]  [稳定性：新增]
- `self.sleep.pause`：user_only 工具，空参数；受理后设备进入用户暂停态——`SleepAudioSink` duck（保留订阅）、表盘动画停止、`SendState("paused","pause")`；重复调用幂等（已暂停时不重复上报）。
- `self.sleep.resume`：user_only 工具，空参数；仅当用户暂停态置位时生效——unduck、表盘动画恢复、`SendState("playing","resume")`；未暂停时为空操作。
- **用户暂停态**：会话级内存标志（不持久化、重启后按启动流程进入播放态）；置位期间设备端任何自动恢复入口（数字人交还完成事件等）必须早退，不得解 duck、不得恢复表盘动画、不得上报 `playing`。
- **上报原因参数化**：`SleepApp::Pause(reason)` 区分 `pause`（用户主动）与 `wake`（唤醒避让），`notifications/sleep-state-changed.params.reason` 如实携带；既有 `wake` 语义零变更。
- **兼容**：新增工具不改变 `self.sleep.start/stop/config/scene` 既有请求与应答；服务端按工具存在性判定兼容降级（旧设备无 pause/resume 时仍可仅停泵）。
- 变更记录：`20261127_sync-sleep-pause` 新增 §1.20（API-CHA-12；对端 `server-api.md` §1.11、`spec.md` F-10）。

