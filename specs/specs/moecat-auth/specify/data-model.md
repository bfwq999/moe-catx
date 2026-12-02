# 数据模型：moecat-auth（运行期结构）

> 组件：`moecat-auth`。子工程：`xiaozhi-esp32-mobile` / `xiaozhi-esp32-server`。契约状态：**已冻结**（2026-11-05 SPEC 设计出口卡点通过，CHK-1~5 / DEC-1~5 按推荐闭环）。
> 本份只定义**本组件产生的运行期结构**；登录状态存放位置、会话分区形状的定义权归 `specs/specs/moecat-app/specify/data-model.md`（只引用不复制、对其零修改）。
> **本条不新增数据库表、不新增本地持久化键、不新增迁移**（DEC-4 推荐复用既有用户表字段；若 DEC-4 改判，须按 `xiaozhi-esp32-server/AGENTS.md` 写新迁移并同步 `sql/schema.sql`）。

## 1. 结构总览

| 结构 | 形态 | 存放 | 落点 | 是否持久化 |
|---|---|---|---|---|
| 登录表单草稿 | 运行期内存态 | 应用进程内 | `src/moecat/auth/LoginScreen.tsx` 局部态（§2） | 否 |
| `AuthResult` | 编译期类型 + 运行期值 | 应用进程内 | `src/moecat/auth/types.ts`（§2） | 否 |
| 登录请求 / 响应数据 | 网络报文 | 单次请求 | `xiaozhi-esp32-server-api.md` §2 定义；本份只引用 | 否 |
| 会话分区写入内容 | 运行期内存态 | `moecat-app` 定义的 `session` 分区 | `moecat-app/data-model.md` §9.1 定义形状，本份 §3 定义**字段来源** | 由 `moecat-app` 协议定 |

## 2. 表单草稿与校验结果（局部态，不进状态中心）

| 结构 / 字段 | 类型 | 含义·口径 | 必填 | 落点 |
|---|---|---|---|---|
| `phone` | `string` | 手机号原文（允许分隔符）；校验时去分隔符后按 11 位数字判定 | 是 | `LoginScreen` 局部态 |
| `code` | `string` | 6 位数字验证码（用户输入值，不由本地生成） | 是 | 同上 |
| `agreed` | `boolean` | 协议勾选；默认 `false` | 是 | 同上 |
| `countdown` | `number` | 发送后的剩余秒数（60→0）；归零后按钮恢复可点 | 是 | 同上 |
| `pending` | `boolean` | 鉴权请求进行中；为 `true` 时提交不再发起第二次请求 | 是 | 同上 |
| `AuthResult.ok` | `boolean` | 本地校验 / 鉴权是否通过 | 是 | `auth/index.ts` 返回给界面 |
| `AuthResult.reason` | `'empty' \| 'agreed' \| 'phone' \| 'code' \| 'server' \| 'network'` | 失败原因；前四类按固定顺序判定、首个命中即返回；后两类来自服务端失败分支 | 失败时必填 | 同上；界面据此取对应文案键就地提示 |

- 校验顺序 `empty → agreed → phone → code` 与 `spec.md` F-1 输入段**两处一致**（判据在需求份，结构在本份）；实现侧函数签名属 IMPLEMENT 细节、不在设计份定义。
- **验证码原文不落盘、不进会话分区**（INV-1 的「无第二份状态」禁令同样覆盖它）。

## 3. 会话分区写入内容（字段来源，形状归 moecat-app）

> 形状、注册项、写入口一律引用 `moecat-app/data-model.md` §9.1；本份只定义「值从哪来」，不重复定义分区。

| 写入键 | 值来源 | 口径 |
|---|---|---|
| `signedIn` | 服务端鉴权成功 | 成功写 `true`；`signOut` 写 `false` |
| `token` | 服务端统一响应体 `data.token`（JWT） | **唯一来源**（INV-2）；不自行生成、不从本地存储读取；`signOut` 清除 |
| `phoneMasked` | 输入手机号脱敏生成 | 仅用于展示，不存号码原文 |
| `signedInAt` | 登录成功时刻（进程内时间戳） | 仅用于展示 |
| `registered` | 服务端统一响应体 `data.registered` | 服务端登录即注册返回的注册事实 |

- 写入路径唯一：`signIn` 鉴权成功后经 `moecat-app` 定义的写入口写**恰好一次**；页面、守卫、第三方入口只读（AC-6）。
- 失败（校验不通过 / `ok=false` / 超时 / 网络失败）**不写**任何会话字段。
- token 的取用与 request 注入协议归 `moecat-app`（AC-7），本组件不定义取用入口。

## 4. 服务端账号数据（复用，零变更）

- 既有用户表 `t_users` 现状字段见 `xiaozhi-esp32-server/core/user/models.py`；本条按 DEC-4 推荐以 `username` 承载手机号，**不新增列、不写迁移**。
- 服务端登录即注册：按手机号查用户；不存在则按既有 `UserRegister` 口径建号后签发 JWT，一次请求完成（AC-5）。并发/唯一约束由服务端既有约束承接。
- 注册事实只由服务端返回，前端不持有、不推断。

## 5. 统一响应体与错误码（引用，不定义）

- 响应体 `{ok, code?, message?, data?}` 与错误码表单点定义在 `specs/specs/moecat-app/specify/xiaozhi-esp32-server-api.md` §4；本组件只消费。
- 本条新增的登录相关码（凭证非法 / 账号禁用 / 服务端异常）随 `xiaozhi-esp32-server-api.md` §2 登记，**不另建第二套码表**。

## 6. 字典与平台配置

- 结论：N/A（会话为运行期内存结构，不是持久化实体；无低代码平台字典/视图/菜单/实体新增）。vp-config 前置查询不触发，理由见 `design.md` §4。

## 变更记录

- `20261103_moecat-auth` 组件新建：§1 结构总览、§2 表单草稿与 `AuthResult`（含 `server`/`network` 两类失败）、§3 会话写入字段来源（含 `token`）、§4 服务端账号复用、§5 响应体引用、§6 N/A 结论。（受影响 AC-2, AC-4, AC-5, AC-6, AC-7, AC-11）
