# 唤醒功能需求台账（合并总工单 20261020_wake）

> 本工单聚合 wake 组件（`specs/specs/wake/`）2026-09-22 ~ 2026-10-21 共 9 个同源原始需求/追加轮 + 1 个结构迁移与实现对齐轮，按时间顺序分节保留原文（照搬旧 `specs/wake/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_wake_report.md`。组件现状（需求清单 F-n / AC / 设计 / 任务）以 `specs/specs/wake/` 为准。
>
> 迁移说明（2026-10-21）：本台账由旧四文件结构（`specs/wake/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 `spec/spec.md` 开头保留 REQ→F 映射表）；AC-1~AC-22 原号全部保留、不重排，本迁移轮新增 AC-23~AC-27 向后编号。**各节「组件现状入口」指向迁移后的 F-n / 工程约束 / 基线归属**。原文中带 `k` 前缀的状态名（`kClock`/`kAiChatting`）、旧路径（`main/wake/`、`xiaozhi_service.*`）与已废止符号（`EmoteId`/`SetEmote`/`PresentExpression`/`kEmoteChanged`/`EmoteChange`/`kWakerequested`）为**当轮历史事实**；符号废止对照与现码真源见 `specs/specs/wake/plan/xiaozhi-esp32-embedded2-api.md` 开头对照表，现判据以组件 `plan/quickstart.md` 为准。

## 20260922_wake 唤醒能力分层重建（REQ-1~18 / AC-1~18）

- 需求 ID：`20260922_wake`
- 创建时间：2026-09-22
- 状态：implementing（一期 T1~T16 在码；T17/AC-18 二期真检测未落地）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：初版（自老工程 `xiaozhi-esp32-embedded/specs/wake/` 的**行为语义**迁移，按 embedded2 三层架构重写；老工程 spec 不同源、代码不共用）
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-1 检测能力与板级降级 / F-2 入口收敛与状态驱动进入 / F-3 本地反馈与上报 / F-4 未就绪分支 / 跨功能基线 AC-17 / 工程约束）

#### 背景 / 目标（原文留档）

**背景 A：embedded2 尚无唤醒能力，且缺音频物理层。** 重构工程 `xiaozhi-esp32-embedded2`（ESP-IDF v6.0.2 / esp32s3，三层：`components/framework/` → `components/board_<x>/` → `main/`）目前：音频设备抽象为空壳（只有静音属性），无采集/播放/编解码通路；未引入语音识别依赖与唤醒词模型；构建配置中无相关开关。已有「唤起聆听」的板级语义输入（按键 / QEMU 控制台命令）与状态机消费路径（进入会话态）；已有向云端上报唤醒词的协议出口，但没有本地唤醒来源。即：**上层链路（语义 / 状态机 / 协议出口）已有骨架，缺的是"本地检测出唤醒词"这一物理层事实，以及把它接进应用层的完整链路。**

**背景 B：老工程唤醒功能的可用经验（迁移来源，非照搬）。** 老工程沉淀了必须继承的行为语义：① 唤醒一旦到达入口就必须有确定性反馈，**不得静默丢弃**（老工程曾出现"通道已打开时唤醒被吞"、"启动窗口期唤醒被吞"两起缺陷）；② 唤醒后**先本地即时反馈**（零网络延迟），再由云端返回正式招呼语，两分支互斥不得重复播报；③ 网络/云端不可用时走**离线分支**：本地离线提示音 + 暂态表情（30 秒后回退钟表）；④ 启动至云端建链的窗口期唤醒，播报语义是"正在连接网络"而非"网络不可用"；⑤ 唤醒可打断进行中的聆听/播报；睡眠/熄屏态下唤醒须先恢复可交互；⑥ 唤醒入口必须唯一收敛，且进入该入口前须先置为连接中态（老工程曾因状态守卫导致唤醒被静默丢弃）。老工程把这些逻辑**内聚在一个巨大的应用类里、物理检测与业务响应耦合**；本次迁移必须在其分层架构下重做：物理层只报事实、应用层只管语义。

**目标**：在 embedded2 上建立**分层清晰**的唤醒能力（物理层负责"检测到唤醒词"这一硬件事实，可随板替换/降级；应用层负责"唤醒之后该做什么"的业务语义与表现）；无论唤醒来自语音检测还是等效输入源（按键 / 控制台命令），上层链路**对来源无感**；继承老工程全部行为语义（不静默丢弃、本地即时反馈、离线兜底、窗口期区分、可打断、失败必回可再次唤醒态）。

#### 范围（原文留档）

- 在范围内：**物理层**（本地语音唤醒词检测能力，可按设备能力启用/降级/关闭；命中后仅上报"检测到唤醒词"硬件事实含唤醒词标识；"本设备是否具备本地唤醒能力"可查询结论；等效输入源产出同一事实）；**应用层**（唤醒事实 → 状态机驱动进入会话态；向云端上报唤醒词唤起请求；本地即时反馈；离线分支；启动窗口期确定性反馈；打断进行中聆听/播报；睡眠/熄屏先恢复交互；失败必回可再次唤醒态并有反馈）；**分层契约**（物理层不得依赖应用层，应用层不得直接访问硬件）；两款目标板（QEMU 虚拟板、Waveshare 1.75C 真机板）构建均须通过，QEMU 上以等效输入源可完整复现链路。
- 不在范围内（非目标）：唤醒词模型本身的训练/替换/识别率调优；音频播放与表情渲染**子系统**的建设（解码、渲染引擎、资源打包——本需求只定义应用层**调用的表现接口契约**，目标板未具备该能力前允许表现接口以日志占位兑现）；云端/服务端侧改动（不新增协议字段）；配网态、OTA 升级态下的唤醒语义（属各自 spec 范畴，本需求只约束"不得静默丢弃"与"不得打断进行中流程"）；唤醒词音频数据上传（仅上报唤醒词标识）；语音对话语种 / ASR·TTS 语言（属 `specs/specs/multilingual/` 范畴）。

#### 原始需求（原文留档）

- **REQ-1**：系统须能在设备本地检测语音唤醒词（**不依赖网络与服务端**），并在命中时产出"检测到唤醒词"这一事实，携带唤醒词标识供上层消费。
- **REQ-2**：物理层须**仅上报硬件事实**，不承载业务语义——不得在检测上下文内直接切换设备状态、直接播报语音、直接发起云端请求。
- **REQ-3**：系统须能在**不具备本地语音唤醒能力**的设备上优雅降级：不产生虚假唤醒、不崩溃、不影响其它功能，并向上层提供"本设备是否具备本地唤醒能力"的可查询结论。
- **REQ-4**：系统须支持以**等效输入源**（按键、控制台命令等）产生与语音检测**同一**唤醒事实，使上层链路对来源无感（换来源不改应用逻辑）。
- **REQ-5**：系统须能按设备状态**按需开启/关闭**唤醒检测；关闭期间不得产生唤醒事实，且开关不得影响采集链路本身的稳定性。
- **REQ-6**：本地唤醒能力须**随设备可替换**：更换/新增目标板只换物理层实现，应用层唤醒逻辑零改动。
- **REQ-7**：应用层收到唤醒事实后，须**经状态机**驱动设备由待机（钟表）态进入会话态；状态迁移须由事件驱动，不得在检测上下文内直接改状态。
- **REQ-8**：进入会话须向云端上报唤醒词（唤起请求），由云端决定招呼语与表情；**非唤醒场景**（手动进入聆听、通道重连等）不得误发该请求。
- **REQ-9**：唤醒后须给出**本地即时反馈**（提示音 + 表情），零网络依赖，且先于云端应答，以降低用户感知延迟。
- **REQ-10**：云端/网络不可用时须走**离线分支**：播本地离线提示音 + 切暂态表情，该表情 **30 秒**后自动回退钟表；若窗口期内用户再次唤醒/进入对话/云端通道成功建立，则取消该自动回退。
- **REQ-11**：系统在**启动窗口期**（网络/云端会话尚未就绪）收到唤醒请求时**不得静默丢弃**，须给出确定性反馈；且该反馈**不得打断**进行中的启动/联网/激活流程。
- **REQ-12**：离线反馈须区分两种语义并播对应提示音：窗口期（正在建链、尚未失败）播"正在连接网络"；连接失效/服务不通播"网络不可用"。
- **REQ-13**：唤醒须能**打断**进行中的聆听/播报，清理残留音频后重新进入会话。
- **REQ-14**：睡眠/熄屏态下收到唤醒，须先恢复可交互（退出睡眠/亮屏），再进入会话。
- **REQ-15**：唤醒处理失败（会话通道打不开、请求无法送达）时，须回到**可再次唤醒**的待机态并给出反馈，**不得滞留中间态**、不得无任何表现。
- **REQ-16**：同一次唤醒中，本地即时反馈、云端应答、离线提示三者的播报须**互斥**，不得同时/重复播报。
- **REQ-17**：唤醒链路须**可自动验证**：目标板构建通过；在 QEMU 上以等效输入源触发，可观测到确定的状态迁移与上报行为（不依赖真机麦克风即可复现）。
- **REQ-18**：物理层与应用层须以**事件**为唯一耦合点：物理层不得依赖应用层，应用层不得直接访问硬件；检测能力的启用/替换/降级均不引起应用层改动。

> 后续修订（以组件 spec 现状为准）：REQ-7 的"经状态机进入会话态"在 2026-09-25~2026-10 期间先被改记为"收敛入口同步直调会话启动"（D-wake-direct），**后随状态编排改造回到状态机口径**——现码入口只登记唤醒词，会话启停由状态机迁移 + 应用生命周期编排兑现（`20261020_wake` 偏差①）。REQ-10/REQ-15 的"30s 回退钟表 / 失败必回待机"在现码为**离线停留会话态 + 静默超时回退**，投失败事件的回退出口无生产者（偏差②，checklist DEC-3 待裁定）。

#### 追加轮 changelog（原文留档）

- 2026-09-22：draft 初版（迁移自老工程 `xiaozhi-esp32-embedded/specs/wake/` 的**行为语义**，按 embedded2 三层架构重写）：提取 REQ-1~REQ-18，物理层（检测硬件事实）/应用层（唤醒语义与响应）分离。用户指示：不是原样迁移，先设计，按分层，将物理层和应用层分开。
- 2026-09-23：implementing —— 设计完成（分层契约：框架 D11 `WakeDevice` + `kWakeEventBase` / 板级两板降级实现 / 应用 `main/wake/` 服务）、AC-1~AC-18 与 tasks 就位。用户指示"继续未完成任务"视为 sign-off，进入实现。
- 2026-09-23：实现 + VERIFY —— T1~T16 落地（T17 二期未做）；V1 PASS（bin 0xf7100）、V2 严格切板 PASS、V5 静态分层 PASS；V3/V4 运行时待用户侧 5557 实例，AI 不自启、不伪装 PASS。

#### 完成报告

见同目录 `20261020_wake_report.md`（首轮分节）。

## 20260925_wake-merge 唤醒响应上提会话启动（T18~T21）

- 需求 ID：`20260925_wake-merge`
- 创建时间：2026-09-25
- 状态：done（当轮）→ **该语义后被推翻**（现码入口不再直调会话启动，见 `20261020_wake` 偏差①）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-3 / F-4 的反馈与分支语义仍成立；装配落点改记为会话模块内部动作）

#### 原始需求（原文留档）

用户拍板：唤醒响应统一上提到会话启动函数，由它承担本地反馈、云端上报、C 轴三分支、打断与暂态表情回退，删除独立的反馈模块。附带修复一处历史断链（引用了不存在的服务接口导致整文件编译不过，改用真实采集接口）。

#### 追加轮 changelog（原文留档）

- 2026-09-25：D-wake-merge 实现 + VERIFY：T18~T21 落地，V1 构建 PASS（退出码 0）。

## 20260925_wake-absorb 独立唤醒目录收编（REQ-4/5/7/18 落位重构，T22~T26）

- 需求 ID：`20260925_wake-absorb`
- 创建时间：2026-09-25
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-2 入口收敛）、`plan/xiaozhi-esp32-embedded2-api.md` §1（`app::App` 收敛入口与检测开关落点）

#### 原始需求（原文留档）

用户拍板：**彻底移除 `main/wake/`**——表现端口并入 `main/xiaozhi/`、来源归一与检测开关并入 `App`、删除整个唤醒目录与构建条目、清理过时注释。分层判据（框架/板级零业务语义、应用层零板型判定）与"两来源同一收敛入口"的语义不变，仅落位变化。

#### 追加轮 changelog（原文留档）

- 2026-09-25：D-wake-absorb 规格追加（design §2.2/§2.3/§四 + 偏差记录、AC-5/AC-16 落位更新、T22~T26），组件状态置回 implementing。
- 2026-09-25：实现 + VERIFY：T22~T25 落地；V1 PASS（bin 0xfd620，退出码 0）、V5 PASS（无残留引用、分层判据成立）；V3/V4 运行时仍待用户侧。

## 20260925_wake-neutral 会话态基线表情（REQ-19 / AC-19）

- 需求 ID：`20260925_wake-neutral`
- 创建时间：2026-09-25
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-5 会话态基线表情）

#### 原始需求（原文留档）

- **REQ-19**：唤醒进入**真实会话**时（云端就绪分支；含窗口期挂起在 `kCloudUp` 兑现进会话的情形），系统须呈现**中性（neutral）表情**作为会话态基线表情；进入真实会话须同时取消任何残留的离线暂态表情及其 30s 回退定时器。neutral 与离线暂态表情（crying）、回退表情（clock）三者在任一时刻互斥呈现。

#### 追加轮 changelog（原文留档）

- 2026-09-25：D-wake-neutral 规格追加（REQ-19 / AC-19 / T27~T30）。顺带纯 bug 修复：再唤醒不复位空闲计时器（`ResetIdleTimer`，豁免 spec，历史偏差记于旧 design §八）。
- 2026-09-25：实现 + VERIFY：T27/T28/T29 落地，V1 PASS、AC-19③ 静态互斥走查 PASS；AC-19①② 运行时待用户侧。
> 后续修订：`clock` 作伪表情于 2026-09-28 被废除（回退语义 = 释放共用视图），符号 `EmoteId`/`SetEmote` 后被 `ShowEmote(name)` 取代（偏差③）。

## 20260925_wake-direct 删除冗余归一应用事件（AC-5 当轮判据修订，T31~T33）

- 需求 ID：`20260925_wake-direct`
- 创建时间：2026-09-25
- 状态：done（当轮）→ **当轮 AC-5 判据（入口内同步直调会话启动）后被推翻**（`20261020_wake` 偏差①，AC-5 判据已改写为结果口径）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-2 + AC-5/AC-23/AC-24）

#### 原始需求（原文留档）

用户拍板：**设备层事件即逻辑事件**，删除冗余归一应用事件 `kWakeRequested` 与其载荷 `WakeRequest`，归一改由收敛入口直接调用会话启动；AC-5 判据随之修订（`grep` 冗余符号须 0 命中）。

#### 追加轮 changelog（原文留档）

- 2026-09-25：D-wake-direct 规格追加（AC-5 判据修订、T31~T33）。
- 2026-09-25：实现 + VERIFY：T31~T33 落地，V1 PASS（bin 0xfcfb0）、AC-5 静态走查 PASS；运行时仍待用户侧。

## 20260925_wake-renegotiate 会话未就绪先重协商（REQ-20 / AC-20）

- 需求 ID：`20260925_wake-renegotiate`
- 创建时间：2026-09-25
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（依赖 websocket2 / 服务端）
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-4 未就绪分支 + AC-20/AC-26）

#### 原始需求（原文留档）

- **REQ-20**：唤醒时会话未就绪（C 轴 C0/C1）**不得直接判定为云端不可用**：系统须先**尝试重新发起会话协商**（transport 仍可达 ⇒ 发 hello，待服务端 hello 回来兑现会话）；仅当协商**无法发起**（传输层不可达 / hello 发送失败）时才判定唤醒处理失败，回可再次唤醒待机态并给失效期反馈。协商已发起但未就绪期间按窗口期语义反馈（"正在连接网络"）。C 轴事件语义（协商发起 ⇒ C1 / 协商成功 ⇒ C2 / 会话结束 ⇒ C0）不变。

#### 追加轮 changelog（原文留档）

- 2026-09-25：D-wake-renegotiate 规格追加——定位真正主因：`StopChat` 关会话投 C0 ⇒ 后续 wake 恒落离线分支秒回 `kClock`。REQ-20 / AC-20 / T34~T36。
- 2026-09-25：实现 + VERIFY：T34/T35 落地，V1 PASS；T36 运行时待用户侧。根因由服务端日志佐证。
> 后续修订：现码 `kCloudDown` 不可达分支**不再立即回退待机**（`xiaozhi_app.cc:381` 注释明示，防会话界面闪现即被钟面覆盖），失败事件出口 `PostWakeFailed` 零调用者（偏差② / AC-26 / DEC-3）。

## 20260926_wake-emote-screen 表情真实上屏（REQ-21 初版 / AC-21 初版）

- 需求 ID：`20260926_wake-emote-screen`
- 创建时间：2026-09-26
- 状态：done（当轮手段）→ **当轮实现手段被 2026-09-28 轮推翻**（事件化呈现 + 钟表识别表情名）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-6 上屏与单一视图）

#### 原始需求（原文留档）

- **REQ-21（2026-09-26 初版）**：表情切换须**真实上屏**：收到表情指令时以表情英文名文字在屏幕呈现，且呈现效果不得被待机钟表刷新覆盖（表情优先），表情释放画面后钟表应用自行恢复钟面。提示音本轮仍允许以日志占位兑现，不随本条上屏。

#### 追加轮 changelog（原文留档）

- 2026-09-26：用户复测 wake 后屏幕无表情文字，定位为表现端口一期日志占位（设计如此）+ 钟面 1Hz 重绘覆盖路径；用户拍板本轮仅做表情文字上屏（英文名）。回原 spec 追加 REQ-21 / AC-21 / T37~T42（旧 design §2.7 + 字段契约 + 目录 + V6）。
- 2026-09-26：实现 + VERIFY：T37~T41 落地（`kEmoteChanged`/`EmoteChange`、`SetEmote` 投事件、新增 `main/emote/` EmoteView、ClockView 抑制/恢复、装配 + CMake）；V1 PASS、AC-21 静态走查 PASS、分层与副作用核对 PASS；V2 本轮未重跑；V6 运行时待用户侧 5557。

## 20260928_wake-view 画面共用单一视图（REQ-22 / REQ-21 修订 / AC-22）

- 需求 ID：`20260928_wake-view`
- 创建时间：2026-09-28
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-6 + P-3 呈现互斥）、`plan/data-model.md` §4.2 表情名表

#### 原始需求（原文留档）

- **REQ-22**：全部屏幕内容须**共用同一视图门面**（single view）：钟表等常规画面与暂态表情均经同一呈现组件渲染，呈现组件内置互斥仲裁——表情持有画面期间须拒绝其它画面的绘制请求；各应用**互不感知**：钟表应用不得识别任何表情名，小智应用不得感知钟表存在，应用之间不得为呈现目的新增应用域事件（表情互斥不依赖事件总线）。
- **REQ-21（2026-09-28 修订）**：伪表情 `clock` 废除（"回退"语义 = 释放共用视图），禁跨应用呈现事件；表情经共用视图门面直接渲染并持有画面。

#### 追加轮 changelog（原文留档）

- 2026-09-28：用户推翻 D-wake-emote-screen 的"事件化呈现 + ClockView 识别表情名"设计（clock 应用不得感知 crying 等表情、不应存在 `kEmoteChanged` 跨应用事件、不应在 EmoteView::Show 之上再加中间 API）。经两轮方案审核拍板"保留 Emote、全画面共用一个 view"。回原 spec 追加 REQ-22 + 修订 REQ-21、AC-21 修订 + AC-22、T43~T48（旧 design §2.8 取代 §2.7 手段 + 偏差记录）。
- 2026-09-28：实现 + VERIFY：T43~T47 落地（EmoteView 门面重构含 `std::mutex` 互斥事务、`app_events` 删 `kEmoteChanged`/`EmoteChange`、`XiaozhiApp` 成员化 `ShowEmote`/`ReleaseEmote` + `StopChat` 释放、`ClockApp` 删表情感知改 `BeginDraw` 事务、`App::emote_view()` getter）；V1 PASS（BOARD=qemu，bin 0x130a20，app 分区余 70%）、AC-21/AC-22 静态走查 + grep 判定 PASS、V5 PASS（framework/板级零触碰）；V2 未重跑；V6 运行时待用户侧 5557。

## 20261015_wake-takeover 会话全程接管小猫（REQ-21/AC-21 再修订，协同 digital-human）

- 需求 ID：`20261015_wake-takeover`
- 创建时间：2026-10-15
- 状态：done（效果已在现码；旧 tasks T49~T52 未勾选，20261020_wake 迁移轮如实校正，见组件 `review/review.md`）
- 涉及子工程：xiaozhi-esp32-embedded2（协同 `specs/specs/digital-human/` REQ-4 会话全程接管修订）
- 组件现状入口：`specs/specs/wake/spec/spec.md`（F-6 + AC-21/AC-22 + P-3）、`plan/data-model.md` §5 日志锚点

#### 原始需求（原文留档）

- **REQ-21（2026-10-15 修订）**：表情须**真实上屏**为数字人（小猫）呈现的对应表情（经 EmoteView 转发数字人引擎驱动 12 预设，取代原"表情英文名文字占位"）；小猫从 wake 到会话结束**全程可见**（会话全程接管）；表情呈现期间与钟表画面互斥、`BeginDraw` 在数字人接管态全局抑制常规绘制。
- **AC-21（2026-10-15 修订）判据变化**：运行时判据由 `[emote] draw <name>` 文字改为数字人 `EXPRESSION ENTER E%02u` 表情切换。

#### 追加轮 changelog（原文留档）

- 2026-10-15：同源追加（协同 digital-human V13，D-wake-view 修订）——EmoteView `ShowEmote` 由"画表情英文名文字"改为**转发数字人呈现表情**；`ReleaseEmote` 让小猫回归中性；`BeginDraw` 增加数字人接管态全局返回 false。旧 tasks 记为 T49~T52（含依赖 `App::HumanTakeover()` / `PresentExpression` 桥接、V6 判据更新、两板构建）。
> 后续修订（`20261020_wake` 核实）：转发原语实际落码为 `app::App::PushServerEmotion(name)`（`PresentExpression` 全仓 0 命中）；接管态抑制已核实（`BeginDraw` 含 `emote_active_` 与 `HumanTakeover()` 两路拒绘）；V6 的 `EXPRESSION ENTER` 与 `qemu.display: frame pushed` 两个运行锚点在现码不可观测（前者 0 命中、后者在 `components/board_qemu/qemu_display.cc:325` 已注释停用）→ AC-21 运行判据按现码重述，维持条件项不伪造 PASS（偏差⑤）。

## 20261020_wake 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_wake`
- 创建时间：2026-10-20（委托）／交付 2026-10-21
- 状态：done（迁移轮本身；组件整体 status=implementing——AC-18 未落地、运行级待用户侧、DEC-3 待裁定）
- 涉及子工程：specs（规格资产），**不动固件代码**
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「在工作目录执行规格资产迁移：**把旧四文件规格 `specs/wake/` 迁移并重写为聚合根五件套 `specs/specs/wake/`，并按当前代码实现重新对齐**。纯写文档任务：不改代码、不删任何文件、不编辑共享索引、**不执行 `idf.py build`**（历史构建断言照旧留档，不虚构新结果）。允许 grep/read 只读核实。」并附：必读格式样板 `specs/specs/ota/`（C++ 嵌入式组件权威样板）与次参考 `specs/specs/xiaozhi-service/`；台账 ID `20261020_wake`；范围=结构迁移+实现对齐，**正文即现状**；漂移按现码修正并记入 plan 的 api 偏差段；有需求无实现 ⇒ 保留标「未落地」；有实现无在册 ⇒ 补录新 AC；AC/UT 原号全保留、新增向后；REQ→F 映射表放 spec.md 开头；F 正文零实现符号、符号真源 `plan/`、命令只 `quickstart.md`；**交叉一致性硬约束**（wake 侧不出现直接 StartChat 类装配语义，引用判据指向 `specs/specs/xiaozhi-service/`）；`.loop-state.json` status 按核实真实状态；旧文件矛盾留痕校正。

#### 业务影响面

- **规格资产重切**：旧四文件 + 旧状态文件 → 聚合根五件套（`spec/` 3 份、`plan/` 5 份、`tasks/` 1 份、`review/` 1 份、`.loop-state.json`）+ 本合并总工单（requirement + report）。
- **口径变更点（正文即现状）**：① 唤醒入口语义由"同步直调会话启动"校正为"登记唤醒词 + 状态机迁移 + 生命周期编排启停"（AC-5 判据改写为结果口径，新增 AC-23 唤醒词透传 / AC-24 零直接装配）——与 `specs/specs/xiaozhi-service/` F-7/D15/AC-19 对齐；② 离线分支校正为"停留会话态 + 静默超时/再操作回退"，`kWakeFailed` 登记为**无生产者死路径**（AC-11/AC-15/AC-20 重述 + 新增 AC-26；checklist DEC-3 待人工裁定，tasks V1 未闭环）；③ 表情/提示符号换代登记（`EmoteId`/`SetEmote`/`kEmoteChanged`/`EmoteChange`/`PresentExpression` 全仓 0 命中），AC-19/AC-21/AC-22 锚点下沉到 `ShowEmote(name)` / `[emote] emote=<name> (转发数字人)` / `PushServerEmotion`；④ AC-4 换板判据范围收窄（`main/` 全域板型名 70 命中属 REPL/board-moe 装配面，改指状态机与呈现两文件 0 命中 + 逐处归属审查）并新增 AC-27（第三类板不提供 wake 设备 ⇒ `GetWake()` 空 ⇒ 应用层零分支即降级）；⑤ AC-21 运行锚点不可观测（`EXPRESSION ENTER` 0 命中、`frame pushed` 注释停用）→ 运行判据重述、维持待用户侧/条件项；⑥ 状态迁移日志字面按现格式改版（业务态名不带 `k` 前缀）；⑦ 事件枚举序号按现码（`kWakeFailed=4`）——凡按序号写判据处改用名与语义；⑧ `IsAvailable()` 有契约无消费者如实登记。
- **补录（有实现无在册）**：AC-23 / AC-24 / AC-25（绑定前置 wake 侧可观测结果，判据真源 xiaozhi-service AC-32）/ AC-26 / AC-27；对应 TP-8/TP-9/TP-13/TP-17/TP-18/TP-19 等新增测试点。
- **未落地如实承载**：REQ-1 真检测 / AC-18 / TP-20（二期）；提示音 `PlayPrompt` 仍日志占位（REQ-21 明示非目标）。
- **索引与旧目录**：本轮按纪律**未编辑** `specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`，**未删除** `specs/wake/`（组件 tasks T57/V7 转收口轮，用户侧决定）。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `xiaozhi-esp32-embedded2` 现码为行为事实源，逐项 grep/read 核实（`main/application.cc` 收敛入口 `:312-319`、检测开关 `:321-343`；`main/state/app_state_machine.cc` `WakeTargetState` `:24-40` 与 `kWakeFailed` 分支 `:113-124`；`main/xiaozhi/xiaozhi_app.cc` `StartChat` `:334-424`、兑现点 `:474`、表现端口 `:548-574`、回退定时器 `:576-609`、生命周期 `:613-634`；`main/emote/emote_view.cc` `:33-70`）。
- U-2：物理层与降级事实——`components/framework/device/wake.h`（`IsAvailable()` 恒 false 基类默认、`StartDetection`/`StopDetection` 返回 `ESP_OK`、`EventId kWakeWordDetected=0`、`word[16]` 截断拷贝）、两板 `qemu_wake.cc`/`waveshare_wake.cc` 各返回降级设备（`GetWake() override`），`board.h:81` 基类默认 `nullptr`。
- U-3：等效输入源——REPL `wake` 命令经 board_qemu trampoline（`qemu_console_repl.cc:263`）投 `(kBoardEventBase, kVoiceListening)`，与语音检测分支共用同一 `EmitWakeRequest`（AC-5 判据）。
- U-4：交叉组件口径取自各组件**已迁移**的新路径正文：`specs/specs/xiaozhi-service/`（F-7/AC-19、F-8/AC-32/33/35）、`specs/specs/digital-human/`（F-4/AC-5/AC-40）、`specs/specs/ota/`（F-6/AC-16）；本组件不复制其判据正文，只引用并保证不冲突。
- U-5：历史构建断言（bin 0xf7100 / 0xfd620 / 0xfcfb0 / 0x130a20、V2 2026-09-23 严格切板 app 分区 0x3f0000）为当轮真实记录，本轮**未执行任何构建**，原样留档不虚构新数值。
- U-6：`.speckit/constitution.md` v1.0.0（2026-10-20 批准）为合规基准；spec 正文符号清理与"文档错位须闭环纠正"据此执行（旧 ota 台账所述"constitution 未生成"对其当时时点成立，本组件现时点已存在）。

#### 完成报告

见同目录 `20261020_wake_report.md`（末分节 `[migration+realignment]`）。

## 验收标准原文留档（AC-1~AC-22，旧 `specs/wake/spec.md` 逐条命令原文）

> 现状判据（按新目录路径、新符号与对齐口径）见 `specs/specs/wake/plan/quickstart.md`；本节保留旧文原始命令作追溯。旧文头 `ac_count: 21 / req_count: 21` 与正文 AC-22/REQ-22 自相矛盾，计数不作依据。

- **AC-1**（REQ-2, REQ-18）：`components/framework/device/wake.h`、`components/board_qemu/qemu_wake.cc`、`components/board_waveshare_amoled_175c/waveshare_wake.cc` 三文件中 `grep -n "MainState\|kAppEventBase\|Protocol\|SetEmote\|esp_timer"` **无输出**。验证：grep 静态检查。
- **AC-2**（REQ-3）：`QemuWakeDevice::IsAvailable()` 返回 `false`；QEMU 启动至进入运行态期间日志**不出现** `[wake] detected`，且无重启/abort。验证：代码走查 + QEMU 运行时日志（端口 5595）。
- **AC-3**（REQ-3, REQ-5）：两板一期 `StartDetection()`/`StopDetection()` 均返回 `ESP_OK` 且不投递任何事件；调用时不打印错误、不影响状态迁移。验证：代码走查 + QEMU 日志无 `[wake]` 错误行。
- **AC-4**（REQ-6, REQ-18）：`main/` 下 `grep -rn "board_qemu\|waveshare\|BOARD_"` 无输出；`XIAOZHI_BOARD=qemu` 与 `XIAOZHI_BOARD=waveshare_amoled_175c` 两次 `idf.py build` 均退出码 0。验证：grep + 两次构建（V1/V2）。
- **AC-5**（REQ-4, REQ-7）：`App::OnEvent` 中 `kWakeEventBase::kWakeWordDetected` 与 `kBoardEventBase::kVoiceListening` 两分支均调用同一 `EmitWakeRequest()`，其内**同步收敛直接调** `xiaozhi_svc_.StartChat(word)`（D-wake-direct 后不再投归一应用事件，`AppEventId::kWakeRequested`/`WakeRequest` 已删除）；唤醒处理不在检测回调上下文内改状态（无 `SetMain`/直接写 ctx）。验证：`grep -n "EmitWakeRequest"` 命中 2 处调用；`grep -rn "kWakeRequested\|WakeRequest"` 在 `main/` 下 0 命中。
  > 现状校正（`20261020_wake` 偏差①）：入口体内**无会话启动调用**，只登记唤醒词；启动由状态机迁移 + 生命周期编排兑现。
- **AC-6**（REQ-7）：QEMU REPL `wake` 后日志出现 `state: kClock -> kAiChatting`（当前为其它运行态时 `-> kAiChatting` 同样成立）。验证：QEMU 运行时（V3）。
- **AC-7**（REQ-8）：`SendWakeWordDetected` 调用点**唯一**，位于会话服务 `StartChat` 的云端就绪分支内；会话打开/重连/手动进入聆听路径不含该调用。验证：`grep -n "SendWakeWordDetected"` 全仓仅 1 处业务调用（协议层实现除外）；联网时 QEMU 日志出现 `[wake] send wake word detected`（本机无可连服务端时标"待用户侧确认"，不伪装 PASS）。
- **AC-8**（REQ-9）：日志顺序为 `[wake] ack` →（上报/开会话）。验证：QEMU 日志时序（V3）。
- **AC-9**（REQ-16）：单次唤醒中 `GiveLocalAck()` 与 `GiveOfflineFeedback()` 位于同一 if/else 的两个分支；`ReportToCloud()` 仅出现在云端就绪分支。验证：代码走查。
- **AC-10**（REQ-10）：日志依次出现 `[wake] prompt=network_unavailable`、`[wake] emote=crying`，30 s 后出现 `[wake] emote=clock`；再次唤醒/进入会话时存在取消定时器的调用点。验证：QEMU 运行时（无服务端可达，V4）+ 代码走查取消点。
  > 现状校正（偏差③⑤）：`clock` 伪表情已废，回退 = `ReleaseEmote`（`[emote] emote released (小猫回归 neutral)`）+ 定时器 `kRevertDelayUs=30s`。
- **AC-11**（REQ-11, REQ-12）：C 轴 `kCloudConnecting` 时日志为 `[wake] prompt=network_connecting` 且**无**状态迁移；C 轴 `kCloudDown` 时为 `prompt=network_unavailable` 且投递 `kAppEventBase::kWakeFailed` → 状态回 `kClock`。验证：QEMU 运行时 + 代码走查。
  > 现状校正（偏差②）：`kCloudDown` 分支不投失败事件、停留会话态（`running_=true` + `ResetIdleTimer()`），回退由静默超时驱动。
- **AC-12**（REQ-11）：`AppStateMachine::NextState` 的唤醒分支在 `PrimaryStateOf(main) != kRunning` 时返回**当前态**；QEMU 启动早期 `wake` 日志有反馈但无 `state:` 迁移行。验证：代码走查 + QEMU 早期触发（V3）。
- **AC-13**（REQ-13）：`kAiChatting` 期间再次唤醒，日志出现 `[wake] abort (reason=wake_word)`，且状态保持/重入 `kAiChatting`。验证：QEMU 连续两次 `wake`（V4）。
- **AC-14**（REQ-14）：`kScreenOff` 下唤醒，状态机目标为 `kClock`（先亮屏/退出睡眠），再次唤醒才 `kAiChatting`。验证：QEMU `screen` 后 `wake` 观测两段迁移（V3）。
- **AC-15**（REQ-15）：离线分支后日志出现 `state: ... -> kClock`；随后再次 REPL `wake` 仍能触发完整链路。验证：QEMU 连续两次 `wake`（V4）。
- **AC-16**（REQ-5）：`App` 消费 `kStateEventBase::kMainStateChanged`，按目标态调用 `StartDetection()`（钟表/待机/睡眠/熄屏）或 `StopDetection()`（会话/配网/绑定/启动/OTA），日志可见 `[wake] detection=on|off`。验证：代码走查 + QEMU 日志（能力不可用时空操作，按 AC-3 不报错）。
- **AC-17**（REQ-17）：`cd xiaozhi-esp32-embedded2 && idf.py build`（BOARD=qemu）退出码 0；`XIAOZHI_BOARD=waveshare_amoled_175c idf.py build` 退出码 0。验证：V1/V2。
- **AC-18**（REQ-1，**二期·真检测，当前不判定**）：Waveshare 板接入语音检测后 `IsAvailable() == true`，说出唤醒词后日志出现 `[wake] detected` 并进入会话态。验证：真机运行时（二期）；一期不执行、不伪装 PASS。
- **AC-19**（REQ-19）：① 云端就绪时 REPL `wake`，日志出现 `[wake] emote=neutral`；② 窗口期唤醒后 `kCloudUp` 兑现进会话同样出现 `[wake] emote=neutral`；③ 离线分支不出现 neutral（为 `[wake] emote=crying`），三者互斥。验证：代码走查（旧记 `app::SetEmote(EmoteId::kNeutral)` 调用点 = 两个兑现点且同点取消回退定时器）+ QEMU 运行时日志（用户侧 5557）。
  > 现状校正（偏差③）：兑现点为 `ShowEmote("neutral")`（`xiaozhi_app.cc:365` 云端就绪、`:474` `kCloudUp` 兑现）。
- **AC-20**（REQ-20）：① 会话被 `StopChat` 正常关闭（C0）后再 `wake`：日志 `hello sent`/`CloudConnecting posted` → `session ready`/`CloudUp posted` → `[wake] emote=neutral` → `start listening`，状态保持 `kAiChatting`，**不出现** `kWakeFailed`/`-> kClock`；② 传输层不可达（断网）时 `wake`：日志 `发送 hello 失败` → `prompt=network_unavailable` + `[wake] emote=crying` → `kWakeFailed` → `-> kClock`；③ 服务端日志出现设备重协商的 hello 报文（且此后有 wake word 上报）。验证：代码走查 + QEMU 运行时（用户侧 5557）+ 服务端日志交叉验证。
  > 现状校正（偏差②）：② 中 `kWakeFailed → kClock` 一段无生产者，不判定；其余成立。
- **AC-21**（REQ-21，2026-09-28 修订、2026-10-15 修订）：① 离线分支 `wake`：`[wake] emote=crying` 后数字人 `EXPRESSION ENTER E%02u`（crying→WRONGED 06），且接管态下不再出现 `qemu.display: frame pushed`；② 云端就绪 `wake`：`[wake] emote=neutral` 后数字人呈现对应表情，`wake`→`kAiChatting` 全程接管（无交还日志），回 `kClock` 仍保持接管；③ 无显示设备时静默降级，无崩溃、无错误日志刷屏。验证：代码走查（旧记 `ShowEmote` 经 `app_->PresentExpression` 转发；`BeginDraw` 含 `HumanTakeover` 抑制）+ `idf.py build` 两板 + QEMU 运行时观测（V6，用户侧 5557；AI 自启一律 5590–5599 段）。
  > 现状校正（偏差⑤）：转发原语为 `PushServerEmotion`；`EXPRESSION ENTER` 与 `frame pushed` 两锚点在现码不可观测，运行判据改为 `[wake] emote=<name>` → `[emote] emote=<name> (转发数字人)` 序列，接管抑制以 `BeginDraw` 分支为静态判据。
- **AC-22**（REQ-22，2026-10-15 修订）：① `app_events.h/cc` 无 `kEmoteChanged`/`EmoteChange`（grep 零命中）；② `main/clock/` 无任何表情名字符串（crying/neutral/clock 零命中），`ClockApp` 不订阅 `kAppEventBase`；③ `main/emote/` 无 `EventBus::Subscribe`/`Post`；④ 互斥原子性走查：`BeginDraw` 与 `ShowEmote` 经同一 `std::mutex` 短临界判定，且 `BeginDraw` 在 `App::HumanTakeover()` 为真时返回 false；⑤ 两板构建通过（V1/V2）。验证：代码走查 + grep 静态判定 + `idf.py build`；运行时侧与 AC-21 共用 V6 观测。

> 新增（`20261020_wake` 补录，原号不动）：**AC-23** 唤醒词登记—透传链（空词落默认词）；**AC-24** 唤醒入口零直接装配（会话启动调用不在入口体内）；**AC-25** 绑定前置在方向判定处生效、wake 侧不播提示不直启（判据真源 `specs/specs/xiaozhi-service/` AC-32）；**AC-26** 离线停留与超时回退路径 + 失败出口死路径如实登记；**AC-27** 第三类板不提供 wake 设备 ⇒ 应用层零分支即降级。逐条命令见 `specs/specs/wake/plan/quickstart.md` §2~§5。
