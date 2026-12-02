# 接口设计：xiaozhi-esp32-mobile 子工程（现状）

- 契约来源：本文件即移动端时钟主题模块的设计契约定义处；其下游依赖的 HTTP 路由由 `xiaozhi-server` 实现（见 `xiaozhi-server-api.md` §1.3「面向移动端的时钟 HTTP 路由」），最终经服务端触发设备侧 `update_clock_theme` 动作（见 `embedded2-api.md` §1.11/§1.12）。
- 宪法符合性：通过（沿用既有 `api.ts` 统一封装、JWT 鉴权、资源 URL 拼接约定，不新增鉴权机制；三端共用一份代码）。
- 分层：本端是**用户触达侧**（发起方）+ **UI 层**；网络请求只落在 `src/services/api.ts` 的统一请求封装，UI 在 Moe-Cat `Watch` 屏（`registry.ts` 的 `Watch` 行接线）；不直接 `fetch`、不硬编码资源地址、不发 `{"cmd":...}` 演示帧。
- **废弃旧界面（UI-CHA-01）**：旧 `src/screens/ClockScreen.tsx` 已自根路由摘除、运行时不可达，本轮起**不再是时钟入口**；按工程 `AGENTS.md`「旧屏文件与其既有单测保留（回归网不拆）」，其文件、`__tests__/clock.test.tsx` 与 `MoeCatEntryIT` 的文件存在断言均保留，仅契约层废弃。

## 0. 角色与代码落点

- **角色**：时钟表盘的唯一用户操作入口与展示层（`Watch` 屏）。负责按 `package_type` 展示「按星期自动切换（week 包）」与「普通表盘（normal 包）」两类入口、24 小时制呈现、设备圆屏预览，把用户选定的包绑定到默认设备并触发今日主题下发，轮询真实下载进度。
- **选择粒度**：用户选的是**主题包**，不再是单个主题；`week` 包的七天预览展示包内 7 个主题（非固定星期圈），今日该显示哪一张由服务端按 `package_type` 分支解析（见 `xiaozhi-server-api.md` §1.4 / `data-model.md` §5.6），本端不参与判定。
- **落点**：`src/moecat/nav/registry.ts` 的 `Watch` 行接线 + `Watch` 屏文件 + `src/services/api.ts`；上行统一走机制层请求封装，命令名/`net`/`sim` 字面量不出现在页面文件。
- **本期不做**：四款普通表盘的**真实可下发实例**（工作区无对应 CLKP 资源），原型四款仅作预览占位；升级条件＝美术与打包交付 4 个 `normal` 包实例后接入（AC-23 就地标注）。

- **链路**：`Watch` 屏 → `pushClock(id, token)` → `GET /xiaozhi/clock/update/{id}` → server 按包类型解析用户/默认设备 → 经 MCP 工具触发设备侧 `update_clock_theme` 动作（携带下载地址）→ 设备下载并重载（AC-11 / AC-23 / AC-24 完整链路）。

### 0.1 功能代码文件结构（代码落点）

> 本节列本功能在 `xiaozhi-esp32-mobile/` 的**代码落点**（as-built，2026-10-27 逐文件核对）；标注约定：`★` = 本需求新增/修改，其余为复用不改动。接口契约见 §1/§3；本节非对外契约，变更不触发跨子工程评审。

```text
xiaozhi-esp32-mobile/
└── src/
    ├── screens/
    │   ├── ClockScreen.tsx          ★ 新增：时钟主题页（§2 全部 UI 行为：列表/Hero 卡/应用主题/进度轮询与兜底超时）
    │   └── HomeScreen.tsx           ★ 修改（L26 import；L30 TabKey 增 'clock'；L43 tab 项「时钟」；
    │                                   L258~260 tab==='clock' 渲染 <ClockScreen token={token}/>——页面入口在此，旧清单漏列）
    └── services/
        └── api.ts                   ★ 修改：时钟接口与类型集中处（§1/§3）——
                                       listClocks(L297) / pushClock(L316) / getClockProgress(L338) +
                                       ClockItem/ClockListResponse/ClockPushResponse/ClockProgressTask/ClockProgressResponse；
                                       走既有统一封装与 JWT 头拼装，不直接 fetch
```

- **落点纪律**：
  1. 网络请求与类型全部落 `services/api.ts` 既有封装；页面只在 `screens/`；无新增 service/http 文件。
  2. 页面接入沿用 HomeScreen 既有 tab 机制（枚举 + 标签 + 渲染三分支），不新建路由体系。
  3. 资源 URL 一律 `${API_BASE_URL}` 拼接（§1.4），不硬编码地址。
- 测试现状（as-built，20261028 收口轮更新）：`__tests__/` 下现有 `App.test.tsx`、`sleep.test.ts`；**时钟用例已落地**——新增 `__tests__/clock.test.tsx`（UT-41 / IT-8），按 `integration-test.md` IP-4 / U-15 对 `api.ts` 时钟调用与 `ClockScreen` 打桩（替身原则、不真连后端），断言参数拼装、`is_default` 置顶采用、进度轮询终态复位、三种业务码分支；jest 8/8 通过。L3（Web/原生真机或人工 UAT 验真实连通）仍由人工执行。
  - 注：文件扩展名为 `.tsx`（含 JSX），原落点建议写的 `.ts` 已按实际更正。
- 变更记录：
  - 20261028 收口轮：时钟测试落地 `__tests__/clock.test.tsx`（UT-41 / IT-8），更新「测试现状」段落
  - 20261027_rebuild-clock-theme 按规范补 as-built 代码文件结构：补入漏列的 `HomeScreen.tsx` 修改点（tab 注册与渲染）；核实 api.ts 三个函数真实行号与类型清单；标注时钟测试未落地
  - 20261027 同日按用户要求将本节由 §6 前移至 §0.1（目录结构放前面）

## 1. 对服务端契约接口（调用侧）

### 1.1 `listClocks(token?)` — 拉取时钟主题清单 [关联 AC-11 发起侧]

- 请求：`GET /xiaozhi/clock/list`，头 `Authorization: Bearer <token>`（token 可选；携带时 server 把该用户默认设备当前主题置顶并标 `is_default=true`）。
- 响应：`ClockListResponse { success, count, data: ClockItem[], message? }`。
- 失败语义：网络不可达 → 捕获异常，UI 显示「无法连接服务器，请检查网络或服务端地址配置」；`success=false` → 显示 `message`。

### 1.2 `pushClock(id, token)` — 下发所选主题到默认设备 [关联 AC-11 发起侧]

- 请求：`GET /xiaozhi/clock/update/{id}`，头 `Authorization: Bearer <token>`。
- 响应：`ClockPushResponse { success, message, code?, success_count?, skip_count?, fail_count?, task_id? }`。
- 异步语义：`success=true` 且返回 `task_id` 时，进入进度轮询（见 §2 与 1.3）；无 `task_id` 时按同步语义处理（显示「下发成功」）。
- 失败语义：业务码 `UNAUTHORIZED`（未登录/令牌失效）、`NO_DEVICE`/`NO_DEFAULT_DEVICE`（无默认设备）、`DEVICE_OFFLINE`/`DEVICE_NOT_READY`/`DEVICE_NOT_SUPPORTED`、`PUSH_FAILED`、`NOT_FOUND`（主题不存在）、`BAD_REQUEST`、`ERROR` → 顶部 banner 展示 `message` 或服务端 `code`。

### 1.3 `getClockProgress(taskId, token)` — 轮询异步下发进度 [关联 AC-11 / L6 进度]

- 请求：`GET /xiaozhi/clock/progress?task_id=<taskId>`，头 `Authorization: Bearer <token>`（server 据 token 校验任务归属）。
- 响应：`ClockProgressResponse { success, task?: ClockProgressTask, message? }`；`ClockProgressTask` 字段见 §3。
- 终止态：`status=completed` → banner「下发成功，时钟主题已更新」并刷新列表；`status=failed` → banner 展示 `detail`；`success=false` → banner 展示 `message`。

### 1.4 资源访问 URL 规则

- 封面/预览：`${API_BASE_URL}/xiaozhi/clock/asset/${id}/${cover}`（`cover` 为 `ClockItem.cover` 相对路径）。
- 下载地址：`ClockItem.url` = `/xiaozhi/clock/download/{id}`（设备侧据此获取包；`API_BASE_URL` 在 Web 走 `/api` 代理、原生走局域网 IP，见 `AGENTS.md` 后端接口约定）。

## 2. UI 行为（Moe-Cat `Watch` 屏）

- **布局**：返回首页 → 标题「时钟表盘」→ 圆形设备屏实时预览（**通用圆盘样式**：约 190、主题色描边 + 外发光 + 渐变底，内显实时时间 / 日期 / 星期，统一样式、不分款式）→「按星期自动切换」开关（选 `week` 包时开，七天预览展示包内 7 个主题、只读）→「24 小时制」开关 → **普通包列表（`normal`，由服务端清单动态遍历渲染、数量不预设、不引入款式枚举字段）** →「应用到小泡泡」按钮（`pushClock`，**三色渐变、圆角 28、高 56**）。
- **两类入口**：`week` 包对应「按星期自动切换」，`normal` 包对应「固定一款表盘」；今日显示哪一张由服务端按包类型判定，本端零星期判断。
- **加载态**：进入即 `listClocks(token)`；`loading` 显示活动指示器，失败显示错误文案，空数据显示「暂无数据」。
- **默认态标记**：`ClockItem.is_default=true` 的项在列表左上角标「当前」角标；选中项高亮并显示粉色勾选；默认设备正在使用的主题置顶（由 server 在 list 时处理）。
- **应用主题**：点击「应用主题」调用 `pushClock`；`pushing` 期间禁用按钮；返回 `task_id` 后启动 1s 间隔轮询 `getClockProgress`，按钮内显示下载进度条+百分比（`progress>=0` 显示百分比，否则显示已下载 MB）；`progress=-1` 表示服务端未返回总量（常见于反代去掉 Content-Length），进度条按 40% 占位、文案显示 `received/1MB`。
- **兜底超时**：轮询中若连续 120s 无任何字节进展（`received` 不变）判超时，banner「下发超时（进度长时间无变化），请到设备查看或重试」。
- **提示 banner**：成功/失败统一用顶部 inline banner（与「设备」页一致），不弹窗。

## 3. 类型契约（集中在 `api.ts`）

| 类型 | 关键字段 | 说明 |
| --- | --- | --- |
| `ClockItem` | `id, name?, path?, cover?, url, is_default?` | 单条**时钟主题**；`cover` 相对路径、`url` 下载地址、`is_default` 由 server 标记 |
| `ClockPackage` | `id, name, cover?, package_type` | **主题包**：用户的选择单位；`package_type`（`normal` / `week`）决定本端展示「固定一款表盘」还是「按星期自动切换」两类入口。完整字段、槽内映射与今日解析规则以 `data-model.md` §5 为唯一真源（本端只消费包 id、展示字段与类型，不参与星期/节假日判定）；`pushClock(id)` 的 id 为**包 id**（§5.5）。字段由 `API-CHA-01` 新增，旧客户端忽略即可 |
| `ClockPackageItem` | `weekday(1=周一…7=周日), theme_id, name?, cover?` | week 包七天预览单元（server `/list` 的 `items[]`，随包返回）：`cover` 为该天主题封面相对路径，本端按 `/xiaozhi/clock/asset/{theme_id}/{cover}` 拼图 URL（20261127_watch-weekday-cover 缺陷补录：原 days 无 cover 致七天预览只能复用包级封面） |
| `ClockListResponse` | `success, count, data: ClockItem[], message?` | `listClocks` 返回 |
| `ClockPushResponse` | `success, message, code?, success_count?, skip_count?, fail_count?, task_id?` | `pushClock` 返回；`task_id` 非空即异步 |
| `ClockProgressTask` | `task_id, user_id?, device_id?, url?, progress(-1=未知), received, total, status(pending/downloading/completed/failed), detail?, created_at?, updated_at?` | 进度轮询单元 |
| `ClockProgressResponse` | `success, task?: ClockProgressTask, message?` | `getClockProgress` 返回 |

- **业务码枚举**（Push 与进度接口共用）：`OK / UNAUTHORIZED / NO_DEVICE / NO_DEFAULT_DEVICE / DEVICE_OFFLINE / DEVICE_NOT_SUPPORTED / DEVICE_NOT_READY / PUSH_FAILED / NOT_FOUND / BAD_REQUEST / ERROR`。

## 4. 失败语义与降级

- 网络不可达 / 解析异常：捕获后统一文案「无法连接服务器，请检查网络或服务端地址配置」，不崩溃。
- 服务端业务失败：按 `code`/`message` 展示；不重复触发下发（按钮 `pushing` 期间禁用）。
- 进度轮询：异常或失败即停止轮询并复位 `pushing`；未知总量与长时间无进展均有兜底，避免误判挂起。

## 5. 与 AC 覆盖关系

- **AC-11（服务端下发主题更新动作）发起侧**：本端是用户触达入口，`pushClock` 触发 server 经 MCP 转发设备侧 `update_clock_theme`；完整链路见 `integration-test.md` IP-4 / IT-8。
- 进度可视化（L6）属于体验增强，非阻断 AC，但为契约一致性在 UT-41 登记轮询状态机断言。

（代码落点文件结构已前移至 §0.1。）

## 20261112_watch-align-themes 增量：Watch 屏契约对齐重写

- **变更记录**：`20261112_watch-align-themes/API-CHA-02`｜状态 `done`｜batchId `20261112_watch-b1`｜方向：用户纠偏→设计｜对端需求份：F-2 / AC-25~AC-29（F-CHA-01）。
- **落点（★ 本轮）**：`src/moecat/watch/WatchScreen.tsx` 按 §2 冻结契约重写——删屏内自绘返回与标题头部（统一外壳 `header: 'title-back'` 承担，消双返回）；页内补圆形设备屏预览区（时间 / 日期 / 星期文本，24h 制开关只切预览文本格式）、「按星期自动切换」开关（week 包选中时开启 + 七天主题只读预览）、「24 小时制」开关、包列表（`package_type` 两类、`is_default` 置顶 + 「当前」角标、空态「暂无主题包」）、「应用到小泡泡」按钮 + `task_id` 进度轮询（1s 间隔、按钮内进度条/百分比、120s 无进展超时 banner、终态复位）。
- **`watch/api.ts` 增量**：新增进度轮询封装 `getClockProgress(taskId)`（`GET /xiaozhi/clock/progress/{task_id}`，legacy 形状透传）；`listClockPackages` / `applyClockPackage` / `getClockToday` 既有签名零变更。
- **对齐基准（DEC-3 定稿，已被 20261113 DEC-1 推翻）**：原 20261112 定「以本份 §2 冻结契约为准，非原型 HTML 逐像素」；**20261113 用户纠正「未按原型」+ 概念纠正（时钟主题只分 7 天 / 非 7 天两类，非 7 天包由清单读取、数量不固定、App 不关心具体样式）后，由 DEC-1 改判**：对齐基准 = **原型** `design/project/Watch.dc.html`（界面布局 / 控件形态 / 配色体系逐项对照），但**内容为清单驱动、不硬编码款式**——原型四款圆盘仅为示例；契约层（选包语义 / 24h 仅预览层 / 下发链路）仍以本份为准（见 `20261113_watch-prototype-align` 增量段）。
- **§0.1 as-built 注记（存量口径修正）**：§0.1 所列 `ClockScreen.tsx` / `src/services/api.ts` 落点为**旧屏时代 as-built，运行时不可达**（UI-CHA-01 已废弃）；现行落点 = `src/moecat/watch/{WatchScreen.tsx,api.ts,i18n-entries.ts}` + `nav/registry.ts` Watch 行，本轮重写不改该结构。
- **复用既有测试锚点**：旧 `__tests__/clock.test.tsx`（UT-41/IT-8，旧屏回归网）保留不动；本轮新用例落 `__tests__/watch/`。
- **as-built 契约文本修正（实现暴露，API-CHA-02 同批补记，2026-11-13）**：§2/§1.3 所写进度路由 `GET /xiaozhi/clock/progress/{task_id}` 与服务端实际不符——真实注册为 `GET /xiaozhi/clock/progress?task_id=...`（query 参数，`http_server.py` 路由表 + `handle_progress` 读 `request.query`）；`listClockPackages` 服务端原始体为 `{success, count, data:[]}`、既有客户端 fixture 用 `items` 键——客户端双兼容读取 `items ?? data`（AC-22 旧客户端兼容口径不受影响）。本修正随 AC-28 实现落地同步登记，路由零代码变更。

## 20261113_watch-prototype-align 增量：按原型逐元素对齐重写（API-CHA-03）

- **变更记录**：`20261113_watch-prototype-align/API-CHA-03`｜状态 `done`（20261113_watch-prototype-align 交付归档）｜batchId `20261113_watch-prototype-b1`｜方向：用户纠偏→设计｜对端需求份：F-2 / AC-25, AC-30~AC-33（F-CHA-02）；`integration-test.md` IP-9 / IT-15（TC-CHA-04）；`data-model.md` 零变更（服务端清单驱动、不新增款式字段）。
- **概念纠正（覆盖 20261112 假设）**：时钟主题只分两类——`week`（7 天模式）与 `normal`（非 7 天模式）；**非 7 天模式的包由服务端 `index.json` 的 `packages[]` 动态读取，数量不固定，App 不关心各包具体视觉**；原型 `Watch.dc.html` 里四个圆盘（经典/极简/指针/晨昏）**仅为清单示例、非穷举**，App 不为其硬编码三套样式。
- **逐元素 UI 契约（对齐原型 `Watch.dc.html`）**：
  - **预览圆盘（通用）**：约 190 直径、6px 主题色（`tokens.accent`）描边、`watch.dialGlow` 外发光、`watch.dialBg` 径向/线性渐变底；内显实时时间/日期/星期（统一样式，**不分款式**）；`testID="watch-preview-dial"`。
  - **两行开关（卡片化 + 自绘）**：每行 = 渐变卡片容器（`watch.switchCardBg` + `watch.switchCardBorder` + 圆角 `watch.switchCardRadius`）+ 标题（`watch.switchTitle`）+ 副标题（`watch.switchSubOn` / `watch.switchSubOff`，文案键 `watch.auto.on/off`、`watch.hour24.hint`）+ **自绘 52×32 渐变开关**（开 `watch.switchOn`、关 `watch.switchOff`、滑块 `watch.switchKnob`；**弃用 RN `Switch`**）；`testID="watch-switch-row-auto"` / `"watch-switch-row-24h"` / `"watch-switch-thumb-auto"` / `"watch-switch-thumb-24h"`。
  - **包列表（4 列网格，清单驱动）**：`week` 包选中 → 七天网格：7 张卡（`watch.weekCardBg/Border`、圆形封面缩略 ~54 + 星期名、七张卡统一样式（`watch.weekCardBg/Border`）、不区分今天）；`normal` 包选中（或常态）→ **遍历服务端返回的全部 `package_type='normal'` 包**渲染 N 张卡（封面缩略 + 包名 `name`、选中态描边 + 发光 `watch.pkgCardSelectedBg/Border/Glow`），**卡片数 == 服务端 normal 包数、不硬编码 2/3/4**；`testID="watch-week-grid"` / `"watch-normal-grid"` / `"watch-pkg-card-{id}"`。
  - **应用按钮（三色渐变）**：`watch.applyGradient`（`#FF5FD2→#8F7BFF 60%→#5FA8FF`）、`watch.applyRadius=28`、`watch.applyHeight=56`、`watch.applyShadow`；`testID="watch-apply-btn"`；点击走 `applyClockPackage` 上行（AC-23/AC-28 不变）。
- **`watch` 主题取值组（新增，`theme/schema.ts` + `theme/values.ts`，界面零色值字面量，AC-12）**：承载上述 `dialGlow/dialBg/switchCard*/switchOn/switchOff/switchKnob/weekCard*/pkgCard*/apply*` 等键；色值/尺寸唯一出处 `values.ts`。
- **文案键（新增，`watch/i18n-entries.ts` + `i18n/locales/{zh,en}.ts`）**：`watch.auto.on`（「每天 0 点自动换成当天的表盘」）、`watch.auto.off`（「关闭后固定显示您选择的表盘」）、`watch.hour24.hint`（「关闭后显示上午 / 下午」）、（今天项仅做高亮描边 + 发光、无「今天」前缀文案，故不新增该键）等；零文案字面量（AC-i18n 键集声明）。
- **落点（★ 本轮）**：`src/moecat/watch/WatchScreen.tsx` 按本段逐元素 UI 契约重写预览圆盘 / 开关行 / 包列表网格 / 应用按钮；`theme/{schema,values}.ts` 新增 `watch` 组；`i18n` 新增键；`__tests__/watch/` 现有用例与 IT-14 同步改（开关自绘、网格清单驱动）。
