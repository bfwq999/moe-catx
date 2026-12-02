# 确认区（CHK 澄清 + DEC 决策）：moecat-auth

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均须人工答复、结论回写对应清单与设计、并逐条删除，分节删空后移除。
> 状态：`20261103_moecat-auth` 分节**已闭环删除**（2026-11-05 用户拍板「`checklists.md` 中 `<待答>` 都按推荐做，然后直接进入实现阶段」）；契约已冻结，进 ③ IMPLEMENT。2026-11-06 ③ IMPLEMENT 阶段 B/C 完成、已交付归档（下一节点 ④ 代码审核）；闭环结论不变，本节为历史留痕。

## 闭环留痕索引

| 条目 | 结论（按 AI 推荐采纳） | 回写落点 |
|---|---|---|
| CHK-1 验证码通道 | 本期不接短信通道，服务端本地校验任意 6 位数字；真实短信另立需求 | `spec.md` AC-3 部分不做标注、`server-api.md` §2.2、`design.md` 结论 4 |
| CHK-2 会话持久化 | 沿用 `moecat-app` 协议 `persist:'none'`，冷启动恒回登录；本组件不自定义、不复用旧 `authStorage` 两键 | `spec.md` F-1 状态机/生命周期、`data-model.md` §1、`design.md` §2 |
| CHK-3 登录端点 | 复用并改造 `POST /xiaozhi/user/login`（手机号+验证码、统一响应体、登录即注册），不新增端点；`/register` 保留但前端不调用 | `server-api.md` §2.1/§2.2、`design.md` §3 |
| CHK-4 前置依赖 | `moecat-app` 登录后凭据协议定义已随第 13 轮补齐（§9.1 `token` / §9.5 / API-13）；两组件同批评审后冻结 | `moecat-app/data-model.md` §9.5、`moecat-app/xiaozhi-esp32-mobile-api.md` API-13 |
| DEC-1 登录即注册 | 候选 A：服务端登录端点内聚，一次请求完成查/建用户 + 签发 JWT；前端零注册请求 | `server-api.md` §2.2、`design.md` 结论 2 |
| DEC-2 token 注入落点 | 候选 A：`moecat-app` 统一请求封装按协议注入 `Authorization: Bearer`；本组件只写会话、不碰通信层 | `moecat-app/xiaozhi-esp32-mobile-api.md` API-13、`design.md` 结论 1 |
| DEC-3 响应体与 JWT | 候选 A：复用 `moecat-app` server 份已冻结 `{ok,code?,message?,data?}` 与 `UserLogin._issue_token` 的 HS256 JWT | `server-api.md` §2.1、`design.md` 结论 3 |
| DEC-4 手机号字段 | 候选 A：复用 `t_users.username` 承载手机号，零表结构变更、零迁移 | `data-model.md` §4、`server-api.md` §3 |
| DEC-5 统一鉴权拦截器（第 4 轮追加） | 候选 A：aiohttp `@web.middleware` + 白名单，成功注入 `request["user_id"]`，失败统一 401 `{ok:false,code:UNAUTHORIZED}`；设备侧端点豁免 | `server-api.md` §2.3、`spec.md` AC-7、`integration-test.md` IP-4/IT-4、`design.md` §3 |
| CHK-5 豁免端点范围（第 4 轮追加） | 放行 login/register、设备侧 `/xiaozhi/ota/*` 与 `/mcp/*`、全部 `OPTIONS`；设备 WS 独立端口不受影响；既有 6 个 handler 的重复解析保留兼容、收敛另立需求 | `server-api.md` §2.3 白名单表 |

- 结论已逐条回写、**原分节 12 条 CHK/DEC 条目全部删除、分节删空移除**；无残留 `<待答>`。
