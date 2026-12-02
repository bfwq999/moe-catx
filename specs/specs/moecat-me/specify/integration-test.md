# 跨单元集成测试设计：moecat-me

> 组件：`moecat-me`。本组件无跨服务集成，集成点均为「本组件屏 ↔ moecat-app 机制」的组件级协作；真实后端接口仅 `20261114_device-timezone` 增量「时区设置保存」1 处（INV-1 破例，经 `comm.request` 上送服务端）；其余为 0。集成测试在组件装配 + 网络桩环境下执行。

## 1. 集成点矩阵

| IP-n | 集成点 | 本组件侧 | 对端（moecat-app / moecat-auth） | 边界/契约 | 测试类 |
|---|---|---|---|---|---|
| IP-1 | Me 主入口渲染 | MeScreen | 导航主入口 F-1 | 已登录才可达 | `__tests__/me/MeScreen.test.tsx`（已回填，T5/T6） |
| IP-2 | 分组行 navigateTo | MeScreen 行点击 | 导航注册表 navigateTo | 目标屏未交付走占位（AC-6） | `__tests__/me/MeScreen.test.tsx`（已回填，T5/T6） |
| IP-3 | 退出登录 | MeScreen 退出按钮 | `moecat-auth` signOut() + 守卫 AC-29 | 清会话 → LoginScreen，零上行 | `__tests__/me/MeScreen.test.tsx`（已回填，T5/T6） |
| IP-4 | 语言切换同步 | LangScreen setLanguage | 状态中心语言分区 F-8 + AC-38 | 全应用同键重渲染 | `__tests__/me/LangScreen.test.tsx`（已回填，T5/T7） |
| IP-5 | 文案单源 | 五屏 t()/useText() | i18n 单源 AC-37 | 文案字面量 0 | `__tests__/me/static-scan.test.ts`（已回填，T2） |
| IP-6 | 令牌/资源单源 | 五屏 theme/asset | 主题 AC-12 / 资源 AC-14 | 色值字面量 0、缺项占位 | `__tests__/me/static-scan.test.ts`（已回填，T2） |
| IP-7 | 我的设备入口行 ↔ moecat-device 分发 helper（增量 `20261107_device_manage`） | MeScreen「我的设备」行按压 | `navigateToDeviceManagement()` + `devices` 镜像 + `navigateTo` | 调 helper → 分发 `DeviceDetail` / `DeviceRegister`；零上行、零分区写入（F-6 / AC-11、AC-12） | `__tests__/me/MeScreen.test.tsx`（已回填，T5/T6；spy 用 jest.spyOn 透传） |
| IP-8 | 时区设置保存上行 ↔ 统一请求封装（增量 `20261114_device-timezone`） | Timezone 屏保存按钮 → `comm.request` 上送 | 状态中心 `timezone` 分区（`persist async`）+ 服务端（归 `clock-theme`） | 携带 `timezone_offset`（东为正分钟数）；成功回写 `timezone` 分区 + 网络桩 ≥1；失败（`NO_DEVICE`）分区零写入（F-7 / AC-13、AC-14） | `__tests__/me/TimezoneScreen.test.tsx`（新增；网络桩 + 分区写入 spy） |

## 2. IT 小节

- **IT-1 Me 屏装配与跳转**：真实根组件装配下渲染 MeScreen，断言头像卡/分组卡/退出登录存在；逐行点击断言路由名与栈深；退出登录断言当前屏 LoginScreen + 网络桩 0。→ 已落地 `__tests__/me/MeScreen.test.tsx`（登录态经生产 UI 路径 + sim 通道建立；逐行点击 + goBack 往返证明栈深）。
- **IT-2 Lang 同步**：切换语种后断言两处同键元素同时变新语言、无半新半旧；切同步开关断言网络桩 0、语言分区不变。→ 已落地 `__tests__/me/LangScreen.test.tsx`（同树探针组件承接同一次 setLanguage）。
- **IT-3 静态单源**：静态扫描五屏目录，文案字面量命中 0、色值字面量命中 0；取未登记资源断言占位。→ 已落地 `__tests__/me/static-scan.test.ts`（文案/色值/网络原语/语言分区直写/分区直写五规则 + 变异自检；缺项占位由 `__tests__/moecat/assets.test.ts` 既有用例守护）。
- **IT-4 我的设备入口行（增量 `20261107_device_manage`）**：真实根组件装配下点「我的设备」行 → spy 断言 `navigateToDeviceManagement()` 调用一次 → 当前屏 `DeviceDetail`（台账空时 `DeviceRegister`）、返回路径 +1；网络桩调用 0、五屏业务分区写入 0 `[F-6 / AC-11, AC-12]`。不测 `moecat-device` 内部分发判定（归其 `DeviceNavIT`）。→ 已落地 `__tests__/me/MeScreen.test.tsx`（jest.spyOn 命名空间透传：调用数 + 真实分发双兑现；空/有台账双分支）。
- **IT-5 时区设置保存（增量 `20261114_device-timezone`）**：真实根组件装配下渲染 Timezone 屏，断言预设列表渲染 + 当前选中态标记（环点/勾）；点击某预设 → 本地选中态；点保存 → 网络桩断言存在 1 次 `comm.request` 且请求体含 `timezone_offset`（东为正分钟数）+ 成功后 `timezone` 分区写入 spy 命中（`persist async`）+ toast；失败分支（模拟未绑定设备返回 `NO_DEVICE`）断言 toast 错误且 `timezone` 分区零写入 `[F-7 / AC-13, AC-14]`。→ 落 `__tests__/me/TimezoneScreen.test.tsx`（网络桩 + 分区写入 spy）。
- 测试类回填：已回填——`__tests__/me/TimezoneScreen.test.tsx`（5 用例 2026-11-14 实跑 PASS：预设列表 12 项与环点选中 / 点击置本地态零上行 / 保存恰 1 次上行携值层断言与分区回写 / NO_DEVICE 失败分区零写入 / IT-5 真实根组件装配全链含统一外壳断言）。

## 3. 本期不做 / 执行策略

- 真实短信/账号/权限/上传接口：本期不做（INV-1），以 UI-only 或本地态覆盖。
- 执行策略：单测（按 AC 派生）+ 静态扫描 + 组件装配桩，全部绿即交付；真机目视非必须。
