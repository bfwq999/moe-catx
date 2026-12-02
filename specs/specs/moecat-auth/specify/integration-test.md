# 跨单元集成测试设计：moecat-auth

> 组件：`moecat-auth`。子工程：`xiaozhi-esp32-mobile`、`xiaozhi-esp32-server`。契约状态：**已冻结**（2026-11-05 SPEC 设计出口卡点通过，CHK-1~5 / DEC-1~5 按推荐闭环）。
> 集成测试测「多个单元通过真实装配一起跑起来的行为」，不是把单元测试再跑一遍；纯逻辑单测在 `quickstart.md` 的 S-1 中按 AC 派生，**不在本份列清单**。
> 执行策略（TDD 门禁）：本条测试任务须在 ③ IMPLEMENT 任何实现任务之前落地，先红后绿；`*-IT` 仅在 `BUILD_TESTS=1` 下执行。

## 1. 分工与边界

| 项 | 口径 |
|---|---|
| 集成测试覆盖 | 登录表单 → 服务端登录端点（HTTP 桩）→ 会话分区写入 → 守卫重求值 → 主界面挂载 → 后续 request 带 token；退出登录回登录界面 |
| 单元测试覆盖 | 四类校验纯函数、倒计时纯函数、文案/色值字面量静态扫描、会话写入点计数（见 `quickstart.md`） |
| 不覆盖 | 真实短信通道、第三方登录真实 SDK、真机视觉核对、数据库迁移（本条零迁移） |
| 装配基线 | 移动端用与生产同构的根组件装配（RN test-renderer + HTTP 桩 + 可注入时钟）；服务端用进程内 aiohttp 测试服务或等价 HTTP 桩，**不连真实数据库** |
| 契约口径 | 移动端不设接口契约份：登录会话模块的函数签名是 IMPLEMENT 实现细节、由 AC 派生；本份的「参与单元」按可观测 seam 描述，不引用模块签名；服务端接口契约单点在 `xiaozhi-esp32-server-api.md`、状态/凭据协议单点在 `moecat-app`（只引用不复制） |

## 2. 集成点矩阵

| IP | 集成点 | 类型 | 参与单元 | 装配方式 | 依赖/Stub | 覆盖 AC | IT |
|---|---|---|---|---|---|---|---|
| IP-1 | 登录屏 → 服务端登录端点 | 跨子工程 / 网络 | `LoginScreen`、`signIn`、统一请求封装、服务端 `UserHandler` | 真实根组件 + HTTP 桩（成功/失败/超时三类） | 桩响应统一响应体；不连 DB | AC-2, AC-4, AC-5 | IT-1 |
| IP-2 | 鉴权成功 → 会话分区写入 → 守卫重求值 → 主界面 | 跨组件 / 状态迁移 | `signIn`、`moecat-app` 状态中心、`LaunchGate`、根组件 | 真实根组件装配，会话分区为生产实现 | 无 stub；断言写入次数与渲染树 | AC-6, AC-8 | IT-2 |
| IP-3 | 会话 token → 每个 request 注入凭据 → 退出清除 | 跨组件 / 协议消费 | `moecat-app` 统一请求封装、会话分区、`signOut`、受保护端点桩 | 真实请求封装 + 多路径请求桩；**不 mock 掉注入点** | 受保护端点桩校验 Bearer | AC-7, AC-11 | IT-3 |
| IP-4 | 服务端统一鉴权中间件 → 业务 handler | 同子工程 / 装配 seam | `auth_middleware`、`decode_token`、受保护 handler、白名单端点 | **真实 aiohttp `web.Application(middlewares=[...])` 装配**（TestClient），不绕过中间件直调 handler | DB 用 SQLite 测试 session；设备侧 `AuthManager` 不参与 | AC-4, AC-7, AC-11 | IT-4 |

- 矩阵缺口自检：spec.md 中凡「调用 / 读写 / 装配 / 状态迁移」处的会话写入（AC-6）、请求注入（AC-7）、守卫重求值（AC-8）、端点鉴权（AC-4/5）、退出回调（AC-11）、**服务端中间件装配（DEC-5 / AC-7 服务端侧）** 均已落在 IP-1~IP-4；纯本地校验与倒计时无跨单元装配，归单测，非缺口。**缺口 0**。
- 反模式自检（增补 IT-4）：不得直接调用 handler 函数或用不带 `middlewares` 的裸 app 断言 401（那样中间件这一缝从未执行，生产断链而测试全绿）；不得把白名单写成测试内临时变量绕过真实配置。
- 反模式自检：IT-3 不 mock `moecat-app` 的注入点（否则 AC-7 被弱化）；IT-1 不用「返回写死的 token」替代服务端签发链路断言（否则 AC-4 弱化）；IT-2 不断言「组件存在」而断言写入次数与渲染树变化。

## 3. 按子工程分节

### 3.1 `xiaozhi-esp32-mobile`

- **IT-1 `MoeCatAuthLoginIT`**（IP-1）
  - 组件：登录屏 + `signIn` + 统一请求封装。
  - 集成点：HTTP 请求发往服务端登录端点；成功/失败/超时三类响应。
  - 装配：与生产同构的根组件 + HTTP 桩 + 可注入时钟。
  - seam 边界：真实发请求与真实状态中心；仅服务端网络与时钟可 stub。
  - 验证范围：四类非法输入零网络且会话不变；合法输入请求数=1、请求参数含 `phone`/`code`；成功响应含 `data.token`/`data.registered`；失败/超时会话不变、不写 token、就地提示。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthLoginIT.test.tsx` → `MoeCatAuthLoginIT` 用例组（4 例，用例名带 IT-1 / AC-2 / AC-4 / AC-5）；2026-11-06 全绿。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthLoginIT.test.tsx`（4 例，用例名带 IT-1/AC 号）；2026-11-06 全绿。

- **IT-2 `MoeCatAuthSessionIT`**（IP-2）
  - 组件：`signIn` + `moecat-app` 状态中心 + `LaunchGate` + 根组件。
  - 集成点：会话分区写入与守卫重求值。
  - 装配：真实根组件，会话分区用生产实现；登录屏由守卫 gate 之外渲染。
  - seam 边界：不断言内部函数被调用次数以外的私有实现；断言可观测的会话快照与渲染树。
  - 验证范围：冷启动四入口/导航容器渲染 0；鉴权成功后写入恰好一次且 token 等于服务端返回值；守卫重求值后主界面挂载、首页选中、无需重启；`Login` 不入栈。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthSessionIT.test.tsx` → `MoeCatAuthSessionIT` 用例组（3 例，用例名带 IT-2 / AC-6 / AC-8）；2026-11-06 全绿。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthSessionIT.test.tsx`（3 例）；2026-11-06 全绿。

- **IT-3 `MoeCatAuthTokenIT`**（IP-3）
  - 组件：`moecat-app` 统一请求封装 + 会话分区 + 受保护端点桩 + `signOut`。
  - 集成点：每个 request 取 token 注入 `Authorization: Bearer`；退出后清除。
  - 装配：真实请求封装（**注入点不被 mock**）+ 多条不同路径的请求桩。
  - seam 边界：网络桩可 stub；取 token 与注入逻辑必须真实执行。
  - 验证范围：登录后多个不同路径请求逐条带头且值等于会话 token；未登录不带头；`signOut` 后带头缺失、守卫拦截回登录界面。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthTokenIT.test.tsx` → `MoeCatAuthTokenIT` 用例组（3 例，用例名带 IT-3 / AC-7 / AC-11）；2026-11-06 全绿。装配注记：登录成功后主界面首次挂载会由 Provider 按缺省 sim 重装通道，测试在 effects flush 后把同一 net + fetch 桩通道装回（只替身网络，注入点真实执行），消除跨套件时序竞态（T-10）。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-mobile/__tests__/it/MoeCatAuthTokenIT.test.tsx`（3 例，net 通道 fetch 桩观测真实注入头）；2026-11-06 全绿。

### 3.2 `xiaozhi-esp32-server`

- 登录端点行为由 IT-1 通过 HTTP 桩以「契约对齐」方式覆盖（桩按 `xiaozhi-esp32-server-api.md` §2 构造统一响应体）；真实服务端联调在契约冻结后按 `quickstart.md` P-1 由人工执行，AI 不判定 Pass/Fail。
- **IT-4 `MoeCatAuthMiddlewareIT`**（IP-4，第 5 轮 DEC-5 定稿新增）
  - 组件：`core/api/auth_middleware.py` + `core/user/jwt_util.decode_token` + 真实 `web.Application(middlewares=[...])` + 受保护 handler + 白名单 handler。
  - 集成点：中间件装配 seam —— 请求是否真的经过中间件、成功是否把 `user_id` 下传、失败是否在进 handler 前短路。
  - 装配：用 aiohttp `TestClient` 起**带 `middlewares=[auth_middleware]` 的真实 app**（与 `core/http_server.py:65` 同构）；DB 用 SQLite 测试 session、隔离 schema；`auth.jwt_secret` 由测试配置注入（不硬编码凭据）。
  - seam 边界：仅 DB 与网络可替身；**中间件本体、白名单常量、`decode_token` 必须为生产实现**，不得 mock 掉。
  - 验证范围：① 有效 JWT → handler 收到 `request["user_id"]` 且等于签发时的 `sub`；② 缺失 / 过期 / 篡改 token → 401 `{ok:false,code:"UNAUTHORIZED"}` 且 handler 调用数 0；③ 四类白名单端点（login / register / `OPTIONS` / 设备侧 OTA·MCP）无 token 也放行；④ 新增的 `/xiaozhi/*` 端点默认受保护（fail-closed）；⑤ 设备侧 `AuthManager` 端点不受 JWT 中间件影响。
  - **测试类（③ IMPLEMENT 已回填）**：`xiaozhi-esp32-server/tests/test_auth_middleware_it.py` → `MoeCatAuthMiddlewareIT` 用例组（12 例，用例名带 IT-4 / AC-7 / AC-11 / CHK-5）；2026-11-05 全绿。

## 4. 跨子工程分节

| 链路 | 覆盖 | 断言要点 |
|---|---|---|
| 移动端 → 服务端登录端点 | IP-1 / IT-1 | 统一响应体、`data.token` 由服务端侧产生、失败不发 token |
| 服务端 token → 移动端会话 → 后续请求 | IP-2 + IP-3 / IT-2 + IT-3 | token 从服务端响应流入会话、再流入每个 request，全链路取值一致（AC-6/7 串起来） |
| 服务端中间件 → 业务 handler | IP-4 / IT-4 | 用户身份从中件下传到 handler，401 在 handler 之前短路（AC-7 服务端侧） |

## 5. 本期不做与执行策略

- 本期不做：真实短信服务商联调、真机视觉核对、第三方登录 SDK 联调；既有 6 个 handler 的重复解析收敛另立需求（CHK-5）。
- 执行顺序：IT-4（先红：中间件未装配）→ IT-1（端点桩未对齐）→ IT-2（会话写入与守卫）→ IT-3（token 注入）；四者全绿后方可进入实现任务验收。
- 断言弱化禁令：禁止以「不抛异常」「组件存在」「快照存在」代替 AC-2/4/6/7/8/11 的计数、取值与渲染树断言；IT-4 禁止用裸 app 或直调 handler 替代真实中间件装配。

## 变更记录

- `20261103_moecat-auth` **第 6 轮 ③ IMPLEMENT 回填测试类**（2026-11-06）：§3.1 的 IT-1/IT-2/IT-3 各回填实际测试类与用例数（4/3/3 例，共 10 例），IT-3 补装配注记（登录后主界面挂载会重装缺省 sim 通道，测试在 effects flush 后装回 net 桩通道消除跨套件竞态，注入点不 mock）；IT-4 已于第 1 批回填。集成点矩阵 IP-1~IP-4 缺口仍 0，IT-1~IT-4 全部定位到真实测试类且实跑全绿。（受影响 AC-2, AC-4, AC-5, AC-6, AC-7, AC-8, AC-11）
- `20261103_moecat-auth` **第 5 轮定稿冻结**：矩阵新增 IP-4、§3.2 新增 IT-4 五要素（中间件装配 seam）、§4 增跨子工程链路行、§5 执行顺序改 IT-4 先行 + 装配禁令；契约状态改已冻结。集成点 3→4，**缺口仍 0**。（受影响 AC-4, AC-7, AC-11）
- `20261103_moecat-auth` 组件新建：§1 分工边界、§2 集成点矩阵（IP-1~IP-3，缺口 0）、§3 按子工程分节（IT-1~IT-3 各 5 要素）、§4 跨子工程链路、§5 不做与执行策略。（受影响 AC-2, AC-4, AC-5, AC-6, AC-7, AC-8, AC-11）
