# 评审与完工留档：moecat-auth

> 过程审计留档（非现状五件套）。按需求 ID 分节，交付不清除。本节为 ③ IMPLEMENT 阶段 C 的**证据快照**，在清除 `tasks/tasks.md` 本需求分节前落盘；④ 代码审核的 AI 初审问题清单与人工终审结论在同一文件后续分节追加。

## 20261103_moecat-auth 登录、注册、统一鉴权

### C-1 任务 → AC → 证据快照（2026-11-06 阶段 C）

| 任务 | 验收点 | 交付物 | 验证证据 |
|---|---|---|---|
| T-1 | IP-4 / IT-4 / AC-4, AC-7, AC-11 | `xiaozhi-esp32-server/tests/test_auth_middleware_it.py` | 先红 21 failed（实现缺失）→ 12 例全绿 |
| T-2 | AC-4, AC-5, AC-6, AC-7, AC-11 | `xiaozhi-esp32-server/tests/test_user_login_contract.py` | 9 例全绿；断言到 `data.token` 类型 / 无 `success` 键 / JWT 载荷 |
| T-3 | AC-7, AC-11 / IT-4 | `core/api/auth_middleware.py`、`core/api/base_handler.py`（CORS 单点） | `pytest tests/test_auth_middleware_it.py -q` 全绿 |
| T-4 | AC-4, AC-5, AC-6 / IT-1 | `core/user/login.py::login_by_phone`、`core/user/user_handler.py` | `pytest tests/test_user_login_contract.py tests/test_alarm.py -q` 35 passed |
| T-5 | AC-7 / S-8 | `core/http_server.py:67` 挂载 `middlewares=[create_auth_middleware(self.config)]` | `imports OK` + S-8 唯一挂载点 |
| T-9 | AC-7, AC-11 / IP-3 / IT-3 / S-5 | `src/moecat/comm/authToken.ts`、`src/moecat/comm/channel/request.ts` | IT-3 3/3 全绿；注入点唯一、未登录不注入且不抛错 |
| T-6 | AC-1~AC-11 | `src/moecat/auth/**`、`i18n/{schema.ts,locales/zh.ts}`、`assets/registry.entries.ts`、`nav/registry.ts` 的 `Login` 行 | `npx tsc --noEmit` 0 error；`npm run web:build` PASS；S-1/S-2/S-4/S-5/S-6/S-7 命中 0 |
| T-7 | AC-1~AC-11 / IP-1~IP-3 / IT-1~IT-3 | `__tests__/moecat/{auth.test.ts,LoginScreen.test.tsx}`、`__tests__/it/MoeCatAuth{Login,Session,Token}IT.test.tsx` | 全量 Jest 最终 162 passed / 0 failed（批次内另一次 159 passed，工作区并行新增用例致套件数浮动）；测试类名已回填 `integration-test.md` |
| T-10 | AC-7, AC-11 / IP-3 / IT-3 | `__tests__/it/MoeCatAuthTokenIT.test.tsx` 竞态稳定化 + 断言修正 | IT-3 单跑与全量连跑 2 轮均绿；`src/**` 零改动 |
| T-8 | AC-5, AC-6, AC-7, AC-10 | 本报告 + `quickstart.md` S-3/S-6 判据精度回补 | S-1~S-9 全部符合预期；两端全量回归通过数不降 |

### C-2 阶段 C 复核项

| 项 | 结论 | 依据 |
|---|---|---|
| C1 AC 全覆盖 | PASS：11 条 AC 逐条对账，`covered` 10 / `waived` 1（AC-3 真实短信通道，AC 行已标「部分不做 + 升级条件」） | `spec.md` 全量 AC 做差 + `grep -rEho 'AC-[0-9]+'` 对账，11 条均命中带 AC 号测试方法 |
| C2 集成点全覆盖 | PASS：IP-1~IP-4 矩阵缺口 0；IT-1(4) / IT-2(3) / IT-3(3) / IT-4(12) 测试类全部定位且实跑全绿，断言未弱化 | `specify/integration-test.md` §2/§3 回填的「测试类」 |
| C3 任务证据与一致性 | PASS：T-1~T-10 全部 `[x]` 且带证据；`specify/` 八份冻结契约与实现一致；`checklists.md` 本需求分节已删空 | `tasks/tasks.md` 第 1/2 批进度段 + 报告第 6/7 轮 |
| C4 装配同构 / 防假绿 | PASS：IT-1~IT-3 真渲染生产根组件链（Store → Gate → Comm → 导航容器），注入点不 mock；IT-4 用真实 `web.Application(middlewares=[...])`；IT-3 修正后须断言退出后**新发出**的请求无凭据头 | `it-utils.tsx` `mountApp()` + `integration-test.md` 反模式自检 |

### C-3 遗留风险与移交

- 服务端全量回归（`--ignore=tests/test_clock_package_import.py`）`271 passed / 3 failed`，三条均为本需求之前既有的失败，与本条 AC / 改动文件无交集；另 `tests/test_clock_package_import.py` 收集期即报同一缺失模块。根因明细（2026-11-06 定向复跑采集）：
  - `test_clock_package_resolve.py:215` → `ModuleNotFoundError: No module named 'build_clock_theme'`（仓内模块缺失 / 导入路径问题，归 clock-theme 相关需求）。
  - `test_db_migration.py:60` → `assert {r[0] for r in rows} == {"20260908200824"}` 失败，`schema_migrations` 实际含 `20261028143000`、`20261106003053` 等新增迁移版本，测试基线期望仅基线版。
  - `test_db_migration.py::test_existing_t_tables_without_records_gets_recorded` → `sqlite3.OperationalError: duplicate column name: current_clock_package_id`（迁移链与 `models.py` 建表重复加列）。
  - 三条均涉 `clock-theme` / 数据库迁移链（AGENTS.md 明确禁止改已应用迁移、关键路径须人签），修复需另立需求并按 I-4.3.1 先报用户确认，未擅自扩围。
- 全量 ESLint 仍 191 errors（均为既有旧屏/其它模块），本需求 10 个文件 0 error；较改动前减少 10 个。
- 真实短信通道（AC-3 部分不做）、真实服务端联调、三端真机/目视按 `quickstart.md` P-1/P-2 归 ⑤ 用户验收测试（人工执行，AI 不判定 Pass/Fail）。
- ④ 代码审核为下一节点（人主导终审）：本节点只做机器侧完工检查与归档，不给合入「通过」结论。
