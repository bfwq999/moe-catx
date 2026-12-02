# 设计主纲：moecat-auth（登录、注册与鉴权实现）

> 组件：`moecat-auth`（独立聚合根）。需求 ID：`20261103_moecat-auth`。子工程：`xiaozhi-esp32-mobile`、`xiaozhi-esp32-server`。
> 契约状态：**已冻结**（2026-11-05 用户拍板「`<待答>` 都按推荐做」；CHK-1~5 / DEC-1~5 全部按推荐闭环回写、`checklists.md` 分节删空，SPEC 设计出口卡点通过，进 ③ IMPLEMENT）。
> 配套设计份：`data-model.md`（运行期结构）、`xiaozhi-esp32-server-api.md`（**服务端接口契约**：登录端点与鉴权）、`xiaozhi-esp32-mobile-ui.md`（**移动端界面设计**）、`integration-test.md`（集成点）、`quickstart.md`（验证命令）。**移动端不设 `-api.md`**：`xiaozhi-esp32-mobile` 是前端子工程，`-api.md` 按 `specify/SKILL.md` 步骤 5 属后端接口契约；移动端登录会话模块的函数签名是 IMPLEMENT 实现细节、由 AC 派生，协议全部引用 `moecat-app`（只引用不复制）。
> **归属边界（用户 2026-11-05 拍板）**：`moecat-app` 只定义、不实现——登录状态存放位置、取 token 入口、每个 request 带 token 的协议；本组件实现登录、注册与服务端鉴权，登录成功后按 `moecat-app` 定义的位置写状态。本组件**不定义状态存放位置、不定义请求封装协议、不定义守卫机制**。

## SPEC 增量日志

- 2026-11-05 [需求→设计] `D-CHA-01`（`pending-impl-sync`，`batchId=20261105-spec-01`）：组件新建，落结论 1~4、技术上下文、目录树、基线门禁、复杂度表。原因：`20261103_moecat-auth` 独立成 spec。对端同步：`spec.md` F-1/AC-1~11、其余七份设计份、台账三处。
- 2026-11-05 [设计→需求] `D-CHA-02`（`pending-impl-sync`，`batchId=20261105-spec-01`）：取证服务端现状为「账号+密码登录 + 独立注册 + `{success,message}` 响应」，且 `moecat-app` server 份已冻结统一响应体与 JWT 口径；据此把 AC-4/AC-5 定为「服务端鉴权 + 登录即注册」，验证码真实通道列为 CHK-1。对端同步：`spec.md` AC-3/4/5、`xiaozhi-esp32-server-api.md` §2、`checklists.md` CHK-1/DEC-1/DEC-3。
- 2026-11-05 [用户纠偏→设计] `D-CHA-03`（`pending-impl-sync`，`batchId=20261105-spec-02`）：用户指出「移动端应该只有 ui 设计，不需要 api 设计」。取证 `specify/SKILL.md` 步骤 5：`-api.md` 定义后端接口契约、`-ui.md` 定义前端界面；`xiaozhi-esp32-mobile` 为前端子工程，其登录会话 `registerAuth/signIn/...` 是实现侧函数签名而非接口契约，且与 `moecat-app` API-12 重复定义。处置：**删除 `xiaozhi-esp32-mobile-api.md` 整份、内容不迁移**——编排/边界在 `design.md` §1.1~1.4、判据在 `spec.md` AC、逐跳四态在 `xiaozhi-esp32-mobile-ui.md` §3、静态扫描在 `quickstart.md` S-3~S-7 各有单点真源，函数签名属 IMPLEMENT 按 AC 派生的细节。对端同步：本份 header/§3/增量日志/变更记录、`data-model.md` §2、`xiaozhi-esp32-mobile-ui.md` §2、`integration-test.md` §1、`.loop-state.json`、报告第 3 轮、`changes.md`、`moecat-app/spec.md`+`design.md` 份数表述。**AC 零变更、CHK/DEC 零变更、仍停在 SPEC 设计出口卡点**。

## 1. 技术方案总览与设计思想

### 1.1 一句话方案

移动端登录界面收集手机号 + 验证码 → 向服务端登录端点发起一次鉴权请求 → 服务端登录即注册并签发 JWT → 移动端按 `moecat-app` 定义的写入口写会话一次 → 守卫重求值挂主界面 → 此后每个 request 由 `moecat-app` 的统一请求封装自动带 token。

### 1.2 设计结论

| # | 结论 | 理由 | 被否方案 | 待定/定稿 |
|---|---|---|---|---|
| 1 | **协议与实现分层**：本组件只实现登录/注册/鉴权，不定义状态存放位置与请求注入协议 | 用户裁定 `moecat-app` 是协议定义方；实现方自定义协议会形成第二套真源 | ① 本组件自建登录态分区：与 `moecat-app` 状态中心冲突；② 本组件包装请求自行注入 token：形成第二套请求出口 | 已定（用户拍板） |
| 2 | **服务端登录即注册**：一次请求完成「查/建用户 + 签发 JWT」 | AC-5 要求前端零注册请求、零注册页；注册事实由服务端持有更可靠 | 前端先探测再注册后登录：两次请求 + 竞态 | 待 DEC-1 |
| 3 | **复用既有服务端体系**：复用 `POST /xiaozhi/user/login` 路径、`UserLogin._issue_token` 的 JWT 与 `moecat-app` server 份已冻结的统一响应体 | 避免第二套凭据体系与响应体；服务端已有 JWT、CORS `authorization` 头、受保护端点校验 | 为移动端另立端点/JWT/响应体：双套凭据 | 待 DEC-3/CHK-3 |
| 4 | **验证码通道解耦**：界面倒计时与校验顺序在本组件，验证码真伪判定在服务端；真实短信通道本期不做 | 链路目标与短信服务商解耦，AC-3 可自动判定 | 本期接短信 SDK：引入外部依赖、无法自动判定 | 待 CHK-1 |

### 1.3 数据流

```
登录界面常规事件（点击/输入）
  → 本地按序校验 empty/agreed/phone/code
  → POST /xiaozhi/user/login { phone, code }（统一请求封装，登录前无 token）
  → 服务端登录即注册 → UserLogin._issue_token 签发 JWT
  → 统一响应体 { ok, code?, message?, data:{ token, user, registered } }
  → 按 moecat-app 定义的写入口写 session 分区一次（含 token）
  → LaunchGate 订阅重求值 → 主界面挂载
  → 后续每个 request 由 moecat-app 统一封装取 token 注入 Authorization: Bearer
```

- 登录链路**不产生**注册请求、**不产生**任何设备端直连、**不读写**旧 `authStorage` 两键。
- 失败（校验失败 / 鉴权失败 / 超时）只就地提示，会话分区保持不变。

### 1.4 控制流与时序

- 冷启动 → 守卫链求值 → 登录守卫读会话分区为未登录 → 容器外渲染登录界面（四入口/导航容器渲染 0）。
- 登录成功必须**先**写会话分区（含服务端 token），**后**由守卫重求值挂主界面；不允许绕过写入直接切屏。
- 后续 request 的 token 取值来自会话分区，不由页面透传、不由测试注入。
- 退出登录 → 清 token 与登录态 → 守卫再次拦截 → 其后 request 不带凭据。

### 1.5 依赖与不变量

- 前置依赖：`moecat-app` 的会话分区形状（含 token 字段）、取 token 入口、request 注入协议（本轮在 `moecat-app` 补协议定义，见其 `design.md` 结论 14）；协议未就绪时 AC-6/AC-7 不可独立验收（CHK-4）。
- 不变量：INV-1 登录态唯一真源、INV-2 token 唯一来源、INV-3 协议归属不变（`spec.md`）。
- 本期不做：真实短信通道（升级条件：短信服务商接入需求立项并定稿）；第三方登录真实 SDK（升级条件：各渠道接入需求立项）。

## 2. 技术上下文

| 项 | 取值 |
|---|---|
| 目标子工程 | `xiaozhi-esp32-mobile`（RN 0.86 / React 19 / TS，三端同码）、`xiaozhi-esp32-server`（Python 3.10 / aiohttp） |
| 新增依赖 | **零**：移动端复用 `moecat-app` 的状态中心/守卫/统一请求封装/文案与资源登记；服务端复用 `PyJWT`、`core/user/*` |
| 存储 | 会话分区运行期内存态，持久化策略由 `moecat-app` 协议定（本组件不自定义、不新增本地键） |
| 网络 | 仅一次上行登录请求；统一响应体；无 WebSocket、无设备直连 |
| 性能 | 登录请求并发上限 = 1（表单成功即失活）；倒计时 60s 由可注入时钟驱动，便于自动判定 |
| 约束 | 三端同一份界面代码；界面零文案字面量、零色值字面量；服务端不改设备通道端口与握手 |

## 3. Project Structure（源码目录树）

```
xiaozhi-esp32-mobile/
├── src/moecat/auth/                 + 本组件实现目录
│   ├── types.ts                     + 登录输入 / AuthResult / 服务端 data 形状（本组件定义）
│   ├── index.ts                     + 登录会话实现（函数签名属 IMPLEMENT 细节，按 AC 派生，不设接口契约份）
│   ├── LoginScreen.tsx              + 登录界面（表单与四态）
│   └── i18n-entries.ts              + 登录屏文案键登记（写入 moecat-app 的登记处）
├── src/moecat/assets/registry.entries.ts  （追加 3 个第三方入口图标登记，归 moecat-app 登记表）
├── __tests__/moecat/auth.test.ts          + AC 派生单测
├── __tests__/moecat/LoginScreen.test.tsx  + AC 派生单测
└── __tests__/it/MoeCatAuthChainIT.test.tsx + IP-1~IP-3 集成测试

xiaozhi-esp32-server/
├── core/user/user_handler.py        （改：登录入参与统一响应体，注册并入登录）
├── core/user/login.py               （改：按手机号登录即注册，复用 _issue_token）
├── core/api/base_handler.py         （改：统一响应体单点收口）
└── core/http_server.py              （路由复用，不改路径）
```

- 目录规范遵循 `xiaozhi-esp32-mobile/AGENTS.md`（`src/` 分层、用例在 `__tests__/`）与 `xiaozhi-esp32-server/AGENTS.md`（`core/api/` 处理器、Flyway 风格迁移）。本条按 DEC-4 推荐**零表结构变更**，故不新增迁移文件；若 DEC-4 改判新增列，则须按 server `AGENTS.md` 写新迁移并同步 `sql/schema.sql`。

## 4. 基线符合性门禁

- 已读 `xiaozhi-esp32-mobile/AGENTS.md` 全文与 `xiaozhi-esp32-server/AGENTS.md` 工程约束；两工程均无「跨工程基线」小节，按 constitution I-5 只核对工程特有条款，不阻塞。
- 移动端逐条：① 三端同码、平台差异用取值注入（Apple 入口仅 iOS）；② 所有网络请求经 `src/services/` 之统一请求封装的等价机制层出口（本条为 `moecat-app` 的封装，不在页面直用 `fetch`）；③ 用例落 `__tests__/`、复用 `test-utils.ts`；④ 颜色取主题令牌、文案取统一取用入口；⑤ 不新增依赖、不动原生工程生成文件。
- 服务端逐条：① aiohttp 处理器放 `core/user/`、不改设备通道；② 统一响应体收口到 `_json()` 单点；③ 日志用 loguru `logger.bind(tag=TAG)`；④ 表结构若变更走 `sql/migrations/` 纯 SQL 前向迁移并同步快照，**禁止代码内 `CREATE TABLE`/`ALTER TABLE`**；⑤ 表名 `t_` 前缀、字段避 MySQL 保留字；⑥ JWT 复用 `auth.jwt_secret` 不新增密钥配置。
- **设计前置护栏**：本条不涉及低代码平台实体/字段/视图/字典/菜单（RN 手写页面 + Python aiohttp 端点），vp-config 查询不触发；会话分区为 `moecat-app` 已定义的运行期结构，非平台数据字典。

## 5. 复杂度与自研举证

| 复杂度点 | 是否超出简洁基线 | 举证 |
|---|---|---|
| 登录会话与守卫消费 | 否 | 复用 `moecat-app` 的 `registerSlice` / `registerLaunchGuard` / 统一请求封装，本组件只写一次会话、注册一条守卫 |
| 本地按序校验 + 60s 倒计时 | 否 | 纯函数 + 可注入时钟，约 60 行，无第三方等价物必要 |
| 服务端登录即注册 | 是（有并发/唯一约束风险） | 自研范围限于「按手机号查/建用户 + 复用既有 `_issue_token`」；被否：引入完整账号中台（超出本需求、已有 `UserRegister`/`UserLogin` 可复用） |
| token 注入每个 request | 否 | 由 `moecat-app` 统一请求封装按协议完成，本组件不重复实现 |

## 变更记录

- `20261103_moecat-auth` **第 4 轮用户纠偏：删除移动端 api 设计份**（2026-11-05）：删除 `xiaozhi-esp32-mobile-api.md` 整份（移动端为前端子工程，只需 `xiaozhi-esp32-mobile-ui.md`；后端接口契约在 `xiaozhi-esp32-server-api.md`）；header 配套设计份清单改为八份、§3 目录树把会话函数签名降级为 IMPLEMENT 细节、增量日志新增 `D-CHA-03`。内容不迁移、AC/CHK/DEC 零变更。（受影响 AC：无）
- `20261103_moecat-auth` 组件新建：结论 1~4 / 技术上下文 / 目录树 / 基线门禁 / 复杂度表；契约状态未冻结（停在 SPEC 设计出口卡点）。（受影响 AC-1~AC-11）
