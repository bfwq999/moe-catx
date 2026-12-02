# 快速上手：moecat-remind

> 组件：`moecat-remind`（提醒设置：闹钟定时 / 番茄钟 / 自定义提醒）。消费 `moecat-app` 机制层，不新增机制；提醒配置「服务端数据库 + 设备端本地存储」双写，服务端为准、设备端为离线可执行副本。
> 状态：设计冻结（2026-11-11；单表 / 双写 / 语音 MCP）。本份为 ③ IMPLEMENT 落地指引；按用户要求，本轮**不进入实现阶段**，仅完成 SPEC 冻结。

## 1. 范围

- 移动端：`Remind` 占位屏换真实屏，三 Tab 按 `Remind.dc.html` 1:1 还原；三类提醒增删改启停；番茄钟本地秒级计时；进页拉取 + 失败回滚。
- 服务端：6 个 `/xiaozhi/app/remind/*` 统一响应体端点；**单表 `t_reminders`**（`kind` 区分 alarm/custom/pomodoro，合并原 `t_alarms` + `t_reminders` + `t_pomodoro_configs`，既有 `t_alarms` 经迁移并入并标记废弃）；新增 **MCP 工具 `self.reminder.add`**（小智语音添加提醒，与 HTTP 端点同源落库）；1 个迁移 + `schema.sql` 快照 + ORM 三处同步。
- 固件：零改动；响铃 / 贪睡 / TTS / 设备屏显 / 多端推送本期不做（升级条件见 `spec.md` AC-14/21/27/31 与 `integration-test.md` 本期不做表）。

## 2. 前置依赖（机制层需就绪）

| 依赖 | 登记处 | 用途 |
| --- | --- | --- |
| 屏注册表 | `src/moecat/nav/registry.ts` | `Remind` 行 `component: null` → 真实屏；`Me` 入口行已存在、零改动 |
| 统一请求封装 | `src/moecat/comm/comm.ts` | 六个 HTTP 请求、`MoeCatResponse` 永不 reject |
| 状态中心 | `src/moecat/store/store.ts` | `registerSlice` 注册单一 `remind` 分区（`persist:'none'`） |
| 文案机制 | `i18n/schema.ts` + `locales/{zh,en}.ts` | `REMIND_TEXT_KEYS` 键集 + 两语种全量必填 |
| 主题令牌 | `theme/schema.ts` + `theme/values.ts` | `remind` 域组键集与唯一取值 |
| 鉴权中间件 | `core/api/auth_middleware.py` | 新增路径默认受保护、`request["user_id"]` |
| 既有闹钟能力迁移 | `core/user/models.py::Alarm`（标记废弃）+ `call_mcp_tool` | `alarm_handler` 改写走单表 `t_reminders` + 复用尝试下发链（CHK-17） |
| 数据库迁移 | `core/db_migrate.py` | 启动时自动应用新迁移（含并入 `t_alarms`） |
| MCP 工具注册出口 | 既有 MCP 工具注册处（与 `self.alarm.*` 同族） | 注册 `self.reminder.add`（CHK/DEC 确认后落地） |

## 3. 落地清单（③ IMPLEMENT，卡点通过后执行）

1. 服务端先落 DDL：`V20261110220000__add_remind.sql`（CREATE `t_reminders` + 索引 + 并入 `t_alarms` 数据）→ `sql/schema.sql` → `core/user/models.py` 三处同步（单表 ORM，取代 `Alarm`/`Reminder`/`PomodoroConfig`）。
2. `core/api/remind_handler.py` 六端点（按 `kind` 路由）+ MCP 工具 `self.reminder.add`（复用同一落库编排）+ `core/http_server.py` 路由与 OPTIONS；定向 pytest 先红后绿。
3. `alarm_handler.py` 改写走单表 `t_reminders`（`kind='alarm'`），既有 `/xiaozhi/alarm/*` 四端点对外行为零回归（CHK-17）。
4. 移动端 `remind/` 域：`types.ts` → `state.ts`（纯函数状态机与映射）→ `api.ts` → `i18n-entries.ts` → 四个 Tab 组件 + 编辑子屏 `EditorScreen.tsx` → `icons.tsx` → `RemindScreen.tsx` → `index.ts` 幂等装配。
5. 登记处增量：`nav/registry.ts` 一行、`i18n/schema.ts` 一 import 一联合、`locales/{zh,en}.ts` 全量译文、`theme/{schema,values}.ts` 域组；`moecat/index.ts` 与 `assets/registry.entries.ts` 零改动。
6. 单测按 AC 派生（测试名带 AC 号）+ IT-1~IT-9 落地回填；真实链路档 IT-7 起独立临时库与动态端口服务；MCP 语音入口由 IT-8 覆盖。
7. 固件 F-7（CHK-18~24）：`main/alarm/` 四域文件（alarm_app 工具注册 + local_store littlefs/NVS + ring_controller 状态机）→ 墙钟校正与 repeat 本地推算 → `kAlarmRinging` 接线（亮灯/本地铃声/表情/触摸关闭/贪睡一次）→ QEMU 档 IT-9（`test/alarm/`，`gen_qemu_flash.sh` 复用镜像）。
8. 回归：既有 `/xiaozhi/alarm/*` 14 条用例、机制层与已交付屏全量套件、tsc / lint / Web 构建。

## 4. 静态扫描（机判手段，命中数必须为 0）

| # | 断言 | 命令要点 | 期望 | 豁免 | 回链 |
| --- | --- | --- | --- | --- | --- |
| S-1 | 本组件页面内用户可见文案字面量 0 | 扫 `src/moecat/remind/` 内中文字符 `[\u4e00-\u9fa5]`（`.ts/.tsx`） | 命中 0 | 无（本组件不含取值表文件） | AC-4 |
| S-2 | 本组件页面内色值字面量 0 | `grep -rnE "#[0-9A-Fa-f]{3,8}|rgba?\(" src/moecat/remind --include='*.ts' --include='*.tsx'` | 命中 0 | 无（唯一取值表在 `theme/values.ts`） | AC-4 |
| S-3 | 零设备直连 / 零原型 `cmd` 帧 | 扫 `src/moecat/remind/` 内 `set_alarm\|pomodoro\|set_reminder\|transport\|WebSocket` 字面量 | 命中 0 | 无 | INV-2、AC-20 |
| S-4 | 页面零请求路径字面量 | 扫 `*.tsx` 内 `'/xiaozhi/`；路径常量只允许出现在 `remind/api.ts` | 命中 0 | `remind/api.ts` | INV-5、AC-20 |
| S-5 | 零平台配置调用 | 扫本组件全部新增文件内 `vp-config` / VP REST 配置端点 | 命中 0 | 无 | workspace 规则 |
| S-6 | 服务端零代码内 DDL | 扫 `core/api/remind_handler.py` 内 `CREATE TABLE\|ALTER TABLE\|create_all` | 命中 0 | 无 | `AGENTS.md` 迁移纪律 |

## 5. 验收入口

- 单测：`__tests__/remind/*.test.ts(x)`（AC 号可 `grep`）、`tests/test_remind.py`。
- 集成测试：`integration-test.md` IT-1~IT-8（含真实链路档 IT-7、语音 MCP 档 IT-8）；`integration-test.md` 矩阵缺口为 0。
- 工程门禁：mobile `pnpm test` / `npx tsc --noEmit` / `pnpm lint` / `pnpm web:build`；server `pytest tests/test_remind.py` + `python -m core.db_migrate` 迁移实跑 + 全量回归零新增失败。
- ⑤ 用户验收：按 `spec.md` AC 生成用例（`changes/20261102_moecat-remind/testcases.xlsx`），人工执行，不引入 AI 判定 Pass/Fail。

## 变更记录

- `20261102_moecat-remind` 快速上手建立（2026-11-10，第 1 轮）：范围 / 前置依赖 / 落地顺序 / S-1~S-6 机判 / 验收入口。
- `20261102_moecat-remind` [第 1 轮修订 · 用户纠偏] 单表 + 语音 MCP（2026-11-10）：服务端由「`t_alarms` 扩列 + 新建两表」改为**单表 `t_reminders`（kind 区分，并入 `t_alarms`）**；新增 MCP 工具 `self.reminder.add` 注册入口；IT 计数 7→8；落地清单补 `alarm_handler` 改写（CHK-17）与 MCP 工具落地。
