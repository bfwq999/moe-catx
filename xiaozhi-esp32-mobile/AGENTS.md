# AGENTS.md — xiaozhi-esp32-mobile（小智移动端）

> 工程定位：本目录 `xiaozhi-esp32-mobile/` 是基于 React Native 0.86 的移动端应用，一套代码同时支持 **iOS**、**Android** 与 **Web（react-native-web）** 三端。
> 〔2026-11-14 更新〕**应用根入口为 Moe-Cat 外壳**（`src/moecat/` 域，`MoeCatApp`）——旧小智界面已**物理删除**（2026-11-14 用户裁定：旧屏、旧组件、旧服务封装、主题兼容层及其旧单测全部移除），应用仅存 Moe-Cat 一套界面。机制层契约见 `../specs/specs/moecat-app/specify/`（唯一真源）；凡与"Moe-Cat 现状"冲突处以本节与 `src/moecat/` 实际为准。

面向 AI 编码助手的指南。人工开发者请优先阅读 `README.md`。

## 项目概述

- 名称：`XiaozhiMobile`，显示名 `小智`，版本 `0.0.1`（私有）。
- 基于 React Native `0.86.0` + React `19.2.3` + TypeScript。
- 三端复用同一套业务代码：
  - iOS / Android 走原生 RN CLI（`pnpm ios` / `pnpm android`）。
  - Web 走 Vite（`pnpm web`）经 `react-native-web` 在浏览器运行，代码完全一致，无需重写。
- 后端对接 `xiaozhi-esp32` 的服务端 HTTP 接口（默认 `server.http_port=8003`，路径前缀 `/xiaozhi/`），由 `src/services/api.ts` 统一封装。

## 技术栈与工具链

- **框架**：React Native `0.86.0`，React `19.2.3`。
- **语言**：TypeScript（配置继承 `@react-native/typescript-config`）。
- **导航**：`@react-navigation/native` v7（bottom-tabs + native-stack，每主入口一条独立栈，自绘 `MoeCatTabBar`）〔20261102_moecat-shell DEC-1〕。
- **图形**：`react-native-svg`（导航图标与渐变，DEC-2）；字体 Fredoka 本地化（DEC-3，`src/assets/fonts/`，Web 经 `fonts.css` @font-face，原生注册待 prebuild 后 `npx react-native-asset`，见 `react-native.config.js`）。
- **多语言**：`i18next`（DEC-10：探测器/持久化后端显式禁用；语言状态唯一真源在状态中心语言分区）。
- **样式**：React Native `StyleSheet`；**唯一取值表在 `src/moecat/theme/values.ts`**（Moe-Cat 暗色板，DEC-4 定稿）；页面零色值字面量（quickstart S-1 机判）。
- **安全区适配**：`react-native-safe-area-context`（App 用 `SafeAreaProvider` 包裹）。
- **本地存储**：`@react-native-async-storage/async-storage`（持久化适配器载体；Moe-Cat 机制层零持久化，`persist` 声明位 `'none'|'async'|'custom'` 由归属需求声明）。
- **Web 构建**：`vite` + `vite-plugin-react-native-web`（注意用 `.mts` 的 ESM 配置以规避该插件 CJS 缺陷，见 `vite.config.mts` 注释）。
- **测试**：Jest（`@react-native/jest-preset`），用例在 `__tests__/`。
- **Lint/Format**：ESLint（`@react-native/eslint-config`）、Prettier（`2.8.8`，配置 `.prettierc.js`）。
- **原生工程**：Android 用 Gradle（`android/`），iOS 用 Xcode + CocoaPods（`ios/`，需 `pod install`）。
- **Node 版本要求**：`>= 22.11.0`（见 `package.json` engines）。

## 目录结构

```
.
├── App.tsx                 # 应用根组件：渲染 <MoeCatApp />（含通道装配与持久化装配）
├── app.json                # RN 应用名与显示名（name=XiaozhiMobile, displayName=小智）
├── index.js                # RN 原生注册入口（AppRegistry.registerComponent）
├── index.html              # Web 入口 HTML（#root 设为 flex 列容器以撑满高度）
├── web/
│   └── main.tsx            # Web 启动入口（import fonts.css 后 AppRegistry.runApplication）
├── src/
│   ├── assets/fonts/       # Fredoka 字体 + fonts.css（Web @font-face；原生注册见 react-native.config.js）
│   └── moecat/             # ★ Moe-Cat 域目录（机制层 + 归属需求登记处）
│      ├── index.ts         # 域出口（App 只 import 这一处）
│      ├── nav/             # registry.ts（22 屏注册表·唯一导航注册点）/ MoeCatApp / MoeCatTabBar / PlaceholderScreen
│      ├── store/           # 统一状态中心（分区注册 + 读/写/订阅；persist 三取值声明位）
│      ├── launch/          # 启动守卫链（registerLaunchGuard + LaunchGate，订阅分区写入重求值）
│      ├── comm/            # 统一请求封装（唯一网络出口，统一响应体）+ WS 推送帧单点编解码 + channel/{request,push,sim}
│      ├── theme/           # schema（键集·零字面量）/ values（唯一取值表）/ tokens（再导出）
│      ├── i18n/            # schema（文案键集·零文案字面量）/ locales/<lang>.ts（唯一文案出处）/ 统一取用入口
│      ├── assets/          # 资源注册表（registerAsset/asset，缺项占位；登记处 registry.entries.ts）
│      ├── auth/            # 〔归属 20261103_moecat-auth〕登录会话与登录界面
│      └── screens/         # PlaceholderMain（主页面占位）
├── __tests__/              # Jest 单测（moecat/ 机制单测 + it/ 集成测试 IT-1~IT-11）
├── __mocks__/              # Jest mock
├── android/ ios/           # 原生工程（当前检出未生成；生成后按 react-native.config.js 链接字体）
├── babel.config.js         # Babel（module:@react-native/babel-preset）
├── metro.config.js         # Metro 打包配置
├── vite.config.mts         # Web 构建配置（含 /api 代理到后端）
├── tsconfig.json           # TypeScript 配置（types: jest+node）
├── react-native.config.js  # RN CLI 资源配置（字体目录）
└── jest.config.js          # Jest 配置（preset + ESM 白名单 transformIgnorePatterns）
```

## 常用命令

> 先安装依赖（已执行可跳过）：`pnpm install`。所有命令在工程根目录执行。包管理器统一用 **pnpm**（锁文件为 `pnpm-lock.yaml`；`.npmrc` 设 `node-linker=hoisted` 兼容 Metro/Jest；多 worktree 场景依赖走全局 store 硬链接，新 worktree 安装秒级完成）。

```bash
# 启动 Metro 开发服务器
pnpm start

# 运行 Android（需连接设备/模拟器且配置 ANDROID_HOME）
pnpm android

# 运行 iOS（仅 macOS，首次需先 pod install）
cd ios && pod install && cd ..
pnpm ios

# Web 开发服务器（默认 http://localhost:8081）
pnpm web
# Web 生产构建
pnpm web:build
# 预览 Web 构建产物
pnpm web:preview

# 类型检查
npx tsc --noEmit

# 单元测试
pnpm test

# Lint
pnpm lint
```

### 测试与验证隔离（自起服务，硬约束）

凡为验证自行启动服务/进程（Metro、Web dev server、联调脚本等）或补测试，须遵守（流程门禁详见 implement skill「隔离验证门禁」）：

- 改动（含补测试）在独立 `git worktree` 分支内进行，不污染主工作区未提交状态；
- 端口避开本工程常驻 **8081**（Metro / Web dev server）；联调服务端时目标用其 dev 验证端口 **8013**（见 server 工程约定），不占用 8000/8003；
- 验证结束自动清理进程与临时文件，不把启动/执行动作推回用户。

## 后端接口对接（关键约定）

> 〔2026-11-14 更新〕旧入口已物理删除，本节仅保留 Moe-Cat 域口径。

- **Moe-Cat 域（现行）**：网络访问只在 `src/moecat/comm/` 内（统一请求封装 `comm.request(实际参数)` = 唯一网络出口 + 通道实现 `channel/{request,push,sim}`）；**页面事件处理器直接调用统一请求封装**（传该请求的实际参数，不套帧、无动作层），消费**统一响应体** `{ok, code?, message?, data?}`（永不 reject）；对话对象只有 `xiaozhi-esp32-server`（零设备直连）；真实端点/凭据由装配注入（INV-8，契约见本组件 server 份）。页面对帧结构与通道类型零感知（S-7 机判）。
- **接口前缀**：所有路径以 `/xiaozhi/` 开头（如 `/xiaozhi/user/login`、`/xiaozhi/device/list`、`/xiaozhi/emoji/list|update/{id}`、`/xiaozhi/clock/list|update/{id}`）。
- **鉴权**：登录态 JWT 由统一请求封装自动携带 `Authorization: Bearer <token>`（`src/moecat/comm/`）。
- **Base URL（Moe-Cat 域）**：Web 走相对路径 `/api`，由 `vite.config.mts` 的 `server.proxy` 转发到后端（默认 `http://localhost:8003`），代理把 `/api/xiaozhi/...` 还原为 `/xiaozhi/...`；原生端由 `src/moecat/comm/serverConfig.ts` 统一取值（缺省 `http://localhost:8003`，真机经 `globalThis.__MOECAT_API_BASE_URL__` 覆盖口改电脑局域网 IP）。

## 应用入口与路由逻辑（Moe-Cat 现行）

- `App.tsx` 渲染 `<MoeCatApp />`：装配链 `MoeCatStoreProvider → LaunchGate（启动守卫链）→ MoeCatCommProvider（通道装配，缺省 sim）→ NavigationContainer（4 主入口各自独立栈 + 自绘 MoeCatTabBar）`。
- 主界面是否挂载由**可注册的启动守卫链**决定：零守卫直进主界面；守卫由归属需求经 `registerLaunchGuard` 注册（登录守卫归 `20261103_moecat-auth`、隐私同意守卫归 onboarding，DEC-16 定稿隐私同意在前）。
- 新增页面：在 `src/moecat/nav/registry.ts` 登记一行（22 屏注册表为唯一导航注册点，SC-1 注册点 ≤2）+ 页面自身文件；旧「`HomeScreen.TABS`」注册点已随旧入口删除，不复存在。
- 页面写法约束（强制）：视觉取值只取 `tokens` 令牌键（AC-12）、文案只经 `t()`/`useText()` 按文案键取得（AC-37，键与译文在归属需求登记处登记）、状态只经 `useStore`/状态中心读写（跨屏零副本）、交互只有常规事件且上行只经统一请求封装（AC-36）、Android 返回键口径＝非首页回首页、首页退出应用（AC-33）。

## 编码规范

- **语言/风格**：TypeScript + React 函数式组件 + Hooks；ESLint 用 `@react-native/eslint-config`，提交前运行 `pnpm lint`。
- **样式**：使用 RN `StyleSheet.create`，颜色一律引用 `src/moecat/theme` 令牌（`tokens`，唯一取值表 `values.ts`，暗色为主）；不要散落硬编码色值。
- **类型**：接口/响应用 `interface` 在各归属域的 api 模块集中声明（如 `src/moecat/watch/api.ts`、`src/moecat/device/api.ts`），UI 层复用，避免重复定义。
- **服务分层**：网络请求只在 `src/moecat/comm/`（统一请求封装 + 通道实现）；页面只负责 UI 与状态，事件处理器直接调用统一请求封装，不直接调 `fetch`。
- **存储**：本地持久化只经状态中心 `persist` 声明位（`'async'` 适配器写穿 AsyncStorage，如 moecat-auth 会话、me/timezone）；不要在页面自建存储键。
- **平台兼容**：同一份代码需同时跑 iOS/Android/Web。涉及平台专属 API 时优先 RN 跨平台方案；若必须分平台，使用 `.web.tsx` 等变体（已在 `vite.config.mts` 的 `resolve.extensions` 优先匹配），不要用 `Platform.OS` 大段 `#if`。
- **Web 注意**：`vite.config.mts` 已做 `global`/`__DEV__`/`process.env.NODE_ENV` 的 define 垫片，新增 Web 相关逻辑不要破坏这些垫片。

## 单元测试规范（验证纪律）

> 依据项目宪法 `.speckit/constitution.md` §4.1「测试方法公共纪律」。三层最低集：① 纯逻辑层（宿主机）② 目标环境层（三端实跑）③ 验收层（端到端 + 人工 UAT）。本工程详细跑法写在本节。

### 分层与跑法

| 层 | 位置 / 命令 | 覆盖什么 |
| --- | --- | --- |
| L1 纯逻辑 | `__tests__/` 下的 `*.test.ts(x)`，跑 `pnpm test`（Jest，preset `@react-native/jest-preset`） | 不依赖原生能力的逻辑：接口参数拼装与响应映射、登录态判断、主题取值、设备列表状态同步 |
| L2 静态校验 | `npx tsc --noEmit`（类型）+ `pnpm lint`（规范） | 三端共用同一套代码，类型与规范漂移是主要故障源，必须在合入前拦住 |
| L3 目标环境 | Web：`pnpm web`（走 `vite.config.mts` 的 `/api` 代理直连后端）；原生：`pnpm android` / `pnpm ios`（iOS 需 macOS） | 只有跑起来才成立的行为：三端渲染差异、`AsyncStorage` 登录态持久化、真实接口连通与鉴权 |

### 纪律

- **替身原则**：L1 用例对 `src/services/api.ts` 的网络调用一律打桩替身，不真连后端；真实连通与鉴权放 L3 或人工 UAT 验。
- **凭据与测试数据**：用例不得出现真实 token、账号或生产地址（地址用占位示例）；凭据不入仓。
- **环境不可达**：iOS 构建只能在 macOS 执行、Android 需真机或模拟器；目标环境不可得时对应用例记 `SKIPPED` 并写明原因，**不判 FAIL、不伪造 PASS**（宪法 §4、§4.1）。
- **断言证据说话**：断言指向行为结果（返回值、渲染输出、存储内容、鉴权分支），不以"看起来正常"当通过证据。
- **缺陷驱动补测（最高优先级之一）**：用户侧暴露的 bug 视为该场景用例缺失或断言过松——修复同时必须新增或更正能精确复现该 bug 的用例；① 用例须执行真实代码，禁止为凑绿伪造通过；② 须同时证明"旧实现为何出错、新实现为何正确"；③ **无新增/修正测试的修复不予合入**。
- **门禁**：按改动范围跑对应层，全绿方判 AC 通过；**禁止以手动操作替代上述 pnpm 命令**。

## 环境要求与平台约束

| 平台 | 操作系统 | 工具链 |
| :--- | :--- | :--- |
| Android | Windows / macOS / Linux | Android SDK、JDK 17、Node ≥ 22.11 |
| iOS | macOS（必需） | Xcode、CocoaPods、Node ≥ 22.11 |
| Web | 任意（含 Linux/WSL） | Node ≥ 22.11、Vite |

- **iOS 构建只能在 macOS 上执行** `pod install` 与 `pnpm ios`；本仓库当前在 Linux/WSL 下开发，仅可构建 Android / Web。
- 应用标识：`android/applicationId = com.xiaozhimobile`；iOS Bundle Identifier = `org.reactjs.native.example.XiaozhiMobile`（可在 `ios/XiaozhiMobile/Info.plist` 与 `project.pbxproj` 修改）。

## 后续规划（来自 README，尚未实现）

- 设备配网（Wi-Fi / 蓝牙）。
- 实时对话状态与表情展示（当前表情包为下发到设备，移动端以 GIF/封面预览展示）。
- 远程控制：MCP 协议对接 `xiaozhi-esp32` 的 MCP 服务（设备端能力扩展）。

## 注意事项 / 约束

- 不要修改 `android/` 与 `ios/` 原生工程里的生成文件，除非明确需要（改包名、权限等）；原生改动优先通过 RN 配置或文档记录（字体原生注册是 DEC-3 定稿的明确需要，待原生工程生成后执行）。
- `node_modules/`、`Pods/`、`dist/` 等由 `.gitignore` 忽略，不要提交。
- **新增页面**：在 `src/moecat/nav/registry.ts` 登记 + 页面文件落 `src/moecat/` 对应域（屏内容归各 UI 需求的登记处）；旧入口已物理删除，不存在其它注册点。
- Web 与原生共用 `App.tsx`，改动根路由逻辑时注意三端行为一致。
- 后端地址在真机调试时必须用局域网 IP（见「后端接口对接」Base URL 说明），`localhost` 在设备端指向自身会导致连不上服务器；Moe-Cat 域的真实端点由装配注入（INV-8），缺省 sim 装配零网络。

## 单元测试规范（强制：后续开发必须编写单测）

- **框架**：Jest（`@react-native/jest-preset`）+ `react-test-renderer`；配置见 `jest.config.js`。
- **位置**：用例统一放 `__tests__/`，文件名 `<模块>.test.ts(x)`，与 `src/` 平级；共享工具目录 `__tests__/helpers/` 不计入测试套件。
- **共享工具**：`__tests__/helpers/test-utils.ts` 已沉淀——`textOf(node)`（收集渲染树文本）、`findPressable(root, label)`（按文案找可点击节点）、`stubFetch(handlers)`（按 URL 子串桩 `fetch`，返回 `{calls, opts}` 供断言）、`render(element)`（带 `act` 的渲染）。新增用例**优先复用**，勿重复实现。
- **全局 mock**：`jest.setup.ts` 已统一 mock `react-native-safe-area-context`，单个测试文件无需再 `jest.mock`。
- **存储**：`@react-native-async-storage/async-storage` 由 `__mocks__/` 下的**内存态** mock 接管，支持 `multiSet/Get/Remove` 真实往返；用例 `beforeEach` 调 `AsyncStorage.__reset()` 隔离。
- **网络**：所有请求经 `src/services/api.ts` 发出，测试用 `stubFetch({'/path/': 响应体})` 按 URL 子串打桩，断言 `calls`（请求 URL）、`opts`（method / headers / body），**不真连后端**。
- **运行命令**：
  - `pnpm test` 运行全部用例
  - `pnpm test:watch` 监听变更
  - `pnpm test:coverage` / `pnpm test:ci` 产出覆盖率（`coverage/` 目录含 html/lcov 报告）
- **覆盖率下限**：当前设全局地板（statements/lines ≥ 25%、branches/functions ≥ 20%）防回归，随单测补全逐步上调；`src/services` 为重点保障对象。
- **要求**：新增 / 修改 `src/` 下逻辑（接口、组件、工具类）须配套单测；组件测试重点覆盖渲染文案、交互回调、错误分支透出（与服务端失败码语义一致）。
