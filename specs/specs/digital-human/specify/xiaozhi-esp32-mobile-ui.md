# mobile-ui.md — digital-human 移动端界面设计（按子工程：xiaozhi-esp32-mobile）

> 范围：`xiaozhi-esp32-mobile`（RN 0.86，iOS/Android/Web 三端同代码）。本界面为 **Moe-Cat 外壳内的归属屏**，遵循 mobile AGENTS.md 现行（Moe-Cat 域）口径：网络只经 `src/moecat/comm/` **统一请求封装**（页面事件处理器直接调用、传实际参数，无动作层、零设备直连），消费**统一响应体** `{ok, code?, message?, data?}`（永不 reject）；视觉取值只取 `src/moecat/theme/` tokens 令牌键（零色值字面量）；文案只经 `t()`/`useText()` 按文案键取得（零文案字面量，键在归属登记处登记）；页面文件落 `src/moecat/` 对应域、在 `src/moecat/nav/registry.ts` 唯一注册点登记；L1 用 jest `stubFetch` 打桩不真连后端，L2 必跑 `npx tsc --noEmit` 与 lint。
> 本文件是该子工程界面契约的**唯一定义处**；服务端字段口径见 `./xiaozhi-esp32-server-api.md`（本节只引用不复制主体口径，字段清单为便于实现的对应表）。
> 〔对齐记录 `20261106_dh-expr-pack-ui`〕本文件头部与 §4 原按 F-13 旧屏口径（`src/services/api.ts`）书写；应用根入口已替换为 Moe-Cat 外壳（mobile AGENTS.md 2026-11-05 定稿），本界面屏落 Moe-Cat 域，消费契约随其现行口径改写（SP-CHA-28）；服务端接口路径与字段不变。

## 1. 界面范围（`20261106_dh-expr-pack-ui`）

把数字人主题包在移动端以「**主题包列表页（ExprPacks）+ 主题包明细页（Expr）**」呈现，作为主题包的预览与选择入口（Moe-Cat 外壳内首页「表情库」入口卡可达）。本界面即 `spec.md` F-16；主题包 = 数字人主题包、每套由多个表情组成，移动端仅做预览与选择，设备侧渲染/切换逻辑归 F-1 / F-2 / F-8。

- 与既有「数字人主题」区块（`20261030_dh-multi-theme`）同源：列表/切换范式沿用，本增量把单列表扩展为「列表页 → 明细页（该包表情网格）」双页形态，并新增试看/应用单表情能力。
- 入口现状：应用根入口已替换为 Moe-Cat 外壳（旧 `NekoStyleScreen` 七 Tab 与「风格」页入口自根路由摘除，组件文件保留但不可达）。本界面入口在 Moe-Cat 外壳内由 `moecat-app` 机制层登记处登记（首页「表情库」卡 → `ExprPacks` → `Expr`）；与 `moecat-expr-watch` 组件登记的 `Expr` 屏为同一屏，归属 digital-human 承载其预览/选择语义。

## 2. 列表页（ExprPacks）：主题包卡片

| 元素 | 内容 | 约束 |
| --- | --- | --- |
| 页面 | `ExprPacks`（Moe-Cat 外壳内独立屏） | 首页「表情库」入口卡导航到达 |
| 列表 | 竖向卡片列表，每项：封面 + 名称 + 状态角标 +（下载类）下载进度 +（会员专属）会员标记 | 颜色取 `src/theme.ts`，禁止硬编码 |
| 主题包 ID / 名称 / 状态 | 全部来自服务端 list 接口的 `id` / `name` / `status` / `member_only`（见 server-api §1.6），移动端零硬编码、不预设 | 卡片数 == 服务端返回条数 |
| 状态角标 | 「出厂自带」/「免费下载」/「即将上线」三态文案，由 `status` 字段映射 | 文案经统一取用入口，零字面量 |
| 操作 | 点击卡片 → 进入该包的 `Expr` 明细页 | 纯导航，零请求 |

## 3. 明细页（Expr）：表情网格 + 试看/应用

| 元素 | 内容 | 约束 |
| --- | --- | --- |
| 页面 | `Expr`（按包 ID 进入，各包同构） | 来自 `ExprPacks` 卡片导航，携带包 `id` |
| 表情网格 | 该包 `expressions` 字段声明的全部表情（数量与 ID 以主题包实际为准；见 `data-model.md` §5），每项：静态缩略图（`icon` 经 asset 路由读取，打包工具链生成的预览图）+ 显示名（`name`，服务端返回） | 网格数量 == 该包 `expressions` 长度，id/name/icon 同源清单 |
| 单个表情试看 | 点表情 → 经设备侧按表情名播放（对应 `human <expr>` / `preview_expression`）；不切换当前主题包、不持久化 | 下发单表情播放指令，非整包切换 |
| 应用整套 | 「应用主题包」按钮 → 经既有下行通道下发该包下载地址 + `action=update`（设备侧 `human update <url>`，F-8） | 失败码透出与 F-13 一致 |
| 状态约束 | `status=factory` 无「卸载」入口；`status=coming_soon`「应用」按钮禁用并提示「即将上线」，点击零下发 | 见 AC-90 |
| 视觉 | 配色统一取机制层令牌（CHK-4 裁决：不需要主题色、不随包换色），零色值字面量 | 像素还原归 ⑥ UAT |

## 4. 接口消费契约（对应服务端契约；Moe-Cat 统一请求封装）

> 消费形态：页面事件处理器直接调用统一请求封装 `comm.request(<HttpSpec>)`（唯一网络出口，`Authorization: Bearer` 由封装按登录态自动注入，页面不手工拼 token）；响应为统一响应体 `{ok, code?, message?, data?}`——`ok=false` 时按 `message` 呈现语义文案（服务端失败码机判面零硬编码）。响应类型（清单项 interface）随本界面域文件声明，字段与服务端一致。

| 服务端接口 | 页面消费（HttpSpec 要点） | 说明 |
| --- | --- | --- |
| `GET /xiaozhi/xiaozhi/list` | `request({method:'GET', path:'/xiaozhi/xiaozhi/list'})` | Bearer 自动注入（有登录态时服务端把当前应用主题置顶并标 `is_default`）；`data` 为清单项数组，含 `expressions`（每项 `{id, name, icon}`）/ `status` / `member_only` / `download_progress`（进行中的下载进度 0~100，无则 null，应用后轮询刷新） |
| `GET /xiaozhi/xiaozhi/asset/{id}/{rel}` | 清单项返回的 `cover_url` / `expressions[].icon_url`（绝对地址） | 页面直接用服务端拼好的 `cover_url`/`icon_url`（与 F-13 封面同款约定，SP-CHA-28）；图片无鉴权头通道，路由免 JWT |
| `GET /xiaozhi/xiaozhi/update/{id}` | `request({method:'GET', path:'/xiaozhi/xiaozhi/update/<id>'})` | Bearer 必需（未登录由服务端 401 统一响应体拒绝）；`ok=true` 即下发成功，进入轮询；`ok=false` 按 `code`/`message` 透出 |
| 试看单表情 | `GET /xiaozhi/xiaozhi/preview/<theme_id>/<expr_id>`（server-api §1.10，SP-CHA-28 补记）→ 服务端经 `send_emote` 下发 → 设备侧 `PlayByName` | 移动端经统一请求封装触发（设备连接经服务端中转，零设备直连；设备侧零改动） |

清单项字段（`data` 数组项）：`id` / `name` / `cover` / `cover_url` / `url` / `is_default` / `expressions` / `status` / `member_only` / `download_progress`。

## 5. 行为约定

- 列表页：拉取清单后按返回条数渲染卡片；状态角标与会员标记按字段呈现；点击进入明细。
- 明细页：渲染该包表情网格（数量 == 该包 `expressions` 长度）；点表情 → 试看（单表情播放）；点「应用主题包」→ 调用 `pushXiaozhiTheme` 下发整包切换；应用后进入「下载中」态——轮询 list 刷新 `download_progress`，完成/失败退出轮询（失败展示服务端失败语义）；`status=coming_soon` 禁用应用并提示。
- 独立性：本界面请求失败不得影响其它屏；错误按服务端 `code` 展示语义文案。

## 6. 测试契约（mobile jest）

| 文件 | 覆盖 |
| --- | --- |
| `__tests__/xiaozhi_expr_pack.test.tsx` | 列表按服务端清单动态渲染且状态语义正确（AC-86）/ 进入明细渲染主题包实际表情网格（AC-87）/ 试看下发单表情播放指令（AC-88）/ 应用下发整包切换且 URL 同源（AC-89）/ factory 无卸载、coming_soon 应用禁用零下发（AC-90）/ 源码零硬编码主题与表情 ID（AC-91） |

## 7. 变更记录

- `20261030_dh-multi-theme`：新增本文件（移动端数字人主题列表与切换界面契约）。
- `20261106_dh-expr-pack-ui`：把「数字人主题」区块扩展为设计稿「表情主题包」界面——列表页（ExprPacks，卡片含状态/会员标记）+ 明细页（Expr，表情网格 + 试看/应用），承载 `spec.md` F-16；主题集合与表情集合由服务端/主题包动态提供、不预设（原型稿样例数字不作规格事实）；入口迁至 Moe-Cat 外壳（由 moecat-app 登记）。
- `20261106_dh-expr-pack-ui`（SP-CHA-28 对齐）：头部与 §4 消费契约由旧屏 `src/services/api.ts` 口径改写为 Moe-Cat 域现行口径（统一请求封装 + 统一响应体 + tokens/t() 零字面量）；屏落 `src/moecat/` 域目录并在 `nav/registry.ts` 登记（`ExprPacks` 新增行 + `Expr` 归属改判本需求）；服务端接口路径与字段面不变。
