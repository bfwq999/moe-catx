# 移动端 UI 视觉规格：moecat-me

> 组件：`moecat-me`。子工程：`xiaozhi-esp32-mobile`。事实源：原型 `moe-catx-20261019/moecat-app/design/project/{Me,Lang,Privacy,Help,About}.dc.html`（内容区 `390×844`）。
> 基线符合性：**N/A（纯内容登记，机制层归 moecat-app）**。状态：**已冻结**（2026-11-07，DEC-1~DEC-5 按推荐口径定稿）。
> 本份只写五屏视觉与布局；界面要素与 AC 在 `spec.md` F-1~F-5；文案键与译文归 `me.*`/`lang.*`/`privacy.*`/`help.*`/`about.*`（本期仅 `zh`/`en`，DEC-1）；资源经 `asset('me.avatar')` / `asset('about.appIcon')` 取用（DEC-3）。颜色一律取令牌键（AC-12）。

## 1. 我的主页与设置子页视觉规格

### 1.1 Me 屏
| 项 | 取值 / 口径 |
|---|---|
| 容器 | 根视图取 `bg`；内容区 `390×844`、安全区由 `react-native-safe-area-context` 处理；不带手机外框 |
| 头像卡 | 顶部卡片：圆角 `radius.lg`、底色 `card`、描边 `line`；头像为圆形（直径约 94，**渐变环**取 `gradientPrimary`）+ 编辑图标按钮（描边 `accent`、图标取 `accent`）；标题取 `text`（字重 700、`fontDisplay`）；副标题取 `subText`（AC-1 随绑定态） |
| 分组卡 | 两个分组各一卡片（底色 `card`、描边 `line`、圆角 `radius.lg`）；分组标题取 `subText`；每行高约 62、分隔线取 `line`、行内图标取语义色令牌、行标题取 `text`、行副文取 `subText`、右侧箭头取 `subText` |
| 退出登录 | 红描边按钮：描边 `err`、文字 `err`、底色半透明 `panel`、圆角 `radius.md`、高约 50（AC-3） |
| 底部导航 | 自绘 `MoeCatTabBar`（当前为「我的」选中） |

### 1.2 Lang 屏
| 项 | 取值 / 口径 |
|---|---|
| 顶部栏 | **由框架统一外壳提供**（`moecat-app` 的 `ScreenShell`，见其 ui 份 §1.3.1 / §8 MC-2）：标题按注册项 `titleKey` 取用（原「语言设置」文案键归本组件 i18n 取值表）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| 语种列表 | 卡片（底色 `card`）内单选列表：每语种一行（高约 64），语言徽标色块取语义令牌、语言名取 `text`、副文取 `subText`；选中态＝环点/勾（取 `accent`） |
| 同步开关 | 卡片（底色 `card`）+ 标题/副文（取 `text`/`subText`）+ 开关（开启态取 `accent`，UI-only 本地态，DEC-2） |
| 注记 | 文本取 `subText`（方言在 AI 页设置、仅中文可用） |

### 1.3 Privacy 屏
| 项 | 取值 / 口径 |
|---|---|
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（原「隐私与权限」文案键归本组件 i18n 取值表）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| App 权限卡 | 卡片（底色 `card`）：5 行（高约 62），图标取语义令牌、标题取 `text`、副文取 `subText`、状态文案取 `subText`、「去开启」取 `accent`（纯 UI 呈现，DEC-4）；底部注记取 `subText`（无需麦克风权限） |
| 数据与隐私卡 | 卡片：4 行（高约 50），标题取 `text`；「撤回授权·注销账号」取 `err`（红色 UI 文案，DEC-4） |

### 1.4 Help 屏
| 项 | 取值 / 口径 |
|---|---|
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（原「帮助与反馈」文案键归本组件 i18n 取值表）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| 常见问题卡 | 卡片：≥5 条 Q（每行高约 50，标题取 `text`，右侧展开箭头取 `subText`）；展开答案文本取 `subText` |
| 反馈卡 | 卡片：多行文本域（底色 `card`、边框 `line`、占位文案取 `hint`）+ 截图上载按钮（取 `accent`）+ 联系方式单行文本（同文本域）+ 提交按钮（满宽、圆角 `radius.pill`、底色 `gradientPrimary`、文字取 `text`，UI-only 提交，DEC-4）；注记取 `subText` |

### 1.5 About 屏
| 项 | 取值 / 口径 |
|---|---|
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（原「关于我们」文案键归本组件 i18n 取值表）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| 品牌区 | 居中：App 图标（圆角 `radius.lg`、阴影取 `panel`、经 `asset('about.appIcon')`）+ 品牌字「Moe-Cat X」取 `text`/`fontDisplay` + 副文取 `subText` + 版本徽标（取 `card` 底、文字取 `subText`） |
| 信息卡 | 卡片：4 行（高约 54），标题取 `text`、检查更新状态文案取 `subText`；公司名取 `text` |
| 底部 | 备案号 / 版权文本取 `subText` |

### 1.6 控件 → 字段 / AC 追溯
| 控件 | 文案键（`<域>.<语义>` 点分小写英文） | 资源 id | 回链 AC |
|---|---|---|---|
| Me 头像 | — | `me.avatar` | AC-1/AC-10 |
| Me 标题 | `me.title` | — | AC-1 |
| Me 副标题 | `me.subtitleUnbound` / `me.subtitleBound` | — | AC-1 |
| Me 退出登录 | `me.signout` | — | AC-3 |
| Me 我的设备入口行（增量 `20261107_device_manage`） | `device.entry`（键定义归 `moecat-device`） | — | F-6 / AC-11, AC-12 |
| Lang 语种 | `lang.zh` / `lang.en` | — | AC-4 |
| Lang 同步开关 | `lang.syncTitle` / `lang.syncHint` | — | AC-5 |
| Lang 方言注记 | `lang.dialectNote` | — | AC-5 |
| Privacy 权限行 | `privacy.permBle` / `privacy.permLocation` / `privacy.permNotify` / `privacy.permLan` / `privacy.permPhoto` / `privacy.permStatus` / `privacy.permOpen` | — | AC-6 |
| Privacy 数据行 | `privacy.policy` / `privacy.collectList` / `privacy.shareList` / `privacy.revoke` | — | AC-6 |
| Help 问题 | `help.q1`~`help.q5` / `help.a1`~`help.a5` | — | AC-7 |
| Help 反馈 | `help.fbDesc` / `help.fbUpload` / `help.fbContact` / `help.fbSubmit` / `help.fbNote` | — | AC-7 |
| About 品牌 | `about.brand` / `about.version` | `about.appIcon` | AC-8/AC-10 |
| About 信息行 | `about.checkUpdate` / `about.terms` / `about.policy` / `about.company` / `about.icp` / `about.copyright` | — | AC-8 |
| Me 时区设置入口行（增量 `20261114_device-timezone`） | `me.timezone`（标题）/ `me.timezoneSub`（副文） | — | F-7 / AC-13 |
| Timezone 时区预设（增量 `20261114_device-timezone`） | `tz.preset.<id>`（常见 UTC 偏移预设） | — | F-7 / AC-13, AC-14 |
| Timezone 保存（增量 `20261114_device-timezone`） | `tz.save` / `tz.title` | — | F-7 / AC-14 |

> 五屏均受主题令牌（AC-12）、资源注册（AC-14）、状态中心（AC-27/INV-12）、文案单源（AC-37）约束；零上行请求（除退出登录经 `signOut()` 本地契约，AC-3；`20261114_device-timezone` 增量「时区设置」保存经 `comm.request` 真实上送服务端，属 INV-1 破例）、零色值字面量（AC-12）、零文案字面量（AC-37）。

### 1.7 Timezone（时区设置）屏〔20261114_device-timezone 增量〕
| 项 | 取值 / 口径 |
|---|---|
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（`tz.title`）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件 |
| 时区预设列表 | 单列列表（每项行高约 56，底色 `card`、按压态取 `panel`）：左侧标签取 `tz.preset.<id>`（如「UTC+8 北京/香港/新加坡」）、右侧环点/勾选标记（选中态取 `accent`、未选取 `subText`）；当前已选以环点/勾标记（回链 AC-13） |
| 保存按钮 | 满宽、圆角 `radius.pill`、底色 `gradientPrimary`、文字取 `text`，文案 `tz.save`；点击经统一请求封装 `comm.request` 上送服务端（携带 `timezone_offset`），成功回写本地 `timezone` 分区 + toast（AC-14） |
| 空/错误态 | 未绑定设备时保存返回 `NO_DEVICE` 错误 toast（`timezone` 分区不变）；预设为静态注册，无空数据态 |

## 2. 页面变更记录

- 2026-11-07 新建本份，登记五屏视觉规格，回链 `spec.md` F-1~F-5 / AC-1~AC-10；资源 `me.avatar`/`about.appIcon` 经 `asset()` 取用（DEC-3），语种仅 zh/en（DEC-1）。
- 2026-11-07 增量（`20261107_device_manage` 用户裁定入口归位）：§1.6 追溯表追加「我的设备入口行」——沿用 Me 分组行样式（底色 `card`、行高 62、箭头取 `subText`），按压调 `moecat-device` 导出的 `navigateToDeviceManagement()`；零请求、零新屏、零新增资源。回链 `spec.md` F-6 / AC-11、AC-12；既有五屏冻结视觉规格零改写。
- 2026-11-14 增量（`20261114_device-timezone` 用户拍板方案 A 采纳推荐口径）：§1.6 追溯表追加「时区设置入口行 / 时区预设 / 保存」三行（文案键 `me.timezone`/`me.timezoneSub`/`tz.*`）；新增 §1.7 Timezone 屏视觉规格（单选列表 + 保存按钮，回链 F-7 / AC-13、AC-14）。本增量首次打破「零上行」——保存经 `comm.request` 真实上送服务端（INV-1 破例）。既有五屏冻结视觉规格零改写。
