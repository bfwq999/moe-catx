# 设计份：moecat-me — 机制引用与设计决策

> 组件：`moecat-me`（独立聚合根）。本份只承载「如何消费 `moecat-app` 机制」的设计，不重新定义任何机制。

## 1. 组件定位

moecat-me 是 moecat 移动端「我的」主页与设置支持子页的内容登记组件。它**不定义**导航 / 状态中心 / i18n / 主题 / 资源 / 登录会话机制——这些一律由 `moecat-app` 定义，本组件只消费并按需登记屏、文案键与资源。

## 2. 机制引用清单（只引用 `moecat-app`，不复制不修改）

| 机制 | 定义位置（moecat-app） | 本组件用法 |
|---|---|---|
| 统一入口 / 底部导航 | F-1 主入口 `Me`；F-2 子页入边 + 占位骨架（AC-6） | Me 屏主入口；分组行 `navigateTo` 到 DeviceInfo/Lang/Remind/Privacy/Help/About；未交付屏走占位 |
| 导航注册表 | `nav/registry.ts` | 五屏（Me/Lang/Privacy/Help/About）作为屏注册项，owner = 本组件；Me 为主入口、其余入边来自 Me 分组行 |
| 状态中心 | `store`；F-8 语言分区（`setLanguage` 唯一写入口）；AC-27/INV-12；AC-38 切换同步；AC-39 回落；AC-40 `listLocales` | Lang 屏读当前语言、写语言分区；Me 屏读设备分区拼副标题 |
| 统一取用入口 / i18n 单源 | AC-37 / INV-12 | 五屏文案只经 `t()`/`useText()`；键集在 `i18n/schema.ts`，译文 `zh.ts`/`en.ts` |
| 主题令牌 | AC-12；`theme/values.ts` | 五屏视觉只取令牌键，零色值字面量 |
| 资源注册表 | AC-14；`assets/registry.entries.ts` | `me.avatar` / `about.appIcon` 经 `asset()` 取用，缺项灰块 |
| 登录会话 / 守卫 | F-9（auth）；`moecat-auth` AC-11 `signOut()`；AC-29 守卫重求值 | 退出登录复用 `signOut()`，清会话分区 → 守卫回 LoginScreen |

## 3. 契约映射（五屏 → moecat-app 机制）

| 屏 | 注册的导航项 | 写入的状态分区 | 取用的资源 | 引用的文案域 |
|---|---|---|---|---|
| Me | 主入口 `Me`（F-1） | 只读设备分区（副标题） | `me.avatar` | `me.*` |
| Lang | 子页 `Lang`（入边 Me） | 语言分区（`setLanguage`，F-8） | — | `lang.*` |
| Privacy | 子页 `Privacy`（入边 Me） | 无 | — | `privacy.*` |
| Help | 子页 `Help`（入边 Me） | 无 | — | `help.*` |
| About | 子页 `About`（入边 Me） | 无 | `about.appIcon` | `about.*` |

> 注：DeviceInfo / Remind 两行虽由 Me 分组卡承载，但归属各自组件（`moecat-device` 等），本组件只负责 `navigateTo` 跳转，不在本组件实现其屏。

## 4. 资源 / 状态 / i18n 登记清单

- 资源（经 `assets/registry.entries.ts` 登记，缺项灰块）：`me.avatar`、`about.appIcon`。
- 状态分区：仅 Lang 屏写语言分区（`setLanguage`，`moecat-app` F-8 唯一写入口）；其余屏只读或不写。
- i18n 文案域（本期仅 `zh`/`en`）：`me.*` / `lang.*` / `privacy.*` / `help.*` / `about.*`，键集见 `data-model.md` 文案键集。

## 5. 设计决策摘要（DEC-1~DEC-5，2026-11-07 用户拍板）

- **DEC-1 语种只 `zh`/`en`**：否定原 REQ-5 四语种；`listLocales()` 本期返回 `['zh','en']`；Lang 屏视觉收敛为两行。
- **DEC-2 同步开关 UI-only**：「小泡泡同步使用该语言」开关纯本地态，不发上行、不发帧、不持久化。
- **DEC-3 头像/编辑/图标**：头像与 App 图标经 `asset()` 取用、缺项占位；编辑资料按钮仅 UI（无跳转/无真实写入）。
- **DEC-4 权限/反馈 UI 呈现**：权限状态纯 UI（不发真实系统权限请求、不写分区）；反馈提交 UI-only（不发上行、不真实上传）。
- **DEC-5 退出登录复用 signOut**：直接复用 `moecat-auth` `signOut()` 契约清会话分区，零上行。

## 6. 变更记录

- `20261102_moecat-me` 设计份新建：机制引用清单 + 契约映射 + 登记清单 + DEC-1~DEC-5；`moecat-app` 机制层零改动。
- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：我的页设备入口行归本组件（`spec.md` F-6 / AC-11、AC-12、`ui.md` §1.6、`data-model.md` §1/§4、`integration-test.md` IP-7/IT-4），按压只调 `moecat-device` 导出的 `navigateToDeviceManagement()`；本组件不新增屏 / 分区 / 资源 / 译文（`device.entry` 键归 `moecat-device`）。既有 §1~§5 冻结设计零改写。
- `DM-CHA-01`（`20261102_moecat-me` 实现期增量，`done`（实现已同步并经阶段 C 核验），2026-11-07）：§4 i18n 文案域按原型补键 25 枚（落 `data-model.md` §2，各键标 `⟵DM-CHA-01`）；全部键在 `me/i18n-entries.ts` 单点登记（`i18n/schema.ts` 零改动，沿用 ME_TEXT_KEYS 推导）。AC 集合零变化。
