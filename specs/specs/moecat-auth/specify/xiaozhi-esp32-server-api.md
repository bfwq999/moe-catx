# API 契约：moecat-auth · xiaozhi-esp32-server

> 组件：`moecat-auth`。子工程：`xiaozhi-esp32-server`。契约状态：**已冻结**（2026-11-05 用户拍板「`checklists.md` 中 `<待答>` 都按推荐做」；CHK-1~5 / DEC-1~5 全部按推荐闭环回写并删空分节，SPEC 设计出口卡点通过）。
> 本份定义**登录/注册端点、统一鉴权拦截器与后续请求鉴权**；统一响应体形状、错误码表、JWT 口径、设备通道首帧认证一律引用 `specs/specs/moecat-app/specify/xiaozhi-esp32-server-api.md`（已冻结，只引用不复制、对其零修改）。
> 归属口径（用户 2026-11-05）：服务端怎么鉴权属 `moecat-auth` 组件实现；`moecat-app` 只定义状态/取 token/带 token 的协议。

## 1. 服务端现状取证（as-built，2026-11-05）

| 事实 | 落点 | 对本条的约束 |
|---|---|---|
| `POST /xiaozhi/user/login` 入参 `account` + `password`，成功返回 `{success, message, token, user}` | `core/user/user_handler.py:70`、`core/user/login.py:46` | 入参与响应体需改造；路径按 CHK-3 复用 |
| `POST /xiaozhi/user/register` 独立注册（username/password/email/nickname） | `core/user/user_handler.py:38` | 前端零注册请求；端点保留但不参与登录链路 |
| `UserHandler._json(status, payload)` 与 `BaseHandler._json(data, status)` 各有一份 | `core/user/user_handler.py:29`、`core/api/base_handler.py:12` | 按 `moecat-app` server 份 CHK-19① 定稿「`_json()` 单点、直切不留 `success` 兼容字段」收口到 `BaseHandler` |
| JWT 由 `UserLogin._issue_token(user)` 签发，HS256，`auth.jwt_secret` / `XIAOZHI_JWT_SECRET`，payload `{sub, username, exp}`，30 天 | `core/user/login.py:37` | 本条复用，不新增密钥/不过期口径（DEC-3） |
| **HTTP app 为 `web.Application(middlewares=[])`，无任何统一拦截器** | `core/http_server.py:65` | 新增统一鉴权中间件的挂载点（DEC-5） |
| **用户 JWT 校验单点在 `core/user/jwt_util.py:23` 的 `decode_token`，但每个 handler 各自解析** | `core/api/clock_handler.py:52`、`emoji_handler.py:32`、`alarm_handler.py:74`、`xiaozhi_handler.py:92`、`sleep_handler.py:42`、`core/user/device_handler.py:34` | 形成重复解析、失败返回不一致；本条以中间件统一，既有 6 处保留兼容、收敛另立需求（CHK-5） |
| `core/auth.py:13` 的 `AuthManager` 是 **HMAC-SHA256 设备侧三元组**（client_id/device_id/签名），**不是用户 JWT 校验** | `core/auth.py`、`core/api/ota_handler.py`、`core/api/vision_handler.py` | 设备侧端点必须列入中间件白名单，两套凭据并存 |
| CORS 允许头已含 `authorization` | `core/api/base_handler.py:24` | 后续 request 带 Bearer 无需改 CORS |
| 用户表 `t_users` 含 `username` / `password_hash` / `email` / `nickname` / `is_active` 等 | `core/user/models.py` | DEC-4 定稿：以 `username` 承载手机号，零表结构变更、零迁移 |
| 路由集中在 `core/http_server.py`（`/xiaozhi/user/login`、`/register`、`/xiaozhi/ota/`、`/mcp/vision/explain` 等） | `core/http_server.py:69-88` | 白名单按路由前缀枚举；设备 WS 为独立端口，不受 HTTP 中间件影响 |

## 2. 登录端点契约（改造后）

### 2.1 `POST /xiaozhi/user/login`

- 请求体：

| 字段 | 类型 | 必填 | 口径 |
|---|---|---|---|
| `phone` | string | 是 | 11 位数字（前端已去分隔符）；服务端按此查/建用户 |
| `code` | string | 是 | 6 位数字；本期服务端本地校验任意 6 位数字有效（CHK-1） |
| `device_id` | string | 否 | 可选，沿用既有约定，不参与本条判定 |

- 成功响应（统一响应体，`data` 承载业务数据）：

| 字段 | 类型 | 含义 |
|---|---|---|
| `ok` | bool | `true` |
| `data.token` | string | 服务端签发 JWT（INV-2 唯一来源） |
| `data.user` | object | 既有 `user` 口径（不含口令哈希） |
| `data.registered` | bool | 本次是否发生注册（登录即注册的事实） |

- 失败响应：`{ ok:false, code, message }`（HTTP 400/401/500 按错误码），无 `data`、不签发 token；**不留 `success` 兼容字段**（CHK-3 定稿）。
- 错误码：统一码表单点见 `moecat-app` server 份 §4；本条占用 `INVALID_PARAM`（参数/验证码非法）、`UNAUTHORIZED`（账号禁用/凭据非法）、`SERVER_ERROR`（异常），不另建码表。

### 2.2 登录即注册（DEC-1 候选 A）

- 服务端按 `phone` 查 `User.username`；不存在则以该手机号为 `username` 建号（`password_hash` 填服务端内部不可登录随机值、`is_active=True`），再签发 JWT；已存在则直接签发。
- 一次请求完成，前端零注册请求、零注册页（AC-5）；并发重复登录靠 `username` 唯一约束 + 先查后建，不产生第二条注册事实。
- 真实短信通道本期不做（AC-3 部分不做；升级条件：短信服务商接入需求立项并定稿）。

### 2.3 统一鉴权拦截器（DEC-5 / CHK-5）

#### 2.3.1 装配与责任

| 项 | 口径 |
|---|---|
| 挂载点 | `core/http_server.py:65` → `web.Application(middlewares=[auth_middleware])` |
| 新增文件 | `core/api/auth_middleware.py`（aiohttp `@web.middleware` 工厂） |
| 唯一校验入口 | `core/user/jwt_util.py:23` 的 `decode_token(token, config)`（HS256、复用 `auth.jwt_secret`） |
| 成功 | 解析 `payload["sub"]` → `request["user_id"] = int(sub)` → 继续调用 handler；**不改写响应** |
| 失败 | 直接返回统一响应体 `{ok:false, code:"UNAUTHORIZED", message:"未登录或登录已过期"}` + HTTP **401** + CORS 头；不进入 handler |
| 禁止 | 不在中间件内查库、不签发 token、不读设备侧 `AuthManager`、不吞异常、不改写既有 handler 的返回结构 |

#### 2.3.2 白名单（CHK-5 定稿，全部按「放行」处理）

| 类别 | 路径 / 条件 | 理由 |
|---|---|---|
| 登录与注册 | `POST /xiaozhi/user/login`、`POST /xiaozhi/user/register` | 未登录时本来就无 token |
| CORS 预检 | 所有 `OPTIONS` 请求 | 预检不带凭据，拦截会破坏跨域 |
| 设备侧端点 | `/xiaozhi/ota/`、`/xiaozhi/ota/download/*`、`/mcp/vision/explain` | 用 `AuthManager` 的 HMAC 设备凭据，两套凭据体系并存 |
| 设备 WS 通道 | 独立端口 `/xiaozhi/v1/` | 不经 HTTP app，天然不受影响 |
| 其余 | 所有 `/xiaozhi/*` 业务端点 | 统一要求 `Authorization: Bearer <JWT>` |

- 白名单以**前缀元组**在中间件单点定义，新增受保护端点默认受保护（fail-closed）。
- 既有 6 个 handler 的 `_current_user_id` **保留兼容**：中间件成功后它们仍各自解析也能通过；统一收敛为读 `request["user_id"]` 属跨组件改动，另立需求（CHK-5 推荐）。

#### 2.3.3 完整鉴权流程

```
移动端冷启动（无 token）
  → POST /xiaozhi/user/login {phone, code}   ← 白名单放行
  → 服务端登录即注册 + UserLogin._issue_token 签发 JWT
  → {ok:true, data:{token, user, registered}}
  → 移动端按 moecat-app 定义的写入口写 session.token 一次（AC-6）
  → 此后每个 request 由 moecat-app 统一封装注入 Authorization: Bearer <token>（AC-7）
  → auth_middleware：非白名单 → decode_token → request["user_id"] → handler（AC-7 服务端侧）
  → token 缺失/过期/篡改 → 401 {ok:false, code:"UNAUTHORIZED"}（AC-7 / AC-11）
  → signOut 清 token → 其后请求不带凭据 → 401 → 守卫拦截回登录界面
```

- 设备 WS 首帧认证 `t:'auth'` 复用同一 `auth.jwt_secret`（`moecat-app` server 份 §3.1 已冻结），本条不改端口、不改握手、不新增密钥。

#### 2.3.4 设备 token 校验分支（20261109_device-http-auth 增量 · 方案 A · **已冻结 2026-11-09**）

- **触发**：Bearer 凭证存在但 `decode_token` 解析失败（非用户 JWT）时，**回落**尝试设备 token 校验——复用既有 `core/auth.py` `AuthManager.verify_token`（HMAC-SHA256，与 OTA 签发/WS 校验同源），一致性条件：请求头 `Device-Id` 非空且与凭证三元组中的设备标识一致（client_id 取值与 WS 握手同源，实现期对齐 `verify_token` 签名核实）。
- **成功**：注入 `request["device_id"]` 后进 handler；**不**伪造 `request["user_id"]`（设备身份 ≠ 用户身份，归属解析归 handler）。
- **失败**：返回既有统一 401 体，不进 handler（fail-closed 不放松）。
- **零改判**：用户 JWT 优先顺序、白名单（§2.3.2）、`server.auth.allow_device_id_only` 既有语义（本期不动，收口另立需求）、既有 6 个 handler 的 `_current_user_id` 兼容路径全部保持。
- **背景**：设备端 HTTP 此前无统一授权口径（framework 20261109_device-http-auth 方案 A：设备端复用 OTA HMAC 设备 token）；分支使设备路由在中间件层可用设备身份通过，handler 层按设备绑定关系解析归属用户（首落地：`GET /xiaozhi/clock/today`）。



## 3. 与既有冻结契约的边界

- 本条**不改**：`moecat-app` server 份已冻结的统一响应体形状、错误码表、JWT 体系、设备通道握手、CORS。
- 本条**只实现**：登录端点入参/出参切换、登录即注册、验证码本地校验、`_json()` 收口到 `BaseHandler`、统一鉴权中间件与白名单。
- **已知破坏面（如实登记）**：旧 App 登录/注册接口依赖 `{success, message, token, user}`，按 CHK-19① 定稿「直切不留 `success` 兼容字段」直切；旧登录页自根路由摘除后不可达（AC-25），本条不保留兼容分支。
- 零表结构变更（DEC-4）：不写迁移脚本；若后续改判新增 `phone` 列，须按 `xiaozhi-esp32-server/AGENTS.md` 写 `sql/migrations/V<时间戳>__add_phone.sql` 并同步 `sql/schema.sql`，禁止代码内 `ALTER TABLE`。

## 4. AC 覆盖

| AC | 服务端承接 |
|---|---|
| AC-4 | 登录请求成功/失败/超时三类响应、token 只由服务端签发 |
| AC-5 | 登录即注册、注册事实计数、前端零注册请求 |
| AC-6 | `data.token` 与 `data.registered` 为会话写入的唯一来源 |
| AC-7 | 统一鉴权中间件：每个受保护请求经同一点校验、成功注入 `user_id`、失败统一 401；白名单可枚举 |
| AC-11 | 退出登录后凭据缺失/失效由中间件统一返回 401 |

## 变更记录

- `20261103_moecat-auth` **第 5 轮定稿冻结（2026-11-05，用户拍板「`<待答>` 都按推荐做」）**：§1 取证纠错（`AuthManager` → `decode_token` + `middlewares=[]` 事实）、§2.3 重写为**统一鉴权拦截器契约**（挂载点/白名单/完整流程/失败 401）、CHK-1~5 与 DEC-1~5 结论回写、契约状态改已冻结。零新增 AC（AC-7 验证手段补服务端侧判据见 `spec.md`）。（受影响 AC-4, AC-5, AC-6, AC-7, AC-11）
- `20261103_moecat-auth` 组件新建：§1 as-built 取证、§2 登录端点契约、§3 与冻结契约边界、§4 AC 覆盖。（受影响 AC-4, AC-5, AC-6, AC-7, AC-11）
- 20261109_device-http-auth（跨组件增量，需求主档在 framework）`API-CHA` · 新增 §2.3.4 设备 token 校验分支：Bearer 非用户 JWT 时回落 `AuthManager.verify_token`（HMAC）+ `Device-Id` 一致性，成功注入 `request["device_id"]`、失败维持 401；用户 JWT/白名单/`allow_device_id_only` 零改判。关联 AC：framework AC-95；batchId：`20261109_device-http-auth-B1`。契约已冻结（用户授权直进实现）。
