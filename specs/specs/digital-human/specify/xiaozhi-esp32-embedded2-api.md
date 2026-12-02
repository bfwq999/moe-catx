# xiaozhi-esp32-embedded2-api.md — digital-human 设备侧接口设计（按子工程：xiaozhi-esp32-embedded2）

> 范围：`xiaozhi-esp32-embedded2`（固件）。本文件是该子工程接口契约的**唯一定义处**；前端/服务端只引用，不复制；DDL 与结构契约见 `./data-model.md`。
>
> **契约分层（C-0）**：§1 为**对外契约接口**（被 App/REPL/状态机跨边界消费，带稳定性标注 + 变更记录，评审核心）；§2 为**跨接口/全局流程**（显示通路、任务模型、状态同步，不属于单接口）；§3 为**内部模块边界说明**（渲染内核 rig 与纯逻辑模块，仅说明职责、不逐接口当契约、变更不触发跨子工程评审）。

## 1. 对外契约接口（C-1）

> 每个接口按「用途 / 入参 / 出参 / 失败语义 / 兼容策略 / 处理逻辑 / 覆盖 AC / 变更记录」展开。稳定性标注：`契约不变`（AC-54 跨轮次基线）/ `换代不回归` / `内部可变`。

### 1.1 `DigitalHuman` 引擎门面（`main/digital_human/digital_human.h`）

#### `Start(app)` —— 加载主题 + 分配画布 + 起 RenderTask  [覆盖 AC-2, AC-54]  [稳定性：契约不变]
- 入参：`app`（应用入口，用于取显示设备与画布上下文）；无则返回失败。
- 出参：bool（加载并激活是否成功）。
- 失败语义：主题加载失败（双槽均不可用）→ 降级 `degraded`，返回 false 但**不崩溃、不阻断其他功能**（F-7）；画布分配失败（PSRAM/片内均不足）→ 降级返回 false。
- 兼容策略：签名与语义跨轮次不变（AC-54）；新增能力不得改既有入参语义。
- 处理逻辑：按活动槽→备份槽顺序加载主题（数据模型 §3）→ 分配 360×360 RGB565 画布（`dh_caps_alloc`，PSRAM 优先、失败回退片内）→ 取框架显示设备 → 创建 RenderTask（大栈、优先级 3）。
- 变更记录：
  - `20261019_rig-engine` 加载对象由旧精灵体系换代为 XZRG 单文件包
  - `20261019_display-sink` 显示设备改走框架 `DisplayDevice`
  - `20261024_dh-realhw-render` 可用性门禁由「帧缓冲直取非空」改为「框架显示设备存在」（旧口径随直写后端删除失效；判定抽 `dh_display_gate.h` 纯函数，host 可测；覆盖 AC-68）

#### `Active()` —— 引擎是否激活  [覆盖 AC-2, AC-54]  [稳定性：契约不变]
- 入参：无。
- 出参：bool（主题加载成功且画布就绪）。
- 失败语义：未初始化/降级 → false。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：返回主题加载成功标志。
- 变更记录：`20261019_rig-engine` 激活判定随新包格式承接。

#### `PlayByName(name)` —— 按名字播放表情  [覆盖 AC-3, AC-10, AC-35, AC-54]  [稳定性：契约不变]
- 入参：`name:string`（语义名，REPL 中/英文或 `WINK`/`HEART`/`STAR`；服务端情绪名经两段式解析后亦走此入口）；来源 AC-3/AC-35。
- 出参：bool（是否成功触发播放）。
- 失败语义：未知名 → REPL 兜底 HAPPY（主题无 HAPPY 回落 id 1，不报错）；主题未声明该名 → 忽略（返回 false，不兜底）。
- 兼容策略：方法签名与"未知名兜底 HAPPY"语义跨轮次不变（AC-54）；映射链路重定向由 F-3 承接，不改本方法语义。
- 处理逻辑：语义名 → 主题表情名（映射表）→ 表情 id → 触发最强档（H）播放（含 enter/hold/exit 相位与 group 延迟）。
- 变更记录：
  - `20261018_dynamic-expression-count` 映射改两段式（语义名→表情名→id）
  - `20261019_rig-engine` 直接驱动主题表情名

#### `SetPresenting(bool)` / `ShouldRender()` —— 呈现态与渲染门控  [覆盖 AC-5, AC-54]  [稳定性：契约不变]
- 入参：`SetPresenting` 收 bool（呈现开/关）；`ShouldRender` 无参。
- 出参：`ShouldRender` → bool（是否全速渲染）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：`SetPresenting(true)` 进入呈现态、`false` 交出；`ShouldRender` 在呈现态全速（~30fps），否则 200ms 空转不抢 CPU（F-4/F-10）。
- 变更记录：
  - `20261016_auto-enter-off` 部署口径为关闭（启动不自动呈现）
  - `20261018_session-takeover` 呈现门控随归属门控修订

#### `ResetBase()` / `TakeBaseDirty()` —— 底图重画与脏标志  [覆盖 AC-51, AC-54]  [稳定性：契约不变]
- 入参：无。
- 出参：无（副作用：重置中性底图 / 置脏由渲染重采）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：接管/换主题后重画中性底图基准；脏标志触发下一帧重新采样底图。
- 变更记录：`20261019_rig-engine` 底图语义随整帧合成模型承接。

#### `OnSpeechActivity(bool)` —— 下行播报语音活动入口（仅口型）  [覆盖 AC-20, AC-55, AC-54]  [稳定性：契约不变]
- 入参：bool（**下行**播出有声/静默；来源 = 服务端播报，由应用层下行语音活动出口装配，见 xiaozhi-service 组件 `specify/xiaozhi-esp32-embedded2-api.md` 语音活动出口条目）。
- 出参：无（触发主题 `talk` 行为，渲染 tick 内消费）。
- 失败语义：未激活/运行时未就绪 → 直接返回不动作；主题未声明 `talk` 命令 → 命令未命中（静默忽略，不崩溃）。
- 兼容策略：语义不变（AC-54）；方法名与签名**不变**，收窄语义为"仅下行"（上行改由 `OnUplinkSpeechActivity` 承载，两者不再合流）。
- 处理逻辑：`rig_rule_command(g_rule, speaking ? "talk:start" : "talk:stop")` —— 驱动主题声明的 `talk` 行为（嘴部序列驱动器）；`stop` 时归还嘴通道、回归当前表情基准嘴形。
- 覆盖 AC：AC-20（说话态跃迁）、AC-55（序列驱动器推进）、AC-54（对外接口不回归）。
- 变更记录：
  - `20261015_mouth-speech` 仅驱动嘴通道（不再临时接管画面）
  - `20261019_rig-engine` 口型由 sequence/audio 驱动器承接
  - `20261020_listen-on-uplink` 修改——由"上/下行合流"收窄为**仅下行**（上行改走 `OnUplinkSpeechActivity`），方法签名不变

#### `OnUplinkSpeechActivity(bool)` —— 上行语音活动入口（聆听呈现）  [覆盖 AC-66, AC-67, AC-54]  [稳定性：契约不变]
- 入参：bool（**上行**用户说话起/止；来源 = 采集侧语音活动判定，由应用层上行语音活动出口装配）。
- 出参：无（对主题声明的聆听形态参数设置/清除手动值）。
- 失败语义：未激活/运行时未就绪 → 直接返回不动作；**主题未声明聆听形态参数 → 逐参数静默无效、降级为无聆听反应**（不报错、不判非法包、不影响情绪呈现，AC-67）。
- 兼容策略：新增对外契约，签名与"叠加不改写情绪"语义跨轮次不变（AC-54 基线扩项）。
- 处理逻辑：`true` ⇒ 对聆听形态参数集（`EyeArt_listen` / `IrisArt_listen` / `BrowArt_listen`，值 1.0）逐项 `rig_rule_set_manual`；`false` ⇒ 逐项 `rig_rule_clear_manual` 回归当前表情基准。求值顺序上手动值覆盖位于表情补间与驱动器之后，**只覆盖这三个参数、不改写情绪表情**（表情名与情绪参数集不变，AC-67）。参数名常量集中在本模块一处（`digital_human.cc` 内表），不在引擎 `rig/` 内出现（AC-49 引擎零角色常量）。
- 覆盖 AC：AC-66（上行不驱动嘴：本入口不触碰 `talk` 行为与嘴部参数）、AC-67（聆听叠加与回归）。
- 变更记录：
  - `20261020_listen-on-uplink` 新增该接口（上行语音活动由驱动嘴改为驱动聆听呈现）

#### `theme_updater().Update(url, reload)` —— 主题更新器接入  [覆盖 AC-25, AC-29, AC-54, AC-56]  [稳定性：契约不变]
- 入参：`url:string`（主题包下载地址，HTTP）；`reload:bool`（true=下载备份槽并热替换，false=本地直接热替换当前活动槽）。
- 出参：更新状态机终态（`done`/`failed`，见数据模型 §3）。
- 失败语义：URL 不可达/校验失败 → `failed` 且活动槽与持久化槽位不变、备份槽无临时文件残留；忙拒 `already in progress`；连续 3 次失败后再 1 次成功仍成功。
- 兼容策略：方法签名与"热替换立即生效、重启退为兜底"语义不变（AC-54；AC-25/AC-29）。
- 处理逻辑：`reload=true` → 下载到备份槽（tmp→原子 rename）→ 整包校验（数据模型 §2）→ 翻转活动槽并持久化 → 触发运行中热替换（卸载旧主题、加载新主题、重建缓存、恢复渲染，不重启不黑屏）；失败回挂原活动槽（AC-30）。`reload=false` → 对当前活动槽直接热替换。
- 变更记录：
  - `20261016_server-push-hot-reload` 生效方式由"下次启动"改为"翻转后自动热替换立即生效"
  - `20261019_rig-engine` 适用于新包格式（接管式加载、片外内存单份）

### 1.2 App 门面（`main/include/application.h`）

#### `EnterDigitalHuman(action)` —— 接管/交还唯一入口  [覆盖 AC-5, AC-40~AC-44, AC-54]  [稳定性：契约不变]
- 入参：`action:string`（`on` ⇒ 手动接管 MANUAL；`off` ⇒ 无条件交还 NONE）。
- 出参：无（副作用：置接管归属 + 呈现态）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：手动 `on` ⇒ 接管归属 MANUAL（后续激活不改写归属、不起定时器、会话结束不交还）；`off` ⇒ 无条件交还、归属置空（F-4/数据模型见 `dh_takeover_owner`）。
- 变更记录：
  - `20261015_session-full-takeover` 接管范围升级为会话全程
  - `20261018_session-takeover` 改归属门控
  - `20261016_auto-enter-off` 部署口径关闭

#### `HandleHumanCommand(action)` —— REPL `human` 命令入口  [覆盖 AC-3, AC-10, AC-25, AC-28]  [稳定性：契约不变]
- 入参：`action:string`（REPL 解析后的语义指令：`human <名>`/`on`/`off`/`待机`/`关闭`/`speak*`/`update <url>`/`reload`）。
- 出参：命令回执字符串（如 `sad -> WRONGED`、`update committed slot=1`、`already in progress`）。
- 失败语义：未知名 → 兜底 HAPPY 回执；更新忙 → `already in progress`；坏 URL/坏包 → `update failed(...)`。
- 兼容策略：命令字面集（`human <名>`/`on`/`off`/`待机`/`关闭`/`speak`/`update`/`reload`）跨轮次稳定（AC-54）。
- 处理逻辑：仅转 `EnterDigitalHuman` / `PlayByName` / `OnSpeechActivity` / `theme_updater().Update` 等既有契约（不另造逻辑），详见 §3 REPL 命令边界；**表情命令的可解析集 = 当前主题实际拥有的表情形象**（不再依赖写死的固定预设名集合，见「REPL 表情命令解析」）。
- 变更记录：
  - `20261018_dynamic-expression-count` 命令映射改两段式
  - `20261019_rig-engine` REPL 直接驱动主题表情名
  - `20261116_standard-emotion-set`（API-CHA-06）REPL 表情命令解析集改为随当前主题动态变化（AC-111）

#### `PushServerEmotion(name)` —— 服务端主题表情驱动  [覆盖 AC-15, AC-16, AC-35, AC-54, AC-110]  [稳定性：语义换代]
- 入参：`name:string`（**当前主题的表情形象名**，取值域 = 该主题声明的表情名；经 `emote` 消息或 `llm` 消息 `emotion` 字段提取）。
- 出参：无（副作用：触发表情或接管）。
- 失败语义：主题未声明该表情名 → 忽略不兜底（服务端下发应可信，未知即协议不同步）；空串/空指针 → 忽略（F-3/数据模型 §4）。
- 兼容策略：消息类型与字段名零变更；载荷语义定为「当前主题的表情形象名」——服务端已完成「LLM 符号 → 卡 → 形象」全部解析（`server-api` §1.2 / §1.11），设备侧不再需要任何跨语义映射表（AC-110）。
- 处理逻辑：按主题表情名查当前主题表情 id → 命中即播放（命中唯一）；未命中 → 忽略（不兜底到无关表情、不崩溃）→ 按归属决策：会话中 SESSION 不 arm、非会话 TEMP + 3s、已接管直播 → 合流到 `PlayByName`。
- 变更记录：
  - `20261018_session-takeover` 会话中不交还
  - `20261018_dynamic-expression-count` 映射目标改主题表情名
  - `20261116_standard-emotion-set`（API-CHA-05 / API-CHA-06）解析路径改为「服务端下发主题表情形象名、设备按名直播」；退役设备侧 23 → 12 硬编码就近映射（AC-105 / AC-110）

#### 当前主题表情清单查询（REPL / 预览共用）  [覆盖 AC-107, AC-111, AC-112]  [稳定性：新增]
- 入参：当前已装载主题结构。
- 出参：该主题拥有的表情形象名集合（含 id）；卡名别名映射（主题声明 `cards` 时：卡名 → 形象名）。
- 失败语义：主题未装载 → 空集；主题卡声明非法（`expr` 指向的形象不存在 / `symbol` 重复 / `standard` 清单外）→ 按主题装载校验口径拒绝该包（AC-105）。
- 兼容策略：本清单即 REPL 表情命令的**可解析集**来源（随主题变化，见「REPL 表情命令解析」）；未声明卡的形象仍可按名直接驱动（REPL / 预览）。
- 处理逻辑：主题装载期由主题描述建立「形象名 → id」索引与「卡名 → 形象名」别名索引（源为主题 `cards`，数据驱动，不硬编码预设名集合）。
- 变更记录：`20261116_standard-emotion-set`（API-CHA-06 / API-CHA-07）新增。

#### REPL 表情命令解析（按当前主题实际表情）  [覆盖 AC-111]  [稳定性：语义换代]
- 入参：REPL 输入的表情命令名（可含大小写差异与既有中文别名）。
- 出参：命中的主题表情 id；未命中 → 无。
- 失败语义：当前主题无此表情 → 不切换任何表情（不兜底到无关表情、不崩溃），并按裁定口径回执（推荐：提示「当前主题无此表情」）。
- 兼容策略：REPL 兜底口径属人机交互，与服务端下发链路分离（服务端链路见 `PushServerEmotion`）；既有大小写等价与中文别名机制沿用。
- 处理逻辑：命令名 → 匹配当前主题表情集（形象名 ∪ 卡名别名）→ 命中即 `PlayByName`；未命中 → 回执「当前主题无此表情」并保持当前表情不变（AC-111）。
- 变更记录：`20261116_standard-emotion-set`（API-CHA-06）新增。

**载荷取值域（`emote` / `llm.emotion` 的 `emotion` 字段）**：

| 取值形态 | 例 | 语义 | 处理方 |
| --- | --- | --- | --- |
| 当前主题的表情形象名 | `HAPPY` | 服务端按「表情卡 → 当前主题形象」解析后下发 | 设备按主题表情名直播；主题未声明 → 忽略 |
| 主题表情 id / 预览形态 | `expr id` | 移动端试看单表情场景（`server-api` §1.10） | 设备直查主题表情 id → 播放 |

> 语义名（表情卡语义名）**不经设备链路**：LLM 侧只输出表情符号，服务端完成符号 → 表情卡 → 当前主题形象的全部解析，设备只认主题内的表情形象名 / id（AC-110）。

#### `UpdateDigitalHumanTheme(url)` —— 服务端下发主题更新入口  [覆盖 AC-25, AC-27, AC-28]  [稳定性：契约不变]
- 入参：`url:string`（主题包下载地址）。
- 出参：无（转 `theme_updater().Update(url, reload=true)`）。
- 失败语义：链接缺失/空串/非字符串/超容量 → 安全跳过（不触发更新）。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：解析 `xiaozhi` 消息（容忍空格变体）→ 缺省 action=update、未知 action 忽略 → 调 `theme_updater().Update`。
- 变更记录：
  - `20261018_asset-restructure-rename` 消息 type 由 `dh_theme` 改为 `xiaozhi`
  - `20261016_server-push-hot-reload` 热替换生效

#### `HumanTakeover()` —— 接管态查询  [覆盖 AC-5, AC-61]  [稳定性：契约不变]
- 入参：无。
- 出参：bool（是否处于接管态）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：供 `EmoteView::BeginDraw` 全局抑制常规绘制（跨态不抢屏主闸，F-4/F-10）。
- 变更记录：`20261019_display-sink` 接管抑制随显示下沉承接。

#### `SyncDigitalHumanForState(to)` —— 随主轴状态迁移同步数字人  [覆盖 AC-5, AC-40~AC-44]  [稳定性：契约不变]
- 入参：`to`（目标主轴状态，如 `kClock`/`kIdle`/`kAiChatting`）。
- 出参：无（副作用：按 gate 集合置接管归属 + 会话结束按归属交还）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：gate 集合 `{kClock,kIdle,kAiChatting}` 控制接管；熄屏/低功耗态交还；会话结束（归属为 SESSION）交还并归零（数据模型见 `digital_human_gate` / `dh_takeover_owner`）。
- 变更记录：`20261018_session-takeover` 会话结束按归属门控交还。

#### `InSession()` —— 会话态双条件判定  [覆盖 AC-40, AC-43]  [稳定性：契约不变]
- 入参：无。
- 出参：bool（主轴 `kAiChatting` 或 `xiaozhi_app_.running()`）。
- 失败语义：无。
- 兼容策略：语义不变（AC-54）。
- 处理逻辑：覆盖唤醒后状态迁移未落定窗口（双条件任一为真即判会话中）。
- 变更记录：`20261018_session-takeover` 随接管归属门控新增双条件口径。

### 1.3 REPL `human` 命令集（`digital_human_repl.cc`，仅 QEMU 板编译）

#### `human <情绪名|特效名>`  [覆盖 AC-3, AC-10, AC-35]  [稳定性：契约不变]
- 入参：中/英文情绪名或 `WINK`/`HEART`/`STAR`（含 `哭/哭泣/cry → WRONGED` 修正）。
- 出参：回执 `sad -> WRONGED` 口径（映射目标）。
- 失败语义：未知名 → 兜底 HAPPY 回执。
- 兼容策略：命令字面与映射集跨轮次稳定（AC-54/F-3）。
- 处理逻辑：查映射表 → 表情名 → id → `PlayByName`；REPL 兜底语义属**人机交互口径**（未知名兜底默认表情），与服务端标准表情语义驱动分离、互不影响（AC-110）。
- 变更记录：`20261018_dynamic-expression-count` 映射改两段式。`20261116_standard-emotion-set` 明确 REPL 兜底口径与服务端语义驱动分离（REPL 侧映射表保留）。

#### `human on` / `human off` / `待机` / `关闭`  [覆盖 AC-5, AC-44]  [稳定性：契约不变]
- 入参：开关动作字面。
- 出参：接管画面回执（`fg=yes active=1` / 交还）。
- 失败语义：无。
- 兼容策略：字面集稳定（AC-54）。
- 处理逻辑：`on`/`待机` ⇒ `EnterDigitalHuman("on")`；`off`/`关闭` ⇒ `EnterDigitalHuman("off")`。
- 变更记录：`20261016_auto-enter-off` 部署口径关闭。

#### `human speak` / `speakon` / `speakoff`  [覆盖 AC-20, AC-55]  [稳定性：契约不变]
- 入参：语音活动模拟动作字面。
- 出参：说话态置位回执。
- 失败语义：无。
- 兼容策略：字面集稳定（AC-54）。
- 处理逻辑：模拟 `OnSpeechActivity` 入口（**仅下行口型**；上行聆听无 REPL 模拟命令，其验收走 host 纯逻辑用例与真实对话）。
- 变更记录：
  - `20261015_mouth-speech` 仅驱动嘴通道
  - `20261020_listen-on-uplink` 修改——所模拟入口收窄为仅下行口型

#### `human update <url>`  [覆盖 AC-25, AC-28, AC-29]  [稳定性：契约不变]
- 入参：`url:string`（主题包下载地址）。
- 出参：`update start` → `downloaded <N> bytes` → `verify ok` → `committed slot=1` → `reload done slot=1 id=<new>`；失败 `update failed(...)`；忙 `already in progress`。
- 失败语义：坏 URL/坏包 → `failed` + 活动槽与持久化不变 + 备份槽无 `.tmp`；连续 3 次失败后再 1 次成功仍成功。
- 兼容策略：命令与回执序列稳定（AC-54/AC-25）。
- 处理逻辑：转 `theme_updater().Update(url, reload=true)`（HTTP 下载 → 校验 → 翻槽 → 热替换）。
- 变更记录：`20261016_server-push-hot-reload` 热替换生效。

#### `human reload`  [覆盖 AC-29]  [稳定性：契约不变]
- 入参：无。
- 出参：本地热替换序列回执（`reload done slot=<x> id=<new>`）。
- 失败语义：两槽均坏 → 回挂旧主题/降级，不黑屏。
- 兼容策略：字面稳定（AC-54）。
- 处理逻辑：对当前活动槽直接 `theme_updater().Update("", reload=false)`。
- 变更记录：`20261019_rig-engine` 适用于新包格式。

### 1.3.x 设计稿命令族对照（20261106_dh-expr-pack-ui，F-16）

Moe-Cat 设计稿以产品级命令名描述主题包交互，本组件设备侧复用既有 `human` 命令族承载，**不新增命令字面**（稳定性：契约不变）：

| 设计稿命令 | 设备侧映射 | 承载契约 |
| --- | --- | --- |
| `preview_expression`（试看单个表情） | `human <expr_name>` → `PlayByName(name)`（F-3 / AC-3） | 按主题 `expressions[]` 的 id/名播放该表情，不切换主题包、不持久化 |
| `set_expression_pack`（应用整套主题包） | `human update <url>` → `UpdateDigitalHumanTheme(url)`（F-8 / AC-25） | 下发整包下载地址，设备侧下载→校验→翻槽→热替换 |
| `set_expression`（设置/应用某表情为默认） | `human <expr_name>` 播放 +（若需持久化默认）经既有默认表情持久化位 | 复用 `PlayByName`；持久化默认表情属可选，不在本增量强制 |

- 表情 ID 集合由主题包 `theme.json` 的 `expressions[]` 声明（F-2），数量与 ID 以主题包实际声明为准（原型稿样例数字不作规格事实）；设备侧两段式解析（语义名→表情名→id，F-3）；移动端仅透传清单 `expressions` 字段，不解释语义。
- 设备侧不引入 `set_expression_pack` / `preview_expression` / `set_expression` 字面命令；上述名称仅出现在设计稿与移动端契约描述，落设备侧即映射为既有 `human` 命令（AC-88 / AC-89 验证）。

> 变更记录：`20261106_dh-expr-pack-ui` 新增本对照段，F-16 移动端试看/应用语义归位到既有 `human` 命令族。

#### 主题包下载进度上报（`20261106_dh-expr-pack-ui`，AC-93）

F-8 更新状态机在主题包下载期间须周期上报进度：经既有 WebSocket 上行通道发送 `type=xiaozhi_theme_progress`、载荷 `theme_id` + `progress`（0~100）；节流粒度建议 10% 或 ≥1s 一条（以先到者为准）；下载成功发 `progress=100`、失败发失败终态载荷。上报仅新增观测出口，不影响既有下载→校验→翻槽→热替换闭环（F-8 行为与契约不变）。

> 变更记录：`20261106_dh-expr-pack-ui` 新增（CHK-1 裁决：下载进度真实跟踪）。

### 1.4 框架显示设备接口（digital-human 依赖的框架原语，`components/framework/device/display.h`）

> 数字人经框架 `DisplayDevice` 既有原语落屏（F-10）；本段接口为框架增量、默认退化整屏、不影响其它消费者与板。

#### `FlushFrameRect(x1,y1,x2,y2)` —— 子矩形送显  [稳定性：内部可变（新增原语，默认退化整屏）]
- 入参：开区间端点 `(x1,y1)`～`(x2,y2)`（像素坐标，与 `esp_lcd_panel_draw_bitmap` 同口径）。
- 出参：无（副作用：标记脏并唤醒板级送显任务仅推该子矩形）。
- 失败语义：同 `FlushFrame`（板级不可用 → 静默返回）。
- 兼容策略：`DisplayDevice` 基类默认实现**退化**为整屏 `FlushFrame`（其它板/未覆写板行为不变）；仅 QEMU 板覆写为真·子矩形推送（源指针偏移 = `fb + y1*width + x1`、stride=面板宽）。
- 处理逻辑：数字人每帧传居中舞台矩形（`dh_stage_rect` 输出 + 舞台尺寸），送显像素量较整面板约降 40%（466²→360²）；QEMU 驱动 `draw_bitmap` 自旋忙等时间相应缩短。
- 变更记录：
  - 渲染性能与送显设计优化（非需求变更）：新增该原语（默认退化整屏），数字人 `PresentFrame` 由 `FlushFrame()` 改为 `FlushFrameRect(rx,ry,rx+360,ry+360)`

## 2. 跨接口/全局流程（C-2）

> 不属于单个接口的编排/时序/状态机/并发与任务边界，统一在此；不混进 §1。

### 2.1 显示通路循环（F-10；design §19.4 送显优化 + §19.5 增量脏矩形）

> 三档性能优化（针对「说话嘴动 / 眨眼 / 切表情」）：**① 静止帧跳过**（参数无变化则不渲染不送显）、**② 脏区送显**（只推变化包围盒）、**③ 局部重绘**（`rig_render_clip` 只合成脏区；888 累积缓冲 acc 持久于 `RigScratch`，省每帧 alloc+memset 整幅）。防撕裂 / 避让语义见 AC-65，不退化。

```
loop:
  if (!ShouldRender) { sleep 200ms; continue }
  if (disp->PushInFlight()) { 避让：wait<300ms 时 +3ms 重试；超限告警限流 5s 一条并降级照常渲染 }
  values = rig_rule_update(dt_ms)
  if (values 与上帧全同 && !base_dirty_) { sleep 帧预算; continue }          // ① 静止帧跳过：零渲染零送显
  dirty = need_clear_ ? 整舞台 : out_dirty                                   // 接管首帧=整舞台，否则取脏区
  rig_render_clip(g_theme, g_scratch, values, stage_, clip=dirty, &out_dirty)  // ③ 只合成+量化脏区（acc 持久）
  if (need_clear_) { disp->Clear(); need_clear_ = false }                     // 仅接管首帧整屏清底铺边框
  PresentFrame(dirty)                                                         // ② 只 BlitStrip + FlushFrameRect 脏区
  // 帧预算 ≤50ms（目标 40ms，~25fps）；音频任务优先级高于本 Loop，提速不被饿死
```
- **acc 持久（§19.5）**：888 累积缓冲由 `RigScratch` 持有、跨帧复用；增量帧只 memset 脏区、只合成脏区内部件（按 z 序）、只量化脏区到 `stage_`（`stage_` 脏区外保留上一帧）。契约见 `rig/rig_render.h` 的 `rig_render_clip`。
- **脏区口径（DEC-17）**：相邻帧部件世界矩阵 / alpha / 遮罩形状发生变化的部件，其「本帧 ∪ 上帧」屏幕包围盒并集；首帧 / 接管 / `clear` = 整画布；无变化 = 空矩形（由 ① 拦下）。
- **显示设备可用性 / 画布 / 防撕裂三要素**：合成不碰面板帧缓冲（自有画布）/ 写入窗口短促且整帧覆盖 / PushInFlight 避让有上限（AC-65）；`stage_` = 360×360 RGB565，`dh_caps_alloc` 分配。
- **显示设备可用性门禁（20261024_dh-realhw-render 修订，REQ-26 / AC-68）**：可用性判定 = 框架显示设备存在（纯函数 `dh_display_available(has_device)`，符号单点真源在 `main/digital_human/include/dh_display_gate.h`，host 可直编）；**帧缓冲直取通道（`GetFramebuffer()`）不参与判定**——V20.5 起落屏只经 `BlitStrip`/`FlushFrameRect` 原语，直写后端已删；board-moe AC-12 契约恒不暴露直取（RGB565 面板缓冲防 32bpp 越界写），旧口径致其数字人启动即降级。仅显示设备缺失时降级（日志明确、不崩）。
- **送显**：脏区经 `FlushFrameRect(脏区)` 推送（QEMU 按子矩形 busy-wait 取帧；未覆写子矩形入口的板（如 MOE）走基类默认整屏退化——功能正确、数据量偏大，优化归 REQ-27/V-n）。框架基类默认退化整屏（其它板行为不变）。

### 2.2 任务模型（现状）
| 任务 | 栈 | 核 | 优先级 | 职责 |
| --- | --- | --- | --- | --- |
| `dhuman`（RenderTask） | 大栈 | 默认 | 3 | rig 更新/合成/落屏主循环；仅 `presenting_` 时全速，否则 200ms 空转 |
| 更新任务 | 16KB 片内 | — | 5 | `human update` 下载-校验-翻槽（装配期预创建 + 通知唤醒；PSRAM 栈任务写 flash 会 assert，禁） |
| 嘴/器官 worker | — | — | — | V20 rig 换代后旧 worker 已移除（整帧合成模型） |

> 历史教训（防回归）：右眼 worker 曾因 QEMU core0 抢占饿死 + TCB 被踩引发堆损坏崩溃，随旧引擎移除；更新任务按需创建必失败（片内最大连续块 <4KB）→ 预创建模型固定。

### 2.3 接管归属与状态同步（F-4）
- gate 集合 `{kClock,kIdle,kAiChatting}` 决定接管；熄屏/低功耗态交还（数据模型见 `digital_human_gate`）。
- 归属决策 11 行决策表（`dh_takeover_owner`，AC-45）：会话中 SESSION 不起交还定时器、手动 MANUAL 优先、会话结束仅 SESSION 归属交还。
- 状态同步：`SyncDigitalHumanForState(to)` 跨主轴状态迁移触发；`InSession()` 双条件判定覆盖迁移未落定窗口。

## 3. 内部模块边界说明（C-3，非对外契约）

> 以下模块为设备侧内部实现，仅说明职责与分层，**不逐接口当契约**，变更不触发跨子工程评审；评审只看 §1 对外契约。

### 3.1 渲染内核（`main/digital_human/rig/`，纯 C 零 ESP 依赖）
| 模块 | 职责 |
| --- | --- |
| `rig_types` | 运行时结构与容器（参数/部件/绑定/表情/动作/驱动器/图片表；PSRAM 优先分配 + 全量释放） |
| `rig_pack` | XZRG v3 解析：header/CRC/JSON/文件表校验 → 按 entry 独立 inflate（565+A8 紧凑 3B/px，**解压即常驻，不再展开回 RGBA8888**）→ 构建运行时结构（含 name→图片下标一次性解析）→ 卸载；明确拒绝旧 DHPK 与旧 XZRG v2（RIG_ERR_MAGIC/VERSION/FORMAT）；结构解析完成即释放 cJSON 树（`RigTheme.json` 置 NULL） |
| `rig_rule` | 运行时：参数补间（含离散）、表情多档与 group 延迟、动作叠加、pulse/sequence/audio 驱动器、commands、派生参数 |
| `rig_render` | 合成器：部件树遍历、父链世界矩阵、仿射 blit、RGBA→RGB565 混合、遮罩裁剪与羽化、follow 逐列、z 排序 |
| `rig_surface` | 画布抽象（像素指针 + stride + 格式）——host 像素断言与设备渲染共用同一出口（可测试性 H1） |

**每帧求值顺序（rig_rule）**：表情补间（in_ms + group_offset_ms）→ 动作关键帧叠加 → pulse 取较大值 → sequence/audio 覆盖 → 手动值覆盖 → 限幅 [min,max] → 派生参数。
**绘制原语（rig_render）**：仅三个——blit_affine（通用仿射）、blit_col（逐列位移，follow 用）、mask_polygon（填充 + 边缘线性羽化）。混合 `dst = src*a + dst*(1-a)`，a 含部件 alpha 与父链累计；`a<=1/255` 跳过；无旋转缩放且 alpha≈1 走快速路径。

### 3.2 纯逻辑模块（`main/digital_human/include/`，零 ESP 依赖，host 可编译）
| 模块 | 职责 | 对应 spec |
| --- | --- | --- |
| `human_command_map.h` | REPL 中/英文 → 主题表情名（未知名兜底 HAPPY 名） | F-3 |
| （退役）`server_emotion_map.h` | 既有「服务端情绪名 → 12 预设表情名」硬编码就近映射表**退役**（AC-110）；设备不再持有任何跨语义映射表（LLM 菜单随主题包走、标准表情仅服务端持有） | F-17 |
| `theme_slot.h` | 槽值合法/归一/standby/路径生成/更新状态机 | F-7/F-8 |
| `theme_verify_core.h` | 容器校验纯函数（XZRG：magic/version/CRC/越界/重叠/引用一致性） | F-8/F-5 |
| `dh_reload_plan.h` | 热替换决策（should_remount / after_load 三分支 / WORKER_WAIT_MS=300） | F-9→F-8 |
| `dh_takeover_owner.h` | 接管归属决策（NONE/MANUAL/TEMP/SESSION，11 行决策表） | F-4 |
| `dh_stage_layout.h` | 画布在面板中的通用居中布局（`dh_stage_rect`） | F-10 |
| `dh_display_gate.h` | 显示通路可用性判定（有设备即可用，与帧缓冲直取是否暴露无关） | F-10（AC-68） |
| `dh_load_gate.h` | 接管水位门禁（总量底线 + 连续块底线双判，匹配流式逐素材装载；连续块底线=单素材展开峰值+余量，非整工作集） | F-12（AC-86） |
| `dh_caps_alloc.h` | 分配辅助（PSRAM 优先、失败 INTERNAL|8BIT 兜底） | 基线·内存安全 |
| `digital_human_gate.h` | 状态门控（接管集合 `{kClock,kIdle,kAiChatting}`、熄屏态交还、边沿去重） | F-4 |
| `speech_vad.h` | VAD 纯逻辑（包络 + 滞回 + 防抖） | F-6 |
| `xiaozhi_theme_field.h`（`main/xiaozhi/include/`） | 主题更新消息 url/action 提取纯函数 | F-8 |
| `json_type_match.h`（`main/xiaozhi/include/`） | `json_has_type`/`json_has_kv` 宽容匹配（容忍序列化器空格变体） | F-3/F-8 |

### 3.3 渲染资源生命周期契约增量（20261109_dh-render-uaf）

- `EnsureLoaded()`：幂等语义由「普通 bool 早退」升级为「判定到状态置位全程互斥」；返回成功前须完成画布分配（重分配先释放旧缓冲）、主题装载、预算设置与运行时建立；任一失败分支须清引擎全局指针并归还半建缓冲。
- `Unload()` / `ReleaseResources()`：保持既有非阻塞交还握手，并把该握手升格为全部卸载/重建路径的共同前置。
- `ReloadTheme()`：不得以固定延时替代同步；须走与交还同一套「停呈现 → 等渲染空闲 → 置空指针 → 释放/重建 → 恢复呈现」序列；失败时保持暂停并留可解释告警。
- `theme_load_file()` / `theme_load_from()`：「卸载旧主题 → 挂载新主题」须与渲染侧共用临界区；`theme_current()` 的生命周期契约由该同步原语兑现。
- `rig_render_clip()`：新增入参结构一致性校验（部件/绑定/目标表非空、暂存区部件数相等、遮罩形状索引与列数合法）；不满足时置零 `out_dirty` 并返回负值，调用方只告警不送显。
- **API-CHA-01** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 关联 AC-95/AC-96/AC-97 ｜ 原因：并发卸载与渲染帧竞争导致主题对象悬空 ｜ 对端回写：`spec.md` F-1/F-12、`design.md` §11（D-CHA-01）｜ batchId `20261109_dh-render-uaf-01`。

### 3.4 渲染资源长驻生命周期增量（20261110_dh-resident-load）

- `DigitalHuman::EnsureLoaded()`：语义扩展为「装载即长驻」的唯一入口——开机预装载与接管路径共用本方法（单入口，无旁路装载）；已装载时幂等早退（零开销），交还后再次调用零装载。
- `DigitalHuman::ReleaseVolatile()`（新增，替换渲染任务交还路径的全量 `ReleaseResources`）：仅清除 LRU 展开缓存并复位重画标记，保留主题压缩流 + 结构 + 画布 + 渲染运行时；`loaded_` 保持 true；非阻塞交还握手（`unloading_`/`render_idle_`）与交还完成回调机制不变。全量释放仅存于装载失败回滚与热替换自有路径。
- `rig_theme_evict_pixel_cache(RigTheme*)`（新增，`rig/rig_pack.c`）：释放全部已展开像素缓冲（置回 NULL）、展开缓存记账归 0；压缩流与结构保留；纯内存动作，PSRAM 栈任务可安全调用；清空后经 `rig_image_pixels` 重取与清空前逐字节等价（host `test_dh_resident` 锁定）。
- 应用事件 `AppEventId::kDigitalHumanPreload`（新增，`main/include/app_events.h`）：`kBootComplete` 由应用通配订阅转投本事件，`App::OnEvent` 在 fw_evt（片内栈事件循环任务）中执行开机预装载；预装载失败仅告警、不阻断启动（回退延迟装载语义）。
- **API-CHA-02** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 关联 AC-98/99/100 ｜ 原因：装载生命周期口径换代（开机长驻 + 轻量交还） ｜ 对端回写：`spec.md` F-12（F-CHA-02）、`design.md` §12（D-CHA-02）｜ batchId `20261110_dh-resident-load-01`。
