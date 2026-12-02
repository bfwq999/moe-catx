# 原始需求：20261106_moecat-protocol（Moe-Cat 移动端协议屏）

> 需求 ID：`20261106_moecat-protocol`
> 创建时间：2026-11-06
> 目标分支：`feat/20261106_moecat-protocol`（仅记录，不创建/切换分支）
> 影响聚合根：`moecat-app`（机制层由 moecat-app 提供：导航注册点 `MOECAT_SCREENS`、i18n 取用、theme 令牌）；本协议屏为**独立 spec 组件 `moecat-protocol`**，spec 落 `specs/specs/moecat-protocol/specify/`
> 归属：独立组件 `moecat-protocol`（2026-11-06 用户纠偏：自 moecat-app 的 F-10 子条目调整为独立 spec；不进 `moecat-auth`）

## 1. 需求元信息

- **提出方**：用户（2026-11-06，承接 `moecat-auth` 登录界面协议链接跳转的跨组件依赖闭环）
- **类型**：新增功能（独立 spec 组件 `moecat-protocol`，在聚合根 `moecat-app` 机制层之上登记两屏；不改动 moecat-app 机制代码）
- **范围**：仅协议屏（用户服务协议屏 + 隐私政策屏）的注册、导航可达与本地静态文本展示；不涉及服务端、不涉及状态中心分区、不涉及持久化

## 2. 原始需求

用户原话：「没有（moecat-app 没有协议屏），向 moecat-app 提一条新增协议屏的需求（归 moecat-app 组件，不在本组件内另立）」。

背景与拍板：
- 登录界面（`moecat-auth`）协议名链接需跳转协议/隐私页（原型 `About.dc.html`），但 `moecat-app` 当前 22 屏注册表中**无协议屏**，登录跳转目标悬空。
- 用户拍板 **① 两个独立屏**：用户服务协议屏 + 隐私政策屏，登录两个链接各跳各的；**② 内容来源＝本地内置静态文本**：协议文案随包内置（本地 HTML/Markdown 渲染），无需服务端接口，与本组件零后端依赖一致。
- 「归 moecat-app 组件、不在本组件内另立」原口径已被用户 2026-11-06 纠偏推翻：本条改为**独立 spec 组件 `moecat-protocol`**（spec 落 `specs/specs/moecat-protocol/specify/`），两屏经 moecat-app 的 `MOECAT_SCREENS` 注册点接入。

## 3. 业务影响面

- **moecat-protocol 屏幕注册表（data-model §1）新增 2 屏**：`ServiceAgreement`（用户服务协议）/ `PrivacyPolicy`（隐私政策），均 `kind='sub'`、`tab=null`（不入底部导航栈、不呈现导航）、`owner='20261106_moecat-protocol'`，并经 moecat-app 的 `MOECAT_SCREENS` 注册。
- **导航机制复用（moecat-app F-1）**：登录界面 `navigateTo(id)` 压入协议屏、屏内返回控件 `goBack()` 回到登录；登录界面协议链接跳转目标落地、跨组件依赖闭环（`moecat-auth` 的协议行跳转不再悬空）。
- **文案取用机制复用（moecat-app F-8）**：协议屏标题等 UI 文案经 `t('agreement.*')` 取用，界面代码零文案字面量（INV-12）。
- **零服务端改动**：不发任何上行请求、不引入端点、不写状态中心分区、不注册守卫、不新增持久化键（AC-5）。
- 机制层代码零改动（F-1 导航 / F-8 文案机制不因本条改动）。

## 4. 未知项与假设（U-n）

- **U-1（协议文本语言版本）**：本期仅中文内置协议文本；i18n 键域 `agreement.*` 只登记标题等 UI 文案，协议正文长文仅中文本地文件，多语言协议文本推迟（见 `checklists.md` CHK-1）。
- **U-2（渲染组件选型）**：协议长文用 RN 原生 Markdown 渲染组件 vs `WebView` 加载本地 HTML，待 `checklists.md` DEC-1 拍板（推荐 Markdown 渲染组件，三端一致、无 WebView 安全面）。
- **U-3（协议文本具体内容）**：由产品/法务提供，spec 只定义机制、注册点与占位口径；实现期以本地文件形式随包内置。
- **U-4（原型 `About.dc.html` 处置）**：原型里登录两链接均跳 `About.dc.html`（单一协议页），与本条「两独立屏」不一致；以本条口径（两独立屏）为准，原型该页仅作视觉参考、不照搬单页跳转。

## 5. 待答项（已闭环，见 `specs/specs/moecat-protocol/specify/checklists.md` §已闭环分节）

- CHK-1：协议文本多语言版本 → 本期仅中文内置（2026-11-06 用户拍板「按推荐来」）
- DEC-1：协议长文渲染组件选型 → RN 原生 Markdown 渲染组件（如 `react-native-markdown-renderer`，2026-11-06 用户拍板「按推荐来」）
