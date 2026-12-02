# 服务端接口设计：moecat-remind（六语义端点 · 统一响应体 · 单表 · 语音 MCP 工具）

> 子工程：`xiaozhi-esp32-server`。本份是本特性新增 HTTP 端点、MCP 工具、请求/响应字段与错误码的**唯一定义处**；表与字段引 `data-model.md` DM-1、枚举引 DM-6；移动端只引用不复制（见 `xiaozhi-esp32-mobile-ui.md` 模块契约附录）。
> **状态**：设计冻结（2026-11-14 第 5 轮范围升级重冻结；单表 `t_reminders` / 双写 / 语音 MCP `self.reminder.add` / 设备端三种提醒执行 `self.alarm.*`+`self.reminder.*`+`self.pomodoro.*`）。CHK-1~17、DEC-1~11 裁定；第 5 轮 DEC-12 裁定；契约冻结。
> **基线符合性：通过**（草稿前核对 `xiaozhi-esp32-server/AGENTS.md`：异步优先、handler 落 `core/api/`、loguru 标签、DB 演进走纯 SQL 迁移且 `models.py`/迁移/`schema.sql` 三处同步、禁止代码里 `CREATE TABLE`、表名 `t_` 前缀且避保留字、测试用独立临时库与动态端口；冻结后复检）。三工程无「跨工程基线」小节，按 I-5 只核工程特有条款。
> **零回归边界**：既有 `/xiaozhi/alarm/{add,update,delete,list}` 四端点、其 `success` 平铺响应体与 `tests/test_alarm.py` 14 条既有断言**一律不动**；本份端点为新增路径，不复用其响应格式。既有 `t_alarms` 经迁移并入 `t_reminders` 后，`alarm_handler` 改写落点（CHK-17），但其对外行为须零回归。
> **数据边界**：全部 DDL 只落 `sql/`，不调 `vp-config`、不建任何平台配置对象（workspace 规则）。

## 0. 包级源码目录结构（先总）

```
xiaozhi-esp32-server/
├── core/
│   ├── http_server.py                  # 修改：start() 的 app.add_routes 追加 6 条 POST/GET + 6 条 OPTIONS
│   ├── api/
│   │   ├── remind_handler.py          # 新增：RemindHandler，6 端点 + 校验 + 统一响应体 + 单表落库编排（按 kind 路由）
│   │   ├── alarm_handler.py           # 修改（CHK-17）：改读写 t_reminders(kind='alarm')；既有四端点零回归
│   │   └── auth_middleware.py         # 不改：全局 JWT 中间件，新增路径默认受保护（fail-closed）
│   ├── user/models.py                 # 修改：新增 Reminder（单表，取代 Alarm/Reminder/PomodoroConfig 三 ORM）；Alarm 标记废弃
│   └── providers/tools/device_mcp/
│       ├── call_mcp_tool.py           # 不改：闹钟/提醒保存的尝试下发复用既有工具调用入口
│       └── <mcp 工具注册出口>         # 修改（CHK-17 同口径）：注册 self.reminder.add（与 self.alarm.* 同族）
├── sql/
│   ├── migrations/V20261110220000__add_remind.sql   # 新增：CREATE t_reminders + 索引 + 并入 t_alarms 数据
│   └── schema.sql                     # 修改：最终态快照同步（t_reminders 为唯一提醒表，t_alarms 废弃）
└── tests/test_remind.py               # 新增：端点单测 + IT-2/IT-3/IT-4/IT-7/IT-8 服务端段
```

## 1. API-0 契约边界

- **对外范围**：6 个 `/xiaozhi/app/remind/*` 端点，仅服务已登录移动端用户；路径不在 `AUTH_EXEMPT_PREFIXES` 白名单内，由全局 JWT 中间件注入 `request["user_id"]`。
- **统一响应体**（唯一判定源，形状引 `moecat-app` server 份 §2.1）：
  - 成功：`{"ok":true,"code":"OK","message":"...","data":{...}}`，HTTP 200。
  - 失败：`{"ok":false,"code":"<错误码>","message":"<人可读描述>"}`，**不含 `data`**；仅 `UNAUTHORIZED` 为 HTTP 401，其余 HTTP 200。
- **错误码（复用既有码表，零新增）**：`UNAUTHORIZED`（未登录/令牌失效）、`INVALID_PARAM`（缺参/类型非法/越界）、`NOT_FOUND`（目标 id 不存在或不属于本人）、`NO_DEVICE`（用户无绑定设备）、`NO_DEFAULT_DEVICE`（无默认设备）、`SERVER_ERROR`（数据库或其它内部异常）。
- **下发降级**：闹钟（kind=alarm）、自定义提醒（kind=custom）、番茄钟（kind=pomodoro）保存成功但设备离线/未注册对应 MCP 工具（`self.alarm.*` / `self.reminder.*` / `self.pomodoro.*`）时，仅记日志，不返错、不改成功响应（DEC-8 / AC-40）；三种均以 `skip_has_tool=True` 调用对应工具（固件已注册，AC-41~AC-46），不再维持「设备未注册即静默降级兜底」——设备须就绪，未就绪时仍仅记告警日志不阻断 REST 成功。
- **内部模块边界**：`RemindHandler` 只做校验 / 编排 / 响应；ORM 与会话在 `core/user/`；设备下发在 `core/providers/tools/device_mcp/`；CORS 与路由在 `core/http_server.py`。
- **appFuncCode / entityId / viewCode 绑定**：本工程非 VP 低代码平台，无此类平台寻址，本块不适用。

## 2. API-1 对外契约

### API-1 `GET /xiaozhi/app/remind/list`

- **用途**：进页一次拉取三类提醒数据与设备在线态，作为移动端 `remind` 分区的唯一回填来源（服务端为配置真相）。
- **入参**：无请求体；用户身份取 `request["user_id"]`（中间件注入）。
- **出参**：`data = {alarms: Alarm[], reminders: Reminder[], pomodoro: Pomodoro, deviceOnline: boolean}`；三组均从单表 `t_reminders` 按 `kind` 聚合——`alarm` 行映射为 `Alarm = {id,hour,minute,repeat,sound,label,enabled}`、`custom` 行映射为 `Reminder = {id,title,content,intervalMinutes,startTime,endTime,days,enabled}`、`pomodoro` 行映射为 `Pomodoro = {focusMinutes,restMinutes,rounds}`（DM-1）。`alarms` 按 `hour,minute` 升序；`reminders` 按 `id` 升序；无 `pomodoro` 行时返回默认值 `{25,5,4}` 且不落库。
- **错误·失败语义**：`UNAUTHORIZED`；`SERVER_ERROR`（查询异常）。无默认设备时仍返回成功、`deviceOnline=false`、空 `alarms`（与既有 `handle_list` 口径一致）。
- **兼容策略**：只读端点，不改任何既有端点；兼容既有闹钟数据（已并入 `t_reminders`）。
- **处理逻辑**：① 取用户 → ② 查 `t_reminders`（按 `user_id` 与 `kind` 过滤）与默认设备在线态 → ③ ORM 字段经统一映射转对外键 → ④ `_ok(data)`。
- **覆盖 AC**：AC-6、AC-7、AC-13、AC-22、AC-26、AC-28、AC-29、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-7, AC-13, AC-22, AC-26, AC-28, AC-29）；单表修订（API-CHA-02）。

### API-2 `POST /xiaozhi/app/remind/alarm/save`

- **用途**：新增或编辑（含启停）一条闹钟；`id` 缺省为新增，带 `id` 为更新。底层 `kind='alarm'`。
- **入参**：`{id?:int, hour:int, minute:int, repeat:int, sound:string, label?:string, enabled:boolean}`；校验 `0<=hour<=23`、`0<=minute<=59`、`0<=repeat<=127`、`sound∈{meow,bird}`、`label` 长度 ≤128；`enabled` 缺省 `true`。带 `id` 时该行必须属于当前用户。
- **出参**：`data = {alarm: Alarm}`（保存后的完整对象，含 `id`）。
- **错误·失败语义**：`INVALID_PARAM`（任一校验失败，不下发、不落库）、`NOT_FOUND`（`id` 不存在或不属本人）、`UNAUTHORIZED`、`NO_DEVICE` / `NO_DEFAULT_DEVICE`（新增时无默认设备）、`SERVER_ERROR`。
- **兼容策略**：读写单表 `t_reminders(kind='alarm')`；对外键 `repeat` / `label` / `sound` 与列名 `repeat_mask` / `remark` / `sound` 的映射单点在本端点。
- **处理逻辑**：① 取用户 → ② 解析与校验请求体 → ③ 解析默认设备（新增时）→ ④ 事务内 `INSERT` 或 `UPDATE`（仅本人行）→ ⑤ 尝试经既有 MCP 下发链同步（失败静默降级）→ ⑥ 返回映射后的 `alarm`。
- **覆盖 AC**：AC-8、AC-9、AC-10、AC-11、AC-12、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-8, AC-9, AC-10, AC-11, AC-12）；单表修订（API-CHA-02）。

### API-3 `POST /xiaozhi/app/remind/alarm/delete`

- **用途**：删除一条闹钟（底层 `kind='alarm'`）。
- **入参**：`{id:int}` 必填。
- **出参**：`data = {id:int}`。
- **错误·失败语义**：`INVALID_PARAM`（缺/非法 id）、`NOT_FOUND`（不存在或不属本人）、`UNAUTHORIZED`、`SERVER_ERROR`。
- **兼容策略**：硬删；删除后尝试设备下发，失败不阻断。
- **处理逻辑**：① 取用户 → ② 校验 id → ③ 按 `(id,user_id)` 查行 → ④ 删除 → ⑤ 尝试下发删除 → ⑥ `_ok({id})`。
- **覆盖 AC**：AC-11、AC-12、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-11, AC-12）；单表修订（API-CHA-02）。

### API-4 `POST /xiaozhi/app/remind/reminder/save`

- **用途**：新增或编辑（含启停）一条自定义提醒（底层 `kind='custom'`）。
- **入参**：`{id?:int, title:string, content:string, intervalMinutes:int, startTime:string, endTime:string, days:int, enabled:boolean}`；校验 `title` 1–64、`content` 1–256、`1<=intervalMinutes<=1440`、`startTime`/`endTime` 为 `HH:MM` 且 `startTime<endTime`、`0<=days<=127`、`enabled` 缺省 `true`；`days=0` 表示每天（DM-6，与闹钟 `repeat=0` 语义不同）。
- **出参**：`data = {reminder: Reminder}`。
- **错误·失败语义**：`INVALID_PARAM`、`NOT_FOUND`、`UNAUTHORIZED`、`NO_DEVICE` / `NO_DEFAULT_DEVICE`、`SERVER_ERROR`。
- **兼容策略**：读写单表 `t_reminders(kind='custom')`；字段映射单点在本端点。
- **处理逻辑**：① 取用户 → ② 校验 → ③ 解析默认设备 → ④ `INSERT` 或按 `(id,user_id)` `UPDATE` → ⑤ 尝试经既有 MCP 下发链同步（失败静默降级，不阻断，见 CHK-16）→ ⑥ 返回映射结果。
- **覆盖 AC**：AC-23、AC-24、AC-25、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-23, AC-24, AC-25）；单表修订 + 下发（API-CHA-02）。

### API-5 `POST /xiaozhi/app/remind/reminder/delete`

- **用途**：删除一条自定义提醒（底层 `kind='custom'`）。
- **入参**：`{id:int}` 必填。
- **出参**：`data = {id:int}`。
- **错误·失败语义**：`INVALID_PARAM`、`NOT_FOUND`、`UNAUTHORIZED`、`SERVER_ERROR`。
- **兼容策略**：硬删；尝试设备下发删除，失败不阻断（CHK-16）。
- **处理逻辑**：① 取用户 → ② 校验 id → ③ 按 `(id,user_id)` 删行 → ④ 尝试下发删除 → ⑤ `_ok({id})`。
- **覆盖 AC**：AC-25、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-25）；单表修订 + 下发（API-CHA-02）。

### API-6 `POST /xiaozhi/app/remind/pomodoro`

- **用途**：受理番茄钟动作并保存用户配置（底层 `kind='pomodoro'`）；运行态由移动端本地驱动（DEC-4 待裁定），服务端不计时、不落运行态。
- **入参**：`{action:'start'|'pause'|'reset'|'config', focusMinutes?:int, restMinutes?:int}`；`config` 时两档位必填且 `focusMinutes∈{15,25,45}`、`restMinutes∈{5,10}`；其余 action 可只带 `focusMinutes`/`restMinutes` 的当前值用于持久化，缺省沿用已存配置。
- **出参**：`data = {pomodoro: Pomodoro}`（当前生效配置）。
- **错误·失败语义**：`INVALID_PARAM`（action 非法 / 档位越界）、`UNAUTHORIZED`、`SERVER_ERROR`。
- **兼容策略**：`t_reminders(kind='pomodoro')` 每用户一条，`UPSERT` 幂等（部分唯一索引保证）；`rounds` 本期固定 4 不接受入参；不下发设备。
- **处理逻辑**：① 取用户 → ② 校验 action 与档位 → ③ 按 `user_id` UPSERT 配置 → ④ 返回配置；不创建任何计时任务、不推 app WS 帧。
- **覆盖 AC**：AC-15、AC-16、AC-20、AC-28、AC-30。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-01，受影响 AC-15, AC-16, AC-20, AC-28）；单表修订（API-CHA-02）。

### C-7 MCP 工具 `self.reminder.add`（小智语音添加提醒）

- **用途**：暴露给「小智」对话系统的 MCP 工具，使语音经 LLM function call 调用此工具即可添加提醒/闹钟；与既有 `self.alarm.*` 同族。本期仅做 `add`（用户原话「添加」），`query`/`delete` 等工具标注可扩展、不本期。
- **工具名**：`self.reminder.add`。
- **入参（JSON）**：`{kind:'alarm'|'custom', ...}`；`kind='alarm'` 取 `hour,minute,repeat,sound?,label?,enabled?`，`kind='custom'` 取 `title,content,intervalMinutes,startTime,endTime,days,enabled?`；校验与对应 HTTP 端点（API-2/API-4）完全一致（同一 `RemindHandler` 落库逻辑复用）。
- **出参**：统一 MCP 响应 `{ok:bool, data?, error?}`（或沿用既有 MCP 工具返回形态）；成功返回新建条目映射；失败返回错误描述（不落库）。
- **鉴权与隔离**：经对话会话绑定的 `request["user_id"]`（小智对话已绑定当前用户）；强制 `user_id` 条件，禁止为他人添加；参数越界返回错误。
- **下发**：`kind='alarm'`/`kind='custom'` 保存成功后同样经既有 MCP 下发链同步（对应 `self.alarm.*` / `self.reminder.*`，失败仅记告警日志不阻断，AC-40）。
- **落点**：在既有 MCP 工具注册出口（与 `self.alarm.*` 同处）注册本工具；服务端处理函数复用 `RemindHandler` 的 save 编排，不另写一份落库逻辑（保证与 UI 入口同源、一致）。
- **覆盖 AC**：AC-32、AC-33、AC-34。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-03，受影响 AC-32, AC-33, AC-34）。

### C-8 设备端 MCP 工具契约 `self.alarm.*`（F-7 · 固件注册 · CHK-18~24）

> 与 C-7 方向相反：C-7 是「对话系统 → 服务端落库」的服务端自有工具；C-8 是「服务端 → 设备」的**固件注册工具**（user_only 口径，不在 tools/list 上报，服务端 `skip_has_tool=True` 调用，与既有 `self.assets.update_and_reload` 同机制）。

- **工具名与用途**：`self.alarm.add` / `self.alarm.update` / `self.alarm.delete` / `self.alarm.sync`；由固件 `main/alarm/` 域注册（design.md §3.1），服务端经既有 `call_mcp_tool` 下发链调用。
- **入参（JSON）**：
  - `add`：`{hour, minute, repeat, enabled, label?, server_now_epoch_ms}`（时间/掩码与 API-2 校验同口径；`server_now_epoch_ms` 供设备墙钟校正，CHK-20）；
  - `update`：`{slot, hour?, minute?, repeat?, enabled?, label?, server_now_epoch_ms}`；
  - `delete`：`{slot}`；
  - `sync`：`{server_now_epoch_ms, alarms: [{slot, hour, minute, repeat, enabled, label?}, …]}`（全量覆盖本地副本）。
- **出参**：`add/update` 成功回包携带 `{slot}`（设备本地槽位 0–9，服务端解析回填 `device_slot`，DM-1.F-5）；失败回错误描述、设备端不改本地副本（AC-35）。
- **触发时机**：`add/update/delete` = 落库成功后即时下发（既有编排）；`sync` = 设备 MCP 就绪时服务端主动全量下发一次（AC-36，服务端为配置真相）。
- **失败口径（CHK-24）**：下发失败记录带结果字段（工具名/设备 id/错误摘要）的告警日志、不阻断保存成功响应（AC-40）；`self.reminder.*`（AC-41~AC-43）与 `self.pomodoro.*`（AC-44~AC-46）本期由固件注册，其下发不再依赖「设备未注册工具」的静默降级兜底——设备须注册对应工具；设备未就绪时仍按 AC-40 仅记告警日志不阻断 REST 成功。
- **覆盖 AC**：AC-14、AC-35、AC-36、AC-40。
- **变更记录**：`20261102_moecat-remind` 新增（API-CHA-04，2026-11-12 CHK-18~24 扩范围）。

### C-9 设备端 MCP 工具契约 `self.reminder.*`（F-7 · 第 5 轮扩 · 固件注册 · DEC-12）

> 与 C-8 同族（user_only 口径、不在 tools/list 上报、服务端 `skip_has_tool=True` 调用）；方向相反为「服务端 → 设备」的固件注册工具，用于自定义提醒（kind=custom）的本地副本与触发。

- **工具名与用途**：`self.reminder.add` / `self.reminder.update` / `self.reminder.delete` / `self.reminder.sync`；由固件 `main/alarm/reminder_app.cc` 注册（design.md §3.2），服务端经既有 `call_mcp_tool` 下发链调用。
- **入参（JSON）**：
  - `add`：`{title?, content, interval_minutes, start_time?, end_time?, days, enabled, server_now_epoch_ms}`（`interval_minutes` 1–1440、`days` 掩码 0–127、时间 `HH:MM` 0–23/0–59 与 API-3/API-4 校验同口径；`server_now_epoch_ms` 供墙钟校正，CHK-20）；
  - `update`：`{slot, title?, content?, interval_minutes?, start_time?, end_time?, days?, enabled?, server_now_epoch_ms}`；
  - `delete`：`{slot}`；
  - `sync`：`{server_now_epoch_ms, reminders: [{slot, title?, content, interval_minutes, start_time?, end_time?, days, enabled}, …]}`（全量覆盖本地副本，上限 ≤10，DEC-12b）。
- **出参**：`add/update` 成功回包携带 `{slot}`（设备本地槽位 0–9，服务端解析回填 `device_slot`）；失败回错误描述、设备端不改本地副本（AC-41）。
- **触发时机**：`add/update/delete` = 落库成功后即时下发（既有编排）；`sync` = 设备 MCP 就绪时服务端主动全量下发一次（服务端为配置真相，AC-42）。
- **播报形态（DEC-12a）**：设备到点触发——在线经小智服务 / 大模型返回提示（走既有 TTS 管线），离线本地预置铃声 + 表情 + 屏显提醒文字；离线零依赖。
- **覆盖 AC**：AC-27、AC-41、AC-42、AC-43。
- **变更记录**：`20261102_moecat-remind` 第 5 轮范围升级新增（2026-11-14，API-CHA-05）。

### C-10 设备端 MCP 工具契约 `self.pomodoro.*`（F-7 · 第 5 轮扩 · 固件注册 · DEC-12）

> 与 C-8/C-9 同族（user_only、`skip_has_tool=True`）；用于番茄钟（kind=pomodoro）的配置下发与运行控制。

- **工具名与用途**：`self.pomodoro.config` / `self.pomodoro.start` / `self.pomodoro.stop`；由固件 `main/alarm/pomodoro_app.cc` 注册（design.md §3.3），服务端经既有 `call_mcp_tool` 下发链调用。
- **入参（JSON）**：
  - `config`：`{focus_minutes, rest_minutes, rounds, server_now_epoch_ms}`（与 API-6 校验同口径；落盘本地配置副本，DEC-12c）；
  - `start`：`{}`（设备本地启动番茄钟运行，DEC-12c 仅由服务端下发触发）；
  - `stop`：`{}`（终止运行）。
- **出参**：`config` 成功回包携带 `{ok}`；`start`/`stop` 回包 `{ok}`；失败回错误描述（AC-44）。
- **触发时机**：`config` = 番茄钟保存成功后即时下发（既有编排，API-6）；`start`/`stop` = 由服务端经下发链触发（设备本地不提供启停 UI，DEC-12c）；配置单条随 `config` 幂等覆盖，无需全量 `sync`。
- **屏显形态（DEC-12d）**：设备本地运行番茄钟作为独立全屏 app 状态（类似 `clock_app`）屏显倒计时 / 阶段 / 轮次；阶段结束设备提醒 + 经 app WS 上行 `evt:pomodoro` 帧（AC-45/AC-46）。
- **覆盖 AC**：AC-21、AC-44、AC-45、AC-46。
- **变更记录**：`20261102_moecat-remind` 第 5 轮范围升级新增（2026-11-14，API-CHA-05）。

## 3. API-2 编排

- **进页编排**：`API-1` 一次返回三类数据（单表按 `kind` 聚合）；移动端单分区写入后三个 Tab 各自读取，避免三次请求与三份状态。
- **保存编排**：每个 save/delete 端点与 MCP 工具内部串行「校验 → 落库（单表，按 kind 路由）→ （alarm/custom/pomodoro 均）尝试下发 → 响应」；下发在落库之后，失败不改变已落库结果。
- **下发编排（F-7，API-CHA-04 / 第 5 轮扩 API-CHA-05）**：闹钟经 C-8 `self.alarm.*`、自定义提醒经 C-9 `self.reminder.*`、番茄钟经 C-10 `self.pomodoro.*` 下发（工具均已由固件注册，AC-41~AC-46）；失败仅记带结果字段的告警日志（AC-40）；设备 MCP 就绪时追加一次 `self.alarm.sync` / `self.reminder.sync` 全量下发（AC-36/AC-42）；番茄钟 `start`/`stop` 由服务端经下发链触发（DEC-12c）。
- **失败传播**：任一步失败立即返回统一响应体失败态，不产生部分写入；移动端据此回滚乐观值（AC-9、AC-23、AC-30）。
- **数据范围编排**：所有查询与更新都带 `user_id` 条件，禁止仅凭 `id` 定位（AC-29、AC-34）。

## 4. API-3 内部模块（物理落点与职责）

| 模块 | 落点 | 职责 |
| --- | --- | --- |
| 路由注册 | `core/http_server.py` | 6 条业务路由 + 6 条 `OPTIONS` 预检（复用 handler 的 `handle_options`） |
| 请求处理 | `core/api/remind_handler.py` | `RemindHandler` 六方法 + MCP `add` 复用 + 参数校验 + `_ok`/`_fail` + 按 `kind` 字段映射 |
| 持久化 | `core/user/models.py` | `Reminder`（单表 ORM，取代 `Alarm`/`Reminder`/`PomodoroConfig`）；`Alarm` 标记废弃 |
| 默认设备 | `core/user/device.py` | 复用既有 `DeviceService.list_devices` 取 `is_default` |
| 设备下发 | `core/providers/tools/device_mcp/` | 复用既有 `call_mcp_tool` 与 `self.alarm.*` / `self.reminder.*` / `self.pomodoro.*` 工具名常量（`remind_handler.py` 内常量只读引用） |
| MCP 工具注册 | 既有 MCP 工具注册出口（与 `self.alarm.*` 同处） | 注册 `self.reminder.add`（服务端自有工具，C-7）；`self.reminder.*` / `self.pomodoro.*` 为固件注册工具（C-9/C-10），服务端仅调用不下发注册 |
| DDL | `sql/migrations/` + `sql/schema.sql` | 前向-only 迁移与最终态快照（单表 + 并入 t_alarms） |

## 5. 变更记录

- `20261102_moecat-remind` 服务端契约建立（API-CHA-01，`batchId=20261110_moecat_remind_spec_01`）：新增 6 个统一响应体端点、错误码沿用既有码表零新增、既有四端点零改动、字段映射单点、闹钟下发静默降级；状态 `pending-impl-sync`。（受影响 AC-6~AC-13, AC-15, AC-16, AC-20, AC-22~AC-26, AC-28~AC-30）
- `20261102_moecat-remind` [设计 第 1 轮修订 · 用户纠偏] 单表 + 下发 + 语音 MCP（API-CHA-02 / API-CHA-03）：六端点改读写单表 `t_reminders`（kind 路由）；闹钟与自定义提醒保存均尝试设备下发（失败静默降级）；新增 C-7 MCP 工具 `self.reminder.add` 支持小智语音添加；既有 `t_alarms` 迁移与 `alarm_handler` 改写待 CHK-17；状态 `pending-impl-sync`。（受影响 AC-7~AC-13, AC-15, AC-16, AC-20, AC-22~AC-26, AC-28~AC-30, AC-32~AC-34）
- `20261102_moecat-remind` [设计 第 4 轮修订 · 扩范围] 固件工具契约（API-CHA-04）：新增 C-8 `self.alarm.add/update/delete/sync` 四工具契约（固件注册、user_only、`server_now_epoch_ms` 墙钟校正、slot 回包回填 `device_slot`、设备 MCP 就绪全量 sync）；编排新增「下发编排」条目（闹钟真下发 + 失败日志带结果字段 AC-40，提醒侧维持静默降级）；状态 `pending-impl-sync`。（受影响 AC-14, AC-35, AC-36, AC-40）
- `20261102_moecat-remind` [设计 第 5 轮范围升级 · 用户裁定] 三种提醒设备执行（API-CHA-05）：新增 C-9 `self.reminder.*`（add/update/delete/sync 四工具，固件注册，≤10 上限，DEC-12b）与 C-10 `self.pomodoro.*`（config/start/stop 三工具，DEC-12c 仅服务端触发）；下发编排由「仅 alarm」扩为「alarm/custom/pomodoro 三种均真下发」，解除提醒侧静默降级兜底（AC-41~AC-46）；C-7 自定义提醒下发口径同步；状态 `pending-impl-sync`。（受影响 AC-21, AC-27, AC-40, AC-41~AC-46）
