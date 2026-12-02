# 界面设计：xiaozhi-esp32-mobile — moecat-home 首页与离线形态

## 20261201_offline-reconnect 增量：离线形态「重新连接」真实动作

- UI-P2 按钮表「重新连接」行改写：由「渐变实心钮；点击置灰『连接中…』约 2.5s 的纯前端演示态（零真实网络）」改为「渐变实心钮；点击调 `home/reconnect.ts` 语义化 helper（刷新台账 + 重连 app WS），busy 期间文案 `home.offline.reconnecting` + disabled，以当前默认设备 `state` 快照到达 / 超时兜底结束 busy，真离线如实保持离线形态」 `[AC-45~AC-47]`。
- 零新增页面 / 弹层 / 文案键 / 资源 / 色值：复用既有 `home.offline.reconnect` / `home.offline.reconnecting` 文案键与 `reconnectGradient` 令牌；`OfflineForm` 结构（双按钮行、检查面板、低电量卡）零改动，仅按钮 `onPress` 处理器与 busy 状态机改写。
- 触点对账：本次无新增交互触点（「重新连接」按钮既有，仅行为由演示改真实）；「重新配网」按钮行为零变更，两按钮 busy 期间互斥禁用口径按 CHK-1~3 定稿口径（用户 2026-12-01 确认全部按推荐）落地：重连 busy 时两按钮同禁用、真离线快照恢复按钮可点。
- 变更记录：`20261201_offline-reconnect/UI-CHA-06`｜状态 `done`（③ IMPLEMENT 已按界面口径改写按钮 busy 状态机，零新增文案键 / 色值，IT-9 断言通过）｜方向：用户纠偏→界面设计｜batchId `20261201_reconnect-b1`｜对端需求份：F-8 / AC-45~AC-47。

## 20261111_device-switch-online 增量：状态条归属与未知态

- 首页 `HomeScreen` / `StatusBar` / `OfflineForm` 结构零变更：仍从 `device` 分区读 `online` / `battery` / `charging` / `mood`，归属判定前移到机制层唯一写入点（`moecat-app` 模块契约附录）。
- 切换到新默认设备、其快照到达前：徽标「未连接」、数值 `--`、离线形态不切入（`online` 未知）；快照到达后按该帧即时呈现（AC-44）。`online === false` 才切离线形态的判据不变。
- 零新增页面、零新增按钮 / 弹层、零新增文案键、零新增资源、零新增色值；无平台配置变更（本工程 RN 自建 UI，非 VP 视图配置驱动；已读 specify skill `references/ui-design.md` 后按工程实际与 workspace「禁用 VP 实体配置」规则裁剪）。
- 触点对账：本次无新增交互触点；既有顶部设备快捷入口（F-11）与两入口卡行为零变更。
- 变更记录：`20261111_device-switch-online/UI-CHA-05`｜状态 `done`｜方向：用户纠偏→界面设计｜batchId `20261111_switch-b1`｜对端需求份：F-13 / AC-41~AC-44。

> 〔`20261110_moecat-header` 变更记录，2026-11-10 定稿〕`Main`（页签根屏）按用户 CHK-26/CHK-27 答复**不套框架外壳**（`header: 'none'`）、品牌区 / hero 等原型形态零变更；同组件的 `Offline` 属 `header !== 'none'` 的 21 屏之一，**由框架统一外壳提供标题与返回**（口径见 `moecat-app/specify/xiaozhi-esp32-mobile-ui.md` §1.3.1 / §8 MC-2），实现时不得按 `kind='main'` 把它误判为不套外壳。（受影响 AC-50, AC-52）

> 子工程：`xiaozhi-esp32-mobile`。本份写**视觉结构 / 组件选型 / 布局实现 / 落点**（§1~§7）；本组件 mobile 侧**模块契约**（登记处 / 模块签名 / 编排 / 错误语义）承载于本份 **§8 模块契约附录**——前端子工程不另出独立 `-api.md` 设计份（2026-11-07 用户裁定：mobile 属前端，只出 UI 设计份，原独立 `xiaozhi-esp32-mobile-api.md` 已等价并入）；界面要素与行为口径在 `spec.md`（F-1~F-8），数据结构在 `data-model.md` §2~§8（只引用不复制）。
> **视觉取值全部取机制层主题令牌**（`specs/specs/moecat-app/specify/data-model.md` §5 键集，取值在其 `theme/values.ts` 唯一取值表）——本份不列色值、本组件零色值字面量（INV-3）。**文案全部经 `t()`/`useText()` 按 `home.*` 键取得**（`data-model.md` §8）——本份不列译文。
> 事实源说明：~~原型未随工作区交付~~ **2026-11-07 用户纠偏后原型已取得**（Moe-Cat 设计源 `/home/leiyf/esp/moe-catx-20261019/moecat-app/design/project/Main.dc.html`、`Offline.dc.html` 及 `design/assets/` 位图），本份布局口径 = **原型同构**（逐区元素与取值见 §3 各表，取值色/字号落在机制层主题 `home` 令牌组，界面仍零字面量）；像素级校准仍归 ⑥ 用户验收。
> 基线符合性：**通过**（同 `design.md` §4）。状态：**已冻结**（2026-11-06 契约冻结——11 项 CHK/DEC 由用户拍板全按推荐口径答复并回写；2026-11-07 第 4 轮用户纠偏按原型重做呈现层，行为契约 AC 不变，变更见各节变更记录）。

## 1. 页面功能总览

| 页面ID | 页面 | 类别 | 动作 | 开发方式 | 路由/呈现 | 按钮 | 调用接口 | 回链 |
|---|---|---|---|---|---|---|---|---|
| UI-P1 | 首页（常规形态） | `src/moecat/home/` 屏组件 | 新增 | 自研 RN 屏（机制层无列表/表单模板，见 §3.2 反证） | `Main`（机制层拓扑 home 栈首屏，`data-model.md` §7 行 1）；台账为空**停留首页、无自动跳转**（F-2/AC-6，2026-11-07） | 3（右上设备快捷入口 / 表情库 / 时钟表盘）+ 未绑定虚线添加卡（2026-11-07 本轮恢复）；另有 1 处**纯提示文字**（「轻触我，和我互动吧」，非按钮） | 无上行请求（`-api.md` §2.3 零接口） | F-1~F-8 / AC-1~AC-28 |
| UI-P2 | 首页 · 离线形态 | `OfflineForm.tsx`（`Main` 屏内形态分支，非独立路由） | 新增 | 同上（UI-P1 的分支子树） | `online=false` 时替换 UI-P1 内容区（底部导航保持，CHK-6） | 1（重新配网） | 无（纯导航） | F-8 / AC-25~AC-28 |

- 两「屏」在机制层 22 屏拓扑中的登记（`Main` 主屏 + `Offline` 形态行）见 `specs/specs/moecat-app/specify/data-model.md` §7 第 1/2 行（owner = 本需求 ID）；本条只接线 `Main` 的 `component`（`-api.md` §1.5），**不改机制层拓扑**。
- 目标屏 `Expr`/`Watch`/`Pair2`/`DeviceRegister` 均为本页跳出的「复用不动」屏：内容归 `20261102_moecat-expr-watch` / `20261102_moecat-pairing` / `20261107_device_manage`，未交付时机制层占位骨架承接，本页不展开卡片。`Pair1` 不作为本页入口（未绑定添加链路统一经 `DeviceRegister`，由 `moecat-device` 分发）。

## 2. 源码目录结构（落点目录树）

```
xiaozhi-esp32-mobile/src/moecat/home/
├── HomeScreen.tsx        # UI-P1 首页容器：hero 打底 + 品牌区/问候区 + 分区订阅 + 未知态 selector + online 形态分支
├── StatusBar.tsx         # F-1 状态条：原型胶囊（连接态文案 / 电池图形 / 电量 / Wi-Fi）
├── MoodCard.tsx          # F-3 心情卡：原型 76px 横排卡（标题 / 表情缩略 / 大数字 / 档位标签+提示）
├── InteractHint.tsx      # F-4 互动提示：原型 chip 样式的纯 <Text>，零点击事件 / 零请求
├── EntryCards.tsx        # F-5 表情主题包 / 时钟表盘入口卡（预览图+副标题）+ 未绑定虚线添加卡（F-2，2026-11-07 恢复原型 noDevice 分支）
├── EventBar.tsx          # F-6 事件条：单条状态条（发光绿点 + 最新一条 + 时间）/ 空态（2026-11-07 拍板）
├── OfflineForm.tsx       # UI-P2 离线形态：离线卡（断连圆标 + 检查面板 + 双按钮）/ 低电量警示卡
├── visuals.tsx           # 原型内联 SVG 复刻（爪印/爱心/加号/Wi-Fi/电池/断连/低电量电池/卡片渐变底）
├── mood.ts               # 档位纯函数（§8.3.1；colorKey → gradientKey 对齐 home 令牌组）
├── events.ts             # 事件条搬运模块（§8.3.2）
└── slices.ts             # home 分区注册（§8.2.2）

> 单测落点：根级 `__tests__/moecat/home/`（镜像本树；mobile `AGENTS.md` 测试条款——用例与 `src/` 平级、源码目录内不放用例，2026-11-06 对齐）；IT 落 `__tests__/it/`。

> 每个页面文件行的核心组件职责见 §3 功能卡；与本树同构的登记处增量清单在 §8.2（机制层文件追加行，不在此重复）。

## 3. 页面功能卡

### UI-P1 首页（`Main` · 常规形态）

**页头**：`HomeScreen.tsx`，`src/moecat/home/` 屏组件；入口 = 机制层导航容器首屏（登录守卫通过后）与底部主导航「首页」入口；回链 F-1~F-7 / AC-1~AC-24；动作 = 新增。
**挂接关系**：父级 = 机制层 `MoeCatApp` 导航容器（home 栈根）；`OfflineForm` 作为本页内容区条件子树（UI-P2）。

**§3.2 开发方式**：自研 RN 屏（`StyleSheet` + 机制层令牌）。一档模板反证：目标工程无列表/表单类一档模板可承载宠物陪伴首页（工程 `AGENTS.md` 目录结构中 `src/screens/` 均为手写 RN 屏、无模板体系）；不属降级拼装，无 DEC。核心组合 = `ScrollView`（内容区）+ 机制层 `useStore` / `useText` / `tokens` / `asset()`。

**§3.3 寻址与注册**：屏寻址 = 机制层 `MOECAT_SCREENS` 的 `Main` 行（§8.2.5 接线 `component`）；无菜单、无平台视图配置（平台配置判定 N/A，`design.md` §1.6）。前端注册 key：`Main`（逐字照抄机制层拓扑行）。

**§3.4 核心组件清单**：

| 类别 | 组件 | 本页职责 | 绑定入参 / 数据来源 |
|---|---|---|---|
| ① 布局容器 | `HomeScreen`（ScrollView + 安全区 inset） | 纵向排布五区 + 形态分支 | 无外部入参；分区订阅 |
| ② 主数据组件 | `StatusBar` / `MoodCard` / `EventBar` | 设备事实呈现 | `useStore('device')` / `useStore('home')`（§3.6 逐跳） |
| ③ 交互控制器 | `EntryCards`（含未绑定虚线添加卡 + 重新配网入口） | 四向导航：右上设备快捷入口 / 虚线添加卡 → `moecat-device` 分发（分发先拉服务端清单，2026-11-08 裁定），表情库 / 表盘 → 各屏（零请求） | `navigateTo`（API-4） |

**§3.4.1 纵向节奏（2026-11-07 本轮纠偏补齐：原型 `Main.dc.html` 绝对坐标，390×844 内容区）**：

| 区 | 原型坐标 |
|---|---|
| 品牌区（字标 + 爪印） | left:22 / top:56 |
| 顶部设备快捷入口 | right:16 / top:52，高 40 |
| 状态胶囊 | 品牌区下方 gap:12（top≈102） |
| 互动提示 chip | left:226 / top:108 |
| 问候区 | left:22 / top:236 |
| 404 卡槽（心情卡 / 虚线添加卡二选一） | left:12 right:12 / top:404，高 76 |
| 入口卡双列 | top:492，高 192，列距 10 |
| 事件条 | top:696，高 48 |

> 实现落点：RN 侧保持 `ScrollView` 可滚，各区按上表相对间距以固定 margin 还原（y0 = max(安全区顶 + 页边距, 56)——设备 insets.top ≈ 44 时即原型 top:56，web 预览 insets.top = 0 时取下限 56 使预览与原型绝对坐标 1:1；像素级校准归 ⑥ 用户验收）。2026-11-07 前实现为流式压缩布局，导致问候区掉入 404 卡槽位、各区比例失真——本轮按本表重排（spec「原型同构」口径本已成立，属修本次）。
| ④ 弹窗·浮层承载 | 无（本页无弹窗；失败就地轻提示文本） | — | — |

**§3.5 状态条区（F-1 / AC-1~AC-5；2026-11-07 按原型重做）**：原型胶囊（高 34 圆角 17，底 `home.pillBg`、描边 `home.pillBorder`）内一行承载：

| 元素 | 控件 | 数据（`device` 分区字段，`data-model.md` §3） | 取用键 |
|---|---|---|---|
| 连接态文案 | 胶囊内文本（充电中取 `ok` 色） | `online`/`charging`/`bound` 组合 → 五取值（`home.status.*`，取值对齐原型 onlineText） | `home` 令牌组 + 文案键 |
| 电池图形 | SVG 复刻（描边壳 + 渐变内芯按电量取宽；低电量档换警示填充） | `battery`/`charging` → 原型内联 SVG（`visuals.tsx` BatteryGraphic） | `home` 令牌组 |
| 电量文本 | 胶囊内数字文本（未知 `--`） | `battery`（钳制 [0,100]） | `home` 令牌组 |
| Wi-Fi 图标 | SVG 复刻两态（点亮 / 断连） | `online` | `home` 令牌组 |

**§3.6 心情卡区（F-3 / AC-9~AC-12；2026-11-07 按原型重做）**：原型 76px 横排卡（渐变底 `home.cardGradient`、描边 `home.cardBorder`）：爱心 + 「当前心情」（宽 92）｜表情缩略 62×54（`asset(faceId)`，五档共用原型猫脸图）｜大数字（`fontDisplay` 44，档位配色）｜竖分隔｜档位标签 + 提示语。四要素同取 `moodTier()` 输出（`-api.md` §2.1，gradientKey 对齐 `home` 令牌组五档渐变）；RN 无 masked-view，数字以档位渐变首色实色近似（原设计渐变文字，升级需引入依赖）。**未知态保持同一整行结构**（2026-11-08 用户验收纠偏：未知态不是缩略态——标题组/表情缩略占位（取五档共用猫脸图）/「--」大数字/竖分隔齐全，档位区单行呈现 `home.mood.unknown`，不重复占两行）。**卡槽口径**：404 卡槽二选一互斥，判据同原型 `noDevice`/`hasDevice` 二分、**单一来源 = 本地设备台账**（原型 `Main.dc.html` sc-if 即此二分；2026-11-08 用户验收纠偏：原「`bound` 判心情卡 + 台账空判添加卡」双判据在台账非空、`bound` 未上报象限两不命中，槽位塌陷致入口卡上移遮 hero——且 F-2 第 5 轮裁定已确立台账为未绑定唯一判据）——台账空呈现**未绑定虚线添加卡**（标题/副文案对齐原型 `home.bound.add.*`，点击经 `navigateToDeviceManagement()` → `DeviceRegister`，同 F-2 分发口径）；台账非空呈现心情卡（`mood` 未收到呈未知态「--」整卡未知文案，同 AC-4/INV-5 冷启动口径），判定单点在 `HomeScreen` 卡槽处。

**§3.7 互动提示区（F-4 / AC-13~AC-16；2026-11-07 拍板确认）**：`InteractHint.tsx` 按原型 chip 样式（高 32 圆角 16，`home.chipBg`/`home.chipBorder`，原型 left:226 / top:108 悬浮 hero 区右段）渲染纯 `Text` 节点（testID 挂 Text），文案取 `home.hint.interact`（带「～」对齐原型），引导用户去**触摸终端设备**；不是按钮、无点击事件、不发请求、无失败提示、无防抖、不弹窗不遮挡。

**§3.8 按钮表（触点清单）**：

| 按钮 | key | 归属 | 显示 / 禁用 | 行为 | 目标 | 二次确认 | 成功后 | 失败 | 回链 |
|---|---|---|---|---|---|---|---|---|---|
| 顶部设备快捷入口（`20261107_home-device-entry`） | `deviceEntry` | 前端自研 | **品牌区同行右上角**（原型 right:16 / top:52，高 40 圆角 20，+ 图标 + 文案）：台账空 → `device.add`（添加设备）；非空 → 当前设备名称 | 调外部 helper | `navigateToDeviceManagement()`（归 `moecat-device`，分发到 `DeviceDetail` / `DeviceRegister`） | 否 | — | 占位骨架 | F-2 / AC-6~AC-8, F-11 / AC-36, AC-37 |
| 未绑定虚线添加卡（2026-11-07 恢复原型 noDevice 分支） | `homeAddCard` | 前端自研 | 仅台账空呈现于 404 卡槽（卡槽二分判据见 §3.6，台账非空由心情卡占位；原型 left:12 right:12 / top:404，高 76，虚线描边 + 渐变底 + 圆形加号底 + 尾随箭头）：`home.bound.add.title` / `home.bound.add.hint` | 调外部 helper（同上） | `navigateToDeviceManagement()` → `DeviceRegister` | 否 | — | — | F-2 / AC-6 |
| 表情库 | `exprEntry` | 前端自研 | 常规形态呈现 | 跳转 | `navigateTo('Expr')`（屏归 `20261102_moecat-expr-watch`） | 否 | — | — | AC-17, AC-18 |
| 时钟表盘 | `watchEntry` | 前端自研 | 常规形态呈现 | 跳转 | `navigateTo('Watch')`（屏归 `20261102_moecat-expr-watch`） | 否 | — | — | AC-17, AC-18 |
> 按钮全部零网络调用或单一封装调用、无演示装置控件（INV-4）；顶部设备快捷入口的呈现零请求、纯导航，分发判定交 `moecat-device`——〔2026-11-08 用户裁定〕首页挂载每次主动拉取设备台账刷新镜像、入口点击分发前先拉服务端清单（见 `moecat-device` F-1/AC-1），原「入口全程零请求」口径废除；原底部「设备管理」卡已由 `20261107_home-device-entry` 移除。「轻触我，和我互动吧」**不是按钮、不入触点表**——它是引导用户触摸终端的普通提示文字（F-4 / AC-13），零点击事件。

**§3.9 事件条区（F-6 / AC-19~AC-21；2026-11-07 用户拍板改单条）**：原型 48px 单条状态条（top:696，底 `home.eventBg`、描边 `home.eventBorder`）：发光绿点（`home.eventDot` + 光晕）+ **最新一条**事件文案（`home.event.*`）+ 时间（`HH:MM`，CHK-4）；空态文案 `home.event.empty`。流水数据 = `useStore('home').events`（`data-model.md` §2，容量 5 / 倒序不变，仍由 `events.ts` 写入侧裁剪）——**仅呈现层改为单条**，历史条目留在分区不展示。

**§3.10 交互四态**：加载 = 屏与机制层同步渲染、无独立加载态；空数据 = 数值未知态（`--`）与事件条空态文案；错误 = 非法值钳制（AC-12；互动提示无请求故无失败态）；无权限 = 不涉及（登录门槛归机制层守卫）。

**§3.11 变更记录**：
- `20261102_moecat-home` 第 7 轮用户验收纠偏（2026-11-08，「无心情数据时，样式不对。还有心情数据那块要在下移一点」）：① §3.6 未知态卡由「`--` + 未知文案缩略呈现」改为**保持原型整行结构**（标题组/表情缩略占位/「--」/竖分隔/档位区单行未知文案——`home.mood.unknown` 单键不重复占两行，表情缩略取五档共用猫脸占位）；② §3.4.1 y0 改 `max(安全区顶 + 页边距, 56)`：web 预览 insets.top=0 时整页上浮 44px、心情卡挤进 hero 猫图，取下限 56 使 web 预览与原型绝对坐标 1:1（心情卡回 top:404，设备不受影响）（UI-CHA-05，`pending`）。
- `20261102_moecat-home` 第 6 轮用户验收纠偏（2026-11-08，「有个心情值块没做，表情主题包这块太靠上遮住小泡泡图片了。你看看原型比例」）：§3.6 卡槽判据由「`bound` 判心情卡 / 台账空判添加卡」双判据改为**台账单点二分**（台账空 → 添加卡、非空 → 心情卡含未知态「--」，同原型 `noDevice`/`hasDevice` sc-if 二分）——原口径在台账非空、`bound` 未上报象限两不命中，槽位塌陷致入口卡上移遮 hero；§3.8 添加卡行同步注记。实现落点 `HomeScreen.tsx`（判定单点）、`AddDeviceCard` 移除内部二次台账判（UI-CHA-04，`pending`；FB-20261108-home-slot-bound-vs-ledger）。
- `20261107_home-device-entry` 第 2 轮用户纠偏（2026-11-07，「没按界面原型做：添加设备位置不对；表情主题包上面还有一块，整个位置比例都不对」）：① 顶部设备快捷入口位置由「状态条下方」改为**品牌区同行右上角**（原型 right:16 / top:52，高 40，+ 图标）；② 新增 **§3.4.1 纵向节奏表**（原型绝对坐标），实现由流式压缩布局改为按坐标重排——问候区回 top:236、404 卡槽回 top:404、入口卡回 top:492、事件条回 top:696（UI-CHA-03，`pending`）；③ **恢复未绑定虚线添加卡**于 404 卡槽（原型 noDevice 分支，与心情卡槽位互斥），点击同 F-2 分发 `DeviceRegister`（用户拍板「ok」按推荐项恢复）。
- `20261102_moecat-home` 首轮建立 UI-P1 卡（受影响 AC-1~AC-24）。
- `20261102_moecat-home` 第 4 轮用户纠偏（2026-11-07，「没按界面原型实现，尊重界面原型」）：原型取得后按 `Main.dc.html` 同构重做——hero 通栏图（离线换灰阶变体）打底；新增品牌区（Moe-Cat X 渐变字标 + 爪印 + 未绑定「添加设备」胶囊钮 →Pair1）与问候区（小泡泡 / 今天也在你身边 / 渐隐下划线）；状态条改原型胶囊；心情卡改 76px 横排卡且仅 bound 呈现（卡槽 sc-if 换添加卡）；入口卡带预览图与副标题（表情库→表情主题包，目标屏仍 ExprPacks/Watch）；事件条改单条状态条（拍板②）；新增底部设备管理入口卡（20261107_device_manage 共存，样式对齐原型语言）；取值色/字号落入机制层主题 `home` 令牌组（新增共享 `visuals.tsx`，同 auth `login` 组先例）。行为契约 AC-1~AC-28 不变（呈现层拍板①②③见 data-model §11）。

### UI-P2 首页 · 离线形态（`Offline` 分支）

**页头**：`OfflineForm.tsx`，UI-P1 的内容区条件子树（非独立路由；`nav/registry.ts` 的 `Offline` 行保持 `component:null` 仅作拓扑归档，§8.2.5）；入口 = `online=false` 帧驱动（CHK-6）；回链 F-8 / AC-25~AC-28；动作 = 新增。
**挂接关系**：父页面 = UI-P1 `HomeScreen`；传入参数 = 无（同分区直读）；回传 = 无（形态随分区自动恢复）。

**§3.2 开发方式**：自研 RN 子树（同 UI-P1 反证口径）；底部主导航保持呈现（`Offline` 属 main 类，机制层 AC-4 判定基数）。

**§3.3 寻址与注册**：无独立寻址（形态分支）；跳转目标 `Pair2` 为机制层拓扑既有行（屏归 `20261102_moecat-pairing`）。

**§3.4 核心组件清单**：① 容器 = `OfflineForm`（居中纵向布局）；② 主数据 = `useStore('device')`（`online`/`battery`）；③ 交互控制器 = 重新配网按钮（`navigateTo`）；④ 浮层 = 无。

**§3.5 界面元素与按钮（2026-11-07 按原型 Offline.dc.html 重做）**：

| 元素 | 控件 | 数据 / 取用 | 回链 |
|---|---|---|---|
| 离线 hero | 灰阶暗化变体 `asset('home.offline.illustration')`（由 HomeScreen 统一打底） | 资源注册表 | AC-25 |
| 离线卡 | 断连圆标（SVG）+ 标题 `home.offline.title` + 「可以先检查这几项」面板（`home.offline.check.*` 3 条） | 文案键 + `home` 令牌组 | AC-25 |
| 重新配网（按钮） | 描边钮 | `navigateTo('Pair2')`，零请求 | AC-25 |
| 重新连接（按钮） | 渐变实心钮；点击置灰「连接中…」约 2.5s 的**纯前端演示态**（2026-11-07 用户拍板接受其非真实，零真实网络） | 本地 state，零请求（INV-4 豁免留痕） | AC-25 |
| 低电量警示卡 | 橙色卡（图标 + `home.battery.low` + 百分比 + `home.battery.low.desc`） | `battery` ≤ 20%（CHK-5）；`charging=true` 豁免 | AC-27 |

> 原型「最后在线」行（无 lastOnline 数据源）与「省电模式」卡（固件侧静态演示内容）不做（INV-4）。

**§3.6 交互四态**：加载 = 形态切换同帧完成；空数据 = `online` 未知不误切离线（AC-4 口径延伸）；错误 = 无；无权限 = 不涉及。

**§3.7 变更记录**：
- `20261102_moecat-home` 首轮建立 UI-P2 卡（受影响 AC-25~AC-28）。
- `20261102_moecat-home` 第 4 轮用户纠偏（2026-11-07）：按 `Offline.dc.html` 重做——离线卡（断连圆标 + 标题 + 检查面板）+ 双按钮（重新配网描边 / 重新连接渐变演示态，拍板③）；低电量警示条升级为原型橙色警示卡；灰阶 hero 由 HomeScreen 统一打底；「最后在线」「省电模式」不做（无数据源 / INV-4）。

## 4. 跨容器参数逐跳清单（防断链）

| # | 值 | 发送方 | 第 1 跳 | 第 2 跳 | 消费方 | 缺跳后果 | 状态 |
|---|---|---|---|---|---|---|---|
| 1 | `state` 帧五字段 | 服务端推送 → 机制层通信 `store.write('device')`（单点） | ① 机制层 StoreProvider 合并通知 | ② `HomeScreen` → `StatusBar`/`MoodCard`/`EntryCards` 经 `useStore('device')` 读取 | 状态条 / 心情卡 / 绑定入口 / 离线分支 | 各元素恒未知态或读到陈旧值 → AC-2/AC-23 断 | **已通（机制侧）+ 本组件消费侧待 IT-2**（机制层 IP-2 断言⑤⑥已验跨屏；屏级逐字段消费断言落本组件 IT-2） |
| 2 | `imu`/`touch` 帧条目 | 服务端推送 → `home/events.ts`（`comm.subscribe`，DEC-3） | ① `events.ts` 映射为 `HomeEventItem` 写 `home` 分区（owner 单点） | ② `EventBar` 经 `useStore('home')` 读取 | 事件条流水 | 帧到了但流水不动 → AC-19/AC-24 断 | **待 IT-2**：必须真渲染 `events.ts` + StoreProvider + `EventBar`，不得测试直写 `home` 分区喂值 |
| 3 | 互动提示零交互 + 触摸终端上报帧 | 用户触摸**终端设备** → 服务端推送 `touch` / `state(mood)` 帧（App 侧提示文字无事件、零上行） | ① `touch` 帧 → `home/events.ts` 写 `home` 分区；`state` 帧 → 机制层写 `device` 分区 | ② `EventBar` / `MoodCard` 经 `useStore` 读取 | 事件条 / 心情卡 | 提示文字被包进可点击容器或产生上行请求 → AC-13/AC-14 断；帧没到呈现 → AC-15/AC-16 断 | **待 IT-3**：扫描提示文字零事件属性 + press 后网络桩 0；帧经真实通道注入（不得直写分区） |
| 4 | `online` 翻转信号 | `state` 帧 → `device` 分区 | ① `HomeScreen` 形态分支判定（单点 selector） | ② `OfflineForm` 挂载/卸载 | 离线形态三元素 + 低电量条 | 离线不切换或恢复失败 → AC-25/AC-26 断 | **待 IT-4**：帧注入驱动真实分支渲染，不得用局部 state 模拟 |
| 5 | 未绑定自动跳转 | 本地设备台账 `devices.list`（空 = 未绑定；分区由 `device/assemble` 模块加载期注册，2026-11-07 修复） | ① `HomeScreen` 挂载读 `getDevices()` | ② 台账为空 → `navigateTo('DeviceRegister')`；台账非空 → 停留首页 | 设备注册屏 / 首页 | 台账分区未装配 → 恒判未绑定、永远跳注册屏 → AC-6~AC-8 断 | **已通**：IT-1 断言④（真跳转）+ `DeviceAssembly.test.ts`（装配链） |

## 5. 平台配置对象变更清单

**无平台配置变更**：本组件为 React Native 屏，不涉低代码平台实体 / 视图 / 字典 / 菜单（`design.md` §1.6 判定 N/A）。

## 6. 新增/修改文件目录结构

```
src/moecat/home/                      # 全部新增（§2 目录树 11 文件）
src/moecat/comm/registry.ts           # (修改) 追加 3 行事件登记（§8.2.1；不改机制代码）
src/moecat/assets/registry.entries.ts # (修改) 追加 11 行资源登记（data-model.md §7）
src/moecat/i18n/schema.ts             # (修改) 追加 home.* 键集声明（零文案字面量）
src/moecat/i18n/locales/zh.ts         # (修改/新增) home.* 域 zh 译文（语种范围 zh + en，CHK-4 附带口径定稿）
src/moecat/i18n/locales/en.ts         # (修改/新增) home.* 域 en 译文（同上）
src/moecat/nav/registry.ts            # (修改) Main 行 component 接线 1 处（Offline 行不动）
src/moecat/app 装配处                 # (修改) registerHomeSlices + 三事件登记 + startHomeEventCollector 三次装配调用（§8.4 编排 1）
__tests__/moecat/home/                # (新增) AC 派生单测（根级镜像树；测试名带 AC 号，不计业务目录）
__tests__/it/MoeCatHome*IT.test.tsx   # (新增) IP-1~IP-4 集成测试（不计业务目录）
```

> 除上述登记行与装配调用外**机制层零改动**（`design.md` §5 举证）；不新增第三方依赖；不触碰 `src/screens/`、`src/services/`、`src/theme.ts`。

## 7. 页面变更记录

- `20261102_moecat-home` 首轮建立本份（2026-11-05）：§1 页面总览 / §2 落点目录树 / §3 两张功能卡 / §4 逐跳清单 5 行 / §5 无平台配置变更 / §6 新增修改文件清单（受影响 AC-1~AC-28）。
- `20261102_moecat-home` 第 2 轮用户纠偏（2026-11-05）：§1 按钮 4→3 且调用接口改「无上行请求」；§2 `InteractButton.tsx` → `InteractHint.tsx`（纯 `<Text>`）；§3.4 删互动控制器；§3.7/§3.8 删互动按钮行与失败提示、改为纯提示文字；§3.10 删互动失败态；§4 逐跳清单第 3 行改为「提示零交互 + 触摸终端上报帧」链（受影响 AC-13~AC-16）。
- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：§3.8 按钮表追加「设备管理」卡行——`devices` 镜像非空时呈现、按压调 `moecat-device` 导出的 `navigateToDeviceManagement()`、零请求；回链 `spec.md` F-11 / AC-36、AC-37。既有冻结视觉规格与 AC-1~AC-35 零改写；§3.11 中「底部设备管理入口卡（共存改动）」的原型呈现描述保留，本增量补齐其行为契约归属。
- `20261102_moecat-home` 第 5 轮用户裁定（2026-11-07，「进入首页未绑定自动进入设备绑定界面」）：§1 UI-P1 按钮 3→2、新增「台账为空挂载即自动跳 `DeviceRegister`」路由说明并更新目标屏清单；§3.4 交互控制器改三向；§3.6 卡槽口径去掉添加设备大卡；§3.8 按钮表「添加设备」行改为自动跳转行（非按钮）；§4 逐跳清单第 5 行由「`device.bound` → 添加设备卡显隐 → `Pair1`」改为「`devices` 台账 → `HomeScreen` 挂载判定 → `DeviceRegister`」，并标注 `device/assemble` 生产装配缺口修复（受影响 AC-6/AC-7/AC-8 改写）。
- `20261107_home-device-entry` 用户纠偏（2026-11-07）：撤销自动跳转——§3.8 按钮表「未绑定自动跳转」行与「设备管理」卡行合并为「顶部设备快捷入口」一行（常驻呈现，台账空 → `device.add` 文案 / 非空 → 当前设备名称，按压调 `navigateToDeviceManagement()`）；底部「设备管理」卡移除；入口位置上移至状态条下方。
- `2026-11-08` 首页设备台账真相同步（用户裁定）：§3.4 交互控制器注记分发先拉服务端清单；§3.8 按钮表注解「顶部设备快捷入口零请求」改为「挂载每次主动拉取台账刷新镜像 + 分发先拉」（原零请求口径废除，接口契约归 `moecat-device` F-1/AC-1）；`HomeScreen.tsx` 挂载 effect 调 `syncDevicesFromServer()`。
- `20261107` 落盘归位（2026-11-07 用户裁定「前端不出独立 api 设计份」）：原独立 `xiaozhi-esp32-mobile-api.md` **等价迁移**并入本份 §8 模块契约附录（C-0~§4 → §8.1~§8.6，冻结口径随迁、契约内容与口径不变、仅落盘归位），独立份删除；§1~§6 文内引用节号同步改指 §8；顺带修正附录内一处陈旧节号引用（原「按 §5 映射」→ `data-model.md` §2.1）。

## 8. 模块契约附录（mobile 侧登记处与模块签名）

> 本附录只管 **mobile 侧**契约：不新增任何机制契约——通信 / 状态 / 导航 / 令牌 / 资源 / 文案的对外契约**单点**在 `specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-api.md`（API-1/2/4/5/8/11，已冻结），本附录只引用不复制。本组件另有 server / embedded2 两端能力，契约分别在同目录 `xiaozhi-esp32-server-api.md` / `xiaozhi-esp32-embedded2-api.md`（按子工程分份，与本附录不重定义符号）。
> 本附录定义的是本组件**登记处契约**：向机制层登记的三类条目（推送事件 / 分区 / 资源 / 文案）+ 本组件对页面暴露的模块签名（档位纯函数 / 事件搬运模块）。**本组件无上行接口**：「轻触我，和我互动吧」为普通提示文字、零点击事件（用户 2026-11-05 裁定）。
> 基线符合性：**通过**（同 `design.md` §4）。契约状态：**已冻结**（2026-11-06 契约冻结——11 项 CHK/DEC 由用户拍板全按推荐口径答复并回写，`checklists.md` 分节已删）。

### 8.1 契约边界

| 边界 | 口径 |
|---|---|
| 复用机制层（只引用） | `request`/`subscribe`/`getCounters`（API-1）、`registerSlice`/`useStore`（API-2）、`MOECAT_SCREENS`/`navigateTo`（API-4）、`tokens`/`asset()`（API-5）、`registerEvent`（API-8）、`t()`/`useText()`（API-11）——落点全在 `specs/specs/moecat-app` 交付的 `src/moecat/{comm,store,nav,theme,assets,i18n}` |
| 本组件登记处（本附录定义） | 推送事件登记 3 行（§8.2.1）、`home` 分区注册 def（§8.2.2）、资源登记 11 行（§8.2.3）、文案键集 `home.*` 域（§8.2.4）、`nav/registry.ts` 的 `Main`/`Offline` `component` 接线（§8.2.5） |
| 本组件对页面暴露（本附录定义） | `home/mood.ts` 的档位纯函数（§8.3.1）、`home/events.ts` 的搬运模块启动入口（§8.3.2）——仅 `HomeScreen` 及其子组件消费 |
| 页面禁止 | 页面不直写 `device` 分区（写入入口只有机制层通信一处）、不触碰通道对象、不出现帧 / 通道字面量、零 `fetch`（机制层 AC-34/AC-36 落地为本组件 INV-1/INV-4） |
| 不属本契约 | `Expr`/`Watch`/`Pair2`/`DeviceRegister` 屏的内容与请求（归 `20261102_moecat-expr-watch` / `20261102_moecat-pairing` / `20261107_device_manage`）；`Pair1` 自 2026-11-07 起不再是本页目标屏（添加设备入口移除，改自动跳 `DeviceRegister`）；**服务端互动端点已取消**（本组件零上行请求，原依赖缺口随用户 2026-11-05 纠偏删除） |

### 8.2 登记处契约

#### 8.2.1 推送事件登记（机制层 API-8 增量）

| name | params 描述 | owner | 消费落点 |
|---|---|---|---|
| `state` | `{ online?, battery?, charging?, mood?, bound? }`（全字段可选） | `20261102_moecat-home` | 机制层 → `device` 分区（机制层写） |
| `imu` | `{ action?: 'picked'\|'shaken' }`（CHK-3 定稿） | 同上 | `home/events.ts` → `home` 分区（§8.3.2） |
| `touch` | `{}`（CHK-3 定稿） | 同上 | 同上 |

- 登记**只发生在本组件登记处**（装配时一次性调用）；本组件不登记第四个事件名（AC-22）。
- `state` 帧的分区写入仍由机制层通信完成（本组件零写入）；`imu`/`touch` 帧由 `events.ts` 消费。

#### 8.2.2 分区注册（机制层 API-2 增量）

```ts
// src/moecat/home/slices.ts
export function registerHomeSlices(): void;
// 内部：registerSlice({ id: 'home', initial: { events: [] as HomeEventItem[] },
//                      merge: 浅合并, persist: 'none', owner: '20261102_moecat-home' })
```

- `HomeEventItem` 结构见 `data-model.md` §2.1；重复调用 `registerHomeSlices` 报错（机制层分区重复注册口径）。

#### 8.2.3 资源登记（机制层 API-5 增量）

11 项资源 id 与用途见 `data-model.md` §7；登记处文件 `assets/registry.entries.ts` 追加行（ESM `import` 优先，机制层 DEC-5 口径）；缺项占位由机制层 `asset()` 承接（AC-14）。

#### 8.2.4 文案登记（机制层 API-11 增量）

`home.*` 域键集清单见 `data-model.md` §8；`i18n/schema.ts` 追加键集声明（零文案字面量）、`locales/zh.ts` 与 `locales/en.ts` 追加译文（语种范围 zh + en，CHK-4 附带口径定稿）。

#### 8.2.5 屏组件接线（机制层 API-4 增量）

| 屏 | 登记变更 | 口径 |
|---|---|---|
| `Main` | `component: null → HomeScreen` | `kind:'main'` / `tab:'home'` / owner 原即 `20261102_moecat-home`（机制层 `data-model.md` §7 第 1 行），零语义变更、只接线 |
| `Offline` | 不接线（形态分支） | `Offline` 作为 `Main` 屏内的**形态分支**呈现（CHK-6 推荐），`nav/registry.ts` 保持 `component:null`（永不经导航进入；屏行保留用于拓扑归档） |

### 8.3 本组件模块契约

#### 8.3.1 MOOD 档位纯函数（`home/mood.ts`，DEC-1）

```ts
export type MoodLevel = 'happy' | 'good' | 'calm' | 'low' | 'miss';
export interface MoodTier { level: MoodLevel; labelKey: string; tipKey: string; faceId: string; colorKey: string }
/** 心情值 → 档位；输入须已钳制到 [0,100]（钳制在呈现层单点，见 §8.4）；未知值不得调用（调用方先判未知态） */
export function moodTier(mood: number): MoodTier;
```

| 项 | 约定 |
|---|---|
| 边界 | 90/70/40/20 下界闭区间（`data-model.md` §4）；五档互斥、并集覆盖 [0,100]（AC-9） |
| 纯度 | 无副作用、无全局状态、宿主 jest 可测（测试名带 AC-9） |
| 单点 | 全组件唯一档位判定实现（INV-2）；标签 / 提示语 / 表情 / 配色四要素同取 `MoodTier` |
| 覆盖 AC | AC-9、AC-10、AC-11 |

#### 8.3.2 事件条搬运模块（`home/events.ts`，DEC-3）

```ts
export function startHomeEventCollector(comm: MoeCatComm): () => void;
// 内部：comm.subscribe(frame => …) —— 只处理登记内的 'imu' | 'touch'（state 帧不进本模块）；
//       按 data-model.md §2.1 映射生成 HomeEventItem → store.write('home', { events: [item, …prev] })（容量裁剪 5 条，CHK-4 定稿）
```

| 项 | 约定 |
|---|---|
| 定位 | **登记/装配侧模块**（非页面）：允许感知 `PushFrame`（INV-11 禁的是页面）；启动入口在装配处调用一次 |
| 写入入口 | `home` 分区写入只发生在本模块（AC-15 分界：`device` 写入=机制层通信、`home` 写入=本模块，合计两处） |
| 未知帧 | 未登记 / 非 JSON 帧不会到达本模块（机制层整帧丢弃在订阅上游）；本模块对 `n` 不做第二份登记校验（AC-35 单点） |
| 覆盖 AC | AC-19、AC-20、AC-21、AC-24 |

#### 8.3.3 互动提示文字（零接口）

| 项 | 口径 |
|---|---|
| 呈现 | `home.hint.interact` 文案键 → 纯 `Text` 节点；不是按钮、无 `onPress` / `onPressIn` / `onLongPress` 等事件属性、无可点击祖先（AC-13） |
| 上行 | **零请求**：本组件不定义也不调用任何互动端点，页面不因该文案发起 `request`（AC-14）；原「互动请求路径与载荷」及「服务端互动端点依赖缺口」随用户 2026-11-05 纠偏一并取消 |
| 互动事实来源 | 用户触摸**终端设备**后由设备上报，服务端推送 `touch` / `state(mood)` 帧；事件条条目与心情回填分别由 §8.3.2 搬运模块与机制层 `device` 分区承接（AC-16） |
| 失败态 / 防抖 | 不涉及（无请求、无轻提示、无重试、无连点合并） |

### 8.4 编排（跨模块顺序）

1. **装配**：应用装配处 → `registerHomeSlices()`（§8.2.2）→ 三事件登记（§8.2.1）→ `startHomeEventCollector(getComm())`（§8.3.2）→ `Main` 屏接线生效（§8.2.5）——顺序固定，屏挂载前完成。
2. **屏挂载**：`HomeScreen` 渲染 → `useStore('device')` / `useStore('home')` → 未知态判定（单点 selector）→ 按 `online` 呈现常规 / 离线形态分支；「按 `bound` 呈现/隐藏添加设备入口」逻辑已移除（2026-11-07）。
3. **未绑定自动跳转**（2026-11-07，F-2/AC-6）：`HomeScreen` 挂载 → 首检延后到导航适配器就绪的 microtask → 读本地设备台账 `devices`（`getDevices().list.length === 0`）→ 台账为空自动 `navigateTo('DeviceRegister')`（跨 Tab 到「我的」栈）；台账非空停留 `Main` → 订阅 `devices` 分区变更重判（注册设备后停止跳转，AC-8）。前置：`device/assemble.ts` 模块加载期 `assembleDevices()` 注册分区并读盘回填（缺自调用则判据恒为空、真机永远跳注册屏；回归网 `DeviceAssembly.test.ts`）。
4. **帧驱动**：`state` 帧 → 机制层写 `device` → 重渲染（状态条 / 心情卡 / 形态，不再有绑定入口）；`imu`/`touch` 帧 → `events.ts` 写 `home` → 事件条重渲染。
5. **互动**：无上行（§8.3.3 零接口）；提示文字纯展示；`touch` 帧 → `events.ts` → 事件条，`state(mood)` 帧 → 心情卡回填（模拟用户按提示触摸终端后的设备上报链）。
6. **导航**：三入口 `navigateTo('Expr'|'Watch'|'Pair2')`（零请求）+ 顶部设备快捷入口 `navigateToDeviceManagement()`（分发先拉服务端清单再跳转——2026-11-08 用户裁定，原零请求口径废除）；返回回 `Main`（分区单例状态保持）。

### 8.5 错误语义与依赖缺口

| 情形 | 行为 | 可观测证据 |
|---|---|---|
| 未知字段（键未出现过） | 未知态呈现（`--` / 未连接 / 按未绑定），不显示 0 | 渲染断言（AC-4） |
| 越界 `battery`/`mood` | 呈现层钳制 [0,100] + 一次性可观察记录；分区原值不改 | 钳制值 + 记录数 1（AC-12） |
| `registerHomeSlices` 重复调用 | 报错（fail fast，机制层分区口径） | 测试断言 |
| 互动提示被误包进可点击容器 | 静态 / 渲染树扫描拦截（AC-13）；press 尝试后网络桩与分区写入均为 0（AC-14） | 扫描命中 0 + 网络桩 0（AC-13/AC-14） |
| 资源文件缺失 | 占位灰块，不阻塞交付 | 机制层 AC-14 |

### 8.6 变更记录

- `20261102_moecat-home` 首轮建立（2026-11-05）：C-0 边界 / §1 登记处契约五类 / §2 模块契约（`moodTier` 纯函数 + `startHomeEventCollector` 搬运模块）/ §3 编排五步 / §4 错误语义（受影响 AC-1~AC-28）。
- `20261102_moecat-home` 第 2 轮用户纠偏（2026-11-05）：§2.3 由「互动请求实际参数规格」改为「互动提示文字（零接口）」、删 `appendInteractEvent()` 与 §3 编排第 4 步的上行请求、§4 删互动超时与互动端点两行、C-0 去掉互动端点依赖；互动事实改由设备上报帧驱动（受影响 AC-13, AC-14, AC-15, AC-16）。
- `20261102_moecat-home` 契约冻结（2026-11-06，11 项 CHK/DEC 全按推荐答复）：头部契约状态改已冻结；§1.1 `imu`/`touch` 载荷形状按 CHK-3 定稿（`imu{action?}` / `touch{}`）；§1.4 语种范围 zh+en 定稿；§2.2 容量裁剪 5 条定稿（CHK-4）；本份随四份契约一并冻结（受影响 AC-19, AC-20, AC-21, AC-22——口径不变，仅定稿）。
- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：首页设备管理入口卡归本组件（F-11 / AC-36、AC-37，UI 见 `xiaozhi-esp32-mobile-ui.md` §3.8）——按压只调 `moecat-device` 导出的 `navigateToDeviceManagement()`，**本组件登记处无新增条目**（不新增事件 / 分区 / 资源 / 屏接线 / 文案键；`device.entry` 键定义归 `moecat-device`，C-0「不属本契约」）。零上行请求、零分区写入。既有 C-0~§4 冻结口径零改写。
- `20261102_moecat-home` 第 5 轮（2026-11-07，用户裁定「进入首页未绑定自动进入设备绑定界面」）：C-0「不属本契约」目标屏清单去掉 `Pair1`、加 `DeviceRegister`；§3 编排第 2 步去掉「按 `bound` 呈现添加设备入口」，新增第 3 步「未绑定自动跳转」（台账判据 + microtask 首检 + 分区订阅重判 + `device/assemble` 装配前置），导航四入口改三入口 + 设备管理卡。本组件**仍无新增登记条目**（跳转复用机制层 `navigateTo`、`devices` 分区归 `moecat-device`）。受影响 AC-6/AC-7/AC-8 改写。
- `20261107` 落盘归位（2026-11-07 用户裁定「前端不出独立 api 设计份」）：本附录自独立 `xiaozhi-esp32-mobile-api.md` 等价迁移并入 `xiaozhi-esp32-mobile-ui.md` §8（节号 C-0/C-1/C-2/C-3/§4 对应改 8.1~8.6，冻结口径随迁、内容不变、仅落盘归位）；历史各轮变更记录原文保留（历史节号为当时口径留痕，不回改）。
- `2026-11-08` 首页设备台账真相同步（用户裁定）：§8.3/§8.4 口径注记——`HomeScreen` 挂载每次主动调 `syncDevicesFromServer()`（`GET /xiaozhi/device/list`，接口契约归 `moecat-device`）；原「设备入口零上行请求」表述按新口径废除（分发先拉）；`devices` 分区 `loaded` 标识移除（归 `moecat-device` TBL-1），本组件登记处仍无新增条目（复用 `moecat-device` 的 store/api 单点）。
