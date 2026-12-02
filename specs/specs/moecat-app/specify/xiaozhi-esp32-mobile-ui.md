# 界面设计：xiaozhi-esp32-mobile — moecat-app 导航骨架与机制装配

> 子工程：`xiaozhi-esp32-mobile`。本份写**视觉样式 / 组件选型 / 布局实现 / 落点**；界面要素与行为口径在 `spec.md`（F-1~F-9），机制结构在 `data-model.md` §2~§9（本份只引用不复制），接口契约在 `xiaozhi-esp32-mobile-api.md`。
> **本份不定义具体图片资源、不列具体请求/事件、不列具体令牌取值、不列具体语种与译文**；登录界面视觉规格在 **§4.1**（归属 `20261103_moecat-auth`，第 10 轮落盘；本条在自身登记处登记其文案键、译文与图标，不改机制层）。
> 基线符合性：**通过**（同 `design.md` §4）。状态：**已冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」——shell 分节 CHK-1/2/4/5/7/10/17 与 DEC-1~DEC-8、i18n 分节 CHK-13~16 与 DEC-10~12、auth 分节 CHK-20~25 与 DEC-13~18 全部按推荐口径闭环回写并删除分节；CHK-11/CHK-18/CHK-19/DEC-9 此前已闭环）。

## 1. 页面清单与导航拓扑

### 1.1 主页面 / 子页二分（AC-4 的判定基数）

| 类 | 数量 | 屏 | 底部导航 | 归属需求 |
|---|---|---|---|---|
| 主页面 | 4 | `Main` 首页、`AI` AI 设置、`Sleep` 睡眠、`Me` 我的 | 呈现 | `moecat-home` / `moecat-ai` / `moecat-sleep` / `moecat-me` |
| 主页面（离线态） | 1 | `Offline` 首页离线态 | **呈现**（与原型一致，CHK-4） | `moecat-home` |
| 子页 | 17（栈内 16） | `Expr` / `Trigger` / `Watch` / `Pair1` / `Pair2` / `Pair3` / `Pair4` / `DeviceInfo` / `DevMode` / `Remind` / `Lang` / `Privacy` / `Help` / `About` / `Consent` / `Login`（登录守卫界面，`tab=null` 不入栈，归 `20261103_moecat-auth`）/ `PermPrompt` | **不呈现** | 见 `data-model.md` §7 |

- 逐屏入边（哪个屏能到哪个屏）与归属栈：**单点定义**在 `data-model.md` §7，本份不复制。
- 计数口径：上表子页 17 中 `Login` 为守卫界面、`tab=null` 不入任何栈，故**栈内 = 5 主 + 16 子 = 21 屏**，另 1 屏守卫界面在导航容器外渲染（合计仍 22）。
- 原型第 23 个文件 `Interface.dc.html` 是协议文档页（`760×960`），不出界面，不登记为屏。
- 呈现判定实现：导航容器的自绘 `tabBar` 读当前聚焦栈深度——栈根（`index === 0`）且该屏 `kind === 'main'` 才渲染；否则返回 `null`（一处判定覆盖栈内 16 屏子页，避免每屏各写一份）。
- **守卫界面不入导航栈**：守卫未通过时由 `LaunchGate` 在 `NavigationContainer` **之外**渲染该守卫的 `fallback`（登录界面由 `20261103_moecat-auth` 注册），不占 home 栈、不影响栈深断言；全部通过后才挂载导航容器；`data-model.md` §7 中的 `Login` 行为 `tab=null`，只用于屏清单与 owner 归档（栈内合计 21 屏，另 1 屏为守卫界面）。

### 1.2 导航容器视觉规格（`MoeCatTabBar`，尺寸取原型实测值）

> 颜色项一律取令牌键，**具体取值由 `theme/values.ts` 提供，本份不列具体色值**（AC-10）。

| 项 | 取值 |
|---|---|
| 定位 | 绝对定位，相对内容区左右各 12、距底 10（再叠加安全区底部 inset） |
| 尺寸 | 高 76；宽 = 内容区宽 − 24 |
| 圆角 | 28 |
| 底色 | `nav.bg`（**不透明实色**，由唯一取值表 `theme/values.ts` 的 `nav` 域组提供；2026-11-07 用户纠偏「底部导航不要背景透明」拍板方案 A。本条不新增色值字面量，不改共享 `panel` 键） |
| 描边 | 1 px `line` |
| 排布 | 4 等分（`grid-template-columns: repeat(4, 1fr)`） |
| 单项结构 | 图标（26×26，`viewBox 0 0 24 24`，`fill=none`，`stroke-width` 选中 1.9 / 未选中 1.8）＋ 文案（12 px）＋ 选中指示条（22×3，圆角 2） |
| 选中项 | 文案与图标色 `accent`、字重 700、指示条显示（渐变 `gradientNav`） |
| 未选中项 | 文案与图标色 `subText`、字重 500、指示条不渲染 |
| 语义 | 选中项带 `accessibilityState={{ selected: true }}`（对应原型 `aria-current="page"`），AC-1 的「选中语义标识」以此为准；同一时刻恰好 1 项 |
| 文案顺序 | 固定：首页 / AI / 睡眠 / 我的（`MOECAT_SCREENS` 中 `kind='main'` 的四个入口，不得增删改序） |

图标（本组件只做 4 个导航图标；页内其他图标归各屏需求）：

| 入口 | 图形 | 原型 path 摘要 |
|---|---|---|
| 首页 | 房子 | `M4 11l8-7 8 7v8.5a1.5 1.5 0 0 1-1.5 1.5H15v-6H9v6H5.5A1.5 1.5 0 0 1 4 19.5z` |
| AI | 对话气泡/星形（原型第 2 项） | 取原型 `AI.dc.html` 导航项 `svg` 的 path 原值 |
| 睡眠 | 月亮 | 取原型 `Sleep.dc.html` 导航项 `svg` 的 path 原值 |
| 我的 | 人形 | 取原型 `Me.dc.html` 导航项 `svg` 的 path 原值 |

> 4 个 path 在 implement 时从 5 个主页面的 `nav` 区块逐字拷贝（同一入口在各屏取值一致，取任一屏即可）；拷贝进 `MoeCatTabBar` 一处，页面不得复制图标。

### 1.3 启动路由与占位骨架

| 项 | 口径 |
|---|---|
| 初始路由 | **守卫链求值后决定**：零守卫 → 直进 `Main`（AC-24）；注册了守卫且未通过 → 只渲染该守卫 `fallback`，导航容器不挂载（AC-29） |
| 启动前置挂载点 | `MoeCatApp` 内部：`Store → LaunchGate →（全部通过）CommProvider → NavigationContainer`；守卫求值只读状态中心 |
| 后续接管点 | `20261102_moecat-onboarding` 注册「隐私同意」守卫（排在登录之前）、`20261103_moecat-auth` 注册「登录」守卫；本条不注册任何守卫 |
| 占位骨架（未交付屏） | 深底 + 屏标题 + 「该页面由 `<owner>` 交付」+ 设备摘要（型号 / 电量 / 在线，来自状态中心设备分区；空值为「未连接」）+ 统一返回控件；不得空白、不得崩溃、不得产生异常跳转（AC-2 / AC-6） |
| 未登记屏 id | 不导航、不渲染空页（开发日志 warn）；注册表外的跳转不出现白屏 |
| 子页返回控件 | **由框架统一外壳提供**（`ScreenShell`，§8 MC-2）：标题按 `titleKey` 取用、返回按钮统一走 `goBack()`；占位骨架与真实子页一律不在屏内自绘标题栏或返回控件 |
| 旧入口 | 已物理删除（AC-25），不提供任何入口、不提供调试直入（AC-24 / AC-26，已拍板） |

### 1.3.1 框架层统一头部外壳（20261110_moecat-header）

| 项 | 口径 |
|---|---|
| 覆盖范围 | 注册表 25 项中声明 `header !== 'none'` 的 **20 屏**（`Offline` + 19 个 `tab !== null` 子页）由 `MoeCatApp.tsx` 的 `Stack.Screen` 统一包 `ScreenShell`；声明 `header === 'none'` 的 **5 屏**（登录页 `Login`、四个页签根屏 `Main` / `AI` / `Sleep` / `Me`）按用户 CHK-26/CHK-27 答复**完全不经过外壳包装**、维持原型形态；导航容器外的协议屏等维持现状（屏内返回控件保留） |
| 头部显隐 | 按注册项 `header` 声明：`title-back`（标题 + 返回）/ `title-only`（仅标题）/ `none`（**不套外壳**）；判定只看该显式声明，不靠 `kind` / `tab` 隐式推导（DEC-20 定稿） |
| 标题 | 只经 `t()`/`useText()` 按 `titleKey` 取得，键值只在 `i18n/locales/<lang>.ts` 登记；切换语言即重取（AC-51） |
| 返回 | 唯一入口 `goBack()`；仅 `title-back` 屏呈现返回按钮；不套外壳的 5 屏无框架返回按钮；Android 硬件返回口径（AC-33）零变更。**返回按钮视觉（对齐原型 Lang/Privacy/About.dc.html 头部，20261111 细化）**：44×44 圆形（`backBtn.radius`=22），底色取 `backBtn.bg` `rgba(40,26,92,0.7)`、描边取 `backBtn.border` `rgba(170,120,255,0.35)`；内部白色 SVG chevron（20×20，`stroke`=tokens.text 即 `#FFFFFF`、线宽 2、路径 `M15 5l-7 7 7 7`）；**无可见"返回"文字**，仅 `nav.back.a11y` 作无障碍标签（AC-51 零可见字面量） |
| 视觉取值 | 头部容器取主题令牌键，零色值字面量（AC-12 同款扫描口径）；标题 `fontSize.header`=19px / 700 / tokens.text（白），返回按钮取 `backBtn` 令牌组（size/radius/icon/bg/border），chevron 取 tokens.text |
| 屏内约束 | 套外壳屏的内容区不得再出现标题栏 / 返回控件；既有 7 处自绘头部随本需求删除（CHK-30 按推荐纳入）；不套外壳屏按各自归属需求原样保留 |
| 逐跳清单 | `titleKey` → `ScreenShell` → `t()` → 头部 Text（1 跳）；`header` → `MoeCatApp` 包装判定 → `ScreenShell` → 返回 Pressable → `goBack()`（1 跳）；两跳均由 IP-13 在真实装配下断言 |
| 无平台配置变更 | 纯前端代码改动，无实体 / 视图 / 字典 / 菜单配置对象；本工程按工作区规则禁用 VP 实体配置 |
| 变更记录 | `20261110_moecat-header` 推翻 §1.3 原「真实子页返回样式归各屏需求」条款（`UI-CHA-03`，`pending-impl-sync`，`batchId=20261110-spec-01`）；新增本节（受影响 AC-50~AC-54）；`20261110_moecat-header` 定稿轮：按用户答复改覆盖范围为 21 屏套外壳 / 5 屏不套外壳，`none` 语义由「不呈现头部」改为「不套外壳」（受影响 AC-50, AC-52, AC-53, AC-54）；`20261111` 二级页返回按钮视觉对齐原型：推翻 §1.3.1 原「返回 = `‹` 符号 + 返回文字」实现口径，改为圆形图标按钮（`backBtn` 令牌组）+ 白色 chevron + 无可见文字；标题字号补 `fontSize.header`=19px 档；影响 `ScreenShell.tsx` + `theme/{schema,values}.ts` + `nav/i18n-entries.ts` 与两 locale（`nav.back` → `nav.back.a11y`）；AC-50~54 视觉细化（非新增 AC） |

### 1.4 页面交互形态（「普通页面」口径，INV-11 / AC-36 / SC-5）

> 本条交付的屏全部是导航骨架与占位骨架，**页面不携带任何与服务端对话的代码**；下表是给本条之后所有屏需求（`moecat-home` / `moecat-ai` / `moecat-sleep` / `moecat-me` / `20261103_moecat-auth` 等）的强制写法约束。

| 项 | 口径 |
|---|---|
| 触发方式 | 与普通 RN 页面一致：`Pressable`/`Button` 的 `onPress`、`TextInput` 的 `onChangeText`、开关的 `onValueChange`、表单的 `onSubmit`；**无任何“命令输入框 / 发送命令”类演示控件**（原型装置属演示装置，不迁，INV-1） |
| 事件处理器内只允许三件事 | ① 维护本页 UI 局部态（开/关弹窗、输入草稿）；② **直接调用统一请求封装**（API-1 `request`，传该请求的实际参数）并依据**统一响应体**（状态/错误码/错误描述，AC-41）显示成败；③ 导航（`navigateTo` / `goBack`）（第 7 轮：无动作层中转） |
| 读值 | 只用 `useStore('<分区>')`（INV-3）；**不读帧、不读连接状态、不自持设备事实副本** |
| 写值 | 页面对通信事实分区**不直接 `write`**（写入入口只有通信层一处，AC-34）；需告知服务端的动作一律走统一请求封装 |
| 页面内不得出现（两类字面量） | WS 帧结构（`t:'evt'`、`{t:`、`PushFrame` 等）/ 通道类型（`'net'`/`'sim'`/`createChannel`/`WebSocket`/`fetch`）；页面**允许且只允许**经统一请求封装发上行——`request(` 经封装入口不算违规，直用 `fetch`/`WebSocket` 才算（机判见 `quickstart.md` S-7，AC-36） |
| 请求封装来源 | `src/moecat/comm`（API-1/API-3），由本组件交付；页面事件处理器直接调用，**无动作模块**（第 7 轮） |
| 失败/降级感受 | 请求失败不抛异常到页面（统一封装返回**失败态响应体**：状态非成功 + 错误码/错误描述，API-1）；页面至多显示“未生效”类轻提示，**不得把帧/超时/通道术语写到用户可见文案上** |
| 登录屏例外（F-9） | 登录界面**没有与服务端对话的需求**，事件处理器只调 `auth` 会话模块（本地纯逻辑：发送验证码 / 提交校验）或就地提示；仍属常规事件触发的普通页面，**不引入动作层、不发上行请求、不写帧/通道字面量**（AC-36/INV-11 仍成立；DEC-13 已定稿：`src/moecat/auth/` 本地会话模块，不走统一封装） |

### 1.5 文案取用（多语言机制，INV-12 / AC-37~AC-40）

> 本节只定**界面怎么取文案**的写法约束，**不列任何具体语种与译文**——语种清单归 `20261102_moecat-me`，各屏文案归各屏归属需求；机制结构见 `data-model.md` §8，对外入口见 `api.md` API-11。

| 项 | 口径 |
|---|---|
| 取用方式 | 界面内所有**用户可见文案**一律经 `t('文案键')` 或 `useText()` 取得；**界面代码内不得出现用户可见文案字面量**（AC-37；机判见 `quickstart.md` S-8） |
| 文案键 | 形如 `<域>.<语义>` 的点分小写英文名（DEC-12）；键集在 `i18n/schema.ts` 声明（**零文案字面量**），取值在 `i18n/locales/<lang>.ts`（**唯一文案出处**） |
| 语言状态 | 「当前语言」只存状态中心的**一个分区**（由 `20261102_moecat-me` 注册）；界面**只读该分区**、**不自持语言副本**（AC-40/INV-12） |
| 切换方式 | 语言入口屏（`Lang`，归 `20261102_moecat-me`）调 `setLanguage(lang)`；切换后**所有引用同键的元素同步重渲染**，不需重启、无半新半旧（AC-38） |
| 缺键表现 | 当前语言缺该键 → 默认语言 → 仍缺 → 显示**键名**；不白屏、不崩溃，每次回落留可观察记录（AC-39） |
| 跨屏一致性 | 同一文案键在任意屏取到的值必须一致（同一键集 + 同一取值表 + 同一语言状态）；跨屏接入由各屏归属需求落地（AC-37） |
| 覆盖 AC | AC-37、AC-38、AC-39、AC-40 |

## 2. 主题令牌（消费口径）

- 键集与旧键别名：**单点真源** `data-model.md` §5.1；具体取值只在 `theme/values.ts`（本份不列取值，避免双写漂移）。
- 定义与字面量唯一处：`theme/values.ts`（AC-12 静态扫描豁免该文件）；`theme/schema.ts` 与 `theme/tokens.ts` 只声明/再导出。
- 根容器与状态栏：根视图背景取 `bg`；状态栏前景为浅色（`barStyle="light-content"`）；生效取值全部来自本条取值表（AC-11）。
- 令牌消费映射（下表是**用哪取哪**，不是取值表）：

| 界面元素 | 取用键 |
|---|---|
| 根容器 / 页面底色 | `bg` |
| 卡片 / 列表项 | `card`（分层容器用 `panel`） |
| 底部导航底色 | `nav.bg`（不透明实色，仅导航容器取用；`panel` 的半透明取值仍供其它分层容器使用） |
| 分隔线与描边 | `line` |
| 标题文本 | `text` |
| 次要说明 | `subText` |
| 占位/辅助文本 | `hint` |
| 选中态 / 主强调 | `accent` |
| 成功 / 警告 / 错误语义 | `ok` / `warn` / `err` |
| 导航选中指示条 | `gradientNav` |
| 主按钮 / 强调面 | `gradientPrimary` |
| 品牌字 / 标题 / 数字 | `fontDisplay`（DEC-3 已定稿：Fredoka 本地化 + 中文系统字体） |
| 正文 | `fontBody` |
| 圆角 / 间距 / 字号 | `radius` / `space` / `fontSize` |

## 3. 资源取用（页面侧口径）

- 机制：**注册表 + 取用入口 + 缺项占位**（结构见 `data-model.md` §4）；**本份不列图片清单**，图片由各屏需求在自身登记处 `registerAsset({ id, source, owner })` 登记（AC-14）。
- 页面写法：`const src = asset('<登记方声明的 id>');` → `<Image source={src} />`；**禁止**写 `require('../../assets/...')` 或字符串路径（AC-15）。
- 平台差异只在注册表吸收：原生侧得到可渲染的资源 id、Web 侧得到 Vite 处理后的可渲染引用（AC-16）；页面不做平台判断。
- 缺项：`asset()` 返回占位资源（灰块），不抛异常、不白屏；零登记时应用仍可启动（AC-14/AC-31）。
- 登记方的资源引入方式已定稿（DEC-5）：**登记处 `registry.entries.ts` 用 ESM `import` 优先**、`require()` 回落、平台变体（`.web.tsx` 等）仅兜底且**仅限登记层**。

## 4. 组件映射（含新组件标记）

| 组件 | 性质 | 落点 | 职责 | 备注 |
|---|---|---|---|---|
| `MoeCatApp` | **新组件** | `src/moecat/nav/MoeCatApp.tsx` | 组装 Store Provider → LaunchGate → Comm Provider → NavigationContainer | 需单独评审（应用的唯一外壳） |
| `MoeCatTabBar` | **新组件** | `src/moecat/nav/MoeCatTabBar.tsx` | 4 入口自绘导航 + 选中态 + 可见性判定 | 库内无等价物（`bottom-tabs` 默认 TabBar 视觉不符原型，须自绘） |
| `PlaceholderScreen` | **新组件** | `src/moecat/nav/PlaceholderScreen.tsx` | 未交付屏的占位骨架 | 随各下游需求交付逐步被真实屏替换（注册表换行即可） |
| `MoeCatStoreProvider` | **新组件** | `src/moecat/store/MoeCatStoreProvider.tsx` | 分区注册表 + 读/写/订阅 + `useStore` | 契约见 `api.md` API-2；零内置分区（AC-28） |
| `LaunchGate` | **新组件** | `src/moecat/launch/LaunchGate.tsx` | 按序求值守卫，未通过时渲染该守卫 `fallback` | 契约见 `api.md` API-7；本条不注册任何守卫（AC-29） |
| `MoeCatCommProvider` | **新组件** | `src/moecat/comm/MoeCatCommProvider.tsx` | 单例通信 + **通道装配**（`createChannel`）+ 推送帧写入设备分区；导出**统一请求封装**（API-1）与 `getComm()`（非 hook 入口，页面/测试可用） | 契约见 `api.md` API-6 / API-10；对话对象只有服务端（INV-10/AC-34） |
| `comm/channel/{request,push,sim}` | **新组件** | `src/moecat/comm/channel/` | 上行 HTTP 请求实现（**被统一封装调用**，页面不触碰） / 下行 WebSocket 推送通道 / 本地回环装配位 | 选型与结构见 `data-model.md` §3 / `api.md` API-9 / DEC-8；**无 `poll` 档位、无设备直连** |
| 屏幕栈容器 | 复用第三方 | `@react-navigation/native-stack` | 每主入口一条栈 | 自绘 TabBar 经 `bottom-tabs` 的 `tabBar` 属性注入 |
| 图标 / 渐变 | 复用第三方 | `react-native-svg` | 4 个导航图标 + 指示条渐变 | DEC-2 已定稿（候选 A） |
| 安全区 | 复用既有依赖 | `react-native-safe-area-context` | 导航底部 inset | 已在依赖内，不新增 |
| `LoginScreen` | **新组件**（归属 `20261103_moecat-auth`） | `src/moecat/auth/LoginScreen.tsx` | 登录界面全部视觉与表单交互（§4.1）；守卫 `fallback` 直接渲染它 | `tab=null` 不入栈，在导航容器外渲染（旧入口已物理删除，AC-25） |
| `auth/` 会话模块 | **新模块**（非组件） | `src/moecat/auth/{types,index}.ts` | `session` 分区注册 + 登录守卫注册 + 本地校验与倒计时 | 契约见 `api.md` API-12；**零上行请求、零持久化键**（AC-49） |
| 第三方入口图标 | **新资源登记**（归属 `20261103_moecat-auth`） | `src/moecat/assets/registry.entries.ts` | 微信 / Apple / 本机号码一键登录三个图标 | 经 `asset(id)` 取用、缺项占位（AC-14/DEC-17） |

> **登录界面与登录态分区不在本条交付**：界面、表单校验与登录态分区均由 `20261103_moecat-auth` 注册（经 `registerLaunchGuard` 提供登录守卫 + `registerSlice` 提供登录态分区）；本条只提供它们依赖的两个机制组件 `LaunchGate` 与 `MoeCatStoreProvider`。

### 4.1 登录界面（`Login` · 归属 `20261103_moecat-auth`，第 10 轮落盘）

> 事实源：原型 `Login.dc.html` 的**二手取证**（`specs/changes/20261102_moecat-shell/20261102_moecat-shell_report.md` 第 2 轮「取证」段；原 HTML 未随工作区交付）。
> 本节只写**视觉与布局**；界面要素、校验顺序与四态口径在 `spec.md` F-9，接口在 `api.md` API-12，数据结构在 `data-model.md` §9。

| 项 | 取值 / 口径 |
|---|---|
| 装配位置 | `LaunchGate` 在 `NavigationContainer` **之外**渲染；`MOECAT_SCREENS` 中 `Login` 为 `tab=null`、不入任何栈、不呈现底部导航 |
| 内容区 | `390×844` 内容区本身，不带手机外框装饰（INV-1）；安全区由 `react-native-safe-area-context` 处理 |
| 背景 | 取 `bg` 键；径向辉光类效果若需要，只取 `gradientPrimary`（**不新增色值字面量**，AC-12/AC-49） |
| 品牌区 | 标题 + 副标题 + 品牌图形；图形经 `asset('<本条登记的 id>')` 取得，零登记时显示灰块占位（AC-14） |
| 手机号输入 | `+86` 固定区号（同行左侧 + 分隔线）+ 数字键盘文本框；边框取 `line`、输入底色取 `card`、占位文案取 `hint`；圆角 `radius.md`、内距 `space.md` |
| 验证码输入 | 数字键盘文本框 + 行内「获取验证码」按钮（倒计时期间显示剩余秒数）；按钮禁用态取 `subText`、可点态取 `accent` |
| 协议勾选 | 复选框 + 一行可换行文案（协议名可点）；文案取 `subText`、勾选态取 `accent`；**默认未勾选** |
| 主按钮 | 满宽、圆角 `radius.pill`、底色取 `gradientPrimary`、文案取 `text`；**不置灰不禁用**（提交被拒时就地提示，F-9） |
| 第三方入口 | 分割线 + 三个图标按钮（微信 / Apple / 本机号码一键登录）；图标经资源注册表取用；**Apple 仅 iOS 可见**（以平台取值判定，不写两套页面） |
| 失败提示 | 表单下方就地文本，取 `err` 键；不弹窗、不跳转、不遮挡主按钮 |
| 文案 | 全部用户可见文案经 `t('auth.<语义>')` / `useText()` 取得；**界面代码零文案字面量**（AC-37/AC-49），键与译文由本条在自身登记处登记（CHK-23 已定稿） |
| 图标与资源 | 本条在 `assets/registry.entries.ts` 登记 3 个第三方图标；缺项走占位（DEC-17 已定稿） |

**页面控件 → 字段 / AC 追溯**：

| 控件 | 文案键（键名示意；DEC-12 已定稿：`<域>.<语义>` 点分小写英文 + `Record` 全量必填） | 数据字段（API-12） | 回链 AC |
|---|---|---|---|
| 手机号输入 | `auth.phone.placeholder` | `input.phone` | AC-42 / AC-43 |
| 发送验证码 | `auth.code.send` / `auth.code.countdown` | `AuthResult` / 倒计时局部态 | AC-42 / AC-44 |
| 协议勾选 | `auth.agreement.text` | `input.agreed` | AC-42 / AC-43 |
| 登录按钮 | `auth.submit` | `signIn()` | AC-42 / AC-43 / AC-45 |
| 第三方入口 | `auth.thirdparty.*` / `auth.thirdparty.unavailable` | 无（占位） | AC-42 / AC-48 |
| 失败提示 | `auth.error.empty` / `agreed` / `phone` / `code` | `AuthResult.reason` | AC-43 |

> 逐跳清单见 §6 行 9；本屏**不发任何上行请求**，事件处理器调 `auth` 会话模块（本地纯逻辑），故不写 WS 帧 / 通道类型字面量（AC-36 / INV-11 仍成立）。
> 约束传递：登录界面同样受主题令牌（AC-10/AC-12）、资源注册（AC-14）、状态中心（AC-27/AC-28/INV-13）约束，不得新增色值、不得自持登录态副本。

## 5. 界面四态（本条骨架）

| 态 | 口径 |
|---|---|
| 加载 | 无独立加载态：导航与占位骨架同步渲染（≤1 帧），不出现白屏（AC-2）；**下行 WebSocket 未连接/重连中不阻塞界面**（设备摘要取分区初始值「未连接」，AC-32）；上行请求在途也不阻塞界面（发出即计 `sent`，失败只计数） |
| 空数据 | 设备分区无值 → 占位骨架的设备摘要显示「未连接」；有值 → 显示型号/电量/在线（AC-20/AC-21） |
| 错误 | 目标屏未登记 → 占位骨架 + 可观察提示；非法帧 → 界面不变化（由通信层吞掉并计忽略）；守卫求值抛错 → 按未通过处理并留日志；**登录校验四类失败**（缺项 / 协议未同意 / 手机号非法 / 验证码非法）按 §4.1「失败提示」在表单下就地给一条对应文案，不弹窗、不跳转、会话不变（AC-43） |
| 无权限 | 守卫未通过 → 只渲染该守卫 `fallback`，主界面（四入口与主页面）不挂载（AC-29 / INV-9）；**登录守卫未通过即渲染 `LoginScreen`**（容器外、`tab=null`、四入口与主页面渲染 0，AC-47）；系统权限申请说明屏（`PermPrompt`）归 `moecat-onboarding` |
| 加载（登录态） | 登录校验与守卫重求值同步完成，不留白屏、不出现全局加载遮罩；`LoginScreen` 表单初始为空、协议未勾选，发送按钮显示「获取验证码」（F-9 四态） |

## 6. 跨容器参数逐跳清单（防断链）

> 判定口径：**「已通」= 值到达消费方且该跳有测试实际断言过这个值**；只靠隐式透传、无用例断言的跳记「半通 / 未接通」，不得写「已通」。

| # | 值 | 发送方 | 第 1 跳 | 第 2 跳 | 消费方 | 缺跳后果 | 状态 |
|---|---|---|---|---|---|---|---|
| 1 | 设备分区值 | 通信层收到服务端下发的推送帧 → `store.write('device', patch)` | ① `MoeCatStoreProvider` 合并并通知 | ② 页面 `useStore('device')` 读取 | 占位骨架设备摘要；下游各屏 | 首帧读到空值 → AC-21 断、摘要恒「未连接」 | **已通**（IT-2 真渲染 Store Provider + 真 Navigator，断言叶子取值；**写入入口只有通信层一处，无第二条来路（设备直连）→ AC-34**） |
| 2 | 目标屏 id 与 `params` | 页内入口控件 `navigateTo(id, params)` | ① `NavigationContainer` 路由状态 | ② 目标屏 `route.params` | 目标屏（本条消费 `id` 决定占位文案） | 占位文案丢屏名、下游屏拿不到入参 | **半通**：id 已通（IT-1）；`params` 本条无消费方，由下游需求落地并补断言 |
| 3 | 当前主入口选中态 | 导航状态（`route.state.index` / focused route） | ① `tabBar` 属性注入 | ② `MoeCatTabBar` 的 4 个 `selected` | 4 个入口项的视觉与语义 | 选中态不迁移 → AC-2 断；两项同时选中 → AC-1/INV-5 断 | **已通**（IT-1 断言同一时刻选中数 = 1 且随切换迁移） |
| 4 | 底部导航可见性 | 当前聚焦栈深度 | ① 自绘 `tabBar` 计算 | ② 返回 `null` 或渲染 | 5 个主页面 | 子页仍显示导航 → AC-4 断；主页面不显示 → AC-1 断 | **已通**（IT-1 按拓扑穷举断言导航节点存在性） |
| 5 | 语言 `zh/en/ja/ko`（跨屏） | `Lang` 屏（`moecat-me`） | ① 状态中心**语言分区**（由 `moecat-me` 注册；机制层零内置分区） | ② 各屏经 `useText()` 读取消方言卡（`moecat-ai`） | AI 屏方言卡显隐 | 语言改了 AI 页不响应 → AC-38 断 | **已接通（机制侧）**：本条交付**取用入口 + 回落链 + 语言分区读写**（IP-9 断言「切换 → 写分区 → 同键元素同步重渲染」与「缺键 → 回落默认语言 → 仍缺显示键名」，AC-38/AC-39）；**但取值表与 4 语种清单本身属 `moecat-me` / `moecat-ai` 各自落地**（本条零预置语种与译文，AC-40），跨屏具体文案一致性由各屏补断言 |
| 6 | 启动守卫求值 | `LaunchGate` | ① 按 `order` 逐个 `evaluate(store)` | ② 首个未通过 → 渲染该守卫 `fallback` | 守卫界面 / 导航容器 | 未通过仍挂主界面 → AC-29 断；零守卫进不了主界面 → AC-24 断 | **已通**：IP-6 注册测试守卫（通过/不通过）真渲染 `App → Store → LaunchGate → Navigator` |
| 7 | 通道类型/状态 | 装配处 `createChannel(mode)`（`mode` 只有 `'net' \| 'sim'`） | ① `MoeCatCommProvider` 持有 `CommChannel` | ② 页面只见**统一请求封装**（通道对象不可达） | 页面经封装发上行请求；页面只读分区值 | 页面偷读 `mode`/`push.state` → AC-36 断；直连网络 → AC-23 断 | **已通**：IP-5 两种装配对比**请求序列** + 静态断言页面零通道字面量；IP-8 断言零设备直连与推送帧/统一响应体各自单点（AC-34/AC-35/AC-41） |
| 8 | 请求结果（成功/失败 + 业务数据） | 统一请求封装（API-1） | ① 封装内防抖/超时/错误归一 → HTTP 请求 → **统一响应体**解包 | ② 页面拿到 `MoeCatResponse`（状态/错误码/错误描述/业务数据，AC-41） | 页面事件处理器（据此显示成败提示） | 页面收到异常 → AC-41 断；页面自行解析 HTTP 文本 → AC-36 断 | **已通（机制侧）**：本条交付封装与统一响应体（IP-2/IP-5 断言）；具体请求的成功/失败呈现归各屏归属需求 |
| 9 | 登录态（`session` 分区） | `LoginScreen` 常规事件 → `signIn()`（本地校验，API-12） | ① `auth/index.ts` 经 `store.write('session', patch)` 写**唯一**一次 | ② `LaunchGate` 订阅该分区 → 登录守卫 `evaluate` 重求值 | 守卫全通过 → 挂载 `NavigationContainer`（首页选中）；未通过 → 继续渲染 `LoginScreen` | 分区写完但守卫不重求值 → 永远停在登录页（AC-47 断）；页面自持第二份登录态 → INV-13/AC-46 断；把 `Login` 注册进栈 → 导航壳提前挂载（AC-29 断） | **未接通（待 IT-10）**：本轮只落设计态；`MoeCatAuthIT` 必须真渲染两段装配链并逐跳断言值，**不得**桩掉 `LaunchGate` 或由测试直接写分区喂登录成功 |

## 7. 页面变更记录

- `20261117_sleep-converge-real` **sleep 组件回流：`SleepTheme` 子屏删除、屏数回退（CHK-1 定稿）**：Sleep「屏幕主题」入口与 `SleepTheme` 子屏随睡眠档位收敛删除（用户拍板「连入口一起删除」、2026-11-17 「checklist都按推荐做」），§1.3.1 覆盖范围 / §8 MC-1 联合类型与入栈口径 / MC-2 编排顺序的计数同步回退（注册表 26→25 项、套外壳 21→20 屏）；`registry.ts` 删行随该需求实现阶段执行；存量违规文件 `xiaozhi-esp32-mobile-api.md` 按 20261110 冻结口径仍零改动（受影响 AC-50, AC-52, AC-53）。
- `20261110_moecat-header` **定稿轮（2026-11-10，用户 CHK-26/CHK-27 答复）**：§1.3.1 覆盖范围改为「21 屏套外壳 / 5 屏不套外壳」、`header === 'none'` 语义改为不套外壳、返回与屏内约束按套外壳屏收窄；§8 MC-1 入栈口径与 MC-2 编排顺序同步；联动回写 `moecat-me` / `moecat-device` 的「顶部栏」条款并为 `moecat-ai` / `moecat-home` / `sleep` / `moecat-auth` 登记不套外壳注记（`moecat-protocol` 按推荐零改动）。契约已冻结（受影响 AC-50, AC-52, AC-53, AC-54）。
- `20261110_moecat-header` **框架层统一头部外壳（`UI-CHA-03`，`pending-impl-sync`，`batchId=20261110-spec-01`）**：§1.3「子页返回控件」行由「真实子页的页内返回样式归各屏需求」改写为「由框架统一外壳提供」；**新增 §1.3.1**（覆盖范围 / 头部显隐 / 标题取用 / 返回 / 视觉取值 / 屏内约束 / 逐跳清单 / 无平台配置变更）；占位骨架不再自绘返回控件。各归属屏组件 ui 份里「顶部栏返回控件 + 标题」条款的联动回写待 CHK-30 裁定后在同一 worktree 执行（受影响 AC-50~AC-54）。

- `20261102_moecat-shell` **2026-11-07 用户纠偏「底部导航不要背景透明」（`UI-CHA-02`）**：§1.2 导航容器底色由 `panel`（半透明版本）改为 **`nav.bg`（不透明实色）**，并在 §2 令牌消费映射补「底部导航底色 → `nav.bg`」一行。口径：导航浮于内容区之上，实色遮住其下内容；共享 `panel` 保持半透明供其它分层容器使用（避免连带改 10+ 处消费方）；`nav` 属 `data-model.md` §5.1 域组取值、不占语义色 10 键、具体取值仍只在 `theme/values.ts`。用户已拍板方案 A；被否：全局改 `panel`（扩围 + 实色 / 半透明混搭）、改取 `card`（变暗 + 语义挪用）。对端同步：`spec.md` F-1 / AC-5 / `F-CHA-03`、`design.md` `D-CHA-02`、`data-model.md` `DM-CHA-02`、`tasks.md` T33。（受影响 AC-5）
- `20261102_moecat-shell` / `20261104_moecat-i18n` / `20261103_moecat-auth` **第 12 轮定稿冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）：header 状态=**已冻结**；§1.4 登录屏例外行 DEC-13 定稿；§2 `fontDisplay` 行 DEC-3 定稿；§3 资源引入方式 DEC-5 定稿；§4 图标/渐变行 DEC-2 定稿；§4.1 文案行（CHK-23）/图标行（DEC-17）/控件表键名注（DEC-12）定稿（受影响 AC-13, AC-37, AC-42, AC-48, AC-49）。
- `20261103_moecat-auth` 新增**登录界面内容**：header 改「登录界面视觉规格在 §4.1」；**§4.1 由「已拆出本条」占位改写为完整视觉规格**（装配位置 / 品牌区 / 手机号与验证码输入 / 协议勾选 / 主按钮 / 第三方入口 / 失败提示 / 文案键 / 图标登记 + 控件→字段→AC 追溯表）；§1.4 新增「登录屏例外：无服务端对话、只调 `auth` 会话模块」行；§4 组件映射新增 `LoginScreen` / `auth/` 会话模块 / 第三方图标三行；§5 四态改写错误态与无权限态、新增登录态加载行；**§6 逐跳清单新增行 9（登录态：页面 → 会话分区 → 守卫重求值 → 导航容器，状态「未接通（待 IT-10）」）**；header 的机制结构引用同步 `data-model.md` §2~§8 → §2~§9（受影响 AC-42, AC-43, AC-44, AC-45, AC-46, AC-47, AC-48, AC-49）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 7 轮纠偏（通信形态）：header 改「不列具体请求/事件」并补 DEC-9 缩小注记与 CHK-17/CHK-18；**§1.4 重写**——事件处理器内改为**直接调用统一请求封装**（无动作层中转）、页面内不得出现的字面量收窄为 WS 帧/通道两类（`request(` 经封装入口不算违规）、失败感受改为统一响应体；§4 组件映射 `MoeCatCommProvider` 职责改「推送帧写入 + 导出统一请求封装」、channel 行改「上行 HTTP 实现（被封装调用）」、**删动作模块行**；§6 行 1 发送方改推送帧、行 7 消费方改「页面只见统一请求封装」、行 8 由「动作结果」改为「请求结果 = 统一响应体（已通机制侧）」（受影响 AC-17, AC-18, AC-23, AC-34, AC-35, AC-36, AC-41）。

- `20261102_moecat-shell` 本份首轮建立：§1 页面清单（5 主 + 17 子）与导航容器视觉规格、§2 令牌消费映射、§3 资源取用口径、§4 组件映射（4 个新组件）、§5 四态、§6 跨容器参数逐跳清单（5 行）（受影响 AC-1, AC-2, AC-3, AC-4, AC-5, AC-6, AC-10, AC-11, AC-12, AC-13, AC-14, AC-15, AC-16, AC-21, AC-24, AC-26）。
- `20261102_moecat-shell` 按用户 2026-11-03 纠偏：§1.3 初始路由改为「登录界面」+ 启动门槛不入导航栈口径；§1.4 组件映射新增 `LoginGate` / `LoginScreen` / `MoeCatSessionProvider`（共 3 个新组件）；新增 §4.1 登录界面视觉规格（取值全部映射到既有令牌，不新增色值）；§6 逐跳清单新增行 6（登录态）（受影响 AC-24, AC-27, AC-28）。
- `20261102_moecat-shell` 按用户 2026-11-03② 纠偏（机制与内容分层）：标题改「导航骨架与机制装配」；§1.1 `Login` 改登录守卫界面、owner 改 `20261103_moecat-auth`；§1.2 导航色值全部改令牌键（不列具体色值）；§1.3 初始路由改「守卫链求值后决定」；§3 资源改为注册表机制（删 21 项清单与 `homeHero` 示例）；§4 组件映射删 `LoginScreen`/`MoeCatSessionProvider`/`LoginGate`，增 `MoeCatStoreProvider`/`LaunchGate`/`MoeCatCommProvider`/三档适配器；§4.1 登录视觉规格整段删移（归 auth）；§5 四态改守卫/通信口径；§6 行 1 改状态中心、行 5 改注册机制、行 6 改守卫链、新增行 7（适配器）（受影响 AC-10, AC-11, AC-14, AC-19, AC-20, AC-21, AC-23, AC-24, AC-27, AC-28, AC-29, AC-30, AC-31, AC-32）。
- `20261102_moecat-shell` 按用户 2026-11-04 纠偏（对话对象与拓扑）：header 新增 CHK-11；§4 组件映射 `transport/{sim,ws,poll}` 行改为 `comm/channel/{request,push,sim}`、`MoeCatCommProvider` 职责改「通道装配 + 两路帧写入」；§5 加载态改「下行 WebSocket 未连接/重连中不阻塞界面 + 上行在途不阻塞」；§6 行 1 发送方改「服务端下发的帧（`ack`/`evt`）」并补「写入入口唯一」、行 7 改 `createChannel(mode)`（`'net' \| 'sim'`）与 IP-8 引用（受影响 AC-19, AC-21, AC-23, AC-32, AC-34, AC-35）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 5 轮纠偏（页面交互形态去指令化）：header 改「不列具体动作函数」并补 DEC-9/CHK-12；**新增 §1.4 页面交互形态**（普通页面口径：常规事件触发 + 只调语义化动作函数 + 三类字面量命中 0）；§4 组件映射 `MoeCatCommProvider` 职责补 `getComm()` 导出、新增「动作模块（非组件）」行；§6 行 7 消费方改「仅动作模块取用通信」、状态列改「对比请求序列」，新增行 8（动作结果，未接通：动作本体归归属需求）（受影响 AC-19, AC-21, AC-23, AC-31, AC-34, AC-35, **AC-36**）。
- `20261104_moecat-i18n` 新增**多语言机制**：**新增 §1.5「文案取用」**（INV-12 / AC-37~AC-40：文案只经 `t()`/`useText()` 按键取得、界面零文案字面量、语言状态唯一真源、缺键回落并显示键名）；§6 行 5 状态由「未接通」改为「**已接通（机制侧）**」（IP-9 接住机制断言；取值表与 4 语种清单仍归 `moecat-me`/`moecat-ai`）；header 补 DEC-10~12 / CHK-13~16 与「不列具体语种与译文」；机制结构引用 `data-model.md` §2~§7 → **§2~§8**（受影响 AC-37, AC-38, AC-39, AC-40）。

## 8. 模块契约附录（前端子工程，本份承载）

> 按 `constitution` I-6 与 `specify` §C：`xiaozhi-esp32-mobile` 是前端子工程，模块导出签名 / 注册契约 / 跨组件 helper / 编排顺序 / 错误语义一律并入本份，**不另出 `<子工程>-api.md`**。存量 `xiaozhi-esp32-mobile-api.md`（2026-11-04 冻结）属历史违规文件：本轮**不引用、不扩写、零改动**；其存量引用面清理属文件级范围扩缩 + 已冻结契约变更，须用户显式拍板后另立需求（候选见 `specs/feedback/20261110-mobile-frontend-ui-design.md`），本轮不扩范围。

### MC-1 `MOECAT_SCREENS` 注册契约（本轮修订）

```ts
export type MoeCatScreenId = 'Main' | 'Offline' | /* …共 25 项，见 data-model.md §7 */ 'PermPrompt';
export type MoeCatHeaderMode = 'title-back' | 'title-only' | 'none';
export interface MoeCatScreenDef {
  id: MoeCatScreenId;
  titleKey: string;                 // 头部标题文案键（唯一文案出处在 locales）
  header: MoeCatHeaderMode;         // 头部显隐与返回按钮的唯一声明
  kind: 'main' | 'sub';
  tab: 'home' | 'ai' | 'sleep' | 'me' | null;   // null = 不注册进任何栈（仅守卫界面 Login）
  owner: string;
  component: React.ComponentType<any> | null;  // null → 占位骨架
}
export const MOECAT_SCREENS: readonly MoeCatScreenDef[];   // 长度 = 26
export function navigateTo(id: MoeCatScreenId, params?: Record<string, unknown>): void;
export function goBack(): void;
```

| 项 | 约定 |
|---|---|
| 注册点 | 新增一屏 = ① `registry.ts` 追加一行 ② 页面自身文件（SC-1 的「≤2 个注册点」）；不得改通信层或令牌表；**头部不需第三个注册点**（由外壳按注册声明自动提供，AC-53） |
| 入栈口径 | `tab=null` 不注册进任何导航栈、由 `LaunchGate` 在 `NavigationContainer` 之外渲染（AC-29）；注册表 25 项中 `header !== 'none'` 的 **20 屏套外壳**（含 `Offline` 与 19 个 `tab !== null` 子页）、`header === 'none'` 的 **5 屏不套外壳**（`Login` / `Main` / `AI` / `Sleep` / `Me`）；协议屏等容器外屏维持现状、不套外壳（与 §1.3.1、IP-13 一致） |
| 未实现屏 / 未登记 id | `component: null` → `PlaceholderScreen`（屏名 + `owner` + 状态摘要），且**占位屏同样走统一外壳、不再自绘返回控件**；`navigateTo` 收到未登记 id 不抛异常、不导航、开发日志 warn |
| 错误语义 | 缺文案键按 AC-39 三级回落并留可观察记录，不回落注册表中文、不白屏不崩溃 |
| 覆盖 AC | AC-1、AC-2、AC-3、AC-4、AC-6、AC-7、AC-8、AC-26、**AC-50~AC-54** |
| 变更记录 | `20261110_moecat-header` 用 `titleKey` / `header` 替换 `title` 中文硬编码（`UI-CHA-03`，`pending-impl-sync`，`batchId=20261110-spec-01`；**撤消本轮原拟 `API-CHA-01`**）；受影响 AC-50, AC-51, AC-53 |

### MC-2 `ScreenShell` 统一外壳模块契约（本轮新增）

| 项 | 约定 |
|---|---|
| 落点 / 导出 | `src/moecat/nav/ScreenShell.tsx`；导出 `withScreenShell(def: MoeCatScreenDef, Screen: ComponentType<any>): ComponentType<any>` 与外壳组件本身；`headerShown` 保持 `false`、自绘 `MoeCatTabBar` 不变 |
| 编排顺序 | `MoeCatApp.tsx` 的 `makeTabStack()` **仅对 `def.header !== 'none'` 的 20 个 `Stack.Screen`** 套 `withScreenShell`；`header === 'none'` 的 5 屏直接挂原组件、不生成任何外壳节点；包装层把 `navigation` / `route` 原样透传给屏组件、不改写；外壳 → 头部 → 内容区的渲染顺序固定 |
| 头部 | 标题只经 `t()`/`useText()` 按 `titleKey` 取得（零文案字面量、AC-51）；`header === 'none'` 不渲染头部节点；`header === 'title-only'` 不渲染返回按钮 |
| 返回 | 唯一动作入口 `goBack()`（MC-1），子页逐层弹、栈根不弹空；Android 硬件返回仍由 `registerAndroidBackHandler()` 独立处理（AC-33 零变更） |
| 安全区 | 外壳统一取一次安全区上边距；屏内原有自取 insets 由各归属需求按 CHK-30 裁定后收敛，避免双重留白 |
| 无平台配置变更 | 纯前端代码改动，无实体 / 视图 / 字典 / 菜单配置对象；本工程按工作区规则禁用 VP 实体配置 |
| 覆盖 AC | AC-50、AC-51、AC-52、AC-53、AC-54 |
| 变更记录 | `20261110_moecat-header` 新增（受影响 AC-50~AC-54） |
