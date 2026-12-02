# 技术设计：moecat-protocol（协议屏）

> 聚合根：moecat-app（机制层）。本组件只登记「归属需求」，不新建机制（结论 1）。

## 1. 关键结论

| # | 结论 | 取证/渊源 | 被否方案 | 状态 |
|---|---|---|---|---|
| 1 | **协议屏为归属需求登记处，不做新机制**：两屏经 moecat-app 既有 `MOECAT_SCREENS` 注册点接入（`kind='sub'`、`tab=null`、`owner='20261106_moecat-protocol'`），内容取随包内置本地静态文本；机制代码零改动 | 用户 2026-11-06 拍板「登录协议链接跳转协议页、本组件无协议屏 → 新增两独立屏、本地内置静态文本」；登录界面（moecat-auth）协议链接跳转目标闭环 | ① 把协议屏并入 moecat-me/moecat-onboarding 既有归属（用户明确独立成 spec）；② 协议文本走服务端接口（与 moecat-app 零后端依赖冲突）；③ 用 WebView 加载远程 URL（远程优先背离离线可用性） | DEC-1 已拍板（RN 原生 Markdown 渲染组件，2026-11-06 用户「按推荐来」） |
| 2 | **屏内文件布局**：`src/moecat/screens/agreement/` 下 `ServiceAgreementScreen.tsx` + `PrivacyPolicyScreen.tsx`，各自引入对应本地文本文件 `assets/agreements/zh/service.md` / `privacy.md` | 本地静态文本随包内置，零网络 | 远程 URL 拉取 | — |
| 3 | **渲染组件**：协议长文用 RN 原生 Markdown 渲染组件（如 `react-native-markdown-renderer`）；若既有依赖不含则该组件可引入（属普通纯 JS 依赖，不触发 vp-config/数据库规范） | 零新增原生依赖风险低、三端一致、无 WebView 安全面 | WebView 加载本地 HTML（多一层安全面、与离线优先背离） | DEC-1 已拍板（2026-11-06 用户「按推荐来」） |

## 2. 数据流

- 入口：登录界面（moecat-auth）`navigateTo('ServiceAgreement'|'PrivacyPolicy')` → moecat-app 导航容器压入（tab=null 不入栈）→ 协议屏读本地文本文件 → 渲染长文 + 标题（t('agreement.title')）→ 返回控件 `goBack()` 回登录界面。
- 全程无上行、无状态中心写入、无网络。

## 3. 跨组件契约

- 对 moecat-app：本组件两屏注册进 `MOECAT_SCREENS`；UI 文案经 `t()`、视觉取 theme 令牌；不写任何分区。
- 对 moecat-auth：登录界面协议名链接目标 = `ServiceAgreement` / `PrivacyPolicy`（其 `xiaozhi-esp32-mobile-ui.md` §0 已回填）。
