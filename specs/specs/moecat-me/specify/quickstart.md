# 快速上手：moecat-me

> 组件：`moecat-me`（我的主页与设置支持子页）。消费 `moecat-app` 机制，不新增机制。

## 1. 范围

五屏：Me（主入口）/ Lang / Privacy / Help / About（子页，入边来自 Me）。本期只做内容登记与界面，无真实后端。

## 2. 前置依赖（moecat-app 机制需就绪）

- 导航注册表 `nav/registry.ts`、状态中心 `store`、i18n 单源、主题令牌 `theme/values.ts`、资源注册表 `assets/`、登录会话 `signOut()`。

## 3. 落地清单（③ IMPLEMENT）

1. 重写 `LangScreen`（加 zh/en radio 选中态 + 同步开关 + 方言注记）。
2. 新建 `MeScreen` / `PrivacyScreen` / `HelpScreen` / `AboutScreen`，registry 中 `Me/Privacy/Help/About` 的 `component` 由占位换真实屏。
3. 扩 `i18n`：`me.*` / `lang.*` / `privacy.*` / `help.*` / `about.*` 键集 + `zh.ts` / `en.ts`（仅两语种）。
4. 资源注册：`me.avatar` / `about.appIcon`（缺项灰块）。

## 4. 验收入口

- 单测：`*.test.tsx`（Me/Lang 装配与跳转/同步）+ 静态扫描（文案/色值字面量 0）。
- 设计份：`spec.md`（F-1~F-5 / AC-1~AC-10）、`design.md`、`xiaozhi-esp32-mobile-ui.md`、`data-model.md`、`checklists.md`、`integration-test.md`。
