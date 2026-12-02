# 设计主纲：moecat-app — Moe-Cat 移动端应用机制层（外壳 · 导航骨架 · 状态中心 · 服务端双通道通信）

## 20261115_ai-switch-recover 增量：竞态回放帧对帧监听器可见

- **结论**：`comm.ts` 竞态回放路径（`onDevicesMirrorChanged` 中暂存帧回放合入）在**合入 `device` 分区之后、同步补派发帧监听器恰 1 次**——帧对象与正常到达路径同构（事件名 `state` + 暂存 `d` 载荷，含 `deviceId`）；镜像切到无关设备（暂存帧不匹配）不派发。复位写入（AC-104）本身仍不派发（非帧）。**已按用户 2026-11-16「按推荐全部裁定」冻结（取舍经 `moecat-ai` DEC-4 闭环，本组件侧无独立待裁定项）**。
- **理由**：`20261112_device-switch-reset` 交付的回放只回填分区、不派发帧监听器——帧消费方（`moecat-ai` 在线沿收集器、home 域收集器等）对回放帧不可见，切到在线设备后竞态窗口内恢复路径失效（用户报「切换在线设备后 AI 页仍只读」）。回放本就是「该帧本应到达」的补偿，补派发使回放与正常路径对所有消费方同构，一次修正全部消费面；各消费方按既有幂等口径消费一次，零改动。
- **落点**：`src/moecat/comm/comm.ts`（回放分支补 `for (const listener of frameListeners) listener(回放帧)` 单点）；`integration-test.md` IP-18 / IT-18；帧形状、归属判定、复位触发点、暂存表零改动。
- **基线符合性**：零新增表、零 DDL、零 vp-config；机制层零业务语义不破坏（派发的是已通过登记校验的合法帧，非业务分支）；不改注册表与统一响应体契约。
- **本期不做（升级条件）**：暂存表多帧/淘汰策略（设备量级个位数，单帧暂存足够）；回放帧与在途正常帧的去重合并（现有单帧暂存 + 回放后清除语义下无重复合并面）。
- **变更记录**：`20261115_ai-switch-recover/D-CHA-04`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→设计｜batchId `20261115_ai-switch-b1`｜对端需求份：F-10 行为联动补句 / AC-107（F-CHA-02）；对端消费份：`moecat-ai/specify/design.md`（D-CHA-03）。

## 20261112_cross-tab-back 增量：跨主入口进入子页的两步定向压栈

- **结论**：`navigateTo` 跨主入口分支由「一步嵌套语法 `navigate(tab, { screen: id })`」改为**两步定向**：先 `navigate(tab)` 聚焦并初始化目标主入口栈（至其根屏），随后定向对子栈 `navigate(screen, params)` 压栈；时序口径（同 tick 连发 vs 分帧）以 IT 装配实测为准——同 tick 若读到旧聚焦态导致错误分支，则退避分帧。机制改动集中 `src/moecat/nav/index.ts` 的 `navigateTo` 单函数；`goBack` / AC-33 返回键 / `registry` 注册表零改动。
- **理由**：用户验收暴露「首页点设备进详情，点返回不生效」——bottom-tabs lazy 下目标主入口栈未被访问时子栈 state 未初始化，一步嵌套语法把目标屏设为该栈**栈根**（index=0、无历史）而非压栈，呈现正常但 `isFocusedInSubPage()`（要求 nested.index>0）判 false，返回恒无效（复现实测：连续 3 次 goBack 无效；先访问过目标 tab 则一切正常）。两步定向先初始化子栈再压栈，消除「栈根化」，AC-106 判据成立；`navigateToDeviceManagement` 等分发 helper 与全部页面零改动。
- **落点**：`src/moecat/nav/index.ts`（单函数）；`integration-test.md` IP-17 / IT-17；`registry.ts` / `ScreenShell` / `MoeCatApp` 零改动。
- **基线符合性**：零新增表、零 DDL、零 vp-config；不引入定时器 / 轮询（分帧退避仅为导航 dispatch 时序，非常驻机制）；不改注册表、帧形状与统一响应体契约。
- **本期不做（升级条件）**：跨主入口跳转的过渡呈现动画定制（当前 native-stack 默认过渡，短暂呈现目标入口根屏为可接受代价）；目标主入口栈的预初始化（懒加载保态优化）。
- **变更记录**：`20261112_cross-tab-back/D-CHA-13`｜状态 `done`（2026-11-13 ③ IMPLEMENT 阶段 B 落地并回填 IT-17）｜方向：用户验收缺陷报告→设计｜batchId `20261112_cross-tab-b1`｜对端需求份：F-2 跨主入口行为段 / AC-106（F-CHA-12）。

## 20261112_device-switch-reset 增量：归属复位触发点与竞态回放

- **结论**：在归属判定（D-CHA-11，不变）之上补两件事，全部落机制层 `comm` 模块（`device` 分区唯一写入者，AC-34 不破坏）：① **复位触发点**——`comm` 以模块级 `store.subscribe('devices', …)` 订阅台账镜像，`currentId` 变化即写入复位 patch（事实字段全集显式 `undefined`，经 `deviceSliceMerge` 删键 = 未知态）并同步 `lastOwnedDeviceId`；② **竞态回放**——归属判定丢弃的带 `deviceId` 的 `state` 帧按设备暂存最近一帧（模块级 `Map<deviceId, d>`），`currentId` 变化回调中若暂存帧 `deviceId` 等于新 `currentId`，按归属变更路径合入（先复位清空、再合入暂存帧载荷），随后清除该暂存项。非默认设备帧被丢弃后镜像切到无关设备不回放；忽略计数口径不变（丢弃即 +1，回放不补偿）。
- **理由**：用户验收暴露「切换设备后首页状态未切换」——D-CHA-11 的清空只挂在「下一帧到达」，无 id 变化独立触发点（moecat-home AC-44「快照到达前呈未知态」未兑现）；且服务端切换快照帧经 WS 推送早于客户端 `GET /device/list` → 镜像更新到达，归属判定按「帧到达时刻的 `currentId`」整帧丢弃，回填永不发生。复位触发点兑现 AC-44；暂存回放让被竞态丢弃的快照在镜像更新后即时回填（AC-41「快照到达后回填」语义真实成立），服务端零改动。
- **落点**：`src/moecat/comm/comm.ts`（订阅 + 暂存 + 回放，单文件）；`integration-test.md` IP-16 / IT-16；`data-model.md` 分区形状零变更；两份 `-api.md` 帧形状与端点契约零变更。
- **基线符合性**：零新增表、零 DDL、零 vp-config；不引入定时器 / 轮询（订阅驱动），不改帧形状与统一响应体契约；机制层仍不经 React hook 订阅（模块级 `store.subscribe`，与既有 `resolveCurrentDeviceId` 防御读取同层）。
- **本期不做（升级条件）**：按 `deviceId` 索引的多设备分区结构（波及全部消费方，须另立需求）；暂存帧过期淘汰（TTL）——当前每设备仅最近 1 帧、设备量级为个位数，泄漏面可忽略，设备数增长后再评估。
- **变更记录**：`20261112_device-switch-reset/D-CHA-12`｜状态 `done`（2026-11-13 ③ IMPLEMENT 阶段 B 落地并回填 IT-16）｜方向：用户验收缺陷报告→设计｜batchId `20261112_switch-reset-b1`｜对端需求份：F-10 行为与联动改写 / AC-104, AC-105（F-CHA-11）。

## 20261111_device-switch-online 增量：设备事实分区归属判定

- **结论**：`state` 帧经既有单点解码与事件登记校验后，在 `device` 分区唯一写入点增加归属判定：帧 `d.deviceId` 等于当前默认设备 id（真源 = `devices` 台账镜像 `currentId`）才逐字段合入；不等或缺字段整帧丢弃、忽略计数 +1、不派发给帧监听器。`imu` / `touch` 事件帧不按设备归属过滤。
- **理由**：服务端按用户推其全部绑定设备 `state` 帧（冻结契约），而 `device` 分区是单设备摘要；无归属判定时末帧覆盖，切换后旧设备离线帧恒胜，设备 / App 重连都会重放覆盖。把过滤放在唯一写入点可让首页 / 睡眠页 / 设备详情全部消费方零改动。
- **落点**：`xiaozhi-esp32-mobile-api.md` 模块契约附录、`xiaozhi-esp32-server-api.md` §3.4 快照顺序、`integration-test.md` IP-15 / IT-15；`data-model.md` 分区形状零变更。
- **基线符合性**：零新增表、零 DDL、零 vp-config；不引入定时器 / 轮询，不改帧形状与统一响应体契约。
- **本期不做（升级条件）**：按 `deviceId` 索引的多设备分区结构（波及全部消费方，须另立需求）；设备标识归一化。
- **变更记录**：`20261111_device-switch-online/D-CHA-11`｜状态 `done`｜方向：用户纠偏→设计｜batchId `20261111_switch-b1`｜对端需求份：F-10 / AC-55, AC-56（F-CHA-10）。

> 组件：`moecat-app`（聚合根）｜子工程：`xiaozhi-esp32-mobile` + `xiaozhi-esp32-server`（〔第 9 轮〕app 通道并入本聚合根：mobile 侧 ID 与 `xiaozhi-esp32-mobile-api.md` / `xiaozhi-esp32-mobile-ui.md` 前缀一致，server 侧设计份 `xiaozhi-esp32-server-api.md` **已定稿冻结**，随需求条目 `20261104_moecat-server-channel` 落盘）。
> 本份是**方案之纲**（结论 + 理由 + 主干），详展见同目录 `data-model.md`、`xiaozhi-esp32-mobile-api.md`、`xiaozhi-esp32-mobile-ui.md`、`integration-test.md`、`quickstart.md`。
> **二分原则（第 10 轮改写）**：**机制层条目（F-1~F-8）只定义机制、不定义内容**——不预置图片资源、不预置请求/事件、不定义令牌取值、不内置业务分区、不注册任何守卫、**不预置任何语种与译文**；机制清单 = 导航拓扑 / 主题令牌机制 / 资源存取结构 / 实时通信机制（上行统一请求封装 + 下行 WebSocket 推送）/ 统一状态中心 / 启动守卫链 / 根入口替换 / **多语言机制（文案键 ↔ 文案取值表 + 语言状态单一真源）**。**归属需求条目（F-9 起）是同一聚合根下的内容登记处**：`20261103_moecat-auth` 已在本组件内登记登录界面、`session` 分区、登录守卫及其文案/图标，**登记不改机制代码、不改 AC-27/AC-29 判据**（见 §1.2 结论 13）。
> **对话对象唯一为服务端**：移动端不与设备端 `xiaozhi-esp32-embedded2` 直接交互（INV-10）——上行走 **HTTP 请求**（各请求**按其实际参数**构造、全部经**统一请求封装**发出，**统一响应体**含**状态、错误码、错误描述**）、下行走 **WebSocket 推送**（**WS 通道统一一套 JSON**）；「统一 JSON」只属 WebSocket，**不与上行 request 统一**（详展 §1.2 结论 10 / `data-model.md` §3）。
> 基线符合性：**通过**（核对明细见 §4；本工程 `AGENTS.md` 无「跨工程基线」小节，按 constitution I-5 只核工程特有条款，不阻塞）。
> 契约状态：**已冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」——shell 分节 CHK-1/2/4/5/7/10/17 与 DEC-1~DEC-8、i18n 分节 CHK-13~CHK-16 与 DEC-10~DEC-12、auth 分节 CHK-20~CHK-25 与 DEC-13~DEC-18 全部按推荐口径闭环回写并删除分节；此前已闭环：CHK-3/6/8/9、CHK-12 作废、CHK-11①②③、CHK-18、CHK-19、DEC-9、server 份定稿冻结〔第 11 轮〕）。接口契约冻结于 `xiaozhi-esp32-mobile-api.md` 与 `xiaozhi-esp32-server-api.md`，数据契约冻结于 `data-model.md`，集成测试设计冻结于 `integration-test.md`（集成点矩阵缺口 0）。
> 〔2026-11-10 增量〕`20261110_moecat-header` 结论 15 与 ui 份 §1.3.1 / §8 MC-1·MC-2 / IP-13·IP-14 **已随 CHK/DEC 全部裁定回写并冻结**（定稿口径：21 屏套外壳 / 5 屏不套外壳，按用户 CHK-26/27 答复）；SPEC 设计出口卡点通过，等待 ③ IMPLEMENT 触发。

## SPEC 增量日志

- 2026-11-03 [需求→设计] F-1~F-6 / AC-1~AC-26 首轮落盘；原因：新建组件首轮进 specify；对端同步：本份 §1~§5、`data-model.md` §2~§5、`xiaozhi-esp32-mobile-api.md` §2~§5、`xiaozhi-esp32-mobile-ui.md` §1~§4、`integration-test.md` IP-1~IP-6、`quickstart.md` §1~§3。
- 2026-11-03 [设计→需求] AC-4 导航呈现范围收敛为「4 主页面 + 首页离线态」；原因：取证 22 屏中只有 5 屏含底部导航、其余 17 屏靠页内返回控件；对端同步：`spec.md` F-1 界面行为、AC-4，本份 §1.2 结论 2、`xiaozhi-esp32-mobile-ui.md` §1 主/子二分。
- 2026-11-03 [设计→需求] AC-24~AC-26 入口替换与回归边界；原因：反向对账存量代码发现入口替换触点（登录态路由与页签结构）未在 AC 声明＝需求侧缺口；对端同步：`spec.md` F-6 / AC-24~AC-26、INV-7，本份 §1.2 结论 5。
- 2026-11-03 [设计→需求] 「已登记命令」口径（AC-19 判定范围）；原因：命令登记表含 25 个可下行命令，但本条模拟应答表只覆盖骨架级（CHK-6），若不区分「有应答 / 仅下行」，AC-19 的「任一已登记命令」将无法成立；对端同步：`spec.md` 术语基线新增「已登记命令 / 仅下行命令」，`xiaozhi-esp32-mobile-api.md` §4 命令表新增「应答」列。
- 2026-11-03 [设计→需求] 主题取值单源落点（AC-10/AC-11）；原因：DEC-4 推荐「就地改现有主题模块取值」，若另建常量文件则形成双色板；对端同步：`xiaozhi-esp32-mobile-ui.md` §2 令牌表声明单点定义文件，`data-model.md` §4 给出旧键 → Moe-Cat 键映射。
- 2026-11-03 [设计→需求] AC-22 忽略计数口径（逐帧计数）；原因：`integration-test.md` IP-2 断言⑥ 要求「非 JSON 1 帧 + 未登记事件 1 帧 → `ignoredFrames === 2`」，而需求份验证手段原写「忽略计数为 1」，两者对计数粒度的理解不一致；以设计侧「每帧计 1 次」为准。对端同步：`spec.md` AC-22 验证手段改为「每条被丢弃的帧计 1 次 / 断言为 2」；本份无改动（§1.3 数据流「丢弃 + 忽略计数」原口径不变）。
- 2026-11-03 [需求→设计] 启动顺序改为「先登录门槛、后主界面」（用户纠偏，已被本条下一轮部分推翻）；原因：用户指出「启动不应该是先进入登录界面么，登录界面支持登录和注册这些」，推翻 CHK-3 原推荐（直进主界面 + 预留挂载点）；取证原型 `Login.dc.html` 为手机号 + 验证码、以「未注册的手机号将自动注册」承担注册语义（无独立注册页）。对端同步：本份 §1.1 / §1.2 结论 9 / §1.4 控制流与 launchGate（首页栈 12→11，`Login` 改 `tab=null` 不入栈）/ §3 目录树（新增 `session/`）/ §5 复杂度表；`spec.md` F-6 / AC-24 / AC-27~AC-29 / INV-9 / P-1；`data-model.md` §2.6 / §5；`xiaozhi-esp32-mobile-api.md` API-7；`xiaozhi-esp32-mobile-ui.md` §1.1/§1.3/§4/§4.1/§5/§6；`integration-test.md` IP-6；`quickstart.md` §4。
- 2026-11-03 [用户纠偏→设计] 机制与内容分层（第 3 轮）：`登录界面+本地会话` 拆出为 `20261103_moecat-auth`；删除模拟设备自动应答；实时通信改为三档适配器（`ws`/`poll`/`sim`）选型；图片 21 图清单与令牌具体取值退出本组件；新增统一状态中心机制。本份改动：§1.1 一句话方案、§1.2 结论 3/4/6/7/9 + 新增结论 10、§1.3 数据流、§1.4 控制流、§1.5 落点、§2 存储口径、§3 目录树（删 `session/`、新增 `store/`+`launch/`+`comm/adapters/`）、§4 基线条款、§5 复杂度表。对端同步：`spec.md` F-3~F-7 / AC-10・AC-11・AC-14・AC-19・AC-23・AC-24・AC-27~AC-32 / INV-2・INV-3・INV-8・INV-9 / P-1・P-4・P-6・P-7；`data-model.md` §1~§6 重写；`xiaozhi-esp32-mobile-api.md` C-0 与 API-1~API-9 重写；`xiaozhi-esp32-mobile-ui.md` §1~§6；`integration-test.md` IP-1~IP-7；`quickstart.md` §2~§4；`checklists.md` CHK-9/CHK-10/DEC-8。
- 2026-11-04 [用户纠偏→设计] **页面交互形态去指令化（第 5 轮）**：用户指向前一轮仍把「页面向通信层发 `cmd` 指令帧」留在页面对外契约里（原话「不要页面交互控件用cmd指令，页面交付就是正常点击事件触发的，原型那个是为了演示才那样的，不要抄它的，要改成跟普通页面那样的交互」）。该形态源自原型 `transport({cmd:…})` 的**演示装置**，不属产品能力。本轮定口径：**三层分界**——页面（常规事件处理器 `onPress`/`onChange`/`onSubmit`）→ **动作层**（语义化函数，由归属需求在自己的动作模块实现，本组件零预置）→ 机制层（`comm.request(name, d)` + 下行推送 + 统一帧）；页面代码内命令字符串/帧结构/通道类型三类字面量命中数为 **0**（新增 INV-11 / AC-36 / SC-5）。协议字段名同步由 `cmd` 改为 `req`、`registerCommand` → `registerRequest`、`send()` → `request()`、`droppedCommands` → `droppedRequests`（改造范围待 **DEC-9** 裁定）。本份改动：header 三行、§1.1 一句话方案、§1.2 **结论 3 重写** + **新增结论 11**、§1.3 数据流起手重画、§1.4 控制流补充分界说明、§3 目录树新增 `actions/` 并把 `comm/registry.ts` 口径改名、§4 复检项新增「页面零命令字面量扫描」、§5 复杂度表实时通信行。对端同步：`spec.md` F-5 全段 / INV-2・新增 **INV-11** / AC-17~AC-23・AC-30~AC-32・AC-34・AC-35 / 新增 **AC-36** / P-4・P-6・P-7 / SC-3・新增 **SC-5** / 术语基线；`data-model.md` §3.1~§3.6 改名 + 新增 **§3.7 动作层**；`xiaozhi-esp32-mobile-api.md` C-0 / API-1 / API-3 / API-8 / 新增 **API-10** / C-2 / C-3 / §4；`xiaozhi-esp32-mobile-ui.md` §4/§6；`integration-test.md` IP-2/IP-8；`quickstart.md` S-4/S-6 + 新增 **S-7**；`checklists.md` 新增 **CHK-12**・**DEC-9**。
- 2026-11-04 [用户澄清→设计] **服务端配合义务补登记（第 8 轮）**：用户指出「缺 server 端设计——WebSocket 推送、统一 request 响应报文都要改 server 端」。取证：服务端 app 侧现有端点（`/xiaozhi/user/login`、`/xiaozhi/user/register`，`core/user/user_handler.py`）响应格式为 `{"success": bool, "message": str}`，**不满足**统一响应体 `{ok, code?, message?, data?}`（AC-41）——第 7 轮只定义了客户端侧形状、未登记服务端改造义务，§1.5 上行依赖行「已存在、可直接作为基础」表述不完整，本轮修正；WS 侧缺口（app 侧推送尚不存在）维持原登记。服务端能力建设全部归单列需求 `20261104_moecat-server-channel`（未进 SPEC，pendingSteps 已列），本组件不在 specify 内改服务端（§1.5 同组不混写）。本份改动：§1.5 上行依赖行改写。对端同步：`spec.md` AC-41 验证手段括注 + F-5 变更记录 + 增量日志；`data-model.md` §3.5 依赖缺口 + §3.7 错误码行；`checklists.md` 新增 **CHK-19**（统一响应体服务端配合口径：服务端改造 vs 客户端映射）。
- 2026-11-04 [需求→设计] **多语言机制（F-8，第 6 轮新增需求）**：用户新增「增加国际化，多语言能力」。取证：`xiaozhi-esp32-mobile` 现状**零 i18n 依赖、零 i18n 代码**（`package.json` 仅 8 项依赖、`src` 内 i18n/locale/intl/language 命中 0）；**屏级语言入口与 4 语种清单已存在**（`Lang` 屏归 `20261102_moecat-me`，其 REQ-5 已定中文/English/日本語/한국어），但 `xiaozhi-esp32-mobile-ui.md` §6 该行状态为「**未接通**」——需要的是「接通机制」而非「再建一个语言页」；设备端 `multilingual` 组件属 embedded2 + 服务端 OTA 下发 language（AC-1~10 全未落地、status draft），**与本条不是一回事、不可复用**。本轮定口径：**与 F-3 主题令牌同构**（键集与取值表分离、唯一取值来源、缺项不回落旧值）；「当前语言」以**状态中心的一个分区为唯一真源**（杜绝第二份语言状态，INV-12）；**零预置语种与译文**；回落链 = 当前语言 → 默认语言 → 键名兜底（逐级留可观察记录）。本份改动：header 三行、§1.1 一句话方案、§1.2 **新增结论 12**、§1.3 数据流新增语言支线、§2 技术上下文新增多语言行、§3 目录树新增 `i18n/`、§4 复检项新增⑦文案字面量扫描、§5 复杂度表新增多语言行；并修正 §1.6 对 `data-model.md` 的章节引用（§9 → §10，因 §8 多语言段插入致后序顺延）。对端同步：`spec.md` F-8 全段 / **INV-12** / **AC-37~AC-40** / **SC-6** / **P-8** / 术语基线 4 项；`data-model.md` 新增 **§8 多语言文案字典结构**（原 §8~§10 顺延为 §9~§11）；`xiaozhi-esp32-mobile-api.md` C-0 两行 + **API-11** + C-2/C-3/§4.1/§4.2/§5；`xiaozhi-esp32-mobile-ui.md` 新增 **§1.5 文案取用** + §6 第 5 行接通口径 + §2~§8 引用修正；`integration-test.md` 新增 **IP-9 / IT-9**；`quickstart.md` 新增 **S-8** 与 **P-7**；`checklists.md` 新增 **CHK-13~CHK-16** 与 **DEC-10~DEC-12**；新台账 `20261104_moecat-i18n`。
- 2026-11-04 [用户纠偏→设计] **通信形态纠偏（第 7 轮）**：用户原话「我只说 WebSocket 统一一套 json，没说要跟普通 request 统一，request 按实际请求参数来，只是会统一封装 request，所有请求都通过它。不要搞三层：页面 → 动作层 → 机制层，事件直接调用 request。但要统一响应体，响应体要包含状态、错误码、错误描述」。定口径：① **三层分界与动作层作废**——页面事件处理器**直接调用统一请求封装**（结论 3/11 重写、`actions/` 目录删除、CHK-12 被吸收作废、SC-5 改「页面作者需知通信概念 = 1（统一请求封装）」）；② **上行 = HTTP 请求按实际参数 + 统一请求封装**（唯一网络出口），**不与 WS 统一帧**（结论 10 重写、AC-17/AC-35 改写、新增 **AC-41 统一响应体**）；③ **统一响应体 = 状态 + 错误码 + 错误描述**（业务数据随请求携带）；④ WS 推送仍统一一套 JSON（仅下行）。本份改动：header 三行、§1.1、§1.2 结论 3/10/11 重写、§1.3 上行数据流重画与要点、§1.4、§3 目录树（删 `actions/`、`comm/` 口径改）、§4 表与复检项④⑤⑥、§5 复杂度行。对端同步：`spec.md` F-5 全段 / INV-2・INV-11 改写 / AC-17・AC-18・AC-22・AC-30・AC-35・AC-36 改写 / **新增 AC-41** / P-4・P-6・P-7 / SC-5 / 术语基线与实体表；`data-model.md` §3 重写（删 §3.7 动作层、新增统一响应体结构）；`xiaozhi-esp32-mobile-api.md` API-1/API-8/API-9/API-10/C-0/C-2/C-3/§4；`xiaozhi-esp32-mobile-ui.md` §1.4/§4/§6；`integration-test.md` IP-2/IP-5/IP-8；`quickstart.md` S-7/P-6；`checklists.md` 新增 CHK-17/CHK-18、DEC-9 范围缩小注记。
- 2026-11-04 [用户拍板→设计] **server-channel 归并（第 9 轮）**：用户原话「20261104_moecat-server-channel 应该合并到 moecat-app 上来，他们本身是一起的，除非把 moecat-app 中 websocket 单独拎出来」。拍板：取「合并」——服务端 app 通道需求**并入本聚合根**，不再单列组件（原 CHK-11①「另立需求」改判）；理由：双端通道契约本为一体（帧 schema 与统一响应体两端共享），单列会造成跨组件引用分裂（§1.5 同组聚合行）。server 侧设计落本组件新增 `xiaozhi-esp32-server-api.md` 子工程份；server 侧改动不触碰服务端既有组件（websocket2/xiaozhi-service/transport 等）的 spec，也不在 server 份里定义设备通道语义。本份改动：header 子工程行、§1.1、§1.5 上行依赖行 / 缺口处置行 / 同组聚合行 / 注入参数行、§2 通信行、§3 子工程表（加 server 行）、契约状态行。对端同步：`spec.md` INV-8 / F-5 变更记录 / AC-41 括注 / SC-3 / 增量日志；`data-model.md` §1 / §3.5 / §3.7 / §6；`xiaozhi-esp32-mobile-api.md` C-0 / API-1 / API-9 / C-3 / §5；`integration-test.md` IP-5；`quickstart.md` §2；`checklists.md` CHK-11 / CHK-19 注记；`changes.md` server-channel 行；`specs.md` 修订记录；`20261104_moecat-server-channel/requirement.md` 归并注记。
- 2026-11-04 [需求→设计] **登录界面与本地登录会话（第 10 轮，新需求 `20261103_moecat-auth`）**：把「登录界面拆出」后长期悬空的装配位补成**归属需求登记处**（不是新机制）。定口径：① `src/moecat/auth/` 登记 `session` 分区 + 一条登录守卫 + `LoginScreen`，经既有 `registerSlice` / `registerLaunchGuard` / `MOECAT_SCREENS` 三处注册点接入，**机制代码与 AC-27/AC-29 判据零变更**；② 登录校验为本地纯逻辑（零真实后端、零上行请求、零旧持久化键复用），会话分区为登录态唯一真源（INV-13）；③ 登录与注册一体、无独立注册页，第三方入口占位；④ 冷启动恒未登录（本期不持久化）；⑤ 原型要素为 shell 报告第 2 轮**二手取证**（原 `Login.dc.html` 未随工作区交付）；⑥ 「组件只定义机制」总原则按「机制层条目 / 归属需求条目」二分改写——内容登记处就在同一聚合根内。本份改动：header 契约状态 / 核心原则、§1.2 新增结论 13、§1.3 登录支线、§1.4 控制流、§1.6 章节引用修正、§2 技术上下文、§3 目录树新增 `auth/`、§4 门禁与复检项⑧、§5 复杂度表。对端同步：`spec.md` F-9 / AC-42~49 / INV-13 / SC-7 / P-9 / 术语基线 5 项 / 变更记录、`data-model.md` 新增 §9（原 §9~§11 顺延为 §10~§12）、`xiaozhi-esp32-mobile-api.md` C-0 + API-7 补充 + 新增 API-12 + C-2/C-3/§4/§5、`xiaozhi-esp32-mobile-ui.md` §4.1 改写 / §1.4 / §4 / §5 / §6 行 9 / §7、`integration-test.md` 新增 IP-10/IT-10、`quickstart.md` 新增 S-9/P-9、`checklists.md` 新增本需求分节 CHK-20~CHK-25 与 DEC-13~DEC-18、台账报告第 1 轮。
- 2026-11-04 [设计→落盘] **server 份初稿落盘（第 9 轮延续）**：用户指令「起草 server 份 xiaozhi-esp32-server-api.md 初稿」——本组件 specify/ 下第九份 `xiaozhi-esp32-server-api.md` 初稿新建（未冻结）：§0 服务端现状取证（aiohttp + `_json()` 单点 / JWT 已存在〔`core/user/login.py` `_issue_token`〕/ 设备通道 `websockets.serve` 独立端口 / `{success,message}` 现状格式）；§1 契约边界（与 mobile 份 C-0 同构）；§2 上行端点契约（统一响应体**服务端统一改造**〔CHK-19①，`core/user/user_handler.py` `_json()` 为单点改造处，含消费者盘点与过渡策略待拍〕+ login/register 改造清单 + 新端点登记约定〔路径前缀 `/xiaozhi/`、码表出自 §4.2、handler 落点纪律〕）；§3 下行 app WS 推送通道（承载**候选 A**＝aiohttp 同端口 `server.http_port=8003` `web.WebSocketResponse`、被否候选 B＝扩 `websocket_server.py` 分叉〔污染设备连接索引〕；鉴权推荐**首帧认证** `{"t":"auth","d":{"token":"<JWT>"}}` + JWT 复用、被否 query 传 token〔落 URL 泄露面〕〔待 CHK-11②〕；帧产出义务表〔形状单源 data-model §3.1，本份只写服务端产出义务〕；设备绑定推荐 `d` 内带设备标识、按用户推全部绑定设备〔待 CHK-11③〕；心跳/未认证期/断连快照/背压待定项）；§4 统一响应体错误码表初稿（OK / INVALID_PARAM / UNAUTHORIZED / CONFLICT / SERVER_ERROR，**码表单源在本份 §4**、扩展回本表加行）；§5 不破坏面（设备通道与各设备 handler 零改动等 5 行）；§6 待确认项汇总（5 项，指向 CHK-19 / CHK-11②③ / CHK-18 / server 定稿轮）。对端同步：`changes.md` server-channel 行状态改「server 份初稿已落盘」；`specs.md` moecat-app 修订记录追加本条；`.loop-state.json` pendingSteps server-channel 步更新。契约未冻结——CHK-11②③ / CHK-18 / CHK-19 及 server 定稿轮待定项答复后回写定稿。
- 2026-11-04 [用户拍板→设计] **server 份定稿冻结（第 11 轮）**：用户指令「按推荐口径全部定稿」——`xiaozhi-esp32-server-api.md` 全份 ⟪待⟫ 清账并**冻结契约**，§6 改为裁决记录表（6 行含 DEC-9）：① WS 路径定 **`GET /xiaozhi/app/ws`**（与 app 侧 HTTP 同 `/xiaozhi/` 前缀树，初稿示例 `v1` 段弃用）；② 鉴权定**首帧认证** `{"t":"auth","d":{"token":"<JWT>"}}` + JWT 复用（`auth.jwt_secret`），认证成功**不回任何帧**（保持客户端解码面纯 `t:'evt'`）、失败/超时 **5s** 断开（CHK-11②）；③ 设备绑定定帧 `d.deviceId`（camelCase、取值=`t_devices.device_id`）、按用户推全部绑定设备，映射取数 `t_devices` 按 user_id 查询（CHK-11③）；④ WS **本期纯下行**，控制帧仅 `t:'auth'`/`t:'ping'`，服务端**不回显心跳**、**60s**（2 心跳周期）无帧判死（CHK-18；AC-32 未定死回显 ⇒ 零 mobile 变更）；⑤ `s` 每连接单调、重连从头计，背压=单连接发送队列+慢消费者断开（aiohttp drain），快照=重连按绑定设备事件重推（内容归归属需求）。CHK-19① 定稿：`_json()` 单点、消费者盘点（`/xiaozhi/user/login|register` 迁移后移动端无现存消费者）⇒ **直切**不留 `success` 兼容字段，改造辖域=register/login；DEC-9 按第 7 轮缩小后口径定稿：推送帧 `t:'evt'` + 响应体键名 `ok/code/message/data`。定稿前补三处取证：`register.py` 返回结构（三类冲突归 CONFLICT、校验失败归 INVALID_PARAM）、mobile 消费者盘点、绑定表 `t_devices`（`sql/schema.sql`）。对端同步：`checklists.md` CHK-11/CHK-19/CHK-18/DEC-9 四条答复回写勾选；`data-model.md` §3.1/§3.7 待定注记清账；`integration-test.md` 新增 **IP-11（`MoeCatRealServerIT`）** +「本期不做」行改写（集成点 10→11 缺口仍 0）；`spec.md` 增量日志第 11 轮条目；`changes.md` server-channel 行状态改「已定稿冻结」；`specs.md` 修订记录；`.loop-state.json`。
- 2026-11-04 [用户拍板→设计] **定稿冻结（第 12 轮，SPEC 设计出口卡点通过）**：用户拍板「按推荐口径全部定稿」——shell 分节 CHK-1/2/4/5/7/10/17 与 DEC-1~DEC-8、i18n 分节 CHK-13~16 与 DEC-10~12、auth 分节 CHK-20~25 与 DEC-13~18 全部按推荐口径闭环、回写并删除分节。本份改动：header 契约状态=**已冻结**；§1.2 结论 1/2/6/7/8/9/10/11/12/13 待定列清账；§1.4 DEC-15/DEC-16 注记定稿；§2 多语言/登录会话/新增依赖/字体四行定稿；§3 `comm/registry.ts` 行（不设请求登记表）与 `i18n/locales` 行（DEC-12 组织方式）定稿；§4 复检项④定稿；§5 多语言/字体两行定稿。对端同步：`spec.md` 新增 AC-33 与增量日志第 12 轮、`data-model.md` §2.1/§2.2/§3/§3.6/§8.2/§9 定稿注、`xiaozhi-esp32-mobile-api.md` 冻结与 DEC/CHK 注清账、`xiaozhi-esp32-mobile-ui.md` 冻结与 DEC 注清账、`integration-test.md` IP-4 补字体断言⑥、`quickstart.md` IT-1~IT-11 与 P-2/P-3 定稿口径、`checklists.md` 三分节删除、`changes.md`/`specs.md`/`.loop-state.json`；`xiaozhi-esp32-mobile/AGENTS.md` 回写与 `src/moecat` 落地随 ③ IMPLEMENT（DEC-7 已定稿：随本需求同批回写）。

- 2026-11-05 [用户拍板→设计] **登录后凭据协议补充（第 13 轮，`F-CHA-02`，`pending-impl-sync`，`batchId=20261105-spec-01`）**：用户裁定「app 只定义，不实现，只取 token，然后每个 request 带上 token；登录、注册、鉴权在 `moecat-auth` spec 中实现」。本组件因此只补**协议定义**：`data-model.md` §9.1 `session` 分区增 `token` 字段（形状定义）+ 新增 §9.5 登录后凭据协议；`xiaozhi-esp32-mobile-api.md` C-0 增一行边界 + 新增 **API-13**（取 token 入口与 request 注入约定）；本份 §1.2 增结论 14；`spec.md` 头部增边界说明。**零需求语义变更**：不新增 AC、不改 F-1~F-9 判据、不改 `tasks.md`、不动已冻结的 API-1 / API-12 与 INV-8 / CHK 定稿、不写实现代码。对端同步：`specs/specs/moecat-auth/` 十份新建〔第 4 轮纠偏删除移动端 api 份后为九份〕、`changes.md`、`specs/specs/specs.md` 索引、`20261103_moecat-auth_report.md` 第 3 轮。待复评：本轮属冻结后协议补充，须随 `moecat-auth` SPEC 设计出口卡点一并评审（CHK-4）。

- 2026-11-07 [用户纠偏→设计] **底部导航底色改不透明（`D-CHA-02`，第 15 轮，`pending-impl-sync`，`batchId=20261106-spec-01`）**：用户指出「底部导航不要背景透明」并拍板方案 A。取证：`theme/values.ts` 的 `panel` 为 `rgba(46,32,104,0.78)`、`MoeCatTabBar` 取 `tokens.panel`，且 `panel` 另有 10+ 处消费方（睡眠 / 设备详情 / 表情屏）；若就地去掉 alpha 会连带改未点名界面。定口径：**新增 `nav` 域组专用令牌（`nav.bg`，不透明实色）**，仅导航容器取用；共享 `panel` 保持半透明、其它消费方零改动；沿用 `login` / `home` / `ai` 域组先例，不改语义色 10 键键集、不改 AC-10 计数、不动已冻结的接口与数据契约（本轮只在 `data-model.md` §5.1 补域组登记说明）。被否：① 全局改 `panel` 取值（连带扩围，且与 `cardGradient` 等半透明渐变形成实色 / 半透明混搭）；② 导航改取 `tokens.card`（明显变暗且属语义挪用）。本份改动：仅增量日志新增本条。对端同步：`spec.md` F-1 表格 / AC-5 / `F-CHA-03`、`xiaozhi-esp32-mobile-ui.md` §1.2 / §2 / `UI-CHA-02`、`data-model.md` §5.1 / `DM-CHA-02`、`tasks.md` T33、`loop-state.json`；实现随 ③ IMPLEMENT 落 `theme/{schema,values}.ts` 与 `MoeCatTabBar.tsx`，并回改 IP-4 的 `MoeCatThemeIT` 底色断言。（受影响 AC-5）

- 2026-11-10 [需求→设计] **框架层统一头部外壳（`D-CHA-03`，第 1 轮，`pending-impl-sync`，`batchId=20261110-spec-01`）**：用户提出「所有界面统一头部标题及返回按钮、框架层、所有界面嵌入框架、统一返回」，确认方案 A 与主落点本聚合根。原因：现契约把真实子页返回样式判给各屏需求（`xiaozhi-esp32-mobile-ui.md` §1.3 原条款），7 处屏内自绘「返回 + 标题」、4 屏只有标题无返回，而返回行为已有单点封装 `goBack()`；注册表 26 行 `title` 是中文硬编码、与 AC-37 文案纪律冲突。本份改动：header 契约状态追加「本轮增量未冻结」说明、§1.2 新增结论 15；**不新增 F**（F-2 就地改写）、不动已冻结的 F-1 / F-3~F-9 与 AC-1~AC-49 判据。对端同步：`spec.md` `F-CHA-04`（F-2 改写 + AC-50~AC-54）、`data-model.md` §7 与 `DM-CHA-03`、`xiaozhi-esp32-mobile-ui.md` §1.3/§1.3.1/§7 + §8 模块契约附录 MC-1/MC-2 与 `UI-CHA-03`（按 I-6 / specify §C，前端模块契约并入 ui 份；**撤消本轮原拟 `API-CHA-01`**，违规存量 `xiaozhi-esp32-mobile-api.md` 本轮零改动、清理另立需求）、`integration-test.md` IP-13/IP-14 与 `TC-CHA-02`、`quickstart.md` S-10、`checklists.md` 本需求分节、`changes.md` / `requirement.md` / `loop-state.json`。基线符合性复检：已读 `xiaozhi-esp32-mobile/AGENTS.md`（无「跨工程基线」小节，按 I-5 只核工程特有条款），`docs/` 为空目录无细规范；本轮不新增第三方依赖、不涉实体/视图/字典/菜单，故不触发 vp-config（工作区规则亦禁用 VP 实体配置）。（受影响 AC-6, AC-7, AC-33, AC-50, AC-51, AC-52, AC-53, AC-54）

- 2026-11-10 [用户拍板→设计] **定稿冻结（第 2 轮，SPEC 设计出口卡点通过）**（`D-CHA-04`，`pending-impl-sync`，`batchId=20261110-spec-01`）：用户「checklists回答完毕，未答/待答的都按推荐来」；实填答复 CHK-26 / CHK-27 均为「登录页、四个页签屏不套外壳。」，与第 1 轮推荐（25 入栈屏全嵌外壳、主入口仅隐藏头部）不同，属需求口径变更，按 I-4.2 回流设计。本份改动：契约状态由「尚未冻结」改为「已随 CHK/DEC 全部裁定回写并冻结」、§1.2 结论 15 首段与待定列按「21 屏套外壳 / 5 屏不套外壳」定稿；不新增 F、不动 AC-1~AC-49 判据。对端同步：`spec.md` `F-CHA-05`（F-2 + AC-50/52/53/54）、`data-model.md` §7（`none` = 不套外壳）、`xiaozhi-esp32-mobile-ui.md` §1.3.1 / §8 MC-1·MC-2、`integration-test.md` IP-13 断言 6→7 组、`quickstart.md` S-10（21/5 计数）、`checklists.md` 分节删空 + 索引、`requirement.md` §3/§4、`changes.md`、`loop-state.json`（frozen 批）；并按 CHK-30 / DEC-21 就地回写 `moecat-me` / `moecat-device` / `moecat-ai` / `moecat-home` / `sleep` / `moecat-auth` 的 ui 份（`moecat-protocol` 按推荐零改动）。基线符合性复检：无新增第三方依赖、无平台配置对象，结论同第 1 轮。（受影响 AC-50, AC-52, AC-53, AC-54）

- 2026-11-14 [用户裁定→设计] **旧入口物理删除收口（`D-CHA-14`，不立需求台账，用户直接拍板「移除老版界面、彻底抹除老入口存在」）**：§1.1 根入口句改「根入口即该骨架」、结论 5/6 改写（旧入口已物理删除 / 无兼容别名层）、§1.3 登录支线注、§1.4 占位骨架句、§2 存储行、§3 目录树删旧目录三行（`theme.ts` / `screens/` / `services/`）、§4 对账表两行改「已回写」、复检项⑧与 §5 登录会话行去旧键名。代码侧 `src/screens/`（11 屏）、`src/components/NekoAvatar.tsx`、`src/services/`、`src/theme.ts` 及 5 个旧单测文件删除；IT-6⑦ 改断言文件不存在。对端需求份：INV-7 / AC-25 擦除口径（spec.md 同日条目）。（受影响 AC-24, AC-25, AC-26）

## 1. 技术方案总览与设计思想

### 1.1 一句话方案

在 `xiaozhi-esp32-mobile` 现有 bare RN 工程内新建**单一域目录** `src/moecat/`，把它做成一个**机制层**：用 `@react-navigation` v7 承载「4 主入口 × 各自独立栈」的导航骨架；用**统一状态中心**（分区注册 + 读/写/订阅 + 持久化边界）作为全应用唯一状态容器；用**启动守卫链**（可注册、按序求值）决定主界面是否挂载；用**资源注册表**与**主题令牌键集/取值分离**把图片与视觉取值收敛为可登记、可替换的存取结构；用**非对称双通道**把页面与服务端解耦——上行 **HTTP 请求**（各请求**按其实际参数**构造，全部经**统一请求封装**发出——封装是全应用唯一网络出口，统一超时与错误处理，**统一响应体**含**状态、错误码、错误描述**）+ 下行 **WebSocket 推送通道**（服务端 → 应用，**WS 通道统一一套 JSON**、单点编解码），装配位可整体换成**本地回环**（`sim`，零网络）；页面是**普通页面**——交互由点击/输入/切换/提交这些常规事件触发，事件处理器**直接调用统一请求封装**（**无动作层中转**，第 7 轮拍板），页面对 WS 帧格式与通道实现零感知；应用根入口即该骨架（旧入口已物理删除、不存在并存界面）。**具体图片、令牌取值、请求/事件、动作函数、业务分区、守卫、登录界面与服务端端点/凭据一律不在本组件定义**，由归属需求在各自登记处登记（端点与凭据归本组件 server 份 `xiaozhi-esp32-server-api.md`，随 `20261104_moecat-server-channel` 需求条目定稿，〔第 9 轮〕）；并新增**多语言机制**——界面上的用户可见文案只经统一取用入口按「文案键」取得（键集与取值表分离、取值表按语种分文件），「当前语言」以状态中心的一个分区为**唯一真源**，切换只改这一处、缺键按「当前语言 → 默认语言 → 键名兜底」逐级回落（**本组件零预置语种、零预置译文**）。

### 1.2 关键结论与取舍

| # | 结论 | 理由 | 被否方案 / 代价 | 待定 |
|---|---|---|---|---|
| 1 | 导航用 `@react-navigation/native` + `bottom-tabs` + `native-stack`，每个主入口一条独立栈，底部导航自绘 | 22 屏需要「每入口独立栈 + 逐层返回 + 切入口后栈保持」（AC-3/AC-6~AC-8），导航栈是非业务差异点，按 constitution I-8.2 复用事实标准；自研要把返回键/栈保持/三端差异全部自己实现与被测 | 手写 TabBar + 自造栈：零依赖但重写基础设施，AC-7/AC-8/CHK-1 全压在自研代码上 | —（DEC-1 已定稿：候选 A） |
| 2 | 底部导航**只在 5 屏呈现**：首页 / AI / 睡眠 / 我的 / 首页离线态；其余 16 个子屏进入即隐藏；守卫界面不在导航容器内（`tab=null`） | 与原型取证一致（`aria-label="底部导航"` 仅出现于这 5 个 `*.dc.html`），避免下游需求改外壳判据 | 「所有页面共享导航」：与原型不符，且子页（配网、开发者模式）本应全屏 | —（CHK-4 已定稿：四主页 + 首页离线态） |
| 3 | 页面**不面向通道编程**：页面拿两个机制端口——`MoeCatStore`（读/写/订阅分区）与**统一请求封装**（上行 HTTP 请求唯一入口）；事件处理器**直接调用统一请求封装**（第 7 轮拍板，无动作层中转），页面不 import 任何通道实现、不解析 WS 帧、不直用 `fetch`/`WebSocket` | INV-2 / INV-3 / INV-11 / SC-3 / AC-36：换通道实现或装配时页面零改动，页面只认「统一封装 + 统一响应体」这层稳定契约；原型 `transport({cmd:…})` 属演示装置（INV-1） | **被否：动作层中转（三层分界）**（第 7 轮用户纠偏「不要搞三层，事件直接调用 request」——第 5 轮动作层作废）；页面各自 `fetch` / 各自持 socket：与 SC-3 冲突 | — |
| 4 | **统一状态中心**是唯一状态容器：`registerSlice({id,initial,merge?,persist?,owner})` + `read/write/subscribe/useStore`；**机制层零内置分区**（`session` 归 auth、`device` 由通信层装配时注册）；同 tick 多写合并一次通知；默认不持久化 | 用户 2026-11-03② 纠偏「moecat-app 只定义用户怎么存取」；AC-27/AC-28/AC-31 要求单源存取、分区隔离、零分区可启动；把状态从 Provider+快照单例收敛为一套入口，登录态与设备事实天然分离 | ① Redux/Zustand 等外部状态库：API 面（store 创建/中间件/持久化）超出「分区注册 + 归属登记 + 持久化边界」需求，且需为每个分区单独建 store；② 继续用 Provider + 快照单例：登录态与设备事实耦合、跨屏副本易漂移 | — |
| 5 | 根入口唯一：`App.tsx` 渲染 `<MoeCatApp />`；旧入口已物理删除（2026-11-14 用户裁定），不存在并存界面或调试入口 | 用户 2026-11-03 拍板「直接摘除、不做并存」、2026-11-14 拍板「彻底抹除老入口存在」；INV-7 旧入口擦除不回流，AC-25 可机械判定 | 双入口并存 / 留调试入口：已被拍板否定 | — |
| 6 | 主题**键集与取值分离**：`theme/schema.ts` 只声明键集（零字面量）、`theme/values.ts` 是**唯一取值表**、`theme/tokens.ts` 只再导出；无任何兼容别名层 | INV-4 视觉取值单源；AC-10 要求键集完整 + 机制文件无色值字面量，AC-11 要求改取值即整屏变；写死色值或双色板都会让 AC-11 失效 | ① 取值与键集同文件：机制文件含字面量，AC-10 不可判；② 另建常量并保留旧别名层：双色板长期漂移 | —（DEC-4 已定稿：候选 A，就地改值单一主题源） |
| 7 | 资源用**注册表机制**：`registerAsset({id, source, owner})` + `asset(id)` + 缺项占位；**本组件不预置任何图片**，图片由归属需求登记 | 用户 2026-11-03① 纠偏「先建立图片资源存取结构」；AC-14/AC-15/AC-16：路径字符串不散落、三端同源、缺项不白屏 | 预置 21 图清单：把内容写进机制层，后续增图要改机制代码，违反 F-4 | —（DEC-5 已定稿：A 优先、B 回落、C 兜底且仅限登记层） |
| 8 | 图形与渐变用 `react-native-svg` 一处承载 | 底部导航图标、选中下划线渐变需要矢量与渐变，RN 无内建渐变 | 纯色近似：AC-5 的渐变取值与原型不可对应 | —（DEC-2 已定稿：候选 A，react-native-svg） |
| 9 | **启动守卫链机制**：`registerLaunchGuard({id, order, evaluate, fallback, owner})` + `LaunchGate`；按 `order` 升序求值，全部通过才挂载 `NavigationContainer`；**零守卫直进主界面**；守卫求值抛错按未通过 | 用户 2026-11-03② 纠偏：登录界面另起 `20261103_moecat-auth`，本组件只留机制；AC-24（零守卫直进）/ AC-29（按序、不通过不挂载主界面）；把「登录门槛」硬编码改成可注册链，Consent / 登录两个守卫互不侵入 | ① 硬编码登录门槛（`MoeCatSessionProvider` + `LoginGate`）：登录态与界面耦合进外壳，违反本轮「只定义机制」；② 把 `Login` 注册进首页栈：未登录时导航壳已存在，AC-29 判据无法成立 | —（CHK-9 已闭环：登录迁出 `20261103_moecat-auth`） |
| 10 | **实时通信：非对称双通道，统一只在各自通道内**（第 7 轮重写）。上行 = **HTTP 请求**：各请求**按其实际参数**构造，全部经**统一请求封装**发出（唯一网络出口、统一超时默认 5 s 不重试、统一错误归一），**响应体统一**——包含**状态、错误码、错误描述**（业务数据随请求携带，AC-41）；下行 = **WebSocket 推送通道**（长连接 + 心跳 30 s + 指数退避 1 s→30s），**WS 通道统一一套 JSON 帧**（单点编解码）；`sim` 为开发/测试装配位（`createChannel('net' \| 'sim')`）；**「统一 JSON」只属 WebSocket，不与上行 request 统一**；**对话对象只有服务端** | 用户 2026-11-04 第 7 轮纠偏（原话见增量日志）；第 4 轮取证（移动端 HTTP-only、走 `/api` 代理到 `server.http_port=8003`）；AC-17（统一封装唯一出口）/ AC-19（可插拔）/ AC-23（网络只在封装与通道内）/ AC-32（心跳退避与超时落位）/ AC-34（零设备直连）/ AC-35（WS 帧 + 统一响应体各自单点）/ AC-41（统一响应体）/ INV-8（不绑定端点与凭据） | ① **被否：上行也走统一帧 `{t,n,s,d}`**（第 4 轮「三处共用一套帧」——第 7 轮明确否定：request 按实际参数）；② **被否：动作层中转**（第 7 轮）；③ **被否：`poll`**；④ **被否：与设备端直连**；⑤ socket.io/MQTT：RN 侧额外原生依赖 | —（DEC-8 已定稿：候选 A 两通道全实现；CHK-11 已定稿：首帧认证 + `d.deviceId`；CHK-17 已定稿：不设请求登记表；CHK-18 已定稿：本期纯下行） |
| 11 | **统一请求封装：页面与服务端之间的唯一上行入口**（第 7 轮重写，取代第 5 轮动作层）。一个**统一的 request 入口**：调用方传**该请求的实际参数**，封装统一处理超时、网络错误与**统一响应体**解包（状态/错误码/错误描述 → 调用方拿到结构化结果而非裸文本）；页面事件处理器**直接调用它**，不再经过动作函数中转；机制层不预置任何具体请求（端点与参数语义由归属需求使用） | 用户第 7 轮拍板「不要搞三层，事件直接调用 request」「request 按实际请求参数来，只是会统一封装 request，所有请求都通过它」「要统一响应体：状态、错误码、错误描述」；SC-5 改写：页面作者需知的通信概念从「0」改为「1（统一请求封装）」 | ① **被否：动作层（三层分界）**（第 7 轮，原 CHK-12 与 DEC-9 涉动作层部分随之作废/缩小）；② 被否：页面各自 fetch（绕开统一响应体与唯一网络出口，AC-23 失守） | —（CHK-17 已定稿：不设请求登记表） |
| 12 | **多语言：键集与取值表分离 + 语言状态单一真源**（第 6 轮新增）。`i18n/schema.ts` 只声明「文案键」键集（**零文案字面量**）、`i18n/locales/<lang>.ts` 按语种组织取值（**唯一文案出处**）；统一取用入口 `t()` / `useText()` 供界面按键取文案；「当前语言」只存**状态中心的一个分区**（机制层零内置分区，由 `20261102_moecat-me` 注册），`getLanguage()` 只读、`setLanguage()` 只写，**不存在第二份语言状态**；缺键按「当前语言 → 默认语言 → 键名兜底」逐级回落并留可观察记录；**本组件零预置语种、零预置译文** | 用户 2026-11-04「增加国际化，多语言能力」；取证：移动端现状**零 i18n 依赖、零 i18n 代码**，而**屏级语言入口与 4 语种清单已存在**（`Lang` 屏归 `20261102_moecat-me`，`ui.md` §6 该行标「**未接通**」）——需要的是「把机制接通」而非「再建一个语言页」；AC-37（键集/取值分离 + 统一入口 + 零预置）/ AC-38（运行时切换即生效）/ AC-39（回落链可观察）/ AC-40（语言状态单一真源）/ INV-12；与 F-3 主题令牌同构（键集与取值分离、单一取值来源、缺项不回落旧值） | ① **被否：复用设备端 `multilingual`**（属 embedded2 + 服务端 OTA 下发 language，AC-1~10 全未落地、status draft，与本条不是一回事）；② **被否：i18next 自带 detector/持久化**（会与状态中心形成第二份语言状态，违 INV-12）——若采用 i18next，仅取其取值/插值能力、**探测器禁用**；③ **被否：本条直接预置 4 语种译文**（把内容写进机制层，违反「只定义能力机制」总原则；语种清单与译文归各屏归属需求） | —（CHK-13~16 与 DEC-10~12 已定稿：只交机制 / 语言分区归 `20261102_moecat-me` 注册 / 默认语种 `zh` 固定可配 / 不复用设备端；`i18next` 探测器与后端禁用；点分键 + 按语种分文件 + 全量必填） |
| 13 | **登录界面与本地登录会话是「归属需求登记处」，不是新机制**（第 10 轮新增）。在 `src/moecat/auth/` 内登记 `session` 分区 + 一条登录守卫 + `LoginScreen`，全部经既有 `registerSlice` / `registerLaunchGuard` / `MOECAT_SCREENS` 三处注册点接入；登录校验为**本地纯逻辑**（零真实后端、零上行请求），会话分区是登录态唯一真源（INV-13）；守卫未通过时 `LaunchGate` 在导航容器外渲染 `Login`（`tab=null`），成功后由分区订阅触发重求值挂主界面 | 用户 2026-11-03 纠偏「登录页面另起一个 spec，moecat-app 只定义用户怎么存取」；本组件按聚合根组织 ⇒ 内容与机制同目录，但**机制代码零改动**（AC-27/AC-29 判据不变）；原型 `Login` 为手机号 + 验证码 + 协议勾选 + 第三方入口、无独立注册页（**二手取证**：shell 报告第 2 轮，原 HTML 未随工作区交付） | ① **被否：本条直打服务端登录接口**（服务端 app 侧响应体未改造、CHK-19 未闭环，且 requirement.md 明确「真实短信/账号接口另立需求」）；② **被否：token+user 双键持久化**（形成第二份登录态、违 INV-13，且本条无真实 token）；③ **被否：把登录界面注册进首页栈**（未登录时导航壳已挂载，AC-29 失守）；④ **被否：为登录新建动作层**（第 7 轮已废除，且本条无通信需求） | —（CHK-20~25 与 DEC-13~18 已定稿：完全本地模拟 / 不持久化 / 三入口占位就地提示 / `signOut()` 仅契约 / 任意 6 位码；`auth/` 域目录 / 会话内存态 / 订阅重求值 / 隐私同意在前 / 图标登记） |
| 14 | **登录后凭据协议（第 13 轮，只定义、不实现）**：本组件定义 `session` 分区的 `token` 字段（形状）、取 token 入口 `getAuthToken()`（API-13）与「统一请求封装给**每个** `request` 注入 `Authorization: Bearer <token>`」的约定；登录 / 注册 / 服务端鉴权的**实现**归独立组件 `moecat-auth`。二者是「协议定义方 ↔ 实现方」，不冲突、不重复定义。本轮**不新增 AC、不改 F-1~F-9 判据、不动 `tasks.md`、不写实现代码**；验收由 `moecat-auth` 的 AC-6 / AC-7 承接 | 用户 2026-11-05 拍板「app 只定义，不实现，只取 token，然后每个 request 带上 token；登录、注册、鉴权在 moecat-auth spec 中实现」；本组件为机制层，凭据注入点天然属统一请求封装（结论 11） | ① **被否：本组件实现登录/注册/鉴权**（越界，与 `moecat-auth` 双真源）；② **被否：`moecat-auth` 自定义凭据协议或包装请求**（形成第二套请求出口）；③ **被否：本轮新增 AC 或改已冻结判据**（超出用户批准的「只补协议定义」范围，且 IMPLEMENT 批次 1 已绿） | 待复评（本轮属冻结后协议补充，须随 `moecat-auth` SPEC 设计出口卡点一并评审，`moecat-auth/checklists.md` CHK-4） |
| 15 | **框架层统一头部外壳（定稿，`20261110_moecat-header`）**：在导航装配处用 `nav/ScreenShell.tsx` 统一包裹注册项声明 `header !== 'none'` 的 **21 屏**；登录页与四个页签根屏（**5 屏**，`header: 'none'`）按用户答复**完全不套外壳**；注册项成为是否套外壳、标题文案键与返回显隐的唯一声明点；页面只写内容区，返回按钮统一走既有 `goBack()`；`headerShown` 保持关闭、自绘 `MoeCatTabBar` 不变 | 用户「所有界面要求统一头部标题及返回按钮，框架层的，所有界面都在此框架内嵌入，这样能够统一返回」；取证：7 处屏内自绘「返回 + 标题」、4 屏只有标题无返回，注册表 `title` 是 26 行中文硬编码且只注明「占位骨架显示用」，返回行为却已有单点封装 `goBack()`；结构性包装使新屏不可能漏写头部，且与 AC-37 文案纪律、AC-33 硬件返回口径不冲突；**定稿轮用户答复「登录页、四个页签屏不套外壳」推翻「25 入栈屏全嵌外壳」原推荐，按 21/5 口径回流** | ① **被否：打开 react-navigation 原生 header**（Web 端 native-stack header 行为差异、容器外屏仍需另做）；② **被否：只抽共享 `Header` 由各屏自行引用**（仍靠自觉，不满足「所有界面嵌入框架」）；代价：包装层须透传 navigation props、套外壳屏自取安全区 insets 与外壳叠加需重校（不套外壳的 5 屏无此代价） | **已定稿（2026-11-10，CHK-26/27 按用户答复、CHK-28~CHK-30 与 DEC-19~DEC-21 按推荐；契约冻结）** |


### 1.3 数据流主干

```
【上行】（页面 → 统一请求封装 → 服务端。两层，无动作层，第 7 轮拍板）
页面 `onPress` / `onChange` / `onSubmit`（常规 RN 事件）
  → 统一请求封装 request(<该请求的实际参数>)       [全应用唯一网络出口；调用方 = 页面事件处理器，直接调用]
  → （可配）同请求防抖合并窗口（默认 120ms）        [窗口内连续调用共享同一次发出与同一应答，AC-18]
  → 统一处理：超时（默认 5s、不重试）/ 网络错误归一    [失败不抛崩页面：返回失败态响应体 + requestFailed+1]
  → HTTP 请求 → **服务端**（绝不指向设备，AC-34）      [按该请求的实际参数构造，**无统一帧**]
  → **统一响应体** {状态, 错误码, 错误描述, 业务数据}   [所有请求一致（AC-41）；单点解包]

【下行】（统一只属 WebSocket）
server → WebSocket 推送（长连接，心跳 30s + 退避 1s→30s）
  → channel.push.onFrame(text) → 唯一解码处 → 统一 JSON 推送帧    [WS 通道一套帧格式，AC-35]

【下行帧汇入（上行不经营帧）】

【下行】
server → WebSocket 推送（长连接，心跳 30s + 退避 1s→30s）
  → channel.push.onFrame(text) → 同一解码器 → {t:'evt', n, s, d}

【两路汇入同一后续（上行 ack / 下行 evt 分叉在此结束，AC-35）】
  → 事件登记校验                             [非法/未登记 → 整帧丢弃 + ignoredFrames+1]
  → store.write('<分区>', patch)             [分区合并规则；同 tick 多次写合并为一次通知]
  → 订阅方（页面）重渲染                        [页面只读分区值，不读帧、不读连接状态]

【语言支线】（与上行/下行**互不耦合**：文案取用不经通信层，语言状态不经帧，AC-37/AC-40）
渲染时 → useText()（订阅语言分区）→ 按「文案键」读当前语言取值
  → 命中即渲染                                 [当前语言 → 默认语言 → 键名兜底；缺键留可观察记录，AC-39]
切换 → setLanguage(lang) → store.write('<语言分区>', { lang })   [只写这一处；未登记语种 → 拒绝 + 回落默认语种]
  → 订阅方统一重渲染                             [所有引用同键元素同步变化，不需重启，AC-38]
```

- 推送帧结构、统一响应体、登记项、两条通道与装配组合、分区注册项：**单点真源** `data-model.md` §3 / §2，本份不复制字段表；统一请求封装契约见 `xiaozhi-esp32-mobile-api.md` API-1 / API-10。
- 机制层**不内置任何分区**：`session`（登录态）由 `20261103_moecat-auth` 注册，`device` 分区由通信层装配时注册；机制层零分区也能初始化（AC-28）。
- 页面不持定时器、不解析 WS 帧 JSON、不读连接状态、不直用 `fetch`/`WebSocket`——这些细节全在统一请求封装与通信层（AC-36 的静态扫描即针对此）；页面调封装时传**该请求的实际参数**，不书写统一帧（第 7 轮）。
- 状态是**跨页面共享单例**：切屏不重建、不重新请求，目标屏首帧直接读当前值（AC-21 / AC-27）。
- **语言支线与通信支线完全解耦**：文案取用与语言切换**不产生任何帧**、不走通信层、不依赖服务端就绪；语言状态与设备事实分属不同分区（AC-40）。键集、取值表、回落链：**单点真源** `data-model.md` §8；对外入口见 `xiaozhi-esp32-mobile-api.md` API-11。

```
【登录支线】（与通信支线**完全解耦**：本地校验不产生任何上行请求、不读帧，AC-49）
冷启动 → LaunchGate 按 order 求值 → 登录守卫 read('session').signedIn = false
  → 容器外渲染 LoginScreen（四入口/主页面/导航容器渲染 0，AC-47）
页面常规事件 → sendCode（本地模拟 + 60s 倒计时）/ signIn（empty→agreed→phone→code 校验）
  → 成功写 store.write('session', patch) 一次      [唯一写入口；未注册手机号同写 registered:true]
  → LaunchGate 订阅该分区 → 守卫重求值 → 全部通过 → 挂 NavigationContainer（首页选中，AC-47）
  → 失败仅就地提示；第三方入口只给「暂未开放」提示（AC-48）
```

- 登录支线**不新增机制接口**：分区经 `registerSlice`、守卫经 `registerLaunchGuard`、屏经 `MOECAT_SCREENS` 三处既有注册点接入；会话形状与登记项：**单点真源** `data-model.md` §9；对外入口见 `xiaozhi-esp32-mobile-api.md` API-12；视觉见 `xiaozhi-esp32-mobile-ui.md` §4.1。
- 登录态只有一份：会话分区；页面/守卫只读，不落盘、不复用任何旧持久化键（INV-13 / AC-46）。

### 1.4 控制流主干

```
App.tsx（唯一根入口）
└─ SafeAreaProvider
   └─ MoeCatStoreProvider                    // 统一状态中心：分区注册表 + 读/写/订阅（零内置分区）
      └─ LaunchGate                          // 启动守卫链：按 order 升序求值（零守卫 → 直进）
         ├─ 有守卫未通过 → 该守卫 fallback   // 容器外渲染：登录守卫→LoginScreen（auth 条登记）；隐私同意守卫→Consent（onboarding 条）
         │                                   //   session 分区写入后 LaunchGate 订阅重求值（API-7 补充，DEC-15 已定稿）
         └─ 全部通过
            └─ MoeCatCommProvider(channel)   // 单例通信 + 通道装配（缺省 createChannel('sim')）
               │                              //   channel 内含 request（上行）+ push（下行）；挂载时 push.start、卸载时 close
               └─ NavigationContainer
                  └─ MoeCatTabBar 容器（自绘导航，5 屏呈现）
                     ├─ Tab「首页」 Stack → Main / Offline / Expr / Trigger / Watch / Pair1..4 / Consent / PermPrompt（11）
                     ├─ Tab「AI」   Stack → AI（1）
                     ├─ Tab「睡眠」 Stack → Sleep（1）
                     └─ Tab「我的」 Stack → Me / DeviceInfo / DevMode / Remind / Lang / Privacy / Help / About（8）
```

- **统一请求封装与 React 树解耦**（§1.2 结论 11）：机制层同时导出 hook 入口与非 hook 入口 `getComm()`；页面事件处理器在组件内**直接调用统一封装**（无动作层中转，第 7 轮）；封装不依赖组件树状态，也可在渲染树外被调用与单测。
- 各栈成员与 `data-model.md` §7 的 `tab` 列**逐行一一对应**（栈内合计 21 = 5 主 + 16 子；另 1 屏 `Login` 的 `tab=null`，由 `LaunchGate` 在导航容器外渲染守卫界面，不入任何栈；合计仍 22）。本图仅视图化，不另占口径；改栈归属回 `data-model.md` §7 改并同步本图。
- **跨栈入口不多建设**：屏只有一个归属栈（单点真源 `data-model.md` §7 的 `tab` 列）。`Lang` 虽在原型可从 AI 屏进入，但归属栈是「我的」——从 AI 屏点「切换语言」时切到「我的」栈并在其中压入 `Lang`，不得在两条栈各注册一份（否则返回语义与栈深断言分裂）。同类跨栈入口一律按此口径处理。
- 屏幕清单与归属 Tab 的单点真源是 `src/moecat/nav/registry.ts`（注册点：**导航注册一处 + 页面自身文件**，满足 SC-1 的「注册点 ≤ 2」）。
- 未交付的屏在注册表登记为「无组件」，由 `PlaceholderScreen` 渲染占位骨架（屏名 + 归属需求 ID + 状态中心设备分区摘要），保证 AC-2/AC-6 的「不空白、不崩溃、不产生异常跳转」。
- 守卫链口径：**机制层不注册任何守卫**（AC-29 的机制验收由测试注册自己的守卫完成）；`20261103_moecat-auth` 在自身登记处注册**登录守卫**（`order: 20`，`evaluate` 只读 `session` 分区，`fallback` 为 `LoginScreen`），`moecat-onboarding` 交付后注册「隐私同意」守卫并排在登录之前（DEC-16 已定稿：隐私同意守卫 `order:10` 在前、登录守卫 `order:20` 在后；机制层不写死任何顺序，仅按 `order` 升序求值）。机制层零守卫时直进主界面（AC-24）的判据不变。

### 1.5 跨子工程协作

**代码落点只有 `xiaozhi-esp32-mobile` 一个子工程，但能力上一个依赖服务端**（本轮推翻原「零后端、不触碰 server」的表述——那是错的）：

| 项 | 口径 |
|---|---|
| 对话对象 | **只有 `xiaozhi-esp32-server`**。不与设备端 `xiaozhi-esp32-embedded2` 直接通信（不经蓝牙、不用设备本地地址、不直连设备通道，INV-10/AC-34）；设备侧事实一律由服务端转发 |
| 上行依赖 | 服务端现有 app 侧 HTTP 能力（`/xiaozhi/*`，`server.http_port=8003`，Bearer 鉴权）——**端点能力已存在**（如 `/xiaozhi/user/login`、`/xiaozhi/user/register`），但现有响应格式为 `{"success": bool, "message": str}`（`core/user/user_handler.py` 取证），**不满足统一响应体 `{ok, code?, message?, data?}`（AC-41）**；服务端侧的响应格式改造与新增端点归本组件 server 份 `xiaozhi-esp32-server-api.md`（〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根，**CHK-19**），客户端不在通道内私做格式映射 |
| 下行依赖 | 服务端的 **app 侧 WebSocket 推送通道**——**尚不存在**（取证：`core/http_server.py:54` 给的 `ws://{ip}:{port}/xiaozhi/v1/` 在 `core/websocket_server.py:86` 要求 `device-id` 头，属**设备通道**，不是 app 通道） |
| 缺口处置 | 不假装服务端已具备推送：mobile 侧先交**通道契约 + `sim` 装配位**（零网络可测）；真实通道与鉴权/设备绑定的**服务端侧设计在本组件内推进**（〔第 9 轮拍板〕`20261104_moecat-server-channel` 并入本聚合根、不再单列，以新增 `xiaozhi-esp32-server-api.md` 承载），本组件仅在 `createChannel('net', options)` 处接收参数（INV-8）；缺口记 CHK-11 |
| 同组聚合（〔第 9 轮〕改判原「同组不混写」） | 双端通道契约本为一体（帧 schema 与统一响应体两端共享），单列会造成跨组件引用分裂；服务端 app 通道设计落本组件 `xiaozhi-esp32-server-api.md`，server 侧改动不触碰服务端既有组件（`websocket2`/`xiaozhi-service`/`transport` 等）的 spec，也不在 server 份里定义设备通道语义 |

本组件**不写死任何真实地址与凭据**（INV-8）：注入参数形状见 `xiaozhi-esp32-mobile-api.md` API-9（`{ http: { baseUrl?, timeoutMs }, ws: { url?, heartbeatMs?, backoff? } }`），取值由本组件 server 份 `xiaozhi-esp32-server-api.md` 定稿后注入（〔第 9 轮〕并入本聚合根）。

### 1.6 低代码平台配置

**N/A**：本组件不含实体、字段、视图、字典、菜单，不涉及 `vp-config` 落库；设计前置判定为「无数据模型要素需查询」，故未触发 vp-config 查询与「复用/扩展/新增」判定（`data-model.md` §11 同步登记 N/A；§9 登录会话为运行期内存结构，同样不落库）。

## 2. 技术上下文

| 项 | 取值 | 来源 / 说明 |
|---|---|---|
| 语言 / 框架 | TypeScript 5.8.3、React 19.2.3、React Native 0.86.0 | `xiaozhi-esp32-mobile/package.json` 现状，不改 |
| 三端 | iOS / Android / Web（`react-native-web` 0.21.2 + `vite` 8.1.5 + `vite-plugin-react-native-web` 3.2.0） | 同上；Web 走 Vite，非 Metro |
| 测试 | Jest 29 + `@react-native/jest-preset` 0.86.0 + `react-test-renderer` 19.2.3 | `jest.config.js`：`setupFilesAfterEnv: jest.setup.ts`、`clearMocks: true`、覆盖率地板 statements 25 |
| 运行时 | Node ≥ 22.11 | `package.json` engines 现状 |
| 安全区 | `react-native-safe-area-context` 5.5.2（已在依赖内） | 底部导航定位需 insets，不新增依赖 |
| 通信 | 上行：`fetch`（RN 内建）发 JSON 请求；下行：RN 内建 `WebSocket` 长连接（心跳 + 退避重连）；开发/测试装配：纯内存 `sim` | **零新增依赖**；两通道契约见 `data-model.md` §3.2~§3.4。⚠ 服务端的 app 侧 WS 推送尚待建设（本组件 server 份 `xiaozhi-esp32-server-api.md`，随 `20261104_moecat-server-channel` 需求条目 / CHK-11） |
| 多语言 | 键集与取值表分离（`i18n/schema.ts` 零文案字面量 + `i18n/locales/<lang>.ts` 唯一文案出处）；「当前语言」存状态中心**一个分区**（机制层零内置分区，由 `20261102_moecat-me` 注册）；回落链 = 当前语言 → 默认语言 → 键名兜底 | 已定稿（DEC-10：`i18next`+`react-i18next`，**探测器/持久化后端显式禁用**、语言只经 `setLanguage()` 写入，否则与状态中心双源；`expo-localization` 被否——bare RN 非 Expo；DEC-11：固定默认语种 `zh`、机制层常量声明、装配可配置；DEC-12：点分小写英文键 + 按语种分文件 + `Record<MoeCatTextKey,string>` 全量必填）（AC-37~AC-40） |
| 登录会话（F-9，本地） | `src/moecat/auth/`：`session` 分区（`persist:'none'`）+ 登录守卫 + `LoginScreen`；本地校验与 60s 倒计时，**零网络、零新增依赖** | 不引入真实短信/账号 SDK、不引入状态管理库或存储库；已定稿（DEC-13：`src/moecat/auth/` 本地会话模块、不走统一封装零网络；DEC-14：`MoeCatSession` 内存态 + `persist:'none'`；DEC-15：`LaunchGate` 订阅分区写入即按 order 重求值；DEC-17：3 图标经资源注册表登记） |
| 新增依赖（DEC-1/DEC-2 已定稿） | `@react-navigation/native` 7.x、`@react-navigation/bottom-tabs` 7.x、`@react-navigation/native-stack` 7.x、`react-native-screens`、`react-native-gesture-handler`、`react-native-svg` 15.x | registry 可达性已核：native 7.5.1 / bottom-tabs 7.21.0 / svg 15.16.0；其余按 peer 要求在安装时锁定 |
| 字体 | 拉丁显示体 Fredoka（本地化） + 正文中文系统字体 | DEC-3 已定稿（候选 B）：仅本地化 Fredoka（字体文件随包资源目录分发 + 平台字体注册），中文用平台系统字体；原型用 Google Fonts 在线加载、工程内无字体文件——字体文件获取与注册随 ③ IMPLEMENT 落实 |
| 存储 | 本组件不落盘：状态中心 `persist` 默认 `'none'`，本条不提供持久化适配器 | INV-8；本地持久化只由归属需求的 `persist` 声明位（适配器）提供 |
| 性能目标 | 主入口切换与子页进入无可感知卡顿（≤1 帧空白）；占位骨架首帧即读到设备分区当前值 | AC-2（无空白内容区）、AC-21（首帧读当前值） |
| 约束 | 不修改 `android/` / `ios/` 原生工程，除非 DEC-3 明确要求字体注册 | `xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款 |
| 环境事实 | 当前工程无 `node_modules/`，需先 `npm install`；WSL 不能构建 iOS | U-4、`quickstart.md` §1、CHK-7 |

## 3. Project Structure

| 子工程 ID | 目录 | 设计份前缀 | 本需求角色 |
|---|---|---|---|
| `xiaozhi-esp32-mobile` | `xiaozhi-esp32-mobile/` | `xiaozhi-esp32-mobile-api.md` / `xiaozhi-esp32-mobile-ui.md` | mobile 侧（机制层主体） |
| `xiaozhi-esp32-server` | `xiaozhi-esp32-server/` | `xiaozhi-esp32-server-api.md`（**已定稿冻结**，随需求条目 `20261104_moecat-server-channel`，〔第 9 轮〕） | app 通道服务端侧（上行端点响应格式统一改造 + 下行 WS 推送建设） |

目标目录（新建标 `+`，改动标 `~`，不动标 `=`）：

```
xiaozhi-esp32-mobile/
├─ App.tsx                                  ~ 根入口即 <MoeCatApp />（Store → Gate → Comm → 导航）
├─ src/
│  └─ moecat/                               + 本组件域目录（DEC-6）
│     ├─ index.ts                           + 域出口（App 只 import 这一处）
│     ├─ nav/
│     │  ├─ registry.ts                     + 22 屏注册表（id/kind/tab/owner/component＝null→占位）
│     │  ├─ MoeCatApp.tsx                   + 根容器（Store → LaunchGate → Comm → NavigationContainer）
│     │  ├─ MoeCatTabBar.tsx                + 自绘底部导航（只取令牌键，不写取值）
│     │  └─ PlaceholderScreen.tsx           + 占位骨架（屏名 + owner + 设备分区摘要 + 返回）
│     ├─ store/
│     │  ├─ types.ts                        + StoreSliceDef 等类型
│     │  ├─ store.ts                        + 分区注册表 + 读/写/订阅 + 合并通知 + 持久化边界
│     │  ├─ MoeCatStoreProvider.tsx         + Provider + useStore / useStoreApi
│     │  └─ slices.ts                       + 分区登记入口（本条零内置分区，AC-28）
│     ├─ launch/
│     │  ├─ types.ts                        + LaunchGuard 类型
│     │  ├─ guards.ts                       + 守卫注册表（本条零内置守卫，AC-29）
│     │  └─ LaunchGate.tsx                  + 按 order 求值 + fallback 渲染
│     ├─ comm/
│     │  ├─ types.ts                        + WS 统一推送帧类型 / **统一响应体类型** / 登记项 / RequestChannel・PushChannel・CommChannel 契约类型
│     │  ├─ registry.ts                     + 推送事件登记表（本条为空集，AC-30）；**不设上行请求登记表**（CHK-17 已定稿——页面按实际参数直接调统一封装）
│     │  ├─ frame.ts                        + WS 推送帧唯一编解码处（JSON ↔ 推送帧，仅下行，AC-35）
│     │  ├─ comm.ts                         + **统一请求封装**（实际参数入参 → 统一响应体出参；防抖合并 / 超时 / 错误归一 / 计数含 requestFailed）+ 推送登记校验；对外暴露 `request`/`subscribe`/`getCounters`（API-1，调用方=页面事件处理器）
│     │  ├─ MoeCatCommProvider.tsx          + 单例装配 + 推送帧写入设备分区；导出 `useMoeCatComm`（页面/测试用）与 `getComm()`（非 hook 入口）
│     │  └─ channel/
│     │     ├─ request.ts                   + 上行 HTTP 请求实现（按该请求**实际参数**构造 → **服务端**；统一响应体解析；超时 5s 不重试，AC-34；**被统一封装调用**，页面不触碰）
│     │     ├─ push.ts                      + 下行 WebSocket 推送通道（心跳 30s + 退避 1s→30s，AC-32）
│     │     ├─ sim.ts                       + 本地回环装配位（零网络，开发/测试默认，AC-23）
│     │     └─ index.ts                     + createChannel(mode, options)（mode 只有 'net' \| 'sim'）
│     ├─ theme/
│     │  ├─ schema.ts                       + 键集声明（零字面量）
│     │  ├─ values.ts                       + 唯一取值表（AC-12 扫描豁免此文件）
│     │  └─ tokens.ts                       + 再导出 + 类型收窄
│     ├─ i18n/
│     │  ├─ schema.ts                       + 文案键集声明（MoeCatTextKey，**零文案字面量**，AC-37）
│     │  ├─ locales/<lang>.ts               = 按语种组织的文案取值表（**本条不建任何语种文件**；零预置语种/零预置译文，AC-40；DEC-12 已定稿：按语种分文件 + `Record<MoeCatTextKey,string>` 全量必填）
│     │  └─ index.ts                        + 统一取用入口（t / useText / getLanguage / setLanguage）+ 回落链（AC-38/AC-39/AC-40）
│     ├─ auth/                                + 归属需求登记处（20261103_moecat-auth）
│     │  ├─ types.ts                          + MoeCatSession / AuthResult（登录态唯一真源，INV-13）
│     │  ├─ index.ts                          + registerAuth / sendCode / signIn / signOut / useAuth（本地校验、零上行请求）
│     │  └─ LoginScreen.tsx                   + 登录界面（tab=null，守卫 fallback 直接渲染，§4.1 视觉规格）
│     ├─ assets/
│     │  ├─ types.ts                        + AssetEntry 类型
│     │  ├─ registry.ts                     + registerAsset / asset（缺项占位，AC-14）
│     │  └─ registry.entries.ts             + 资源登记入口（本条零内置登记）
│     └─ screens/
│        └─ PlaceholderMain.tsx             + 5 个主页面的占位实现（真实内容归下游需求）
└─ __tests__/
   ├─ *.test.tsx                            + 按 AC 派生（测试名带 AC 号）
   └─ it/*IT.test.tsx                       + 按 integration-test.md 的 IP-n 派生
```

> 落点选择理由：按**域**切分摊平——机制层不是 HTTP、注册点唯一为 `src/moecat/nav/registry.ts`；每个需求的文件范围按域目录划定（DEC-6）。
> **零内容落位**：`store/slices.ts`、`launch/guards.ts`、`comm/registry.ts`、`assets/registry.entries.ts` 四个文件在本条交付时都是**空登记表**（只有类型与登记函数导出）——这四处是各归属需求扩表的唯一入口；机制文件本身不含任何具体条目（上行无动作层、页面事件直接调统一封装，第 7 轮；请求登记表去留待 CHK-17）。

## 4. 基线符合性门禁

目标工程 `xiaozhi-esp32-mobile/AGENTS.md` 无「跨工程基线」小节（`CB-n` 为空）→ 按 constitution I-5 只核工程特有条款，不阻塞。逐条核对：

| AGENTS.md 条款 | 符合性 | 说明 / 处置 |
|---|---|---|
| 颜色一律引用主题模块，禁止页面硬编码色值 | 符合（强化） | 唯一取值表落 `src/moecat/theme/values.ts`；页面只取令牌键，AC-12 静态扫描兜底 |
| 网络请求集中在服务层，UI 层禁止直接 fetch | 符合（已回写 DEC-7） | 本条网络访问只在 `src/moecat/comm/` 内（上行 HTTP 实现 + 下行 push，AC-23），**页面不得直接 `fetch` / 直用 `WebSocket`，一切上行经统一请求封装（AC-36）**；机制层把「通道实现」与「业务 HTTP 服务」分开，该条工程事实已随本需求回写（DEC-7）。**目的地址都是服务端，无设备直连（AC-34）** |
| 新增页面注册点唯一 | 符合（已回写 DEC-7） | 注册点为 `src/moecat/nav/registry.ts`（SC-1 注册点 ≤2），页面文件落 `src/moecat/` 对应域；旧注册点口径已随本需求回写（DEC-7） |
| 平台差异用 `.web.tsx` 等变体文件 | 符合 | 仅资源注册层按需使用变体；不得扩散成两套页面（DEC-5 C 仅作兜底） |
| 三层测试（L1 jest 打桩 / L2 tsc + lint / L3 三端实跑） | 符合 | L1/L2 进 `quickstart.md` 自动判据；L3 的 iOS 部分记 SKIPPED(env) |
| 非明确需要不改原生工程 | 符合 | 本条只改 JS/TS 与资源；字体原生注册是否纳入由 DEC-3 决定 |
| 工程无 `docs/` 目录 | 符合 | 设计前置门禁仅取 `AGENTS.md`，无 `docs/` 可核，不阻塞 |

冻结后复检项：① 新增依赖是否被安装并 lock；② `registry.ts` 是否成为唯一注册点；③ 静态扫描范围是否覆盖 `src/moecat/`，**且包含「零设备直连」扫描（蓝牙/设备地址/设备端常量命中 0，AC-34）**；④ 四张登记表（资源/推送事件/分区/守卫）在交付时确为空集（**不设请求登记表**，CHK-17 已定稿）；⑤ WS 推送帧编解码与统一响应体解包各只有一处（`comm/frame.ts` / `comm/comm.ts`，AC-35/AC-41）；⑥ **页面零帧与通道字面量扫描（AC-36 / quickstart S-7）**：页面目录内 WS 帧结构字面量（`t:'evt'`、`{t:`、`WireFrame` 等）/ 通道类型字面量（`'net'`/`'sim'`/`WebSocket`/`fetch`）命中数为 0；页面**允许且只允许**经统一封装发上行——`request(` 经封装入口不算违规，直用 `fetch`/`WebSocket` 才算。⑦ **用户可见文案字面量扫描（AC-37 / quickstart S-8）**：界面目录（`src/moecat/**` 的页面与组件）内**用户可见文案字面量**命中数为 0，文案只经 `t()`/`useText()` 按键取得；扫描**豁免** `i18n/locales/<lang>.ts`（唯一文案出处）与 `i18n/schema.ts`（零文案字面量，命中应为 0）；另核 **“第二份语言状态”**：除状态中心语言分区外无处保存当前语言（AC-40）。⑧ **登录态单一真源与零真实后端（AC-46 / AC-49 / quickstart S-9）**：`src/moecat/auth/` 内 `fetch` / `WebSocket` / `AsyncStorage` / 旧持久化键字面量（`xiaozhi_token` / `xiaozhi_user`）命中数为 0，`session` 分区写入入口恰 1 处，界面目录内无登录态本地副本；且「分区写入 → 守卫重求值 → 主界面挂载」必须由 IT-10 在真实装配下断言，**不得**由测试直接写分区喂登录成功。

## 5. 复杂度 / 自研举证表

| 触发项 | 是否自研 | 举证 |
|---|---|---|
| 导航栈（Tab + 栈 + 返回语义 + 切入口栈保持） | 否（复用第三方） | 复用 `react-navigation` v7；自研方案被否理由见 §1.2 结论 1（22 屏规模下属重写基础设施） |
| 渐变与 SVG 图标 | 否（复用第三方） | 复用 `react-native-svg`（MIT，三端可用）；替代方案 `expo-linear-gradient` 在 bare RN 需额外 autolinking 且图标仍无矢量承载 |
| 实时通信机制（上行统一请求封装 + 下行 WS 推送 + 统一响应体 + 防抖窗口） | 是（自研，约 120 行） | 无第三方可复用：统一请求封装（防抖/超时/错误归一/统一响应体解包，约 40 行）、上行 `request.ts` 用 RN 内建 `fetch`（按实际参数构造，约 20 行）、下行 `push.ts` 用 RN 内建 `WebSocket`（心跳/退避重连，约 40 行）、`frame.ts` WS 推送帧编解码（约 10 行）、`sim.ts` 纯内存回环（约 20 行）——比第 5 轮三层方案（约 150~180 行）**更小**（动作层与请求登记表消失，第 7 轮）。引入 socket.io/MQTT 客户端需额外原生依赖且服务端 app 通道协议未定（INV-8/CHK-11）。被否：① `poll` 档位；② 设备直连；③ 三档对称适配器（第 4 轮推翻）；④ 页面直发指令帧（第 5 轮推翻）；⑤ **三层分界/动作层与上行统一帧（第 7 轮推翻）** |
| 统一状态中心（分区注册 + 读写订阅 + 合并通知） | 是（自研，约 120 行） | 候选外部库 Redux / Zustand / Jotai：其 API 面（store 创建、中间件、selector 缓存、持久化插件）超出「分区注册 + 归属登记 + 持久化边界」的极小面，且需为每个分区单独建 store 或叠加 combine；本条要求「未注册分区读写被拒绝」「同 tick 合并一次通知」「零分区可初始化」三条显式语义，自研反而更短、更可测（AC-27/AC-28） |
| 启动守卫链（注册表 + 按序求值 + fallback） | 是（自研，约 40 行） | 无第三方等价物：导航库的鉴权守卫是「栈内重定向」，与「主界面根本不挂载」的需求（AC-29）不同构；自研仅一个注册表 + 一次 reduce |
| 资源注册表 + 缺项占位 | 是（自研，约 50 行） | 无第三方：RN `Image.resolveAssetSource` 只解析单条资源，不提供「标识 → 来源」登记与缺项占位 |
| 主题令牌（键集/取值分离） | 是（数据表，非基础设施） | 令牌是取值表而非机制，无需第三方；`schema.ts` 零字面量 + `values.ts` 单表 + `tokens.ts` 再导出 |
| 多语言（文案键集 + 取值表 + 取用入口 + 回落链 + 语言状态单一真源） | 是（机制骨架自研，约 60~90 行：`schema.ts` 键集类型 + `index.ts` 取用入口/回落链/语言分区读写）；**取值与插值能力复用第三方**（DEC-10 已定稿：`i18next`+`react-i18next`，探测器/后端禁用） | 若复用 i18next：其**探测器与持久化必须禁用**（否则与状态中心形成第二份语言状态，违 INV-12），仅保留取值/插值/格式化；自研点在于“键集与取值表分离 + 唯一取值来源 + 缺键三级回落 + 语言状态只存状态中心一个分区”这四条语义，第三方库均不自带（i18next 自带 detector/后端插件，与本条口径冲突）。**本组件零预置语种与译文**：语种文件数与文案条目数均属各屏归属需求（AC-40）。**被否**：① `expo-localization`（bare RN 非 Expo）；② 复用设备端 `multilingual`（属 embedded2，非本工程、且未落地）；③ i18next 探测器/持久化开箱（第二份语言状态） |
| 登录会话与登录守卫（本地校验 + 分区订阅重求值） | 是（自研，约 80 行） | 无第三方等价物且本条刻意零后端：`auth/index.ts` 本地校验/倒计时/唯一写入（约 50 行）、`LoginScreen.tsx` 表单与四态（约 30 行）、守卫登记项 1 条。**被否**：① 打真实短信/账号接口（服务端未改造、CHK-19 未闭环，另立需求）；② token+user 双键持久化（形成第二份登录态，违 INV-13）；③ 为登录引入状态管理库 / i18n 库 / 图片库（机制层已有 `registerSlice` / `t()` / `asset()`，新增依赖无收益）；④ 新建动作层（第 7 轮已废除） |
| 字体 | 否（系统字体 + 本地化 Fredoka） | DEC-3 已定稿（候选 B）：仅本地化 Fredoka 拉丁显示体；不引入字体渲染库 |

| 登录后凭据协议（token 字段形状 + 取用入口 + request 注入） | 否（协议定义） | 第 13 轮补充：复用既有统一请求封装（结论 11）与 `session` 分区（API-2），注入点唯一、无新基础设施；被否：`moecat-auth` 自行包装请求（第二套出口） |

**结论**：本组件无「自研基础设施」超基线项；导航与图形均复用第三方，自研部分仅限私有机制的极小面（每项 ≤200 行、各有 AC 与 IT 接住）。

## 变更记录

- 2026-11-14 **旧入口物理删除收口（`D-CHA-14`，用户直接拍板，不立需求台账）**：§1.1 / 结论 5/6 / §2 / §3 目录树 / §4 对账表与复检项⑧ / §5 去旧入口痕迹；旧入口代码与旧单测物理删除，IT-6⑦ 改断言文件不存在（详见 SPEC 增量日志同日条目）。（受影响 AC-24, AC-25, AC-26）
- `20261103_moecat-auth` **第 13 轮归属改判：登录后凭据协议补充（2026-11-05，用户拍板「按此落盘」）**：§1.2 新增**结论 14**、§5 新增凭据协议行、增量日志新增第 13 轮。本组件只定义 `session.token` 形状 / `getAuthToken()` / 每个 request 注入 `Authorization: Bearer` 的协议，**不实现登录/注册/鉴权**（实现归独立组件 `specs/specs/moecat-auth/`）；零新增 AC、零判据改动、零任务改动、零实现代码。对端同步：`spec.md` 头部边界说明与增量日志、`data-model.md` §9.1 `token` + §9.5、`xiaozhi-esp32-mobile-api.md` C-0 + API-13、`changes.md` / `specs.md` / 报告第 3 轮 / `moecat-auth` 九份（第 4 轮纠偏后）。待复评：冻结后协议补充，随 `moecat-auth` SPEC 设计出口卡点一并评审（其 CHK-4）。（受影响 AC：无）
