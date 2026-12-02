# 快速验证：moecat-auth（命令唯一落点）

> 子工程：`xiaozhi-esp32-mobile` + `xiaozhi-esp32-server`。本份是本组件**执行命令唯一落点**（spec 与 tasks 不双写命令）；机制层命令单点在 `specs/specs/moecat-app/specify/quickstart.md`，本份只列本组件增量，各子工程命令在各自工程根目录执行。
> 前置：移动端依赖已安装（`npm install`）、Node ≥ 22.11；服务端 Python 3.10 + `requirements.txt`。状态：**已冻结**（2026-11-05 SPEC 设计出口卡点通过，进 ③ IMPLEMENT）。

## 1. 命令总表

| 用途 | 命令 | 说明 |
|---|---|---|
| 登录模块单测 | `npm test -- src/moecat/auth` | AC 派生单测（测试名带 AC 号，`grep 'AC-6'` 可定位） |
| 登录界面单测 | `npm test -- src/moecat/LoginScreen` | AC-1/2/3/9/10 |
| 集成测试 | `npx jest --testPathPattern='MoeCatAuth' --runInBand` | IT-1~IT-3（§2、§5） |
| 类型检查 | `npx tsc --noEmit` | 三端同码契约 |
| Lint | `npm run lint` | 工程既有 ESLint 配置 |
| Web 预览 | `npm run web` | P-1 手验载体 |
| server 侧单测 | `python -m pytest tests/test_user_login_contract.py -q` | 在 `xiaozhi-esp32-server/` 执行；登录端点统一响应体与登录即注册 |
| server 侧集成测试 | `python -m pytest tests/test_auth_middleware_it.py -q` | 在 `xiaozhi-esp32-server/` 执行；IT-4 真实 aiohttp app + 中间件装配（`web.Application(middlewares=[...])`） |

## 2. 集成测试起手

- IT 文件：`__tests__/it/MoeCatAuthLoginIT.test.tsx`（IT-1）/ `MoeCatAuthSessionIT.test.tsx`（IT-2）/ `MoeCatAuthTokenIT.test.tsx`（IT-3）/ `xiaozhi-esp32-server/tests/test_auth_middleware_it.py`（IT-4 `MoeCatAuthMiddlewareIT`）；用例名带 `IP-n`，断言注明 AC 号（设计见 `integration-test.md`）。
- 装配纪律：真渲染机制层完整装配链（Store → Gate → Comm → 根组件）；会话分区与取 token / 注入点**不得 mock**；仅服务端 HTTP 与时钟可 stub，禁止直写会话分区喂值（违反者结论无效）。

## 3. 静态扫描（自动判据）

| # | 断言 | 命令要点 | 期望 | 豁免 | 回链 |
|---|---|---|---|---|---|
| S-1 | 本组件页面内用户可见文案字面量 0 | 扫 `src/moecat/auth/LoginScreen.tsx` 内中文字符 `[\u4e00-\u9fa5]` | 命中 0 | `i18n-entries.ts`（登记侧，归机制层扫描面） | AC-10 |
| S-2 | 本组件内色值字面量 0 | 扫 `src/moecat/auth/` 内 `#RRGGBB`/`rgba(` | 命中 0 | 无（取值表在机制层 `theme/values.ts`） | AC-10 |
| S-3 | 会话分区写入点唯一 | 扫 `src/moecat/auth/` 内写会话入口调用的**落点文件**（`store.write('session'`） | 命中 1 个文件（`src/moecat/auth/index.ts`）；登录态写入只 `signIn` 成功分支一处，`signOut` 为同模块的清除动作（AC-11 必需） | 无 | AC-6 / INV-1 |
| S-4 | 本地登录态键 0 | 扫 `src/moecat/auth/` 内 `AsyncStorage`、`localStorage`、`xiaozhi_token`、`xiaozhi_user` | 命中 0 | 无 | AC-6 / INV-1 |
| S-5 | token 生成逻辑 0 | 扫 `src/moecat/auth/` 内 `jwt`、`sign(`、`Bearer`、硬编码 token 字面量 | 命中 0（`Bearer` 注入属机制层协议） | 无 | AC-6 / AC-7 / INV-2 |
| S-6 | 注册请求 0 | 扫 `src/moecat/auth/` 内注册端点路径 `/xiaozhi/user/register`（按单词边界 `/register\b`，排除 `data.token/registered` 字段名） | 命中 0 | 无 | AC-5 |
| S-7 | 页面直连网络 0 | 扫 `src/moecat/auth/LoginScreen.tsx` 内 `fetch`、`WebSocket`、`request(` | 命中 0（经 `signIn`/统一请求封装） | `index.ts`（能力侧） | AC-4 / INV-3 |
| S-8 | 中间件唯一挂载 | 扫 `xiaozhi-esp32-server/core/` 内 `web.Application(` 与 `middlewares=` | 挂载点唯一且 `middlewares` 含鉴权中间件 | 无 | AC-7 / DEC-5 |
| S-9 | 白名单单点 | 扫 `core/api/` 内 `Authorization` 解析与白名单前缀字面量 | 白名单常量只在 `auth_middleware.py` 一处 | 既有 6 个 handler 的 `_current_user_id`（保留兼容，收敛另立需求） | AC-7 / CHK-5 |

## 4. 手验（⑥ UAT 前冒烟，`npm run web`）

- **P-1 登录链路冒烟**：冷启动 → 只见登录界面（四入口/导航容器 0）→ 输手机号点发送，倒计时 60→0 且重复点不重置 → 四类非法输入各给一条就地提示且无请求 → 合法输入提交 → 服务端返回 token → 主界面挂载、首页选中 → 触发任意两个业务请求，devtools 中均见 `Authorization: Bearer` 且与会话 token 一致 → 退出登录 → 回登录界面、后续请求无凭据头。
- **P-2 失败与占位冒烟**：让服务端返回 `ok=false` / 断网超时 → 就地提示、会话不变、可重试；点微信 / 本机号码 / Apple（iOS 取值）→ 只提示「暂未开放」、零请求；非 iOS 取值下 Apple 入口不可见。
- 真实服务端联调（契约冻结后、人工执行）：启动 `xiaozhi-esp32-server` 8003 + 测试手机号，按 P-1 走全链路；AI 不判定 Pass/Fail。

## 5. IT 类名与落点清单

| IT | 文件 | IP | 覆盖 AC |
|---|---|---|---|
| `MoeCatAuthLoginIT` | `__tests__/it/MoeCatAuthLoginIT.test.tsx` | IP-1 | AC-2, AC-4, AC-5 |
| `MoeCatAuthSessionIT` | `__tests__/it/MoeCatAuthSessionIT.test.tsx` | IP-2 | AC-6, AC-8 |
| `MoeCatAuthTokenIT` | `__tests__/it/MoeCatAuthTokenIT.test.tsx` | IP-3 | AC-7, AC-11 |
| `MoeCatAuthMiddlewareIT` | `xiaozhi-esp32-server/tests/test_auth_middleware_it.py` | IP-4 | AC-4, AC-7, AC-11 |

## 6. 变更记录

- `20261103_moecat-auth` **第 6 轮扫描判据精度回补**（2026-11-06，③ IMPLEMENT 阶段 B 静态扫描暴露）：S-3 判据从「命中 1 处调用」改为「命中 1 个落点文件 + 登录态写入仅 `signIn` 成功分支、`signOut` 为同模块清除动作」；S-6 判据从裸 `/register` 改为按单词边界的注册端点路径，排除 `data.token/registered` 字段名误命中。归因：判据措辞精度不足（SPEC 文本问题），非需求变化、非 skill/总纲规范漏洞，故不登记 feedback；AC / 冻结契约 / 实现行为均零变更。（受影响 AC-5, AC-6）
- `20261103_moecat-auth` **第 5 轮定稿冻结**（2026-11-05）：§1 增 server IT-4 命令、§2 IT 起手补 IT-4 路径、§3 增 S-8/S-9 中间件扫描、§5 增 IT-4 清单行、头部状态改已冻结。（受影响 AC-4, AC-7, AC-11）
- `20261103_moecat-auth` 组件新建（2026-11-05）：§1 命令总表 / §2 IT 起手 / §3 S-1~S-7 / §4 P-1~P-2 / §5 IT 清单（受影响 AC-2, AC-4, AC-5, AC-6, AC-7, AC-8, AC-10, AC-11）。
