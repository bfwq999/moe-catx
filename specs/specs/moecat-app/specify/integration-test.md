# 集成测试设计：moecat-app（跨单元集成测试）

> 子工程分节：本组件只涉及 `xiaozhi-esp32-mobile`，故只有 `## 子工程：xiaozhi-esp32-mobile` 一节。
> 本份只回答一个问题：**这些单元接起来之后还对不对**。单元测试不在此登记（一律从 `spec.md` 的 AC 派生，测试名带 AC 号）。
> **机制层条目按机制验收，归属需求条目按跨单元链路验收**：不校验具体图片、具体请求/事件、具体色值、**具体语种与译文**——那些属归属需求；`20261103_moecat-auth` 的登录态链路（页面 → 会话分区 → 守卫 → 主界面）由 **IP-10** 在本份接住（该链跨 4 个单元，属本份职责），但其观感与像素级还原仍归 ⑥ UAT。

## 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生（测试名带 `AC-n`，`grep 'AC-27'` 可定位），覆盖单模块分支与边界；本份不维护用例清单。
- **本份测什么**：跨单元耦合——注册表 ↔ 导航容器 ↔ 自绘导航的装配链；**页面（事件处理器）↔ 统一请求封装（实际参数入 / 统一响应体出）↔ 上行 HTTP 通道 / 下行 WS 推送通道（含本地回环装配位）↔ 状态中心**的时序与契约；**页面直接调封装、对帧与通道零感知（无动作层，第 7 轮）**；**WS 推送帧单点解码 + 统一响应体（AC-35/AC-41）**；令牌键集 ↔ 取值表 ↔ 组件样式；资源注册表 ↔ 真实图片 ↔ 渲染；根入口替换与守卫链可达性；**文案键集 ↔ 取值表 ↔ 取用入口 ↔ 语言分区 ↔ 界面重渲染**（多语言支线）；**登录界面 ↔ 会话分区 ↔ 登录守卫重求值 ↔ 导航容器**（登录支线，IP-10）；**注册声明 ↔ 统一外壳 ↔ 屏内容 ↔ 统一返回 ↔ 系统返回监听 ↔ 导航栈**（统一头部支线，IP-13 / IP-14）。
- **不测什么**：界面观感与像素级还原（归 ⑥ UAT）、真机三端实跑（归 ⑥，环境不可达记 SKIPPED）、字体文件加载形态（归 DEC-3 定稿后增量）、**真实短信/账号接口与服务端鉴权联调**（本条零真实后端，另立需求）。登录界面行为已由本份 IP-10 接住，不再外挂给其它 IT。
- **谁跑**：③ IMPLEMENT 不跑本份；④ CONVERGE 闸门前跑一次（命令见 `quickstart.md` §2）。
- **与 UAT 分工**：本份是机器执行的跨单元验证（真实装配 + 契约 + 时序）；⑥ 是黑盒人工验收，用例由 AC + 设计份派生，不从本份复制。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
|---|---|---|---|---|
| IP-1 | `nav/registry.ts` ↔ `nav/MoeCatApp.tsx`（NavigationContainer + 4 Stack）↔ `nav/MoeCatTabBar.tsx` | 22 项注册表行 → 路由生成；聚焦栈深度 → 导航可见性与选中态 | 本条新增，未实现 | IT-1 |
| IP-2 | 页面（事件处理器）↔ `comm/comm.ts`（统一请求封装：防抖/超时/错误归一/统一响应体解包）↔ `CommChannel(sim)`（上行 HTTP + 下行 WS 推送）↔ `store`（`device` 分区）↔ 另一页面 | 统一请求封装契约（实际参数入 / 统一响应体出，AC-41）+ 时序（合并窗口）+ 分区合并 + 跨屏读取 | 本条新增，未实现 | IT-2 |
| IP-3 | `assets/registry.ts` ↔ 真实图片文件 ↔ React Native/Vite 资源解析 | 登记项 → 可渲染资源值的解析链 + 缺项占位 | 本条新增，未实现 | IT-3 |
| IP-4 | `theme/schema.ts` ↔ `theme/values.ts` ↔ `theme/tokens.ts` ↔ `MoeCatTabBar` / 根容器样式 | 键集 → 取值表 → 组件取色（改取值即整屏变） | 本条新增，未实现 | IT-4 |
| IP-5 | `createChannel(net/sim)` ↔ `MoeCatCommProvider` ↔ 统一请求封装 ↔ 页面 | **同一通道契约两种实现**，装配可替换而页面零改动（无动作层，第 7 轮） | 本条新增，未实现 | IT-5 |
| IP-6 | `App.tsx` 根入口 ↔ `MoeCatApp` ↔ `LaunchGate`（守卫注册表）↔ 22 屏可达性 ↔ 旧入口擦除守卫（node:fs） | 根替换后守卫链先于主界面、旧入口已删除且不得回流 | 本条新增，未实现 | IT-6 |
| IP-7 | `store/slices.ts`（分区注册）↔ 跨屏页面 ↔ 未注册读写/零登记启动 | 分区注册/隔离/合并/拒绝口径 + 零登记可启动 | 本条新增，未实现 | IT-7 |
| IP-8 | `comm/channel/net`（上行 HTTP + 下行 WS）↔ `comm/frame.ts`（WS 推送帧单点解码）↔ `comm/registry.ts` ↔ 统一请求封装（响应体单点解包）↔ `store` ↔ 静态扫描面（**含页面零帧/通道字面量扫描**） | **对话对象只有服务端**（零设备直连）+ **WS 推送帧单点解码 + 统一响应体（AC-35/AC-41）** + **页面对通信零感知（INV-11）** | 本条新增（2026-11-04 第 4 轮；扫描面于第 5 轮扩展；第 7 轮改写），未实现 | IT-8 |
| IP-9 | `i18n/schema.ts`（文案键集）↔ `i18n/locales/<lang>.ts`（取值表）↔ `i18n/index.ts`（取用入口 + 回落链）↔ 状态中心**语言分区** ↔ 界面 `useText()`/`t()` ↔ 静态扫描面（**含界面零文案字面量扫描**） | **键集与取值表分离 + 唯一取值来源**（INV-12/AC-37）+ **语言状态单一真源**（AC-40）+ **缺键三级回落**（AC-39） | 已实现（2026-11-06） | IT-9 |
| IP-10 | 登录界面（常规事件）↔ `auth/index.ts`（本地校验 + 会话写入）↔ 状态中心 `session` 分区 ↔ `LaunchGate`（登录守卫订阅重求值）↔ 导航容器 ↔ 静态扫描面（**含登录态单一真源 / 零真实后端扫描**） | **登录态唯一真源**（INV-13/AC-46）+ **守卫先于主界面且成功后重求值**（AC-47）+ **跨容器协作链逐跳**（登录页 → 分区 → 守卫 → 主界面） | 已落地（2026-11-03 修复轮起，拆 4 文件：MoeCatAuthLoginIT / MoeCatAuthSessionIT / MoeCatAuthTokenIT / MoeCatAuthAssemblyIT） | MoeCatAuthLoginIT / MoeCatAuthSessionIT / MoeCatAuthTokenIT / MoeCatAuthAssemblyIT |
| IP-11 | 统一请求封装 ↔ 真实服务端端点（`createChannel('net')`：上行 fetch 桩 + 下行真实 WS 推送）↔ 统一响应体 ↔ 首帧认证 | 真实 `fetch` / `WebSocket` + 统一响应体（AC-41）+ 首帧认证（server 份 §3.1）+ 设备绑定（server 份 §3.2/§3.3） | 已实跑（2026-11-06，7/7 全绿，详见 IP-11 实跑记录） | IT-11 |
| IP-12 | 登录态（状态中心 `session` 分区 token）↔ 通道装配注入 `authToken`（`options.ws.authToken`）↔ `comm/channel/push.ts`（首帧认证）↔ 注入假 `WebSocket` | **登录态唯一真源**（INV-13/AC-46）+ **WS 通道首帧认证**（AC-32，server 份 §3.1）+ **通道内网络**（AC-23）；填补 IP-10 登录链路与 IP-8/IP-11 通信链路的交界 | 本条新增（2026-11-08 第 16 轮），未实现 | IT-12 |
| IP-13 | 注册表（`titleKey` / `header`）↔ `nav/ScreenShell.tsx` 包装层 ↔ `MoeCatApp.tsx` 的 `Stack.Screen` ↔ 屏内容区 ↔ `goBack()` | 注册声明逐跳下传到头部与返回按钮；20 屏套外壳各恰 1 个头部节点、5 屏不套外壳头部与包装层计数 0；套外壳屏内零自绘头部；新屏只登记一行即按 `header` 决定是否套外壳 | **已落地（实跑 7 断言组 PASS，2026-11-11；2026-11-17 随 `20261117_sleep-converge-real` 重跑：①~⑤⑦ PASS（22 屏），⑥ 为主干既有失败——DeviceDetailScreen 注释命中自绘扫描，非本需求引入、不弱化）**：`__tests__/it/MoeCatHeaderIT.test.tsx` | IT-13 |
| IP-14 | `ScreenShell` 返回按钮 ↔ `goBack()` ↔ `registerAndroidBackHandler()`（AC-33）↔ 导航栈 | 两种返回触发方式在子页与栈根行为一致；子页逐层返回、非首页主入口回首页、首页退出应用 | **已落地（实跑 5 断言组 PASS，2026-11-11）**：`__tests__/it/MoeCatHeaderBackIT.test.tsx` | IT-14 |
| IP-15 | app 推送通道 `state` 帧 ↔ 机制层 `device` 分区唯一写入点归属过滤 ↔ `devices` 镜像当前默认设备 ↔ 各消费屏 | 双设备下非默认设备帧零写入 / 缺 deviceId 忽略 / imu·touch 不过滤 / app 重连末帧为默认设备 | 已落地（实跑 4 断言组 PASS，2026-11-12） | IT-15 |
| IP-16 | 服务端切换快照帧（WS 先到）↔ 归属判定丢弃暂存 ↔ `devices` 镜像 `currentId` 更新（HTTP 后到）↔ 复位触发点 ↔ 暂存回放合入 ↔ `device` 分区 ↔ 首页呈现 | **竞态时序真实编排**：快照帧先于镜像更新到达被丢弃 → 镜像更新后暂存回放回填（AC-105）；id 变化即清空未知态、不等待帧（AC-104）；无关设备不回放 | 本需求新增，未实现 | IT-16 |
| IP-17 | 真实入口路径跨主入口压栈（甲 tab 根屏入口 ↔ `navigateTo` 两步定向 ↔ lazy 乙 tab 子栈初始化 ↔ 压栈 ↔ 外壳返回按钮 ↔ 栈弹层） | **编排路径同构**：冷启动（乙 tab 从未访问）跨主入口一步进子页 → 子页为乙栈压栈层（非栈根）、返回弹回乙根屏（AC-106）；已访问乙 tab 前提变体行为一致；同 tab 压栈与 `replace` 主屏交换不回归（AC-4/AC-52） | 本需求新增，未实现 | IT-17 |
| IP-18 | 竞态回放合入（`onDevicesMirrorChanged` 暂存回放）↔ 帧监听器派发 ↔ 各帧消费方（`moecat-ai` 在线沿收集器 / home 域收集器） | **回放帧同构可见**：回放合入后补派发恰 1 次、帧内容与暂存帧一致（AC-107）；无关设备不派发；正常帧派发次数不回归 | 已实现（IT-18 落地，2026-11-16 T46） | IT-18 |

**缺口数：0**（18 个集成点各由 1 组 IT 接住；IP-15 由 IT-15 承接；IP-16 由 IT-16 承接；IP-17 由 IT-17 承接；IP-18 由 IT-18 承接，2026-11-16 T46 落地 `MoeCatReplayDispatchIT`）。第 4 轮新增 AC-34/AC-35、第 5 轮新增 **AC-36**（页面交互形态普通化 / 页面对通信零感知）与 **INV-11** 两个跨单元耦合点均由 IP-2（请求链路）+ IP-8（静态扫描面）接住；第 6 轮新增 **AC-37~AC-40**（多语言机制：键集与取值表分离 / 运行时切换即生效 / 回落链可观察 / 语言状态单一真源）由 **IP-9**（文案取用与语言切换支线）接住；第 7 轮重定义上行形态（**统一请求封装 + 统一响应体 AC-41、无动作层**），**AC-41** 由 IP-2（请求链路与失败态）+ IP-8（响应体单点解包）接住，第 4/5 轮的「上行统一帧/动作层」历史表述已被本轮吸收。**第 10 轮新增 AC-42~AC-49 + INV-13**（登录界面 → 本地校验 → 会话分区 → 守卫重求值 → 主界面）由 **IP-10 / `MoeCatAuthIT`** 接住：跨页面、会话模块、状态中心、守卫链、导航容器五个单元，且「分区写完但守卫不重求值」是单测无法暴露的装配缺陷；IP-6 仍只保留守卫链机制断言，不复验登录界面。无新缺口。

## 子工程：xiaozhi-esp32-mobile

### IP-15 机制层 `device` 分区归属过滤【装配链档】｜ P1 ｜ `MoeCatDeviceSliceOwnershipIT`（20261111_device-switch-online 增量）

- 链路：真实 app 推送通道注入两设备 `state` 帧 → 帧单点解码 → `isEventRegistered('state')` → `comm` 唯一写入点归属判定（比对 `devices` 镜像 `currentId`）→ `device` 分区 → 首页 / 睡眠页 / 设备详情跨屏读取；app 重连多设备快照另走 `push_user_snapshot` 顺序 ｜ [← 20261111_device-switch-online]
- 真实依赖：真装配 Store → Comm（sim / 真实推送通道）→ Navigator；两设备样本（旧 offline / 新 online）；server pytest 断言快照 `is_default` 降序与末帧；库用独立临时库、端口动态分配、测毕释放。
- 断言（4 组）：① 非默认设备 `state{online:false}` → `device` 分区快照不变、忽略计数 +1；当前默认设备 `state{online:true,battery:80}` → 两字段生效且跨屏可读（AC-55）；② 缺 `deviceId` 帧 → 零写入 + 忽略计数 +1；非默认设备 `imu` / `touch` 帧 → 事件条照旧各记一条（AC-56）；③ app 重连两帧末帧为默认设备，交错注入新上线 / 旧断线帧终态仍在线（`moecat-home` AC-43）；④ 静态扫描 `store.write('device', ...)` 写入点仅 1 处。
- 为什么单元测试抓不到：`store.write` 单测与帧解码单测各自可全绿，但「服务端推全部绑定设备帧」「双设备帧到达顺序」「当前默认设备 id 从台账镜像读取的时序」只在真实通道 + 真装配 + 双设备样本下暴露；既有 IT 全部单设备。
- 装配同构声明：真渲染完整链（不桩 Navigator / Store / Comm），帧经真实推送通道注入，不得测试直写分区喂值；断言跨「分区单例 + 忽略计数 + 跨屏取值」三维度。
- 回填测试类（③ IMPLEMENT 阶段 B 已落地，2026-11-12 实跑）：`__tests__/it/MoeCatDeviceSliceOwnershipIT.test.tsx`（IP-15 四组断言：①AC-55 非默认设备 state 帧分区快照不变+忽略计数+1、默认设备帧两字段生效且首页屏读值+机制分区快照跨屏可读 ②AC-56 缺 deviceId 帧零写入+忽略计数+1、非默认设备 imu/touch 帧事件条照旧各记一条 ③AC-43（moecat-home）重连两帧末帧默认设备生效、交错注入新上线 true/旧断线 false 终态仍在线 ④AC-30 静态扫描 `store.write('device'`（含 DEVICE_SLICE_ID 常量形态）写入点仅 comm.ts 一处）；机制单测 `__tests__/moecat/comm-device-ownership.test.ts`（AC-55/AC-56/AC-42 名带 AC 号，含镜像未装配 fail-closed 负例）；server 侧快照顺序断言由 T36 pytest（`xiaozhi-esp32-server/tests/test_user_snapshot_order_it.py`）承接。
- 变更记录：`20261111_device-switch-online/TC-CHA-13`｜状态 `done`｜方向：用户纠偏→集成测试设计｜batchId `20261111_switch-b1`｜对端需求份：F-10 / AC-55, AC-56。

### IP-16 归属复位触发点与快照竞态回放【装配链档】｜ P1 ｜ `MoeCatDeviceSwitchResetIT`（20261112_device-switch-reset 增量）

- 链路：真实 app 推送通道注入设备 B 快照帧（**先于** `devices` 镜像更新）→ 归属判定丢弃 + 暂存 → 镜像 `currentId` 更新为 B（模拟 `applyServerList` 落地）→ `comm` 复位触发点清空旧设备事实字段 → 暂存帧回放合入 → `device` 分区 → 首页跨屏读取 ｜ [← 20261112_device-switch-reset]
- 真实依赖：真装配 Store → Comm（sim / 真实推送通道）→ Navigator；两设备样本（A 当前默认、B 待切换）；镜像更新经 `applyServerList` 真实写入口、**不直写分区**；库 / 端口纪律同 IP-15。
- 断言（4 组）：① 切换编排（帧先到、镜像后更新）终态：分区呈 B 快照值、首页跨屏可读、全程 B 仅一帧（AC-105）；② 镜像更新后、B 快照到达前：分区事实字段键不存在（未知态）、首页呈 `--` / 「未连接」、不显示 A 的结论（AC-104）；③ 镜像切到第三设备 C 不回放 B 的暂存帧、分区保持未知态；④ 被丢弃帧忽略计数 +1 且回放不补偿计数（与 AC-55/AC-56 计数口径一致）。
- 为什么单元测试抓不到：复位触发点与回放是「镜像写入口 → 订阅回调 → 分区写入」的装配链，`store.write` 与订阅回调各自单测全绿不等于链路通；且既有 IT-15 编排是「先落镜像再注帧」的安全顺序，天然掩盖「帧先到」竞态——本 IP 强制按真实到达时序（WS 快照早于 HTTP 刷新落镜像）编排，安全顺序下断言 ① 必假绿。
- 装配同构声明：真渲染完整链（不桩 Store / Comm / Navigator）；镜像更新必须经业务真实写入口（`applyServerList`）触发订阅回调，不得测试直接调 comm 内部函数或直写分区；断言跨「分区快照 + 忽略计数 + 跨屏取值 + 编排时序」四维度。
- 回填测试类（③ IMPLEMENT 已落地，2026-11-13 实跑）：`__tests__/it/MoeCatDeviceSwitchResetIT.test.tsx`（IP-16 四组断言：①AC-105 切换竞态编排（B 快照帧先到被丢→镜像切 B→暂存回放）终态分区呈 B 快照值且首页跨屏可读、全程 B 仅一帧 ②AC-104 镜像切 B 后 B 帧到达前分区事实字段键不存在、首页呈 `--`/「未连接」且无 A 结论、B 快照到达后按帧回填 ③镜像切无关设备 C 不回放 B 暂存帧、分区保持未知态 ④忽略计数 +1 且回放不补偿、正常帧不计数）；机制单测 `__tests__/moecat/comm-switch-reset.test.ts`（AC-104/AC-105 名带 AC 号：复位独立触发点 / 同设备刷新不复位 / 竞态回放 / 无关设备不回放 / 缺 deviceId 不暂存 / 暂存回放后清除不重复合入）；实现 `src/moecat/comm/comm.ts`——模块级 `store.subscribe('devices', …)` 订阅（装配期/帧处理防御性建立）、currentId 变化即写复位 patch（事实字段全集显式 undefined）并同步 `lastOwnedDeviceId`、丢弃带 deviceId 的 state 帧按设备暂存最近 1 帧（模块级 `Map`）、变化回调中匹配回放（先复位清空、再合入暂存载荷）后清除暂存项。
- 变更记录：`20261112_device-switch-reset/TC-CHA-14`｜状态 `done`（2026-11-13 ③ IMPLEMENT 阶段 B 落地并回填）｜方向：用户验收缺陷报告→集成测试设计｜batchId `20261112_switch-reset-b1`｜对端需求份：F-10 行为与联动改写 / AC-104, AC-105。

### IP-17 跨主入口两步定向压栈与返回【装配链档】｜ P1 ｜ `MoeCatCrossTabPushIT`（20261112_cross-tab-back 增量）

- 链路：冷启动真装配（home tab 聚焦、me tab 从未访问）→ 首页真实入口分发 helper（`navigateToDeviceManagement`，含异步清单拉取后 then 分发）→ `navigateTo` 跨主入口两步定向 → 乙 tab 子栈初始化 + 压栈 `DeviceDetail` → 外壳返回按钮 `goBack()` → 弹回乙根屏 `Me` ｜ [← 20261112_cross-tab-back]
- 真实依赖：真渲染完整装配（Store → LaunchGate → Comm → NavigationContainer → BottomTabs → native-stack，不桩导航）；真实 `registry.ts` 注册表；`device-detail-screen` / `nav-shell-back` testID 真树探测；sim 通道响应用例内登记。
- 断言（4 组）：① 冷启动跨主入口一步进子页（真实路径变体）：子页渲染、返回按钮点击 → 子页消失、呈现乙主入口根屏（AC-106，**与既有 IT-14 安全顺序编排互补**——本组禁止先切乙 tab 根）；② 已访问乙 tab 前提变体（先切乙根屏再跨入口进子页）：行为与 ① 一致（AC-106 前提无关性）；③ 同 tab 压栈与 `replace` 主屏交换不回归（AC-4/AC-6：同 tab 进子页栈深 +1、主入口间 replace 栈根不变）；④ 全程零后端网络调用增量（AC-9 不退化）。
- 为什么单元测试抓不到：`navigateTo` 分支判定、bottom-tabs lazy 子栈 state 初始化、嵌套 dispatch 时序三处各自单测可全绿，「目标屏被设为栈根而非压栈」只在真装配 + 冷启动首次跨主入口路径下暴露——既有 IT-14 编排先初始化目标 tab，恰好绕开缺陷路径（假绿）。
- 装配同构声明：**编排路径同构**——① 组必须按用户真实首次触达路径驱动（冷启动后直接调入口分发 helper，不得先 navigate 乙 tab 根做铺垫）；镜像预置经 `applyServerList` 真实写入口；断言跨「栈序列（子页/根屏呈现）+ 返回行为 + 编排变体」三维度。
- 回填测试类（③ IMPLEMENT 已落地，2026-11-13 实跑）：`__tests__/it/MoeCatCrossTabPushIT.test.tsx`（IP-17 四组断言：①AC-106 冷启动点首页设备快捷入口 `home-device-entry`（真实 onPress 委托 `navigateToDeviceManagement`）跨主入口进 DeviceDetail → 点 `nav-shell-back` 弹回 Me 根屏（先红复现：现行一步嵌套语法下返回无效，红点落在预期一跳）②AC-106 已访问乙 tab 前提变体行为一致 ③AC-4/AC-6 同 tab 子页压栈返回与主屏 replace 不回归 ④AC-9 导航与返回动作零后端调用增量）；机制单测 `__tests__/moecat/nav-cross-tab.test.tsx`（AC-106 名带 AC 号：lazy 乙栈两步定向 dispatch 序 / 已访问乙栈保持一步嵌套 / 同步窗口初始栈同 tick 口径 / 未登记 id 零 dispatch / 同栈分支不回归）；实现 `src/moecat/nav/index.ts` 的 `navigateTo`——乙栈已初始化（含装配同步窗口的初始主入口栈）保持既有一步嵌套语法，lazy 未初始化乙栈改两步定向（先 `navigate(tab)` 聚焦初始化、第二步分帧定向压栈，定时器绑定排程装配、装配切换即取消）。
- 变更记录：`20261112_cross-tab-back/TC-CHA-15`｜状态 `done`（2026-11-13 ③ IMPLEMENT 阶段 B 落地并回填）｜方向：用户验收缺陷报告→集成测试设计｜batchId `20261112_cross-tab-b1`｜对端需求份：F-2 跨主入口行为段 / AC-106。

### IP-18 竞态回放帧对帧监听器可见【装配链档】｜ P1 ｜ `MoeCatReplayDispatchIT`（20261115_ai-switch-recover 增量）

- 链路：真实推送通道注入设备 B 快照帧（先于 `devices` 镜像更新）→ 归属判定丢弃 + 暂存 → 镜像 `currentId` 更新为 B（经 `applyServerList` 真实写入口）→ comm 回放合入 `device` 分区 → **补派发帧监听器恰 1 次** → 消费方回调（含 `moecat-ai` 在线沿收集器与 home 域收集器，只断言派发到达与帧内容，消费方内部行为归各自组件 IT）｜ [← 20261115_ai-switch-recover]
- 真实依赖：真装配 Store → Comm（sim / 真实推送通道）→ Navigator；帧订阅计数桩（`comm.subscribe` 真实登记）；镜像更新经业务真实写入口、帧经真实推送通道注入（不得测试直写分区或直调 comm 内部函数）。
- 断言（4 组）：① 竞态编排下回放后帧监听器恰派发 1 次、帧事件名与 `d` 载荷（含 `deviceId`）与暂存帧一致（AC-107）；② 镜像切到无关设备 C（暂存帧属 B）→ 派发数 0（AC-107 无关不派发）；③ 正常到达帧派发次数不变（合法帧恰 1 次，AC-55 既有口径不回归）；④ 复位写入（`currentId` 变化、无暂存帧匹配）不派发任何帧（AC-104 既有口径不回归）。
- 为什么单元测试抓不到：回放分支与 `frameListeners` 迭代各自单测可全绿，但「回放帧对象是否带齐事件名与载荷」「派发是否恰好一次」「复位写入是否被误派发」只在真装配 + 真实时序编排下暴露；既有 IT-16 只断言分区终值与跨屏呈现，不观测帧监听器派发面。
- 装配同构声明：真渲染完整链（不桩 Store / Comm / Navigator）；断言跨「订阅回调计数 + 帧内容一致性 + 编排时序」三维度；消费方只计数不写分区，避免与本 IP 断言互相污染。
- 测试类：`__tests__/it/MoeCatReplayDispatchIT.test.tsx`（IP-18 分组）——已落地（2026-11-16 T46，4 用例：① 回放派发恰 1 次内容一致；② 无关设备不派发；③ 正常帧不回归；④ 复位不派发）。
- 变更记录：`20261115_ai-switch-recover/TC-CHA-08`｜状态 `pending-verify`（2026-11-16 T46 已回填）｜方向：用户缺陷报告→集成测试设计｜batchId `20261115_ai-switch-b1`｜对端需求份：F-10 行为联动补句 / AC-107（F-CHA-02）；对端消费份：`moecat-ai/specify/integration-test.md`（TC-CHA-07 / IP-11）。

### IP-1 注册表 → 路由 → 自绘导航 ｜ P1 ｜ `MoeCatNavIT`

- 链路：`MOECAT_SCREENS`（22 行；`tab=null` 的 `Login` 不入栈）→ `MoeCatApp` 生成 4 个 Tab Stack（栈内 21 屏）→ 屏组件（`component=null` 时取 `PlaceholderScreen`）→ `MoeCatTabBar` 读聚焦栈深度 → 渲染/隐藏导航 ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 `@react-navigation`（Container + bottom-tabs + native-stack，非手写桩）、真实 `registry.ts`、真实 `MoeCatTabBar`、真实 `PlaceholderScreen`、`react-test-renderer`
- 断言（6 组）：① 4 个入口标签各出现 1 次；② 带选中语义的节点数恰为 1；③ 依次点选 4 个入口后，"当前屏 id 与选中入口"一一对应（4 条）；④ 按 §1.1 拓扑经导航逐屏渲染 21 次（`tab≠null`），导航节点存在性 = 5 真 / 16 假（21 条）；`Login`（`tab=null`）不经导航渲染，其"导航节点为 0"由 IP-6 断言；⑤ A→B→C→D 四层进入后连按返回 4 次，屏 id 依次 C、B、A、起始主页面且栈深 4→0，栈空再返回屏 id 不变；⑥ 同一序列执行两遍，栈深快照相等
- 为什么单元测试抓不到：注册表行、路由生成、可见性判定分处三处——各自"写了就绿"，但「注册了却没挂进 Stack」「Stack 里有 route 但导航读不到深度」「子页仍显示导航」只在真实装配下暴露；AC-3 的「切入口再切回仍停在子页」必须由真实导航状态机承载
- 装配同构声明：断言⑤跨**组件装配链**维度——必须真渲染 `MoeCatApp`（Store → Gate（零守卫）→ Comm → NavigationContainer → Stack → Screen），**不得**桩掉 NavigationContainer 或用本地 state 模拟切屏；`react-native-screens` 在 jest 下由 RN preset 提供的 mock 只替换原生视图层，路由状态机仍在 JS 层真实运行 ⇒ 该维度与生产同构。不拍平。

### IP-2 页面事件 → 统一请求封装 → 上行 HTTP → 统一响应体 → 状态中心 → 另一页面 ｜ P1 ｜ `MoeCatCommIT`

- 链路：叶子测试屏 `onPress`（常规事件）→ **直接调用统一请求封装** `comm.request({ method, path, … })`（实际参数，第 7 轮无动作层）→ 防抖合并窗口 → `CommChannel(sim)` 上行 HTTP（回环装配：测试桩回**统一响应体**）→ 封装内统一解包（状态/错误码/错误描述，AC-41）→ 页面依据响应体更新本页呈现；下行推送帧经 `push` → `frame.ts` 单点解码 → 登记校验 → `store.write('device', patch)` → 订阅派发 → `useStore('device')` 重渲染；**页面拿得到封装入口（`MoeCatComm`），拿不到通道对象、不读 WS 原始帧** ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 `comm.ts`（统一请求封装）+ 真实 `frame.ts`（WS 推送帧解码）+ 真实 `createChannel('sim')`（上行 HTTP 回环 / 下行 `push`）+ 真实 `MoeCatStoreProvider` + 真实 `MoeCatCommProvider` + 真实 Navigator（两个不同 Screen）+ 真实事件触发（`fireEvent`/`onPress` 调用，触发必须从页面事件开始）；jest fake timers 只拨时钟，通信逻辑真跑；`global.fetch` / `XMLHttpRequest` / `WebSocket` 用 spy 监测真实网络零调用
- 断言（10 组）：① 同一请求在合并窗口（默认 120 ms）内经页面触发 3 次 → `sent` 增 1 且**三次调用共享同一个响应结果**、发出请求参数 = 最后一次实际参数，跨过窗口再触发 → `sent` 再增 1（AC-18）；② **成功态响应体**：桩回 `{ok:true, data:{…}}` → `request` 以该响应体 resolve、`ok===true` 且 `data` 命中（AC-41）；③ **失败态响应体**：桩回 `{ok:false, code:'X', message:'…'}` → `request` 仍以响应体 resolve（**不 reject**）、`ok===false` 且 `code`/`message` 原样透传（AC-41）；④ 注入一帧 `{t:'evt', n:'state', d:{k:1}}` → 甲屏可观察值变化且 `store.read('device')` 命中（AC-35）；⑤ 先注入 `d:{a:1}` 再注入 `d:{b:2}` → 两键共存、其余键保留；⑥ 甲屏收到推送写入 → 切到乙屏 → 乙屏**首帧**即读到该值（跨屏）；⑦ 注入非 JSON 文本 1 次 + 未登记事件 1 次 → `ignoredFrames === 2`、分区逐键不变、随后正常帧仍生效（AC-22）；⑧ **上行桩为超时**（默认 5 s 到点）→ 以**失败态响应体** resolve、`requestFailed === 1`、分区不变、**不重试、不 reject、不抛到页面**（上行发出次数仍为 1）（§4.2）；⑨ `sim` 装配下真实 `fetch`/`WebSocket` spy 调用数 0（网络能力只在封装与通道实现内，AC-23）；⑩ **页面对帧与通道零感知**：本 IT 的测试屏源码（与生产屏同样写法）事件处理器直接调 `comm.request`（AC-36 允许形态），断言渲染树中无可观测的帧对象属性（页面不读 `t`/`s`/`d` 原始帧）、页面只以统一响应体形态消费结果（AC-36/AC-41）
- 为什么单元测试抓不到：防抖表、响应体解包、订阅派发各自可单测全绿；接起来常见「请求发出去了但响应体没被页面拿到」「失败态被实现层 reject 抛到了页面」「定时器跨页未清导致切屏后不发」「Provider 与 Navigator 顺序颠倒致 hook 抛错」「切屏时分区被重建」「页面绕过封装直用 fetch」——都只在真装配 + 真实路由切换下暴露
- 装配同构声明：断言⑥跨**装配链**与**分区共享单例**两个维度——必须真渲染 `Store → Comm → NavigationContainer → Stack → ScreenA/ScreenB`，**不得**由测试直接把值喂给 ScreenB、也不得桩掉 Navigator 用局部 state 模拟切屏；断言⑩额外要求**触发必须从页面事件开始**（测试经 `fireEvent` 走 `onPress`，不得绕开页面直调 `getComm()`，否则⑩失去意义）。定时器 mock 不改变被测维度。

### IP-3 资源注册表 → 真实图片 → 页面消费 ｜ P2 ｜ `MoeCatAssetsIT`

- 链路：`registerAsset(entry)`（测试在登记处登记一个真实图片文件）→ `asset(id)` → `<Image source={...} />` → 渲染树中 `source` 可解析；未登记 id → 占位 ｜ [← 20261102_moecat-shell]
- 真实依赖：工程真实 jest preset（`@react-native/jest-preset` 的 `assetFileTransformer`）、真实图片文件（测试夹具）、真实注册表模块；不使用手写 `moduleNameMapper` 桩
- 断言（5 组）：① 注册一个真实资源后 `asset(id)` 返回非 `undefined`/`null`/`0`（number 或 object）；② 未登记 id → 返回占位资源且不抛异常；③ 重复登记同一 id → 后值生效并留 warn，不抛异常（机制容忍）；④ 渲染 `<Image source={asset(id)} />` 后渲染树 `source` 非空；⑤ 静态扫描：`src/moecat/` 内资源路径字面量命中数 0（`quickstart.md` §3 命令）
- 为什么单元测试抓不到：注册表若被 mock，返回 `{ testUri: 'x' }` 也"通过"；真实 transformer 与 Vite 对 `import`/`require` 形态的解析差异、`jpg` 默认导出形态差异，只有接真文件与真预设才暴露
- 装配同构声明：使用工程真实 jest 预设与真实资源目录（未映射到 fake 目录）；**Web 打包器（Vite）侧不在本 IT 内**——列进「本期不做」并由 `quickstart.md` 手跑步骤覆盖，故本 IT 结论只覆盖原生解析路径。

### IP-4 令牌键集 → 取值表 → 组件取色 ｜ P1 ｜ `MoeCatThemeIT`

- 链路：`theme/schema.ts`（键集）→ `theme/values.ts`（唯一取值表）→ `theme/tokens.ts`（再导出）→ 根容器背景 + `MoeCatTabBar` 选中/未选中色与指示条渐变 → 渲染树样式值 ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 schema/values/tokens 模块、真实 `MoeCatTabBar`、真实根容器；改值步骤用 `jest.mock` 替换 `values` 模块（渲染路径与生产一致）
- 断言（6 组）：① 键集完整性：语义色 10 键 + 渐变 2 键 + 字体族 2 + 圆角 4 档 + 间距 5 档逐键存在且取值非空（AC-10）；② 根容器背景 = `values.bg`；③ 导航选中色 = `values.accent`、未选中 = `values.subText`、指示条渐变 = `values.gradientNav`；④ 替换 `values` 后重新渲染，上述样式随之变化（证明取值来自取值表而非复制字面量）；⑤ `schema.ts` / `tokens.ts` 内色值字面量命中 0；⑥ **字体令牌落地（DEC-3 定稿，AC-13）**：`values.fontDisplay` 为已本地化的 Fredoka 字体族名、`values.fontBody` 为平台系统字体栈；工程内存在 Fredoka 字体资源文件且可被 jest asset transformer 解析；字体缺失时回落系统字体不抛错（Web `@font-face` 归 quickstart 手验）
- 为什么单元测试抓不到：键集单测与组件单测各自可绿；但「组件是否真的从取值表取色」只有"改取值 → 重渲染 → 断言变化"才能证——这是 AC-11 的核心，也是"页面复制了一遍色值"这类假绿的唯一探针
- 装配同构声明：改值通过模块替换实现，但组件、样式对象、渲染树与生产完全一致（未拍平、未桩掉组件）。

### IP-5 通道可替换而页面零改动 ｜ P1 ｜ `MoeCatChannelSwapIT`

- 链路：同一 `MoeCatApp` **两次装配**（`sim` 本地回环 / `net`（上行 fetch 桩 + 下行本地假 WebSocket server））→ 执行同一交互序列 → 比对发出的请求序列与页面最终呈现 ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 `MoeCatCommProvider` / 页面与导航 / 真实 `createChannel`；`net` 的下行用内存假 socket（可控收发/断线/恢复）、上行为 fetch 桩（被测对象是"可替换性"与连接管理，不是真实网络）
- 断言（5 组）：① 两种装配下"请求方法与路径 + 参数 + 顺序"序列相等（无请求名概念，第 7 轮）；② 任一装配回送同一条推送帧/同一个统一响应体后，页面呈现值一致（AC-41）；③ 静态断言：`src/moecat/screens/`、`src/moecat/nav/` 与占位组件内出现 `mode` / `sim` / `net` / `createChannel` 字面量命中 0（**页面不含通道分支，也不因装配不同而改写交互**）；④ `net` 下行假 socket 断开后 `push.state` 进入 `reconnecting` 并按递增间隔（1s→30s，×2）重试，恢复后继续投递且无帧丢失异常（AC-32）；⑤ **装配差异只在 `channel` 入参**：两种装配下页面的渲染树快照除数据值外结构一致，且**页面源码在两种装配下无需任何改动**（无动作层，AC-19/SC-3/AC-36）
- 为什么单元测试抓不到：通道单测只验自身行为；"页面偷偷判断了通道类型"或"某页把 `sim` 直接 import 进来"必须跨多次装配比对才能发现（SC-3 的判定本质就是"换装配后行为一致"）；同理"某页的交互只在特定装配下才能跑通"会在换装配时暴露
- 装配同构声明：两次装配**只**在 Provider 的 `channel` 入参不同，其余容器链、屏幕、注册表完全相同——差异点即被测变量。

### IP-6 根入口替换、守卫链与旧入口擦除 ｜ P1 ｜ `MoeCatEntryIT`

- 链路：真实 `App.tsx`（不桩）→ `MoeCatApp` → `MoeCatStoreProvider` → `LaunchGate` →（零守卫）`NavigationContainer` ／（注册测试守卫且不通过）`fallback` → 按 22 屏拓扑穷举可达入口 → 旧入口擦除断言（node:fs）｜ [← 20261102_moecat-shell]
- 真实依赖：真实根组件 `App.tsx`、真实 `registry.ts`、真实导航、真实 `MoeCatStoreProvider` / `LaunchGate`（测试注册自己的守卫，不依赖 auth 需求）、`node:fs` 断言旧入口文件不存在
- 断言（7 组）：① 零守卫下冷启动直接渲染主界面：4 个主入口各 1 次、选中语义节点数 1、`Main` 为首屏（AC-24）；② 注册「通过」守卫 → 仍渲染主界面，且 `evaluate` 被调用 1 次（AC-29）；③ 注册「不通过」守卫（`fallback` 为测试占位）→ 只渲染 `fallback`，4 个主入口与主页面内容渲染次数均为 0、导航容器不挂载（AC-29）；④ 两个守卫（一个不通过）→ 求值顺序按 `order`，且在首个不通过处停止（AC-29）；⑤ `evaluate` 抛错 → 按不通过处理、仍渲染 `fallback`、主界面渲染 0（AC-29）；⑥ 旧入口专属文案回流哨兵集合命中数 0，穷举 22 屏可达路径后无任何旧界面残留（AC-24/AC-26）；⑦ 旧入口文件全部不存在：11 个旧屏、`src/components/NekoAvatar.tsx`、`src/services/` 两文件、`src/theme.ts` 及 5 个旧测试文件（`api.test.ts` / `authStorage.test.ts` / `clock.test.tsx` / `sleep.test.ts` / `xiaozhi_theme.test.tsx`）`existsSync` 全为 false（AC-25，旧入口已物理删除、不得回流）
- 为什么单元测试抓不到：现有 `__tests__/App.test.tsx` 只冒烟渲染 App；「旧入口是否被重新引入」要穷举全部可达入口并查文件系统；守卫的真值是「未通过时导航容器根本不在渲染树里」，这只有在真实 `App → Store → LaunchGate → Navigator` 链路下才成立；而 AC-25 的「文件不存在」是渲染断言完全覆盖不到的维度
- 装配同构声明：渲染真实 `App` 根（不桩 App、不注入自定义 Navigator）；守卫经公开 `registerLaunchGuard` 注册（与生产路径一致），**不**直接改 Store 内部值；文件存在性检查使用真实仓库路径。

### IP-7 状态中心：分区注册、隔离、合并与零登记 ｜ P1 ｜ `MoeCatStoreIT`

- 链路：`registerSlice(def)`（测试注册两个分区）→ 页面 A `useStoreApi().write` → 页面 B `useStore` 读取 → 订阅回调 → 未注册分区读写 → 零登记启动 ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 `MoeCatStoreProvider` / `useStore` / `registerSlice`、真实 Navigator（两个不同 Screen）；不使用测试自造的 store 替身
- 断言（6 组）：① 注册分区后读取得初始值；写入后订阅方收到通知恰 1 次、读到合并值（AC-27）；② 同 tick 内两次 `write` → 只通知 1 次、最终值为两次合并结果（AC-27）；③ 页面 A 写入 → 页面 B **首帧**读到同值（AC-27）；④ 写甲分区不改变乙分区任何键（AC-28）；⑤ 读未注册分区 → 抛领域错误并留记录；写未注册分区 → 被拒绝且不产生分区（AC-28）；⑥ 清空全部登记表（零资源/零请求/零事件/零分区/零守卫）后渲染根组件 → 主界面与导航可用、无崩溃白屏（AC-31/AC-36）
- 为什么单元测试抓不到：分区表单测可全绿，但「Provider 是否共享同一实例」「跨屏是否真读到同一份」「同 tick 是否只通知一次」「零登记是否会因空 Map 崩溃」都只在真实 Provider + 真实 Navigator 下暴露；AC-28 的隔离性需要两个分区同时存在才能证伪
- 装配同构声明：两个屏必须是两个真实 Screen 实例，且分区注册走在生产同一入口（`registerSlice`）；**不得**由测试直接把值喂给页面 B。

### IP-8 零设备直连 + WS 推送帧单点解码 + 统一响应体 + 页面对通信零感知 ｜ P1 ｜ `MoeCatChannelIT`

- 链路：【AC-34】静态扫描（依赖面 + 符号面）+ 设备分区写入入口收敛 → 全应用渲染；【AC-35】推送帧经下行 `channel.push`（假 socket `evt`）注入 → `comm/frame.ts` **单点**解码 → `comm/registry.ts` 登记校验 → `store.write('device', patch)` → 两页观察；【AC-41】上行经统一请求封装 → 统一响应体**单点**解包；【AC-36】对页面目录做静态扫描（无动作层，第 7 轮） ｜ [← 20261102_moecat-shell]
- 真实依赖：真实 `comm.ts` / `frame.ts` / `registry.ts` / `MoeCatCommProvider` / `MoeCatStoreProvider` / Navigator；`net` 通道用 fetch 桩 + 内存假 socket；**不引入任何设备端模拟物**（扫描面覆盖整个 `src/moecat/`，`node:fs` 读取依赖清单与源码文本）
- 断言（7 组）：
  ① **静态扫描零设备直连**：`src/moecat/` 与 `package.json` 中蓝牙/设备本地地址/设备通道类字面与依赖（`ble` / `bluetooth` / `espnow` / `udp` / 设备端 host 常量）命中数 **0**（AC-34）
  ② **上行目的地址单一**：fetch 桩发出的所有请求 URL 均以服务端基址开头（测试注入的 `http.baseUrl`），无任何指向设备的 URL（AC-34）
  ③ **写入入口唯一**：全仓 `store.write('device'` 的调用点只有通信层一处（静态计数 1），页面与守卫均不得写设备分区（AC-34）
  ④ **解码/解包单点（第 7 轮改写）**：WS 推送帧解码点与统一响应体解包点各为 **1** 处（静态计数，均只在通信层内）；推送帧经假 socket 注入 → 分区值逐键相等、订阅通知恰 1 次；上行响应经封装 → 页面只拿到解包后的统一响应体（AC-35/AC-41）
  ⑤ **解码与登记单点**：推送通道连续注入 2 条未登记 `n` 的帧 → `ignoredFrames === 2` 且分区不变；再注入 1 条非 JSON 文本 → `ignoredFrames === 3`（与 IP-2 口径一致，逐帧计数）（AC-22/AC-30/AC-35）
  ⑥ **页面不读通道内部**：渲染树中无任何通道对象/`push.state` 可观测属性被页面读取（静态断言 `src/moecat/screens/` 与 `src/moecat/nav/` 无 `channel` / `push` 字面量命中；`request` 经封装入口允许，第 7 轮）（AC-19/AC-35）
  ⑦ **页面零帧/通道字面量（第 7 轮改写，AC-36/INV-11/SC-5）**：页面目录（`src/moecat/screens/`、`src/moecat/nav/` 及各屏）内帧结构字面量（`t:'evt'`、`{t:`、`PushFrame`）与通道类型字面量（`'net'`/`'sim'`/`createChannel`/`WebSocket`/`fetch`）两类命中数均为 **0**；页面**允许且只允许**经统一请求封装发上行——`useMoeCatComm` / `getComm` / `request(` 命中**不算违规**（第 7 轮拍板：事件处理器直接调封装），直用 `fetch`/`WebSocket` 才算；命令字符串（请求名）断言随第 7 轮作废（无动作层与请求名概念，CHK-17）
- 为什么单元测试抓不到：帧解码、登记表判定、分区写入、页面渲染各自单测均可绿；但**「解码/解包是否各只有一处」是跨模块结构约束**（两套解析各自都绿的单测看不出重复实现）；**零设备直连与页面零帧/通道字面量都是全局属性**，只有跨整棵扫描面 + 真实装配的 URL 断言才能证伪（一个页面自己写个 `fetch`，它的组件单测照样全绿）
- 装配同构声明：注入均走**真实通道入口**（上行响应经封装解包、下行推送经 `push` 的消息回调），**不得**由测试直接调用 `store.write` 喂值；扫描命令复用 `quickstart.md` §3 S-5（设备直连面）与 **S-7（页面零帧/通道面，同一套字面量集）**。

### IP-9 文案键集 → 取值表 → 取用入口 → 语言分区 → 界面重渲染 ｜ P1 ｜ `MoeCatI18nIT`（**已落地**：`__tests__/it/MoeCatI18nIT.test.tsx`，7 组断言 2026-11-06 全绿；双消费方同 Provider 单例装配，切换经公开 setLanguage、对照语种经生产 registerLocale 登记入口验完即弃）

- 链路：`i18n/schema.ts`（文案键集，零文案字面量）→ `i18n/locales/<lang>.ts`（按语种取值表，唯一文案出处）→ `i18n/index.ts`（`t()` / `useText()` / `getLanguage()` / `setLanguage()` + 回落链）→ 状态中心**语言分区**（测试在自身登记处注册）→ 界面按键取文案 → 切换语言 → 写分区 → 订阅方同步重渲染；缺键 → 默认语言 → 键名兜底 ｜ [← 20261104_moecat-i18n]
- 真实依赖：真实 `schema.ts` / `locales/<lang>.ts` / `index.ts`、真实 `MoeCatStoreProvider` / `useStore`、真实 Navigator（两个不同 Screen）、真实渲染；测试在**自身登记处**注册语言分区与两语种取值表（走生产同一入口 `registerSlice` 与 `locales/` 目录），**不得**由测试直接把文案值喂给页面；静态扫描用 `node:fs` 读取源码文本
- 断言（7 组）：
  ① **键集与取值表分离**：键集声明处（`i18n/schema.ts`）用户可见文案字面量命中数 **0**（AC-37）
  ② **唯一取值来源**：同一文案键在两语种下取到的值分别等于各自取值表的登记值（而非页面里复制去的一字面量）（AC-37）
  ③ **运行时切换即生效**：切到另一语种后，**所有引用同一键的元素**的渲染树文本同时变为该语种取值，无半新半旧、**不需重启**（AC-38）
  ④ **跨屏一致**：甲屏切换后，乙屏**首帧**即读到新语种取值（同一键集 + 同一取值表 + 同一语言状态）（AC-38）
  ⑤ **回落链可观察**：当前语种缺该键 → 取默认语种值；默认语种亦缺 → 显示**键名**；不白屏、不崩溃，且每次回落留一条可观察记录（AC-39）
  ⑥ **插值缺参不抛错**：占位缺参时保留占位原文并留记录（AC-39）
  ⑦ **语言状态单一真源 + 零预置**：切换只写状态中心语言分区（静态计数：语言分区写入点 1 处），界面无处保存当前语言副本（AC-40）；**零语种、零文案条目**（空 `locales/`）时应用仍可启动、所有取用落到键名兜底（AC-40/AC-31）；静态扫描：界面目录内用户可见文案字面量命中数 0（**豁免** `i18n/locales/<lang>.ts`）（AC-37）
- 为什么单元测试抓不到：`t()` 与 `useText()` 各自单测可全绿；但「界面到底是从取值表取的还是自己写死的」「切换后是不是所有引用同键的元素都变了（某页自持副本就会变一半）」「缺键是不是白屏」「语言状态是不是在两处各存了一份」——都只在真实装配 + 真实渲染 + 静态扫描下暴露；「改了取值表界面不变」这类假绿，只有「切换 → 重渲染 → 断言渲染树文本相等」能证伪
- 装配同构声明：语言分区经公开 `registerSlice` 注册、取值表经 `locales/` 目录真实文件导入、切换经公开 `setLanguage()`——与生产路径完全一致；**不得**由测试直接 `store.write` 语言分区来模拟切换，也不得把文案值以 props 形式喂给页面。静态扫描复用 `quickstart.md` §3 **S-8**。

### IP-10 登录界面 → 会话分区 → 登录守卫 → 主界面 ｜ P1 ｜ 拆为 4 个 IT（MoeCatAuthLoginIT / MoeCatAuthSessionIT / MoeCatAuthTokenIT / MoeCatAuthAssemblyIT）

> **落地现状（2026-11-08 对齐）**：原单一 `MoeCatAuthIT` 未实现，登录链路实际由 4 个 IT 文件分担落地：`MoeCatAuthLoginIT`（登录请求 / 非法输入 / 防重入）、`MoeCatAuthSessionIT`（冷启动守卫 / 会话写入 / 守卫重求值）、`MoeCatAuthTokenIT`（token 注入 / 退出清除）、`MoeCatAuthAssemblyIT`（生产装配 net 通道回归）。
> **编号澄清（2026-11-08 已统一）**：这 4 个文件内部自编号已改为 `AUTH-1`/`AUTH-2`/`AUTH-3`/`AUTH-ASM`（不再与矩阵 IP-1~3 冲突）；其 AC 引用已对齐到 F-9 的 AC-42~49（原错引的导航/主题 AC-2/4/5/6/7/8/11 已修正，映射见下方「落地文件映射」段）。

- 落地文件映射（4 文件分担 IP-10 设计点）：
  - `MoeCatAuthLoginIT`：登录请求参数 / 成功响应 / 失败超时 / 防重入（对照 AC-43/AC-45 的非法输入与合法输入部分）
  - `MoeCatAuthSessionIT`：冷启动守卫拦截、会话写入恰好一次（跨读取一致）、守卫重求值进主界面（对照 AC-47/AC-45/AC-46）
  - `MoeCatAuthTokenIT`：未登录不带头 / 登录后逐条带 token / 退出清除（对照 AC-46 登录态单一真源 + 凭据注入）
  - `MoeCatAuthAssemblyIT`：生产装配 net 通道（INV-8 注入点源级锁定），确保登录请求走 net 而非缺省 sim
  - 剩余项（倒计时 60s AC-44、第三方入口 AC-48/AC-49、手机号去分隔符 AC-43）以代码文件自述与单测为准

- 链路：真实 `App.tsx` 冷启动 → `MoeCatStoreProvider` → `LaunchGate`（登录守卫经 `registerLaunchGuard` 注册，`evaluate` 读 `session`）→ 未通过渲染 `LoginScreen`（导航容器外）→ 页面常规事件（`onChangeText` / `onPress`）→ `sendCode`（本地模拟倒计时）→ `signIn` 校验 → `store.write('session', …)` → `LaunchGate` 订阅重求值 → 挂载 `NavigationContainer`（首页选中）｜ [← 20261103_moecat-auth]
- 真实依赖：真实根组件 `App.tsx`、真实 `MoeCatStoreProvider` / `LaunchGate` / `registerLaunchGuard` / `registerSlice`、真实 `auth/` 会话模块与 `LoginScreen`、真实 Navigator、`react-test-renderer`；`global.fetch` / `WebSocket` 用 spy 监测零调用；jest fake timers 只拨倒计时时钟（会话逻辑真跑）
- 断言（8 组）：① 冷启动只渲染登录界面：4 主入口、主页面内容与导航容器渲染次数均为 0，`+86` / 协议文案 / 登录按钮 / 第三方入口齐备且无注册跳转控件（AC-42/AC-47）；② 四类非法输入分别触发提交 → 提示与 `AuthResult.reason` 一一对应、会话快照不变、登录按钮始终可点（AC-43）；③ 含分隔符手机号按去分隔符后 11 位通过校验（AC-43）；④ 点发送 → 倒计时 60→0、期间按钮禁用且重复点击不重置、归零后可重发并重置（AC-44）；⑤ 合法提交 → 会话分区为已登录（脱敏手机号 + 登录时刻 + `registered:true`），第二次相同手机号登录后注册事实计数仍为 1（AC-45）；⑥ 会话写入后守卫重求值、主界面挂载且首页选中、`Login` 未入任何栈、冷启动重放恒回登录界面（AC-47）；⑦ 两个不同读取位置拿到同一份登录态，静态断言「会话分区写入点 = 1」「页面内登录态存储键/副本 = 0」（AC-46）；⑧ 三个第三方入口触发后仅给占位提示、会话不变、网络桩调用 0；静态断言界面目录内用户可见文案字面量与未声明色值字面量各为 0（AC-48/AC-49）
- 为什么单元测试抓不到：会话模块单测、守卫单测、登录表单单测各自可全绿；但「登录后导航容器到底挂没挂」「守卫是否订阅了分区变化」「登录成功是不是被页面自持的第二份标记顶掉」「`Login` 是否被误注册进某个栈」「倒计时跨卸载是否泄漏定时器」——都只在真实 `App → Store → LaunchGate → LoginScreen → Navigator` 全链路装配下暴露；尤其「分区写完但守卫不重求值」会让所有单测全绿而生产永远停在登录页，与既有 IT 反模式（跨容器协作链被桩掉）同源
- 装配同构声明：断言⑥跨**组件装配链**与**分区共享单例**两个维度——必须真渲染 `App → MoeCatStoreProvider → LaunchGate → LoginScreen`（守卫未通过）与 `… → NavigationContainer`（通过后）两段，**不得**桩掉 `LaunchGate`、不得由测试直接 `store.write('session')` 喂值来模拟登录成功、不得用局部 state 顶替导航容器；分区与守卫均走生产同一注册入口，会话写入必须由登录页真实 `onPress` 触发 `signIn`。平台维度（Apple 入口可见性）以显式平台取值注入，不拍平成单一平台。

### IP-11 真实服务端通道联调（统一请求封装 → 真实端点 + 真实 WS 推送） ｜ P1 ｜ `MoeCatRealServerIT`

- 链路：`createChannel('net', 真实参数)`（`http.baseUrl` 指向真实 `server.http_port=8003`、`ws.url` 指向 `/xiaozhi/app/ws`，server 份 §3.1/§5）→ `comm.request` 发 `POST /xiaozhi/user/login`（真实账号）→ 统一响应体 `{ok:true, data:{token,user}}` → push 通道连接 → 发送认证帧 `{"t":"auth","d":{"token":<JWT>}}` → 服务端开始推业务帧 → `subscribe` 收到 `{t:'evt',n,s,d}` 帧 → 解码单点 `frame.ts` → 登记事件消费者收到事件 ｜ [← 20261104_moecat-server-channel]
- 真实依赖：真实 `xiaozhi-esp32-server`（aiohttp 8003，`t_users`/`t_devices` 可用）；真实 JWT（login 签发，`auth.jwt_secret`）；jest 环境真实 `fetch` / `WebSocket`（本 IT 是全组件唯一允许真实网络的 IT，数据卫生条款对本 IT 豁免、但测试账号须用可重置的专用账号）
- 断言（6 组）：① login 成功响应为统一响应体且 `ok===true`、`data.token` 非空（AC-41 + server 份 §2.2）；② 错误密码登录响应 `{ok:false, code:'UNAUTHORIZED'}` 且统一封装不 reject（AC-41 + server 份 §4.1）；③ 重复用户名注册响应 `code:'CONFLICT'`（server 份 §4.1，已核对 `register.py` 三类冲突归类）；④ WS 连接建立后 5s 内不发认证帧 → 服务端断开（server 份 §3.1 认证超时）；⑤ 认证通过后收到的首帧为 `{t:'evt',n,s,d}` 且 `s` 从小值起单调递增、`d.deviceId` 取值落在该用户 `t_devices` 集合内（server 份 §3.2/§3.3）；⑥ 认证前服务端零业务帧下发、心跳 `t:'ping'` 无回显帧（server 份 §3.1/§3.4）
- 为什么单元测试抓不到：统一响应体的真实形状、JWT 签发-校验闭环、认证超时断开、序号单调性、设备标识与绑定表的一致性，都只在真实服务端下可观测——假 socket/fetch 桩只能验形状规则，验不出服务端真实产出义务（server 份 §3.2「服务端侧产出缺陷」的镜像断言）
- 执行：环境不具备时 `it.skip` 登记（SKIPPED(env)），CONVERGE 闸门前必须实跑一次；执行策略同 §执行策略（命名带 `IP-11`、断言注明 AC 号与 server 份节号）
- **实跑记录（2026-11-06，用户纠偏「要求做」后解除「本期不做」）**：测试类 `__tests__/it/MoeCatRealServerIT.test.tsx`（专用 `jest.it.config.cjs` / `@jest-environment node` 提供真实 `fetch` 与 `WebSocket`），7 组用例对**真实** `xiaozhi-esp32-server` 全绿。服务端真实端点 `GET /xiaozhi/app/ws` 落 `core/api/app_ws_handler.py`（首帧认证 / 认证超时 / 活性超时 / 心跳不回显 / 重连快照）并经 `core/http_server.py` 注册；dev 启动脚本 `scripts/dev_app_server.py` 复用真实 `UserHandler` + app 通道处理器，以内存配置运行、使用**仓外独立库** `/tmp/moecat_dev.db` 种子专用账号与绑定设备（不污染被跟踪的 `data/xiaozhi.db`），端口 8013 以避开既有 8003 上游服务。复跑命令：`MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:8013 MOECAT_REAL_SERVER_AUTH_TIMEOUT_MS=2500 npx jest --config jest.it.config.cjs --runInBand --forceExit`；未设环境变量时仍按 SKIPPED(env) 跳过。配套 Python 端到端校验 `scripts/verify_app_ws.py`。
- 断言②实现注记：冻结契约为「手机号 + 任意 6 位验证码」登录，无「错误密码 / UNAUTHORIZED」语义；实跑以「缺 `code` → 统一失败响应体 `ok:false` + `code` 字符串且 `comm.request` 不 reject」覆盖 AC-41 统一封装本质，`UNAUTHORIZED` 由服务端 `test_auth_middleware_it.py` 既有 IT 覆盖；断言③ `CONFLICT` 经 `core/user/register.py` 返回结构化 `code` + `handle_register` 映射落地（21 项服务端契约测试全绿）。

### IP-12 登录态 → 通信通道带 token 建连 ｜ P1 ｜ `MoeCatAuthWsIT`

- 链路：`signIn`（写状态中心 `session` 分区 token）→ `getAuthToken()` 动态读 token（登录态单一真源）→ `createPushChannel` → 注入假 `WebSocket` → `onopen` 发首帧 `{"t":"auth","d":{"token"}}`；**未登录（token 空）时不建立推送通道** ｜ [← `20261103_moecat-auth` + `20261104_moecat-server-channel`]
- 真实依赖：真实 `auth/`（signIn 写 session + `syncPushChannel` 在登录/水合后 `startPush`、退登后 `stopPush`）/ 真实 `store/`（session 分区单一真源）/ 真实 `comm/channel/push.ts`（动态 `getAuthToken()` 读取、token 空不建连 fail-closed、token 非空 `onopen` 发首帧）+ 注入假 `global.WebSocket`（可控收发、零真实网络）；`global.fetch` / `WebSocket` 用 spy 监测零真实调用（AC-23）
- 断言（3 组）：① 登录成功后从 `session` 分区读到的 token 与登录态一致（AC-46 登录态单一真源），用该 token 装配通道 → `onopen` 首帧为 `auth` 且 `d.token` 等于该 token（前端注入正确，填补 IP-10 登录链路与 IP-8/IP-11 通信链路交界）；② 未登录（`session` 无 token）时**不建立推送通道**（`new WebSocket` 不被实例化、状态 `idle`、无首帧、无重连循环——源头消除服务端「认证超时未认证」重连刷屏，对应用户实见的 vite `ws proxy error` 刷屏）；③ 网络 spy 调用数为 0（AC-23 通道内网络）
- 为什么单元测试抓不到：`push.ts` 单测（`__tests__/moecat/push.test.ts`）可验「带 token 发车」，但「登录态 → 通道」的装配链——token 是否真从 `session` 流向通道装配参数——只有跨单元串联才暴露；单测各自绿而前端漏注入 token 时，IP-10 验登录、IP-8 验通道、唯独这条交界无人接住（即用户实见的「认证超时未认证」盲区）
- 装配同构声明：token 经生产 `signIn` + 状态中心 `session` 分区取得，通道装配入参 `ws.authToken` 取该值（仅作装配形态证据；实际发车由 `getAuthToken()` 运行时动态读取，登录态单一真源）；不得由测试直接写死 token 绕过登录链路（否则本 IT 失去意义）；`global.WebSocket` 注入假 socket 仅控时序、不改变被测维度
- 运行时不变量（2026-11-08 增补，用户决策「未登录不需要推送通道」）：① `push.connect` 内部 `getAuthToken()` 为空则不 `new WebSocket`（不建连、不触发重连循环）；② 登录态→通道的联动由 `auth/index.ts` 的 `syncPushChannel()` 在 `signIn` 成功 / 水合恢复登录态后 `startPush()`、在 `signOut` 后 `stopPush()` 显式驱动（方案B，登录后自动建连、未登录/退登后停止，并覆盖水合恢复边界）；③ `push.connect` 加重入保护（`connecting`/`ready` 态不重复建连），消除登录后二次 `start` 的重复建连；④ `comm.ts` 暴露 `startPush()/stopPush()` 封装，换装配只改 comm 一处。受影响 AC-46（登录态单一真源）、AC-32（WS 通道拓扑）、AC-23（通道内网络）。

## 本期不做与执行策略

### 本期不做

| 不做的场景 | 原因 | 什么条件下做 |
|---|---|---|
| iOS 与 Android 真机构建与实跑 | WSL 不能构建 iOS；Android 工具链环境未验 | ⑥ 用户验收阶段或 CI 具备 macOS / Android 环境时 |
| Vite 打包产物的浏览器级联调 | 需要真实构建 + 浏览器，成本高且不稳定；与 IP-3 解析链不重叠 | IP-3 断言在 Metro 与 Vite 之间出现解析形态漂移时升级（`npm run web:build` + 产物资源清单断言） |
| 真实服务端通道联调（上行真实端点 + 下行真实 WS 推送） | 需真实服务端运行环境（`xiaozhi-esp32-server` 于 8003 + 可注册测试账号）；本组件不绑定端点与凭据（INV-8），真实参数由 server 份定稿注入 | server 份 `xiaozhi-esp32-server-api.md` **已定稿冻结**（2026-11-04，CHK-11②③/CHK-18/CHK-19/DEC-9 与定稿轮五项闭环）；**IP-11 / IT-11（`MoeCatRealServerIT`）已登记**（见上），环境具备时必跑（SKIPPED(env) 模式）；IP-8 的设备直连扫描与推送帧解码断言不依赖真实服务端，本期必跑 **→〔2026-11-06 第 14 轮用户纠偏〕本行「本期不做」状态解除：IP-11 已对真实服务端实跑 7/7 全绿，详见 IP-11 实跑记录** |
| 字体文件加载路径（原生注册 / Web `@font-face`） | **DEC-3 已定稿**（候选 B：Fredoka 本地化 + 中文系统字体） | 字体断言已并入 IP-4 断言⑥（`fontDisplay` 指向本地化 Fredoka 注册名 + 字体资源文件可解析，AC-13）；Web `@font-face` 归 `quickstart.md` 手验；真机字体重渲染归 ⑥ UAT |
| 真实短信 / 账号接口与服务端鉴权联调 | 本条为零真实后端的本地校验；服务端 app 侧响应体改造未闭环（CHK-19），且真实短信/账号体系另立需求 | 接口需求立项并定稿后，新增对应 IT（届时 `signIn` 内部实现可替换而页面与守卫零改动，SC-7） |
| 具体图片/请求/事件/令牌取值的内容正确性 | 属归属需求，本条只验机制（统一请求封装/统一响应体/推送帧的**边界约定与扫描手段**，不含具体请求语义，第 7 轮） | 各屏需求交付时在其 IT 中断言自己的请求与登记项 |
| 具体语种清单与译文内容正确性 | 属归属需求（语种清单归 `20261102_moecat-me`，各屏文案归各屏）；本条只验机制（键集/取值分离、统一取用入口、回落链、语言状态单一真源） | 各屏需求交付时在其 IT 中断言自己的文案键与译文 |

### 执行策略

- **命令**：`npx jest --testPathPattern='__tests__/it/' --runInBand`（`quickstart.md` §2 同源）。
- **命名**：文件 `*IT.test.tsx`；用例名带 `IP-n`（可 `grep 'IP-2'` 定位），断言内注明 AC 号。
- **跳过 ≠ 通过**：外部依赖不可达（如 Vite 产物、真机）用 `it.skip` 并在此处登记，交付报告必须写"跳过 N 条 + 原因"；CONVERGE 闸门前必须实跑过一次。
- **数据卫生**：本组件无业务库、无外部数据；IT 全程不写盘（除 jest 既有缓存）、不发真实网络（`fetch`/`WebSocket` spy 断言为 0 或走假 socket）、不依赖真实时间流逝（fake timers）。
- **装配要求**：任一 IT 不得以"测试自造的假值直喂消费方"替代真实中间容器；违反者该 IT 结论视为无效。

## 子工程：xiaozhi-esp32-moecat-header 增量（2026-11-10）

> 本节的 IP-13 / IP-14 属 `20261110_moecat-header` 设计态增量，随本需求 SPEC 设计出口卡点一并冻结。

### IP-13 注册声明 → 统一外壳 → 屏内容 → 返回 ｜ P1 ｜ 【装配链档·真实导航装配】 `MoeCatHeaderIT`

- 链路：`registry.ts` 的 `titleKey` / `header` → `MoeCatApp.tsx` 的 `Stack.Screen` 包装 `ScreenShell` → 头部 Text 经 `t()` 取值 / 返回 Pressable 调 `goBack()` → 屏内容区 ｜ [← 20261110_moecat-header]
- 真实依赖：真实 `@react-navigation` 装配（NavigationContainer + 4 Stack，非手写桩）、真实 `registry.ts`、真实 `ScreenShell`、真实 `i18n/locales`、`react-test-renderer`
- 断言（7 组）：① 遍历 `MOECAT_SCREENS` 中 `header !== 'none'` 的 20 屏逐一真渲染，框架头部节点计数各恰 1；② `header === 'none'` 的 5 屏框架头部节点与外壳包装层计数均为 0；③ `title-back` 屏返回按钮存在、`title-only` 屏返回按钮不存在；④ 两种语言取值下标题文本分别等于各自译文；⑤ 文案键缺失时显示键名兜底且渲染不为空、回落记录可观察；⑥ 静态扫描套外壳屏目录内自绘返回控件 / 标题栏命中 0（不套外壳屏按归属需求原样保留、不计违规）；⑦ 新增一条 `header='none'` 与一条 `title-back` 注册行分别断言「不套 / 套外壳」（断言 7 组）
- 为什么单元测试抓不到：注册项、包装层、文案取用入口、导航装配分处四处；各自单测全绿，但「注册了却没被外壳包」「外壳取了硬编码标题而非文案键」「屏内又自绘一份头部」只在真实装配下暴露；AC-50 的「恰好一个头部」必须真渲染中间容器才能判
- 装配同构声明：断言①跨**组件装配链**维度——必须真渲染 `MoeCatApp`（Store → Gate → Comm → NavigationContainer → Stack → ScreenShell → 屏组件），**不得**桩掉 NavigationContainer、不得把 `ScreenShell` 换成测试替身、不得由测试直接把 `titleKey` 喂给头部 Text；至少一条缝真渲染中间容器并断言消费方实际收到的标题与返回动作。不拍平。

### IP-14 框架返回按钮 ↔ 系统返回键 ↔ 导航栈 ｜ P1 ｜ 【装配链档·真实导航装配】 `MoeCatHeaderBackIT`

- 链路：点 `ScreenShell` 返回按钮 → `goBack()` → 导航栈弹一层；Android 平台取值下 `registerAndroidBackHandler()` → `navRef` → 同一导航栈 ｜ [← 20261110_moecat-header]
- 真实依赖：真实导航装配与 `react-test-renderer`、平台取值按生产口径注入、网络桩记录调用数
- 断言（5 组）：① 子页点框架返回按钮后屏 id 回到上一屏、栈深减一且页内状态保持；② 子页触发系统返回后屏 id 与①一致；③ 栈根主入口两种触发都不弹空、不出现空白页；④ 非首页主入口系统返回回到首页、首页系统返回触发退出回调（AC-33 不退化）；⑤ 两类触发的网络桩调用记录均为 0（断言 5 组）
- 为什么单元测试抓不到：`goBack()` 与 Android 返回监听各自单测可绿，但「两者是否作用于同一栈、栈根是否一致地不弹空」只有把外壳按钮、返回监听与真实导航状态机串起来才暴露；AC-33 既有单测只验监听函数返回值，未验真实栈变化
- 装配同构声明：断言②/④跨**组件装配链**维度——测试须真渲染根装配并注册真实的 `registerAndroidBackHandler()`，不得用自造 `navRef` 桩替代导航状态机；平台取值维度按生产同一注入口径，不拍平。
- 回填测试类（③ IMPLEMENT 已落地，2026-11-11 实跑）：`__tests__/it/MoeCatHeaderIT.test.tsx`（IP-13 七组断言：①21 屏逐一真渲染各恰 1 头部 ②5 none 屏零外壳节点 ③title-back 返回钮在 / title-only 注入负例不在 ④双语标题取值 ⑤缺键键名兜底 + 回落记录 ⑥S-10① 静态扫描 ⑦注入注册行按 header 定套壳）+ `__tests__/it/MoeCatHeaderBackIT.test.tsx`（IP-14 五组断言：①外壳返回钮弹栈 ②系统返回委托契约 + 同栈驱动 ③栈根不弹空 ④非首页回首页/首页退出 ⑤零网络调用）；单元测试 `__tests__/moecat/header-shell.test.tsx`（AC-50/51/53 名带 AC 号）。计数断言走 `toJSON()` 宿主真树（`root.root.findAll` 对组件边界的宿主节点双计，见测试内注记）。

## 变更记录

- `20261117_sleep-converge-real` **sleep 组件回流：IP-13 计数回退（CHK-1 定稿）**（2026-11-17）：`SleepTheme` 子屏随睡眠档位收敛删除（用户拍板「连入口一起删除」），注册表 26→25 项、套外壳 21→20 屏，IP-13 矩阵行与断言① 计数同步回退；IT-13 已于 2026-11-17 随该需求实现期重跑：断言①~⑤⑦ PASS（22 屏逐一真渲染恰 1 头部），⑥ 为主干既有失败（DeviceDetailScreen 注释命中自绘扫描，属 device 域在途欠账、非本需求引入，不弱化不代修）；2026-11-11 PASS 记录按删除前口径留档。（受影响 AC-50, AC-52, AC-53）
- `20261110_moecat-header` **定稿轮（2026-11-10，用户 CHK-26/27 答复）**：IP-13 矩阵行与断言按「21 屏套外壳 / 5 屏不套外壳」回写，断言 6→7 组（新增 `header='none'` 与 `title-back` 注册行负例、静态扫描范围收窄到套外壳屏）；IP-14 的两种返回触发口径不变、AC-33 判据零变更；缺口数仍为 0。（受影响 AC-50, AC-52, AC-53, AC-54）
- `20261110_moecat-header` **新增 IP-13 / IT-13（`MoeCatHeaderIT`）与 IP-14 / IT-14（`MoeCatHeaderBackIT`）**（`TC-CHA-02`，`pending-impl-sync`，`batchId=20261110-spec-01`）：矩阵新增两行、缺口数 12→14 仍为 0；IP-14 顺带补齐 AC-33 长期缺 IT 的既有缺口（CHK-30 已按推荐裁定保留）。（受影响 AC-33, AC-50, AC-51, AC-52, AC-53, AC-54）
- `20261102_moecat-shell` **第 12 轮定稿冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）：IP-4 断言 5→6 组——**新增⑥字体令牌落地**（DEC-3 已定稿：Fredoka 本地化 + 中文系统字体，AC-13）；「本期不做」字体行改为已定稿引用（受影响 AC-13）。
- `20261103_moecat-auth` **新增 IP-10 / IT-10（`MoeCatAuthIT`）**：矩阵新增登录支线一行、缺口数 9→10 仍为 0、缺口说明补第 10 轮；header 改「归属需求条目按跨单元链路验收」；「本份测什么」补登录支线、「不测什么」把登录界面行为改为**已由 IP-10 接住**、新增「真实短信/账号联调不做」；「本期不做」表把「登录界面与本地登录会话」行替换为「真实短信/账号接口与服务端鉴权联调」；新增 IP-10 五要素（链路 / 真实依赖 / 8 组断言 / 单测抓不到的理由 / 装配同构声明）（受影响 AC-42~AC-49, INV-13）。
- `20261102_moecat-shell` 首轮建立 IP-1~IP-6（受影响 AC-1~AC-26）。
- `20261102_moecat-shell` 按用户 2026-11-03 纠偏：IP-1 断言④改 21 屏、IP-6 改为「登录门槛 + 根入口唯一性」（受影响 AC-24, AC-25, AC-26, AC-27, AC-28, AC-29）。
- `20261102_moecat-shell` 按用户 2026-11-03② 纠偏（机制与内容分层）：IP-2 改「通信层 → 结构中心」链路（删模拟应答）、IP-3 改「注册表登记 → 真实图片 → 缺项占位」（删 21 项断言）、IP-4 改为键集/取值表分离（删具体色值断言）、IP-5 改三种适配器对比 + `ws` 重连断言、IP-6 改为守卫链机制（删登录界面断言，改测试守卫）、新增 IP-7 状态中心；矩阵缺口仍为 0（受影响 AC-10, AC-11, AC-14, AC-19, AC-20, AC-21, AC-22, AC-23, AC-24, AC-25, AC-26, AC-27, AC-28, AC-29, AC-30, AC-31, AC-32）。
- `20261102_moecat-shell` 按用户 2026-11-04 纠偏（对话对象与拓扑）：IP-2 链路改走 `channel.request`、断言改统一帧 `t/n/s/d` 形态并新增超时断言（8→9 组）；IP-5 由三档适配器对比改为**两档通道对比**（`sim`/`net`，4→5 组，测试类改名 `MoeCatChannelSwapIT`）；**新增 IP-8 / IT-8（`MoeCatChannelIT`）**接住 AC-34（零设备直连/写入入口唯一）与 AC-35（统一帧跨通道一致/解码与登记单点）；「本期不做」的轮询/真实 WS 行改为「服务端 app 通道待建」（指向 `20261104_moecat-server-channel` / CHK-11）；集成点 7→8，**缺口仍为 0**（受影响 AC-19, AC-22, AC-23, AC-30, AC-32, AC-34, AC-35）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 5 轮纠偏（页面交互形态去指令化）：header 与「本份测什么」补**页面↔动作层分界**；矩阵 IP-2 单元 A 改为「页面（事件处理器）↔ 动作模块 ↔ …」并以动作函数签名作耦合、IP-5 加入动作层一环、IP-8 扫描面扩展为含页面零命令字面量；**IP-2 改名与链路重写**（触发从 `onPress` 开始、测试侧自建动作模块、`t==='req'`、合并窗口共享同一应答、`droppedRequests`、断言 9→10 组新增⑩页面对通信零感知）；IP-5 断言①改「请求名」、断言③⑤加动作模块不改动口径；IP-7 断言⑥补「空 `actions/` 目录零动作」；**IP-8 断言 6→7 组**（新增⑦页面零命令字面量 + 动作层边界 + `actions/` 无文件）；「本期不做」内容正确性行补动作本体归因；**缺口仍为 0**（新增 AC-36 由 IP-2 + IP-8 接住）（受影响 AC-19, AC-22, AC-23, AC-30, AC-31, AC-34, AC-35, **AC-36**）。
- `20261104_moecat-i18n` 新增 **IP-9 / IT-9（`MoeCatI18nIT`）**：接住 **AC-37~AC-40**（键集与取值表分离 + 统一取用入口 + 零预置语种译文；运行时切换即生效且跨屏一致；回落链可观察且最终显示键名；语言状态单一真源）；「本份测什么」补**文案取用与语言切换支线**；「本期不做」新增「具体语种清单与译文内容正确性」行；集成点 8→9，**缺口仍为 0**（受影响 AC-37, AC-38, AC-39, AC-40）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 7 轮纠偏（上行不套统一帧、无动作层、统一响应体）：header 删「具体动作函数」；「本份测什么」改两层（页面 → 统一请求封装 → 通道）、零感知口径改「页面直接调封装」、一致性口径改「WS 推送帧单点解码 + 统一响应体」；矩阵 IP-2/IP-5/IP-8 删动作模块环节；**IP-2 改名与链路重写**（`onPress` → 直接 `comm.request(实际参数)` → 防抖 → sim 回环统一响应体；断言重写：删 ①seq/⑦`droppedRequests`/动作函数措辞，新增 ②成功态/③失败态响应体（不 reject，AC-41）、⑩改「页面直接调封装、零帧/通道感知」；仍 10 组）；IP-5 断言①②⑤改「请求方法与路径」与页面零改动；IP-7 断言⑥删空 `actions/`；**IP-8 改名**（统一帧跨通道一致 → WS 推送帧单点解码 + 统一响应体）、断言④改解码/解包单点、断言⑥删 `request` 字面量禁令、断言⑦改「帧/通道两类字面量 + 封装命中不算违规」并删 `actions/` 无文件断言；「本期不做」删动作本体归因；**缺口仍为 0**（新增 AC-41 由 IP-2 + IP-8 接住）（受影响 AC-17, AC-18, AC-19, AC-22, AC-23, AC-30, AC-31, AC-34, AC-35, **AC-36**, **AC-41**）。
- `20261104_moecat-server-channel` server 份定稿冻结后新增 **IP-11 / IT-11（`MoeCatRealServerIT`）**：接住真实服务端通道联调（上行真实端点统一响应体 AC-41 + 下行真实 WS 推送帧/首帧认证/设备绑定，server 份 §2/§3/§4）；「本期不做」真实服务端联调行改为「IP-11 已登记、环境具备时必跑」；集成点 10→11，**缺口仍为 0**（受影响 AC-32, AC-41；真实服务端义务断言注明 server 份节号）。
- 2026-11-06 [用户纠偏→需求/实现] **第 14 轮（冻结后增量，`pending-impl-sync`，待复评）**：用户裁定「『真实服务端通道联调（上行真实端点 + 下行真实 WS 推送）』要求做」「要求做，至少支持英文、中文两种」。

- 2026-11-08 [用户纠偏→设计] **新增 IP-12 / IT-12（`MoeCatAuthWsIT`）**：接住「登录态（session 分区 token）→ 通信通道（push.ts）带 token 建连 → 首帧携带 token」——填补 IP-10 登录链路与 IP-8/IP-11 通信链路之间的交界空白（对应 AC-46 登录态单一真源 + AC-32 WS 通道装配首帧认证 + AC-23 通道内网络）；同时补登 2026-11-06 已实跑却漏列矩阵行的 IP-11（矩阵缺口数 10→12 仍为 0）；`push.ts` 纯单测（`__tests__/moecat/push.test.ts`，AC-32/AC-23 派生）按 spec 规则不进 IT 矩阵（受影响 AC-32, AC-23, AC-46）。

- 2026-11-08 [用户纠偏→设计] **IP-10 对齐实际落地（拆 4 文件）**：原单一 `MoeCatAuthIT` 未实现，登录链路实际由 `MoeCatAuthLoginIT`/`MoeCatAuthSessionIT`/`MoeCatAuthTokenIT`/`MoeCatAuthAssemblyIT` 4 个 IT 文件分担落地；矩阵 IT 列与 IP-10 标题已对齐，并新增「落地现状 + 编号澄清 + 落地文件映射」段。发现并标注两处历史漂移：① 4 文件内部自编号 IP-1/2/3/ASM 与矩阵 IP-1~3（Nav/Comm/Assets）冲突；② 4 文件自述 AC（AC-2/4/5/6/7/8/11）与 IP-10 详述早先引用 AC-42~49 编号漂移（AC 重编号遗留）；以代码文件自述为准，AC 编号统一待后续单独处理。① **IP-11 解除「本期不做」并实跑**：落地 `MoeCatRealServerIT`（7 组断言，真实服务端 7/7 全绿）、服务端真实 `/xiaozhi/app/ws` 端点与 dev 启动脚本，补齐 `register.py` 的 `CONFLICT` 结构化 `code`（21 项服务端契约测试全绿）；「本期不做」表行与 IP-11「执行」行已回写实跑记录与命令；集成点数量不变（11），**缺口仍为 0**。② **多语言至少中英双语 + 切换入口**：`locales/zh.ts`/`en.ts` 已有完整译文，`me/i18n-entries.ts` 新增 `lang.*` 键并入 `i18n/schema.ts`，`locales/register.ts` 新增 `listLocales()`，`me/LangScreen.tsx` 实现 `Lang` 屏并经 `nav/registry.ts` 接线；新增 `MoeCatLangIT`（3 组断言全绿）验默认中文装配、入口可见中英、点击切换运行时重渲染；IT-9 既有 7 组与移动端全量回归（41 套件 / 242 用例）不降。本轮为**冻结后增量**，只解除状态与补登记，未改 F-1~F-9 判据、未改四份冻结技术契约。

- 2026-11-08 [用户纠偏→实现] **未登录抑制推送通道（消除 vite ws proxy error 刷屏根因）**：用户实见「启动/访问首页 vite ws proxy error 刷屏」根因——生产装配期未登录即 `installChannel('net')`→`push.start()`，而 `push.ts` 用创建时闭包快照 `authToken`、未登录空 token 时仍建连但不发卡，后端 fail-closed 关连、退避重连循环刷屏。修复：① `push.ts` 改为动态 `getAuthToken()` 读取、token 空时不建连（fail-closed 源头消除）、`connect` 加重入保护；② `comm.ts` 暴露 `startPush()/stopPush()`；③ `auth/index.ts` 新增 `syncPushChannel()` 在 `signIn` 成功 / 水合恢复登录态后 `startPush()`、`signOut` 后 `stopPush()`（方案B，登录后自动建连、未登录/退登后停止，并覆盖水合恢复边界）。测试同步：`__tests__/moecat/push.test.ts` 改为 mock `getAuthToken`、新增「未登录不建连」「登录后动态建连」用例；`MoeCatAuthWsIT` 用例② 升级为「未登录不建连」；`MoeCatChannelSwapIT`（IP-5④）与 `MoeCatSleepRealChannelIT`（AC-1）补登录态前提以验证「登录态下 net 通道建连」。全量回归（stash 双重验证）确认：除 pre-existing 的 `nav.test`/`MoeCatNavIT`/`DeviceApiIT`（导航/设备逻辑 + 异步泄漏，与本次无关）外无新增失败。本次只动运行时与测试，未改 spec 判据；建议回流 `spec.md` 新增 INV「未登录不建立推送通道」。

- 2026-11-14 [用户裁定→设计] **旧入口物理删除收口（`TC-CHA-16`，不立需求台账，用户直接拍板）**：矩阵 IP-6 单元与目的改「旧入口擦除守卫（node:fs）」；IP-6 五要素改写——断言⑥改「旧入口专属文案回流哨兵集合命中 0」、断言⑦由「旧文件全部存在（AC-25 保留口径）」翻转为「旧入口文件全部不存在（AC-25 擦除口径）」；`MoeCatEntryIT` 同步改写（⑦ 断言 `existsSync` 全为 false，覆盖 11 旧屏 + `NekoAvatar` + `src/services/` 两文件 + `src/theme.ts` + 5 个旧测试文件）。（受影响 AC-24, AC-25, AC-26）

## 20261202_device-info-align 第二轮增量：OTA/维护状态推送帧（batchId 20261202_device-info-align-03，7a 通过）

- 集成点：服务端转发推送帧（`n="ota"`，载荷含 device_id/kind/status）→ 机制层推送事件登记校验 → `device` 分区 `upgrade` 字段组合并写入 → 页面经分区订阅感知（消费方 `moecat-device` IT-20）。
- 断言：登记的 `ota` 事件帧校验通过并写入分区、`device_id` 与分区当前设备不一致整帧丢弃（归属过滤）、未登记帧名整帧丢弃、载荷缺字段不出分区写入——断言 ≥4 条（jest，机制层真装配）。
- 为什么单元测试抓不到：推送帧解码→登记校验→分区写入横跨 comm 与 launch/store 真实装配链。
- 装配同构声明：推送帧经真实 `comm/push` 解码路径注入，不走测试专用旁路。
- 变更记录：`20261202_device-info-align/TC-CHA-02（本组件）`｜状态 `pending-sync`｜对端同步：本组件 `xiaozhi-esp32-mobile-api.md` 第二轮增量节、`checklists.md` 分节；跨组件 `moecat-device`（F-CHA-09）、`ota`（F-CHA-01）、`device-reset`（F-CHA-01）。
