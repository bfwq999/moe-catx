# 集成测试设计：moecat-home（跨单元集成测试）

> 子工程分节：第 3 轮起本组件涉及 `xiaozhi-esp32-mobile` / `xiaozhi-esp32-server` / `xiaozhi-esp32-embedded2` 三端；IP-1~IP-4 归 mobile 分节，IP-5 为跨端链（见 `## 子工程：跨端`）。
> 本份只回答**这些单元接起来之后还对不对**；单元测试不在此登记（一律从 `spec.md` 的 AC 派生、测试名带 AC 号）。
> 机制层集成点（帧单点解码 / 统一响应体 / 守卫链 / 通道可插拔等）**单点**在 `specs/specs/moecat-app/specify/integration-test.md`（IP-1~IP-11 已登记，机制判据本组件不重复验收）；本份只验**首页屏级跨单元链路**（分区消费 / 搬运模块 / 屏级交互 / 形态分支）。

## 分工与边界

- **单元测试**：从本组件 `spec.md` 每条 AC 派生（`grep 'AC-9'` 可定位）；档位纯函数边界（AC-9）、未知态判定、事件映射等单模块分支归单测。
- **本份测什么**：① 推送帧 → 机制层 `device` 分区 → 首页五类元素的**屏级消费链**；② `imu`/`touch` 帧 → `events.ts` 搬运模块 → `home` 分区 → 事件条的**登记模块链**（跨页面代码、状态中心、装配三单元）；③ 互动提示文字**零交互**（渲染树无点击事件、press 后零上行零写入）＋ 用户触摸**终端设备**后的 `touch`/`state(mood)` 帧 → 事件条 / 心情卡的**上报呈现链**；④ `online` 翻转 → 形态分支 → 底部导航保持的**形态切换链**；⑤ 终端采集/上报 → 服务端转写与心情维护 → app 推送 → 首页呈现的**跨端链**（IP-5）。
- **不测什么**：机制层自身契约（归机制层 IP-1~IP-11）；界面观感与像素还原（归 ⑥ UAT）；`Expr`/`Watch`/`Pair2`/`DeviceRegister` 屏内容（归各自需求，`Pair1` 自 2026-11-07 起不再是本页目标屏）；**App 侧互动请求联调（已取消——本组件零上行请求，用户 2026-11-05 裁定）**。
- **谁跑**：③ IMPLEMENT 不跑本份；④ CONVERGE 闸门前跑一次（命令见 `quickstart.md` §2）。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
|---|---|---|---|---|
| IP-1 | `nav/registry.ts`（`Main` 接线）↔ 机制层导航容器 ↔ `HomeScreen`（五区子组件装配） | 屏注册 → 首屏挂载 → 五区同步呈现 | 本条新增，未实现 | IT-1 |
| IP-2 | 机制层推送通道（`state`/`imu`/`touch` 帧）↔ `device` 分区（机制层写）↔ `home/events.ts`（`home` 分区写）↔ `HomeScreen` 五区消费 | 两条写入入口（机制层 / 登记模块）× 两分区 × 屏级逐字段消费 | 本条新增，未实现 | IT-2 |
| IP-3 | `InteractHint`（纯 `Text`，零事件）↔ 提示文案渲染树约束 ↔ 服务端 `touch`/`state(mood)` 帧（用户触摸终端后设备上报）↔ `events.ts` / 心情卡 | 提示文字零交互（零上行 / 零分区写入）+ 触摸终端上报帧的屏级呈现链 | 本条新增，未实现 | IT-3 |
| IP-4 | `device.online` 翻转 ↔ `HomeScreen` 形态分支 ↔ `OfflineForm` ↔ 底部导航可见性 ↔ `navigateTo('Pair2')` | 形态分支切换 + 低电量豁免 + 导航保持 | 本条新增，未实现 | IT-4 |
| IP-5 | embedded2 `Poll()`/`SendTyped` ↔ server `core/handle/` 分发 + 转写映射 + 心情维护 ↔ moecat-app app WS 通道 ↔ mobile `device`/`home` 分区 | 两类上行报文 → 三事件推送帧 → 两分区写入的端到端字段一致性 | 本条新增，未实现 | IT-5 |
| IP-6 | 首页顶部设备快捷入口（本组件）↔ `moecat-device` 的 `navigateToDeviceManagement()` ↔ `devices` 台账分区 ↔ `navigateTo` | 挂载即拉取台账刷新镜像（2026-11-08 裁定，每次挂载）→ 按压 → 外部 helper 先拉服务端清单 → 按拉取后台账分发到 `DeviceDetail` / `DeviceRegister`；零分区直写 | 增量新增（`20261107_device_manage`；`20261107_home-device-entry` 改位顶部；2026-11-08 分发先拉改写），未实现 | IT-6 |
| IP-7 | server 设备 WS 连接生命周期 ↔ `moecat_home_forward.set_device_online` ↔ 进程内缓存 ↔ 绑定用户 App `state` 帧 ↔ mobile `device` 分区 | 连接层钩子驱动 `online` 事实下推 + 缓存单源（F-12/AC-38/AC-39/AC-40） | 已实现（2026-11-09 缺陷回流；上线钩子移到建连时执行） | IT-7 |
| IP-8 | `set-default` 成功 ↔ `snapshot_state(新设备)` ↔ app 重连多设备快照顺序 ↔ 机制层 `device` 分区归属过滤 ↔ `HomeScreen` 状态条 | 切换后一帧新默认设备快照 + 末帧确定性 + 非默认设备帧零写入 + 交错帧终态 | 本需求新增，未实现 | IT-8 |
| IP-9 | `OfflineForm` 重新连接点击 ↔ `home/reconnect.ts` helper（台账刷新 + app WS 重连）↔ 服务端 `push_user_snapshot` 重推 ↔ 机制层帧解码 / 归属过滤 ↔ `device` 分区 ↔ `HomeScreen` 形态分支 / busy 状态 | 点击 → 台账刷新与通道 stop/start 各恰一次 → 当前设备快照帧到达结束 busy → 按 online 收敛形态；真离线快照不臆造在线 | 本需求新增（`20261201_offline-reconnect`），测试类 `MoeCatOfflineReconnectIT` 已落 `__tests__/it/MoeCatOfflineReconnectIT.test.tsx`（5/5 passed） | IT-9 |

**缺口数：0**（9 个集成点各由 1 组 IT 接住；IP-8 由 IT-8、IP-9 由 IT-9 承接，测试类待 ③ IMPLEMENT 派生后回填）。

### IP-9 离线态重新连接 → 真实重连 → 快照收敛 ｜ P1 ｜ `MoeCatOfflineReconnectIT`（20261201_offline-reconnect 增量）

- 链路：真渲染 `HomeScreen` 离线形态 → 点击「重新连接」→ `home/reconnect.ts` helper（`syncDevicesFromServer` + `stopPush`/`startPush`）→ 服务端 app WS 认证成功重推 `state` 快照 → 机制层帧解码 / `deviceId` 归属判定写 `device` 分区 → `HomeScreen` 形态分支 + busy 状态 ｜ [← 20261201_offline-reconnect]
- 真实依赖：mobile 真装配（Store → Comm(`sim`，可观测通道调用) → Navigator → HomeScreen）；台账刷新与通道调用经生产入口 spy 观测调用次数（不桩掉 helper 逻辑）；`state` 帧一律经真实推送通道注入，不得测试直写 `device` / `home` 分区；服务端 `push_user_snapshot` 的既有语义由 IP-7 / 服务端 pytest 覆盖，本 IT 不重复验服务端内部、只验 mobile 侧「点击 → 重连 → 快照消费」链路。
- 断言（5 组）：① 离线形态点击 → 台账刷新 1 次 + 通道 `stop`/`start` 各 1 次、按钮文案切「连接中…」+ disabled（AC-45）；② 注入当前默认设备 `state{online:true}` 快照 → busy 解除、常规形态恢复、事件条流水保持（AC-46）；③ 注入当前设备 `state{online:false}` 快照 → busy 解除、如实保持离线、按钮可再点、零新增失败文案（AC-46 / CHK-2）；④ 注入非当前设备 `state` 帧 → busy 不解除、形态不变（AC-46）；⑤ busy 期间重复点击重连动作恰 1 次 + fake timers 拨到兜底时限 busy 解除、形态不变、零异常（AC-47）。
- 为什么单元测试抓不到：`OfflineForm` 单测可断言按钮文案切换与 disabled，但「点击是否真的驱动台账刷新 + 通道重连两步」「服务端快照帧经归属判定是否真到达分区并收敛形态」「非当前设备帧 / 真离线快照 / 超时兜底 / 连点防重的终态」只在真实装配 + 真实通道 + 台账镜像样本下暴露；既有 IT-4 只验帧翻转形态，零覆盖按钮重连链。
- 装配同构声明：真渲染 Store → Comm → Navigator → HomeScreen 全链（不桩父级 / 不直喂 props）；`state` 帧经真实 `sim` 推送通道注入；台账样本经 `applyServerList` 生产入口装配（currentId 指向当前设备）；超时用 fake timers 拨时钟、测毕释放。
- 变更记录：`20261201_offline-reconnect/TC-CHA-07`｜状态 `done`（IT-9 `MoeCatOfflineReconnectIT` 5/5 passed，断言按定稿口径：当前设备快照结束 busy / 真离线保持 / 非当前设备帧不结束 / 8000 ms 兜底）｜方向：用户纠偏→集成测试设计｜batchId `20261201_reconnect-b1`｜对端需求份：F-8 / AC-45~AC-47。

### IP-8 切换默认设备 → 快照重发 → 归属过滤 → 首页在线态 ｜ P1 ｜ `MoeCatDeviceSwitchOnlineIT`（20261111_device-switch-online 增量）

- 链路：真实 `DeviceDetailScreen` 切换选中 → `setDefaultDevice` → 服务端 `handle_set_default`（真实 service + 独立临时库）→ `snapshot_state(new_device_id)` → app WS 推送通道 → 机制层帧解码与 `device` 分区归属过滤 → 真实 `HomeScreen` / `StatusBar` / `OfflineForm`；App 重连另走 `push_user_snapshot` 多设备顺序 ｜ [← 20261111_device-switch-online]
- 真实依赖：server pytest 真实 handler / 内存 app 连接 / 进程内缓存 / 系统动态分配端口；mobile 真装配（真实 `comm` 通道 + 真实 `frame.ts` / `store` / `HomeScreen`），两设备（旧 offline / 新 online）样本，帧一律经真实通道注入，不得测试直写分区。
- 断言（5 组）：① 切换成功 → 恰 1 帧 `state`，`deviceId` = 新默认设备、`online = true`（AC-41）；② 注入旧设备 `state{online:false}` → `device` 分区快照不变、首页仍在线（AC-42 / `moecat-app` AC-55）；③ app 重连 → 两帧且末帧为当前默认设备，首页终态在线（AC-43）；④ 新上线 `online:true` 与旧断线 `online:false` 交错注入 → 终态仍在线（AC-43）；⑤ 切换成功但新设备快照未到达前 → 徽标「未连接」、数值 `--`、不切离线形态，快照到达后回填（AC-44）。
- 为什么单元测试抓不到：`store.write` 单测、`HomeScreen` 单测、`set_default_device` 单测各自可全绿，但「服务端是否真的补推一帧」「多设备帧的末帧归属」「写入点是否按当前默认设备过滤」「交错时序下终态」都只在真实装配 + 真实通道 + 双设备样本下暴露；既有 IT 全部单设备，无法发现末帧覆盖。
- 装配同构声明：真渲染 Store → Comm → Navigator → HomeScreen 全链（不桩父级 / 不直喂 props）；服务端不桩掉 `snapshot_state` 与连接生命周期；库用独立临时库、端口动态分配、测毕释放。
- 测试类回填（2026-11-12 IMPLEMENT 阶段 B 实落）：mobile `__tests__/it/MoeCatDeviceSwitchOnlineIT.test.tsx`（真装配 Store→Comm(sim)→Navigator→HomeScreen 全链 + 帧一律经真实 sim 推送通道注入 + `applyServerList` 生产入口装配/切换镜像，五用例 5/5 实跑通过，覆盖 IP-8①~⑤ / AC-41~AC-44 / AC-30；AC-44「尚无 state 缓存」帧形状按服务端 `_snapshot_d` 语义建模：仅 `{deviceId, bound}`）+ server pytest 段由 `tests/test_device_switch_snapshot_it.py` 承接（set-default 恰推 1 帧 / 重连快照顺序）。
- 变更记录：`20261111_device-switch-online/TC-CHA-06`｜状态 `done`｜方向：用户纠偏→集成测试设计｜batchId `20261111_switch-b1`｜对端需求份：F-13 / AC-41~AC-44。档位判定（AC-9/AC-10）为单模块纯函数 + 屏级渲染，单测从 AC 派生即可覆盖，不立独立 IP（页面 ↔ `mood.ts` 耦合随 IT-2 断言④一并覆盖）。

## 子工程：xiaozhi-esp32-mobile

### IP-1 屏接线 → 首屏装配 → 五区呈现与入口导航 ｜ P1 ｜ `MoeCatHomeScreenIT`

- 链路：真实 `MOECAT_SCREENS`（`Main` 行 `component` 接线）→ 真实导航容器（零守卫装配）→ `HomeScreen` → `StatusBar`/`MoodCard`/`InteractHint`/`EntryCards`/`EventBar` 五区 → 渲染树断言；两入口卡 `navigateTo('Expr'/'Watch')` → 返回回 `Main`（状态保持） ｜ [← 20261102_moecat-home]
- 真实依赖：真实机制层 `MoeCatApp` 装配链（Store → Gate（零守卫）→ Comm（`sim`）→ Navigator）、真实 `nav/registry.ts`、真实 `HomeScreen` 及子组件；网络桩（fetch/WebSocket spy）监测导航零调用；`react-test-renderer`
- 断言（5 组）：① 首屏渲染即 `Main`（台账空/非空均停留，无自动跳转）：状态条 / 顶部设备快捷入口 / 心情卡 / 互动提示文字（纯 `Text`，零点击事件）/ 两入口卡 / 事件条区块齐备（AC-1/AC-13/AC-6）；② 零推送冷启动：徽标「未连接」、电量与心情 `--`、事件条空态文案（AC-4）；③ 底部主导航呈现且「首页」选中（机制层 AC-4/AC-1 在本屏的存在性）；④ 台账为空（清空预置设备）进入首页 → **停留 `Main`**、顶部入口呈「添加设备」；台账非空 → 顶部入口呈当前设备名称（AC-6/AC-7）；⑤ 分别点击表情库 / 时钟表盘入口卡 → 当前屏 id 依次 `Expr`、`Watch`，各返回一次后回 `Main` 且此前分区值（心情 / 流水）保持；导航全过程网络桩调用数 0（AC-17/AC-18）
- 为什么单元测试抓不到：五区子组件各自单测可绿，但「屏是否真被接线进导航」「五区是否同屏齐备」「未知态 selector 是否覆盖全部数值元素」「入口卡是否真驱动了路由状态机并保持状态」只在真实装配下暴露
- 装配同构声明：真渲染机制层完整装配链（不桩 Navigator/Store/Comm），接线走生产 `nav/registry.ts` 行、导航断言走真实路由状态机；`OfflineForm` 此用例不挂载（`online` 未知不误切，AC-4 口径延伸）

### IP-2 推送帧 → 双分区 → 五区消费 ｜ P1 ｜ `MoeCatHomeFrameIT`

- 链路：经机制层推送通道（假 socket 注帧）→ `state` 帧：机制层写 `device` → `StatusBar`/`MoodCard`/`EntryCards` 逐字段消费；`imu`/`touch` 帧：`events.ts`（真模块、装配处已启动）写 `home` → `EventBar` 消费；未登记帧不产生任何呈现 ｜ [← 20261102_moecat-home]
- 真实依赖：真实机制层通信（`sim` 装配 + 内存假 socket 注帧）、真实 `frame.ts`/`registry.ts`/`events.ts`/`slices.ts`、真实 StoreProvider、真实 `HomeScreen` 五区；jest fake timers 只拨时钟
- 断言（7 组）：① 注入 `{battery:85}` → 仅电量变、其余保持；再注入 `{online:true}` → 两值共存（AC-2）；② 注入 `{charging:true}` → 徽标「充电中」+ 电池充电形态（AC-3）；③ 注入 `{mood:95}` → 档位四要素（标签/提示语/表情/配色）同帧切换且取值 = `moodTier(95)`（AC-10，页面 ↔ 档位函数耦合在此覆盖）；④ 注入 `touch` 帧 + `imu(action:'picked')` 帧 → 事件条两条对应文案、时间倒序、`HH:MM`（AC-19）；⑤ 顶部设备快捷入口按台账态呈现（`bound` 帧只驱动状态条徽标、不改变台账驱动的入口文案判据），其余五区不受影响（AC-6~AC-8）；⑥ 连注 7 条事件（上限 5 + 2）→ 流水恒 5 条、最旧被裁（AC-20）；⑦ 注入未登记事件名帧 → 流水与各区不变，随后正常 `touch` 帧仍生效（AC-24）
- 为什么单元测试抓不到：`events.ts` 单测 + 五区单测可各自全绿；但「`state`/`imu` 两条写入入口是否各只有一处」「搬运模块是否真在装配链上启动」「分区值是否真到达叶子元素」「逐字段增量在屏级是否保真」都只在真实通道 + 真实装配下暴露
- 装配同构声明：帧一律经真实推送通道入口注入（**不得**测试直调 `store.write('device'/'home')` 喂值）；断言①③跨装配链与分区单例两维度——真渲染 Store → Comm → Navigator → HomeScreen 全链

### IP-3 互动提示零交互链 + 触摸终端上报链 ｜ P1 ｜ `MoeCatHomeInteractIT`

- 链路：真实 `HomeScreen` → `InteractHint`（纯 `Text`）→ 渲染树 / 静态扫描断言零点击事件；对文案节点 press 尝试 → 网络桩 0 调用、分区 0 写入；另经真实推送通道注入 `touch` + `state(mood)` 帧（模拟用户按提示**触摸终端设备**）→ 事件条 / 心情卡更新 ｜ [← 20261102_moecat-home]
- 真实依赖：真实机制层装配 + `sim` 通道注帧、真实 `InteractHint`/`EventBar`/`MoodCard`/`events.ts`、网络桩（fetch/WebSocket spy 断言零真实调用）
- 断言（4 组）：① 提示文案节点存在且祖先链无 `Pressable`/`Touchable*`/`Button`、无 `onPress` 系事件属性；`src/moecat/home/` 内该文案字面量命中 0（AC-13）；② 对该节点 press → 网络桩 0 调用、分区 0 写入、心情卡 / 事件条不变、不崩溃（AC-14）；③ 注入 `state(mood)` 增量帧 → 心情卡更新、页面零本地 +1 与零 `device` 直写（静态断言两计数 0）（AC-15）；④ 注入 `touch` 帧 → 事件条新增触摸条目、全过程上行请求 0（AC-16）
- 为什么单元测试抓不到：提示文字单测可断言自身无事件属性，但「该文案是否被某个可点击祖先意外包住」「press 是否真的没触发任何封装 / 分区写入」「触摸终端后的帧是否真到达心情卡与事件条」只在真实装配 + 真实通道下暴露
- 装配同构声明：断言①②真渲染完整装配链（不桩 Navigator/Store/Comm）；断言③④帧一律经真实推送通道注入（不得测试直写分区喂值）

### IP-4 离线形态切换链 ｜ P1 ｜ `MoeCatHomeOfflineIT`

- 链路：`state` 帧 `online` 翻转 → `HomeScreen` 形态分支（单点判定）→ `OfflineForm` 挂载（插画占位 / 离线文案 / 重新配网）/ 卸载；底部导航两形态均呈现；低电量条随 `battery` 阈值与 `charging` 豁免切换；离线往返流水保持 ｜ [← 20261102_moecat-home]
- 真实依赖：真实机制层装配 + `sim` 通道注帧、真实 `HomeScreen`/`OfflineForm`/`StatusBar`、真实导航容器与 `MoeCatTabBar`
- 断言（5 组）：① `{online:false}` → 离线三元素齐备 + 底部导航仍呈现 + 当前屏仍 `Main` 栈位（AC-25）；② 点重新配网 → 当前屏 id = `Pair2`（AC-25）；③ `{online:true}` → 常规形态恢复、无重启（AC-26）；④ `{battery:19}` → 警示条 + 电池警示形态；`{battery:21}` 消失；`{battery:19, charging:true}` 不呈现（AC-27）；⑤ 离线往返前后事件条流水快照相等（AC-28）
- 为什么单元测试抓不到：形态分支单测可用局部 state 直切，但「切换是否真由帧驱动」「底部导航是否两形态保持（涉及机制层可见性判定与栈深度）」「低电量豁免的三段时序」只在真实装配下暴露
- 装配同构声明：`online` 翻转一律经真实帧注入驱动（不得用局部 state / 直接改分区模拟）；断言①跨「分区单例 + 导航容器可见性判定」两维度，真渲染完整装配链

## 子工程：跨端（embedded2 → server → mobile）

### IP-5 设备事实端到端链：采集/上报 → 受理/转写 → 推送 → 呈现 ｜ P1 ｜ `MoeCatHomeDeviceStateIT`

- 链路：板级 `Poll()`（测试设值注入 SOC/充电、触发 touch/picked/shaken）→ `main/` `SendTyped("device_state"|"device_event")` → 服务端 `core/handle/` 两分支（真转发/状态模块）→ 转写映射 + 心情累加 → 经 app WS 通道推 `state`/`imu`/`touch` 帧（`d.deviceId`）→ mobile 真装配消费 → 状态条 / 心情卡 / 事件条 ｜ [← 20261102_moecat-home]
- 真实依赖：embedded2 host 单测产物或 QEMU 抓帧（端口 5590–5599）、server pytest 桩（真实 `core/handle/` 分发 + 内存 app 连接）、mobile 真装配（`sim` 通道 + 真实 `frame.ts`/`events.ts`/`slices.ts`/`HomeScreen`）；三侧以**同一组帧样本**串联，不各自造数据
- 升级条件注记〔④ Q1，2026-06 → 2026-11-08 回流〕：原 `online=false` 真机触发依赖的设备 WS 断开钩子**已接入**（server 份 §1.8 / F-12 `set_device_online`，此前空置）；真机离线形态现可由断连事件驱动；设备上线（WS 建立）→ App 收 `state{online:true}`、断连 → `state{online:false}` 的端到端断言归 **IP-7 / IT-7**（本 IP-5 不再记为「已知边界」）。
- 断言（6 组）：① 电量/充电从采集到 `state{battery,charging}` 到状态条的字段值一致（AC-29/AC-30）；② `touch`/`picked`/`shaken` 到 `imu`/`touch` 帧到事件条文案一致、120 ms 去重（AC-31）；③ 固件上行载荷 `mood` 字面量 0、服务端 `mood+1` 钳制与去重、移动端本地 `+1` 算术 0（AC-32/INV-6）；④ 只推绑定用户、未绑定零帧（AC-33）；⑤ 重连恰一次 `state` 快照（AC-34）；⑥ 三端任一未就绪时 mobile `sim` 装配仍完成 AC-1~AC-28（AC-35）
- 为什么单元测试抓不到：三端各自单测全绿也可能字段名/事件名/载荷形状不一致（如 `deviceId` 漏带、`action` 枚举漂移、电量单位不一致），只有同一组样本贯穿三段才能证
- 装配同构声明：帧不得由测试直写分区替代；server 侧不得桩掉转写映射；embedded2 侧用真实 `SendTyped` 产物（或 QEMU 抓帧），不得手写 JSON 冒充

### IP-7 设备 WS 连接生命周期 → 状态中枢推送 ｜ P1 ｜ `MoeCatHomeConnLifecycleIT`（2026-11-08 回流 F-12 / AC-38 / AC-39 / AC-40）

- 链路：设备 WS 建立（server `core/websocket_server` 连接生命周期）→ `set_device_online(True)`（进程内缓存置 `online=true` 并向绑定用户 App 推 `state{online:true}` + 缓存已知 `battery`/`charging`/`mood`，尚无 battery 时仅 `online=true`）↔ mobile `device` 分区（`online` 字段）→ 状态条 / 离线形态分支；设备 WS 断开 → `set_device_online(False)` + 推 `state{online:false}`；app WS 建立 / 重连 → 从进程内缓存推 `state` 快照（含 `online`/`battery`/`charging`/`mood`/`bound` 已知字段，缓存无设备状态时仅带 `bound`）。
- 真实依赖：server pytest 桩（真实 `core/websocket_server` 连接建立 / 断开事件 + 内存 app 连接 + 进程内缓存）、mobile 真装配（`sim` 通道 + 真实 `frame.ts`/`slices.ts`/`HomeScreen`）；server 侧不得桩掉 `set_device_online` 与缓存读取；不得测试直写分区喂值。
- 断言（4 组）：① 设备 WS 建立 → 绑定用户 App 收到 `state{online:true}`（无 battery 时仅 `online=true`）→ 状态条由未知态切「在线」（AC-38）；② 设备 `device_state` 上报后 App 收到 `state{battery,charging}`（AC-30 / AC-40）；③ 设备 WS 断开 → App 收到 `state{online:false}` → 切离线形态 `Offline`（AC-39）；④ app WS 建立 / 重连 → 从缓存收到含 `online` 的 `state` 快照（缓存无设备状态时仅带 `bound`）；缓存建立即写 mood 初值 100——绑定设备快照恒带 `mood` 字段（互动后取累加钳制值）（AC-34 / AC-40 / AC-48，`20261203_mood-init`）。
- 测试类回填：`xiaozhi-esp32-server/tests/test_moecat_home_conn_lifecycle_it.py`（3 用例：①上线在线期间推帧 / ③断连推帧 / ④app 快照含 online+mood；2026-11-09 实跑 3/3、2026-12-03 AC-48 断言回填后续跑 3/3）。
- 装配同构声明：设备 WS 建立 / 断开走真实连接生命周期事件（不直调 `set_device_online` 模拟），帧经真实 app 推送通道注入 mobile；三侧以同一组帧样本串联。上线帧须在**设备连接仍在线期间**产生（2026-11-09 缺陷回流：钩子不得挂到长驻 `handle_connection` 返回之后）；端口由系统动态分配、库用独立临时库。

## 本期不做与执行策略

### 本期不做

| 不做的场景 | 原因 | 什么条件下做 |
|---|---|---|
| iOS / Android 真机实跑 | WSL 无法构建 iOS、Android 工具链未验 | ⑥ 用户验收或 CI 具备相应环境 |
| 像素级视觉还原 | 原型 HTML 未随工作区交付，结构性口径已定稿 | ⑥ UAT 阶段对照原型逐屏目视 |
| 心情每日衰减演示 | 按 B 默认口径由服务端维护、CHK-7 推荐本期不做真实定时 | 服务端实现衰减并推 `mood` 值即自动生效，无需前端改动 |
| 三端真机端到端联调（真 AXP2101 + 真服务端 + 真机 App） | 本期只有设计份、无实现代码；机判链路用 QEMU 测试设值 + server 桩 + mobile `sim` 装配 | 三端实现落地后按 IT-5 升级为真机联调，断言组不变 |

### 测试类回填（2026-11-06 实现交付，全部实跑通过）

| IT | 测试类（实际落盘） | 结果 |
|---|---|---|
| IT-1 | `__tests__/it/MoeCatHomeScreenIT.test.tsx`（5 用例，IP-1①~⑤；2026-11-07 起 IP-1④ 改为「台账为空自动跳 `DeviceRegister`」，其余断言补「台账非空前置」） | PASS |
| IT-2 | `__tests__/it/MoeCatHomeFrameIT.test.tsx`（8 用例，IP-2①~⑦ + AC-7 观察项；2026-11-07 起 IP-2⑤ 改为「添加设备入口已移除 + bound 帧不改台账判据」，补「台账非空前置」） | PASS |
| 单测（装配链，AC-6 前置依赖） | `src/moecat/device/__tests__/DeviceAssembly.test.ts`（2 用例：isolateModules 验证模块加载期注册 `devices` 分区 + 生产入口链连接） | PASS |
| IT-3 | `__tests__/it/MoeCatHomeInteractIT.test.tsx`（4 用例，IP-3①~④） | PASS |
| IT-4 | `__tests__/it/MoeCatHomeOfflineIT.test.tsx`（5 用例，IP-4①~⑤） | PASS |
| IT-5 | server 段 `xiaozhi-esp32-server/tests/test_moecat_home_device_state_it.py::TestMoeCatHomeDeviceStateIT`（5 用例 ip5_1~ip5_5，真实 `TextMessageProcessor` 全链）+ mobile 段 `__tests__/it/MoeCatHomeDeviceStateIT.test.tsx`（5 用例 IP-5①②③⑥ + **真实 QEMU 抓帧回放**：消费 `__tests__/fixtures/moecat-home-qemu-frames.json`（固件 SendTyped 真产物 9 帧，经冻结转写映射重放比对后注入真实通道））+ 设备段 embedded2 QEMU 抓帧（frames.log，fixture 即其逐字提取） | PASS ×3 段 |
| IT-7 | server `tests/test_moecat_home_conn_lifecycle_it.py`（IP-7①③④，真实 `websocket_server` 连接建立 / 断开事件 + 系统动态分配端口的真实 WS + 进程内缓存 + 内存 app 连接，断言在线期间即收 `state{online:true}`、断连收 `online:false`、App 重连快照含 `online`） | PASS（2026-11-09：修复前 2 failed / 1 passed，修复后 3 passed；与 AC 单测及 IT-5 合计 24 passed） |

### 执行策略

- **命令**：`npx jest --testPathPattern='__tests__/it/' --runInBand`（`quickstart.md` §2 同源；本组件 IT 与机制层 IT 同目录分文件）。
- **命名**：mobile 侧文件 `*IT.test.tsx`（`MoeCatHomeScreenIT` / `MoeCatHomeFrameIT` / `MoeCatHomeInteractIT` / `MoeCatHomeOfflineIT`）；跨端 IT-5 为 `MoeCatHomeDeviceStateIT`（server pytest + embedded2 QEMU 抓帧 + mobile jest 三段，命令见 `quickstart.md` §1）；用例名带 `IP-n`（`grep 'IP-2'` 可定位），断言内注明 AC 号。
- **跳过 ≠ 通过**：外部依赖不可达用 `it.skip` 并在此登记；CONVERGE 闸门前必须实跑一次。
- **数据卫生**：全程 `sim` 装配零真实网络（spy 断言 0）、不写盘、fake timers；不得以测试直喂分区替代真实中间容器（违反者该 IT 结论无效）。

### IP-6 首页顶部设备快捷入口 ↔ moecat-device 分发 helper ｜ P2 ｜ `MoeCatHomeDeviceEntryIT`（增量 `20261107_device_manage`；`20261107_home-device-entry` 改位）

- 链路：真实 `HomeScreen`（台账空 / 非空两态）→ 按压顶部设备快捷入口 → `navigateToDeviceManagement()`（归 `moecat-device`，spy 断言调用一次）→ 读 `devices` 台账 → `navigateTo('DeviceDetail')` / `navigateTo('DeviceRegister')`；无任何自动跳转。
- 断言组：① 台账空 → 入口呈「添加设备」（`device.add`）且停留 `Main`（无自动导航）`[AC-6/AC-36]`；② 点击 → helper 调用 1 次、当前屏 `DeviceRegister` `[AC-6/AC-37]`；③ 台账非空 → 入口呈当前设备名称 `[AC-7/AC-36]`、点击 → 当前屏 `DeviceDetail` `[AC-37]`；④ 网络桩调用数 0、`device`/`home` 分区写入数 0 `[AC-37]`；⑤ `EntryCards` 内不存在「设备管理」卡 `[AC-36]`。
- 不测什么：`moecat-device` 内部分发判定（归其 `DeviceNavIT`）；注册/详情屏内容（归其 IT-1）。

## 变更记录

- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：新增 IP-6 / IT-6（`MoeCatHomeDeviceEntryIT`）覆盖 F-11 / AC-36、AC-37；矩阵 5→6 个集成点、缺口仍 0。既有 IP-1~IP-5 / IT-1~IT-5 零改写。
- `2026-11-08` 首页设备台账真相同步（用户裁定）：IP-1 断言④/⑤ 与 IP-6 口径改写——首页挂载**每次**触发一次台账拉取（`MoeCatHomeScreenIT` 断言基线含挂载拉取；`MoeCatHomeInteractIT` IP-3④ 改「基线后零新增上行」；`MoeCatHomeScreenIT` IP-1④ 等待覆盖 120ms 合并窗口）；分发先拉后跳（原「零上行」断言废除）；挂载拉取的接口/镜像链路断言归 `moecat-device` IT-2。
- `20261102_moecat-home` 首轮建立（2026-11-05）：IP-1~IP-4 / IT-1~IT-4，集成点矩阵缺口 0；本期不做 4 项均带升级条件（受影响 AC-1~AC-28）。
- `20261102_moecat-home` 第 2 轮用户纠偏（2026-11-05）：IP-3 由「onPress → 请求 → 响应体 → 条目/回填」重写为「提示文字零交互 + 触摸终端上报帧」，断言 6 组→4 组（AC-13 改零事件属性、AC-14 改 press 后零调用零写入、AC-16 改 touch 帧驱动且上行 0）；分工与边界 / 矩阵 / 本期不做（删互动端点联调项）同步；集成点矩阵缺口仍为 0（受影响 AC-13~AC-16）。
- `20261102_moecat-home` 第 3 轮（2026-11-05，用户拍板「按 B 落盘」）：新增 `## 子工程：跨端` 与 IP-5 / IT-5（6 组断言，覆盖 AC-29~AC-35）；头部子工程分节、分工与边界、矩阵（缺口仍 0）、本期不做（增真机联调升级条件）、执行策略命名同步（受影响 AC-29~AC-35）。
- `20261102_moecat-home` 实现交付回填（2026-11-06，③ IMPLEMENT 阶段 B/C）：五条 IT 全部落地实跑——IT-1~IT-4（mobile jest，22 用例）+ IT-5 三段（server pytest 5 用例真实全链 / mobile jest 4 用例同帧样本 / embedded2 QEMU 抓帧逐字对样本）；新增「测试类回填」表；集成点矩阵缺口仍为 0。
- `20261102_moecat-home` 第 5 轮（2026-11-07，用户裁定「进入首页未绑定自动进入设备绑定界面」）：「不测什么」目标屏清单 `Pair1`→`DeviceRegister`；IP-1 断言④改为台账为空自动跳转、其余断言补「台账非空前置」（真装配 `devices` 分区）；IP-2 断言⑤改为「添加设备入口已移除 + bound 帧不改台账判据」；测试类回填表新增装配链单测 `DeviceAssembly.test.ts`（AC-6 前置依赖：模块加载期注册分区 + 生产入口链连接）。另给 `MoeCatNavIT` / `MoeCatAuthSessionIT` / `MoeCatHomeOfflineIT` / `MoeCatHomeFrameIT` 的 `beforeEach` 补「已绑定设备」装配前置（否则首页被自动引导弹走、破坏其断言前提）。受影响 AC-6/AC-7/AC-8 改写；集成点矩阵缺口仍为 0。
- `20261107_home-device-entry` 用户纠偏（2026-11-07）：撤销自动跳转——IP-1 断言①④改为「台账空/非空均停留 `Main`、顶部入口按台账二态文案」；IP-2 断言⑤措辞同步；IP-6 改位「首页顶部设备快捷入口」（断言组改二态文案 + 点击分发 + 无自动跳转 + 底部卡缺失）。
- `2026-11-08` 第 8 轮回流（用户纠偏，推翻 DEC-5 落库）：新增 IP-7 / IT-7（设备 WS 连接生命周期 → 状态中枢推送：上线推 `state{online:true}`、断连推 `state{online:false}`、App 连接从进程内缓存读含 `online`，F-12/AC-34/AC-38/AC-39/AC-40）；集成点矩阵 6→7、缺口仍 0；IP-5 升级注记更新（`online` 挂点已接入，不再记「已知边界」）；测试类回填表补 IT-7（待实现）。对端同步：spec.md / server-api.md §1.8/§3 / embedded2-api.md §1.3/§1.5/§3 / data-model.md §1/§9。
