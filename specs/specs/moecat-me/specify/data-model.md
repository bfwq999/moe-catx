# 数据模型：moecat-me

> 组件：`moecat-me`。本份只登记屏相关的屏清单、文案键集、资源与状态引用（含 F-7 时区设置增量）；机制数据模型归 `moecat-app`。

## 1. 屏清单

| 屏 id | 类型 | 入口 | 入边 | owner | 状态 |
|---|---|---|---|---|---|
| Me | 主入口 | 底部导航 | — | `20261102_moecat-me` | 本期交付 |
| Lang | 子页 | Me 分组行 | Me | `20261102_moecat-me` | 机制已落地 `LangScreen`，本期补视觉/文案 |
| Privacy | 子页 | Me 分组行 | Me | `20261102_moecat-me` | 本期交付 |
| Help | 子页 | Me 分组行 | Me | `20261102_moecat-me` | 本期交付 |
| About | 子页 | Me 分组行 | Me | `20261102_moecat-me` | 本期交付 |
| Timezone（时区设置） | 子页 | Me 分组行 | Me | `20261114_device-timezone`（F-7） | 新增（注册表 + `Timezone` 屏） |

> DeviceInfo / Remind 由 Me 分组卡跳转，owner 归各自组件，本表不列。

**增量（`20261107_device_manage`，2026-11-07 用户裁定入口归位）**：F-1 分组行「我的设备」按压改接 `moecat-device` 导出的 `navigateToDeviceManagement()`，由其分发到 `DeviceRegister` / `DeviceDetail`（两屏归 `moecat-device`，本表不列）。原目标 `DeviceInfo` 按 CHK-A 已裁定增量覆盖（不新增行）；本组件不新增屏、不新增分区。

## 2. 文案键集（i18n，本期仅 zh/en）

> 标注说明：无标记 = 冻结键（2026-11-07 设计出口）；`⟵DM-CHA-01` = 实现期按原型补登记的增量键（AC 集合不变，仅补词汇表）。

### 2.1 me.*
- `me.title` = 我的 Moe-Cat
- `me.subtitleUnbound` = 设备绑定、网络设置、固件升级
- `me.subtitleBound` = Moe-Cat {{model}} · 固件 v{{ver}}（插值记法按 i18next 双花括号口径，DM-CHA-01 澄清；与 auth.code.countdown 的 {{s}} 同）
- `me.signout` = 退出登录
- `me.edit` = 编辑资料 ⟵DM-CHA-01（编辑按钮无障碍标签，UI-only DEC-3）
- `me.groupDevice` = 设备与个性化 ⟵DM-CHA-01（Me 分组一标题）
- `me.groupAccount` = 账户与支持 ⟵DM-CHA-01（Me 分组二标题）
- `me.remind` = 提醒设置 ⟵DM-CHA-01（Remind 行标题；屏归 moecat-remind，行标签归本组件）
- `me.privacy` = 隐私权限 ⟵DM-CHA-01（Privacy 行标题；屏标题为 `privacy.title`，两者文案不同）
- `me.langSub` = 中文 / English ⟵DM-CHA-01（Lang 行副文，DEC-1 收敛两语种）
- `me.remindSub` = 闹钟定时、番茄钟、自定义提醒 ⟵DM-CHA-01
- `me.privacySub` = 蓝牙、通知等权限，隐私政策 ⟵DM-CHA-01
- `me.helpSub` = 常见问题、意见反馈 ⟵DM-CHA-01
- `me.aboutSub` = 版本 V1.0、服务条款 ⟵DM-CHA-01
- `me.timezone` = 时区设置 ⟵DTZ（F-7 分组行标题；屏标题为 `tz.title`，两者文案不同）
- `me.timezoneSub` = 当前：{{tz}} ⟵DTZ（F-7 分组行副文，当前时区摘要，插值记法同 `me.subtitleBound`）

### 2.2 lang.*
- `lang.title` = 语言设置（既有机制键，屏标题兼 Me 行标题）
- `lang.zh` = 简体中文
- `lang.en` = English
- `lang.syncTitle` = 小泡泡同步使用该语言
- `lang.syncHint` = 开启后对话伙伴也使用此语言
- `lang.dialectNote` = 方言在 AI 页设置、仅中文可用
- `lang.sectionApp` = App 语言 ⟵DM-CHA-01（语种卡分区标题）
- `lang.zhSub` = 中文 ⟵DM-CHA-01（zh 行副文）
- `lang.enSub` = 英语 ⟵DM-CHA-01（en 行副文）

### 2.3 privacy.*
- `privacy.title` = 隐私与权限 ⟵DM-CHA-01（屏标题；Me 行标题为 `me.privacy`）
- `privacy.sectionPerm` = App 权限（只在用到时才申请） ⟵DM-CHA-01
- `privacy.permBle` = 蓝牙
- `privacy.permLocation` = 位置信息
- `privacy.permNotify` = 通知
- `privacy.permLan` = 本地网络
- `privacy.permPhoto` = 相册·相机
- `privacy.permBleSub` = 搜索、连接和配网小泡泡（必需） ⟵DM-CHA-01
- `privacy.permLocationSub` = 系统要求，用于扫描蓝牙、读取 Wi-Fi 名称 ⟵DM-CHA-01
- `privacy.permNotifySub` = 提醒、低电量、固件更新消息 ⟵DM-CHA-01
- `privacy.permLanSub` = iPhone 在同一 Wi-Fi 下连接设备 ⟵DM-CHA-01
- `privacy.permPhotoSub` = 修改头像、反馈时上传截图 ⟵DM-CHA-01
- `privacy.permOn` = 已开启 ⟵DM-CHA-01（行内状态文案；冻结键 `permStatus` 保留为词汇表、界面不渲染）
- `privacy.permOpen` = 去开启
- `privacy.micNote` = App 不需要麦克风权限：和小泡泡说话用的是设备自己的麦克风。 ⟵DM-CHA-01
- `privacy.sectionData` = 数据与隐私 ⟵DM-CHA-01
- `privacy.policy` = 隐私政策
- `privacy.collectList` = 个人信息收集清单
- `privacy.shareList` = 第三方信息共享清单
- `privacy.revoke` = 撤回授权·注销账号

### 2.4 help.*
- `help.title` = 帮助与反馈 ⟵DM-CHA-01（屏标题兼 Me 行标题）
- `help.sectionFaq` = 常见问题 ⟵DM-CHA-01
- `help.sectionFeedback` = 意见反馈 ⟵DM-CHA-01
- `help.q1`~`help.q5` / `help.a1`~`help.a5` = 常见问题与答案（≥5）
- `help.fbDesc` = 问题描述
- `help.fbDescPlaceholder` = 说说遇到的问题或建议… ⟵DM-CHA-01（文本域占位）
- `help.fbUpload` = 上传截图
- `help.fbContact` = 手机号或邮箱（选填）
- `help.fbSubmit` = 提交
- `help.fbSent` = 已提交，感谢反馈 ⟵DM-CHA-01（就地提示：提交后按钮态）
- `help.fbNote` = 提交后我们会尽快处理

### 2.5 about.*
- `about.title` = 关于我们 ⟵DM-CHA-01（屏标题兼 Me 行标题）
- `about.tagline` = 小泡泡 · 你的 AI 桌面伙伴 ⟵DM-CHA-01（品牌区副文）
- `about.brand` = Moe-Cat X
- `about.version` = 版本 V1.0
- `about.checkUpdate` = 检查更新
- `about.terms` = 服务条款
- `about.policy` = 隐私政策
- `about.company` = 深圳市爱进科技有限公司
- `about.icp` = 备案号
- `about.copyright` = 版权

### 2.6 tz.*（增量 20261114_device-timezone，F-7）
- `tz.title` = 时区设置（屏标题兼 Me 行标题）
- `tz.save` = 保存
- `tz.saveOk` = 已保存，设备钟面将按新时区显示（保存成功反馈，⟵DM-CHA-02）
- `tz.saveFail` = 保存失败（保存失败反馈前缀，后拼服务端 `message`，⟵DM-CHA-02）
- `tz.preset.<id>` = 时区预设（常见 UTC 偏移 + 城市示例，值＝东为正分钟数），本期登记 12 个：`tz.preset.utc8` = UTC+8 北京/香港/新加坡（480）；`tz.preset.utc9` = UTC+9 东京（540）；`tz.preset.utc7` = UTC+7 曼谷（420）；`tz.preset.utc10` = UTC+10 悉尼（600）；`tz.preset.utc5_30` = UTC+5:30 印度（330）；`tz.preset.utc3` = UTC+3 莫斯科（180）；`tz.preset.utc1` = UTC+1 柏林/巴黎（60）；`tz.preset.utc0` = UTC+0 伦敦/里斯本（0）；`tz.preset.utc_minus3` = UTC-3 圣保罗（-180）；`tz.preset.utc_minus5` = UTC-5 纽约（-300）；`tz.preset.utc_minus8` = UTC-8 洛杉矶（-480）；`tz.preset.utc_minus12` = UTC-12（=-720）。不支持夏令时。

## 3. 资源登记

| 资源 id | 取用 | 缺项 |
|---|---|---|
| `me.avatar` | `asset('me.avatar')` | 灰块占位 |
| `about.appIcon` | `asset('about.appIcon')` | 灰块占位 |

## 4. 状态分区引用

| 分区 | 操作 | 定义位置 | 用途 |
|---|---|---|---|
| 设备事实分区 | 只读 | `moecat-app` INV-3 | Me 屏副标题绑定态 |
| 语言分区 | 写（`setLanguage`，唯一写入口） | `moecat-app` F-8 | Lang 屏切换 |
| 会话分区 | 写（`signOut()`） | `moecat-auth` AC-11 | 退出登录 |
| `devices` 镜像分区（增量 `20261107_device_manage`） | 只读（经 `navigateToDeviceManagement()` 间接消费） | `moecat-device` `data-model.md` | 我的设备入口行分发判定；本组件零写入 |
| `timezone` 分区（增量 `20261114_device-timezone`） | 写（保存成功回写本地缓存）/ 读（Timezone 屏当前选中态） | 本组件 F-7 | 本地缓存已选时区（`timezone_offset` 分钟，东为正）；服务端为真源、设备端为生效端；`persist: 'async'`（经 `@react-native-async-storage/async-storage`） |

## 5. 语种取值表

- `zh`（简体中文）、`en`（English）；`listLocales()` 返回 `['zh','en']`（DEC-1）。

## 6. 变更记录

- `20261102_moecat-me` 数据模型新建：屏清单 + 文案键集（五域）+ 资源 + 状态引用 + 语种表；机制层零改动。
- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：§1 屏清单注记 + §4 状态引用增加 `devices` 镜像分区（只读、经 helper 间接消费）；本组件不新增屏 / 分区 / 资源 / 译文（`device.entry` 键归 `moecat-device`）。既有冻结条目零改写。
- `DM-CHA-01`（`20261102_moecat-me` 实现期增量，状态 `done`，2026-11-07/08 交付核验）：§2 键集按原型补登记 25 键（含 me.edit）（Me 分组标题/行副文、Lang 分区标题与行副文、Privacy 屏标题/分区标题/权限行副文/已开启态/麦克风注记/数据分区标题、Help 屏标题/分区标题/占位/提交后态、About 屏标题/品牌副文），AC-1~AC-12 集合零变化、冻结键零改写；`lang.zh`/`me.title` 现行 locales 取值对齐本表冻结值（简体中文 / 我的 Moe-Cat）。原因：设计出口键集未穷尽原型行级文案，实现期补词汇表（I-4.1 先文档后实现）；关联 AC：AC-1~AC-9（文案承载）。
- `20261114_device-timezone` 增量（2026-11-14 用户拍板方案 A 采纳推荐口径）：§1 屏清单新增 `Timezone` 子页（owner 本组件 F-7）；§2.1 新增 `me.timezone`/`me.timezoneSub`、§2.6 新增 `tz.*`（12 个 UTC 偏移预设，值＝东为正分钟数，不支持夏令时）；§4 新增 `timezone` 分区（`persist: 'async'` 本地缓存，服务端为真源、设备端为生效端）。本增量首次打破 INV-1 零上行——保存经 `comm.request` 真实上送服务端（AC-14）。既有冻结条目零改写。
- `DM-CHA-02`（`20261114_device-timezone` 实现期增量，状态 `pending-impl-sync`，batchId `20261114_tz-b1`）：§2.6 补登记 `tz.saveOk`/`tz.saveFail` 两枚保存反馈键。原因：AC-14/`ui.md` §1.7 写明保存成功/失败「toast」，但框架层无 toast 机制（全仓无 toast/Alert 范式）且原键集未含反馈文案——按最小合理实现以屏内状态提示行承载 toast 职责，反馈文案须键单源（AC-37）故补键；机制层零改动，AC-13/AC-14 集合零变化（toast 断言落状态提示行呈现）。关联 AC：AC-14（反馈呈现）。

