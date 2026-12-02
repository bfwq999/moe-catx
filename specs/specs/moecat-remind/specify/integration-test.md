# 跨单元集成测试设计：moecat-remind

> 公共一份、不加前缀。集成点只来自设计份的跨单元耦合（`design.md` §1/§3、`server-api.md`、`mobile-ui.md` 逐跳清单、`data-model.md`），不凭印象标。
> **状态**：设计冻结（2026-11-30 第 7 轮提示词角色设定化 + 闹钟在线循环叫床重冻结；单表 `t_reminders` / 双写 / 语音 MCP / 设备端三种提醒执行 / AC-47 循环）。矩阵缺口 0 已复核（IP-1~IP-11）；CHK-1~17、DEC-1~11 与 DEC-12/DEC-13/DEC-14/DEC-15 裁定；契约冻结；第 7 轮 IT-9 断言⑨⑩（TC-CHA-06）随本批实现回填，第 6 轮 QEMU 实跑结论留档：2026-11-14 全量 UT 二进制 `53 Tests 0 Failures 0 Ignored`（见 TC-CHA-05 与 `review/` 证据快照）。

## 1. 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生，测试名带 AC 号、`grep 'AC-1'` 可定位；本份不登记、不维护用例清单。
- **本份测什么**：跨单元耦合——屏注册与域装配逐跳、统一响应体字段与前端映射、单表 ORM↔迁移↔快照三处一致、闹钟/提醒端点与既有下发链的失败降级、番茄钟计时与请求的时序、MCP 语音入口与 UI 入口同源落库、真实服务端产出的统一响应体与落库。
- **不测什么**：界面观感与原型视觉相似度（归 ⑤ UAT 与静态扫描）、单个纯函数分支（归 AC 派生单测）、真机扬声器的物理听感（归 ⑤ UAT；响铃行为本身由 IT-9 QEMU 档断言）。
- **谁跑**：③ IMPLEMENT 阶段 B 不跑集成测试；③ 阶段 C 交付闸门前实跑一次 `IT-1~IT-8`；真实链路档 IT-7 环境不满足时按 `SKIPPED(env)` 如实登记、不得伪造 PASS。
- **子工程分节**：`xiaozhi-esp32-mobile` / `xiaozhi-esp32-server` / 跨子工程。

## 2. 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | `nav/registry.ts` ↔ `RemindScreen` ↔ `EditorScreen` ↔ `remind/index.ts` ↔ 状态中心 | 注册表 component（含 `RemindEditor`）+ 模块加载副作用 + 分区注册；导航 params 逐跳传值 | 本轮新增 | IT-1 |
| IP-2 | `REMIND_TEXT_KEYS` / `remind` 令牌键集 ↔ zh/en 取值表 ↔ 各控件 | 键集类型 + 唯一取值表 + `useText()` / `tokens` 取用链 | 本轮新增 | IT-2 |
| IP-3 | `remind/state.ts` 番茄钟状态机 ↔ 本地计时器 ↔ `pomodoro` 请求 ↔ 圆环渲染 | 动作时序（先请求成功再启计时）、卸载清理、进度换算 | 本轮新增 | IT-3 |
| IP-4 | 6 端点 ↔ `RemindHandler` ↔ 单表 `t_reminders` ORM ↔ 迁移与 `schema.sql` | 对外键↔列名映射（按 `kind` 路由）、`t_` 表名、统一响应体字段、既有 `t_alarms` 并入 | 本轮新增 | IT-4 |
| IP-5 | `alarm/save`、`reminder/save` ↔ 既有 `call_mcp_tool` 下发链 | 工具名常量、设备不可达时静默降级不阻断落库 | 本轮新增 | IT-5 |
| IP-6 | 移动端 `remind/api.ts` ↔ 统一请求封装 ↔ 服务端契约形状【装配链档·sim 回环】 | 请求 method/path/body 形状、响应体 `ok/code/message/data` 消费、失败回滚 | 本轮新增 | IT-6 |
| IP-7 | 移动端 ↔ 真实服务端 ↔ 独立测试库【真实链路档】 | 真实 HTTP / JWT / 端点 / 落库 / 用户隔离 / 错误码产出 | 本轮新增 | IT-7 |
| IP-8 | `self.reminder.add` MCP 工具 ↔ `RemindHandler` ↔ 单表 `t_reminders` ↔ 隔离/校验【装配链档·真实 handler】 | 工具注册 + 与 HTTP 端点同源落库（语音入口=UI 入口） | 本轮新增 | IT-8 |
| IP-9 | 服务端下发链 ↔ 固件 `self.alarm.*` 工具 ↔ littlefs 本地副本 ↔ `RtcDevice` 排程 ↔ `kAlarmRinging` 响铃 ↔ 在线循环叫床【QEMU 档】 | MCP 工具调用（user_only）+ 本地副本落盘/槽位回包 + 墙钟校正 + 到点响铃/贪睡/触摸关闭 + 离线响铃 + 在线循环叫床（15s 重发/判停，AC-47） | 第 7 轮扩（循环） | IT-9 |

**缺口 0**：11 个集成点全部有 IT 承接（IP-1~IP-11）；无「暂无 IT」「转 UAT 但不登记」的悬空集成点。其中 IP-7 为真实链路档（覆盖外部系统产出义务），IP-8 为语音 MCP 入口档（覆盖对话入口落库与隔离，避免「UI 能加、语音不能加」的假绿），IP-9/IP-10/IP-11 为固件 QEMU 档（覆盖设备端三种提醒执行闭环，防「服务端落库了、设备到点不响 / 不触发 / 不屏显」的假绿），均防「矩阵缺口 0 但覆盖不全」的假绿。

## 3. IT 小节（一个集成点 = 一个小节）

## 子工程：xiaozhi-esp32-mobile

### IP-1 屏注册 → 域装配 → 分区 → 编辑页逐跳 ｜ P1 ｜ `RemindScreenAssemblyIT`【装配链档·真实根组件装配】

- 链路：`MoeCatApp` 根装配 → `MOECAT_SCREENS` 查 `Remind` → 加载 `RemindScreen` → 首行 `import './index'` → `assembleRemind()` 注册 `remind` 分区 → `useStore('remind')` 读初值 → 三 Tab 渲染 → 点击行 `navigateTo('RemindEditor', {kind:'alarm', id})` → `EditorScreen` 读导航 params 回填 ｜ [← 20261102_moecat-remind]
- 真实依赖：真实 `MoeCatStoreProvider` / `LaunchGate` / `MoeCatCommProvider` / `NavigationContainer` 根装配；`installSimChannel()` 回环；真实 `registerSlice` / `navigateTo` / `goBack`。
- 断言（7 条）：① `findScreen('Remind').component` 非 null 且等于 `RemindScreen` ② 从 `Me` 点击「提醒设置」到达 `Remind` 且返回回 `Me` ③ 分区 `remind` 已注册且 `persist==='none'` ④ 三 Tab 同时挂载且默认仅闹钟内容区存在 ⑤ 连点三次切换后仅最后内容区存在 ⑥ 点击闹钟行后编辑页字段初值等于该行时间/重复/铃声 ⑦ 编辑页取消/返回后回到列表页且无残留编辑状态。
- 为什么单元测试抓不到：屏文件、装配副作用、注册表、导航栈各自单测都能绿，但「注册表换真实屏后首行装配是否真的执行」「导航 params 有没有逐跳传到编辑页」只有真实根组件串起来才知道。
- 装配同构声明：断言②⑥跨组件装配链维度，测试须渲染真实 `MoeCatApp` 中间容器（由导航栈自行下传屏组件、`RemindScreen` 经 `navigateTo` 跳转 `EditorScreen`），**不得**直接把 `RemindScreen` 当叶子渲染、也不得把导航 params 直喂 `EditorScreen` props；sim 通道只替换网络层，不替换导航与状态装配。
- 测试类：`RemindScreenAssemblyIT`（`__tests__/remind/it/RemindScreenAssemblyIT.test.tsx`）——已回填：**PASS**（2026-11-13，7 用例全过；断言⑥⑦按 TC-CHA-03 改写为「编辑页读导航 params 回填 / 取消返回后无残留」——真实 `MoeCatApp` 根装配内 `navigateTo('RemindEditor', {kind:'alarm', id:1})` 压栈、`EditorScreen` 读 `route.params` 回填 hour/minute/repeat/sound 与动态标题、取消经真实 `goBack()` 弹栈回列表且分区零残留；断言②同步 UI-CHA-03 口径（外壳承载唯一返回、屏内自绘页头/返回节点已删）；①补 `RemindEditor` 行 component=EditorScreen、header='none'）。

### IP-2 文案/令牌键集 → 取值表 → 控件 ｜ P1 ｜ `RemindTextTokenIT`【装配链档·静态+渲染】

- 链路：`REMIND_TEXT_KEYS` → `i18n/schema.ts` 联合 → `locales/{zh,en}.ts` 全量表 → `useText()`；`theme/schema.ts` → `theme/values.ts` → `tokens` → 各控件 `StyleSheet` ｜ [← 20261102_moecat-remind]
- 真实依赖：真实 i18n 注册与三级回落、真实 `tokens` 取值表、真实渲染树；不做网络。
- 断言（6 条）：① 对账表 31 行的键在 `REMIND_TEXT_KEYS` 全数存在 ② zh 表与 en 表均含全部键（缺键数 0）③ 渲染树里可见文案与 zh 表取值逐条一致 ④ 切换语言分区到 en 后文案整体切换且无键名回落 ⑤ 页面目录中文字符与色值字面量静态扫描命中 0 ⑥ 几何样式数值（tab 46 / top 176 / inset 16 / radius 20 / row 80·76 / switch 52×32 / ring 210）与 `remind.layout.*` 逐项一致。
- 为什么单元测试抓不到：键集声明、取值表、控件三者各自单测都绿，但「控件取的键是否在两语种都登记」「几何常量有没有被页面读到」只有串起来并渲染才知道。
- 装配同构声明：断言④跨语言分区维度，须用真实 `setLanguage()` 写分区并订阅重渲染，不得在测试里直接替换 `t` 实现；取值表不做裁剪版。
- 测试类：`RemindTextTokenIT`（`__tests__/remind/it/RemindTextTokenIT.test.ts`）——已回填：**PASS**（2026-11-13，6 用例全过；真实 `setLanguage()` 切换 en 无键名回落、真实 tokens 取值表九项几何逐项一致；UI-CHA-02 批次新增 `remind.editor.title.alarm/reminder` 两编辑页动态标题键亦入 `REMIND_TEXT_KEYS` 并 zh/en 全量登记，断言②以 REMIND_TEXT_KEYS 全量遍历两语种取值表继续成立）。

### IP-3 番茄钟状态机 ↔ 计时器 ↔ 请求时序 ｜ P1 ｜ `RemindPomodoroTickIT`【装配链档·sim 回环 + 假计时器】

- 链路：`PomodoroTab` 动作 → `remind/api.ts` → sim 回环响应 → 成功才启动本地 `setInterval` → 每秒 `nextPomodoroTick()` → 写分区 → 圆环 `strokeDashoffset` ｜ [← 20261102_moecat-remind]
- 真实依赖：真实 `state.ts` 纯函数、真实 `comm` 防抖与 sim 通道、真实 `PomodoroTab` 组件与 Svg 圆环；时间用 Jest 假计时器推进（不桩掉状态机）。
- 断言（8 条）：① 初值 `{25:00, 专注中, 第1轮}` ② 开始请求成功前计时器未启动 ③ 请求失败时计时器仍为 0 且按钮保持「开始专注」 ④ 推进 1 秒剩余 `24:59` 且圆环比例误差 ≤0.01 ⑤ 推进到专注归零后切休息、剩余为休息总秒数 ⑥ 第 4 轮休息归零后计时停止且轮次为 4 ⑦ 暂停后推进 3 秒剩余不变 ⑧ 组件卸载后推进计时器不再触发分区写入。
- 为什么单元测试抓不到：状态机单测与请求封装单测各自绿，但「请求失败会不会误启动计时」「卸载后计时器是否残留」属跨单元时序，必须串起来断言。
- 装配同构声明：请求链须经真实 `comm.request` 与 120ms 防抖合并（不直接调 `fetch` 桩），响应体形状与服务端一致；组件须真实渲染并由 store 订阅驱动圆环，不得把进度值直喂 Svg。
- 测试类：`RemindPomodoroTickIT`（`__tests__/remind/it/RemindPomodoroTickIT.test.tsx`）——已回填：**PASS**（2026-11-13，8 用例全过；真渲染 `PomodoroTab` + 真实 `comm.request` 120ms 防抖合并 + sim 回环、Jest 假计时器推进真实状态机，卸载后计时器不再触发分区写入）。

## 子工程：xiaozhi-esp32-server

### IP-4 端点 ↔ 单表 ORM ↔ 迁移 ↔ 统一响应体 ｜ P1 ｜ `TestRemindEndpointIT`【装配链档·真实 handler + 独立临时库】

- 链路：`POST/GET /xiaozhi/app/remind/*` → 全局 JWT 中间件 → `RemindHandler` 校验 → 按 `kind` 字段映射 → 单表 `Reminder` ORM → 迁移后的临时 SQLite → `_ok`/`_fail` → 统一响应体 ｜ [← 20261102_moecat-remind]
- 真实依赖：真实 aiohttp 路由与 handler 装配、真实 `core/db_migrate.py` 在**独立临时文件库**上跑 `V20261110220000__add_remind.sql`（含 `t_reminders` 创建 + 并入 `t_alarms` 数据）、真实 ORM 会话、真实 JWT 解码；不下发设备。
- 断言（9 条）：① 六个端点均注册且 OPTIONS 预检放行 ② `list` 在空库返回 `data.alarms=[]`/`reminders=[]`/`pomodoro={25,5,4}` ③ `alarm/save` 落库后 `t_reminders.sound` 等于请求值 ④ 并入的旧 `t_alarms` 行读回 `sound='meow'` ⑤ `hour=24` / `repeat=128` / `sound='x'` 各返回 `ok=false,code='INVALID_PARAM'` 且落库行数不变 ⑥ 带他人 `id` 更新返回 `NOT_FOUND` 且他人行未被改 ⑦ `reminder/save` 的 `startTime>=endTime` 被拒且 `t_reminders` 行数不变 ⑧ `pomodoro` 连续两次 UPSERT 后 `t_reminders(kind='pomodoro')` 仍 1 行且值为末次 ⑨ `sql/schema.sql` 单表 `t_reminders` 定义与迁移链、ORM 类字段逐项一致（三方对账）。
- 为什么单元测试抓不到：校验函数、ORM、迁移脚本各自单测都绿，但「对外键 `repeat` 有没有正确映射到 `repeat_mask`」「旧 `t_alarms` 并入后能否读回」「迁移链与快照是否同源」只有真实 handler 打在真实迁移库上才知道。
- 装配同构声明：断言⑥跨用户上下文维度，测试须经真实中间件注入 `request["user_id"]` 并用两个不同用户种子数据，不得把 `user_id` 写死进 handler 桩；库为独立临时文件（非 `data/xiaozhi.db`、非内存 StaticPool），测试结束清理。
- 测试类：`TestRemindEndpointIT`（`tests/test_remind.py`）——待 ③ 回填。

### IP-5 端点 ↔ 既有下发链降级 ｜ P2 ｜ `TestRemindAlarmDownlinkIT`【装配链档·设备连接桩回放真实回包文本】

- 链路：`alarm/save` / `reminder/save` / `pomodoro/save` / `alarm/delete` / `reminder/delete` → 落库成功 → 复用 `call_mcp_tool` 与 `self.alarm.*` / `self.reminder.*` / `self.pomodoro.*` 工具名常量 → 设备在线/离线/未注册工具三种分支 → 统一响应体 ｜ [← 20261102_moecat-remind · 第 5 轮扩]
- 真实依赖：真实 `RemindHandler` 编排、真实 `call_mcp_tool` 调用链、设备连接桩回放已交付工具的真实回包文本格式；只读 `t_devices` 测试库。
- 断言（6 条）：① 在线设备保存时下发工具名与参数形状与既有 `AlarmHandler` 口径一致 ② 设备离线时响应仍 `ok=true` 且记录已落库 ③ 工具未注册（抛错）时仅记日志、不返错、不改已落库结果 ④ 删除时同样尝试下发删除且失败不阻断 ⑤ 自定义提醒保存经下发链调用 `self.reminder.*`（调用数 > 0）且设备未注册工具时按 AC-40 仅记告警日志、不阻断 REST 成功 ⑥ 番茄钟保存经下发链调用 `self.pomodoro.config`（调用数 > 0）且同样失败不阻断；三种提醒均以 `skip_has_tool=True` 调用对应工具（AC-41~AC-46，CHK-16 静默降级口径收口）。
- 为什么单元测试抓不到：落库与下发各自单测都能绿，但「下发失败会不会把整次保存判失败」「提醒端点有没有误触发闹钟下发」只有串起来才知道。
- 装配同构声明：默认设备解析与连接索引须与生产同构（`DeviceService.list_devices` 按 `is_default` 扫描），不得把设备 id 硬编码进桩；工具名常量只读引用 `alarm_handler.py`，不另抄一份。
- 测试类：`TestRemindAlarmDownlinkIT`（`tests/test_remind.py`）——已回填：**PASS**（2026-11-14 第 5 轮实跑 6 断言全 PASS——① alarm/save 下行 C-8 参数形状 + skip_has_tool=True + 槽位回填 ② 离线仍 ok=true 已落库 ③ 下发抛错仅记 AC-40 告警不改落库（DEC-12 收口不再静默降级）④ alarm/delete 按槽位失败不阻断 + ④b reminder/delete={slot} 同口径 ⑤ reminder/add C-9 参数形状（interval_minutes/start_time/end_time/days + server_now_epoch_ms）+ 槽位回填 ⑥ pomodoro config/start/stop 下发映射 + 失败不阻断记告警）；同批 PASS 的还有 `TestRemindReminderSlotDownlink`（AC-41 update 按槽位/未绑定跳过）、`TestRemindSyncIT`（AC-36+AC-42 就绪双同步、全量覆盖回填、失败不回填）、`TestRemindDownlinkAlert`（AC-40 提醒侧告警改写）；test_remind + real_link 55 passed、test_alarm 14 零回归。

## 跨子工程

### IP-6 移动端请求形状 ↔ 服务端契约消费 ｜ P1 ｜ `RemindContractShapeIT`【装配链档·sim 回环】

- 链路：`RemindScreen` 事件 → `remind/api.ts` 六函数 → `comm.request` → sim 回环桩回统一响应体 → `applyBootstrap()` / `rollbackToggle()` → 分区与列表 ｜ [← 20261102_moecat-remind]
- 真实依赖：真实统一请求封装（含 120ms 防抖）、真实 `state.ts` 映射、真实 `RemindScreen` 装配；响应体由 sim 桩回（**只验被测端对契约形状的消费，不验服务端产出**）。
- 断言（6 条）：① 六个请求 method/path/body 形状与 `server-api.md` API-1~API-6 逐项一致 ② `list` 响应映射后 `repeat`/`sound`/`label` 与列表行呈现一致 ③ `ok=false` 时开关回滚且分区业务数据未变 ④ 连续两次开关点击在合并窗口内只产生 1 次请求 ⑤ `days=0`（每天）与 `repeat=0`（单次）经两个不同转换函数、不串用 ⑥ `message`/`code` 原样透传到错误态。
- 为什么单元测试抓不到：`api.ts` 单测与 `state.ts` 单测各自绿，但「页面事件最终发出的路径和 body 是不是服务端要的」「失败回滚有没有真的改回分区」只有装配起来才知道。
- 装配同构声明：sim 只替换网络通道，页面仍经真实 `MoeCatCommProvider` 与 `comm.request`；**本 IT 不得出现「服务端应返回 X」类断言**（产出义务归 IP-7）。
- 测试类：`RemindContractShapeIT`（`__tests__/remind/it/RemindContractShapeIT.test.tsx`）——已回填：**PASS**（2026-11-13，6 用例全过；sim 只换网络层、页面经真实 `MoeCatCommProvider` 与 `comm.request`；UI-CHA-02 后编辑跳转经真实 `navigateTo('RemindEditor', params)` 压栈，删除确认流在子屏内完成，断言①~⑥形状/回滚/合并窗口/语义分叉/透传全部成立）。

### IP-7 移动端 ↔ 真实服务端 ↔ 独立测试库 ｜ P0 ｜ `RemindRealLinkIT`【真实链路档】

- 链路：真实根组件 → 真实 `fetch` → 运行中的真实 aiohttp 服务（动态端口）→ 真实 JWT 中间件 → 真实 `RemindHandler` → 独立干净测试库（先跑迁移 + 注入种子用户/设备）→ 真实响应体 → 回填分区 → 重新进页读回 ｜ [← 20261102_moecat-remind]
- 真实依赖：运行中真实服务端（`bind 0` 由内核分配空闲端口，严禁 8000/8003/8013/8081）、真实 `fetch`、真实 JWT 签发-校验、真实 `python -m core.db_migrate` 迁移（含 `t_alarms` 并入）、独立临时文件库；**不得**用 sim 回环 / `fetch` 桩 / 内存假 socket 替代。
- 断言（8 条）：① 无 token 请求返回 HTTP 401 且响应体为 `{ok:false,code:'UNAUTHORIZED'}`（无 `data` 键）② 合法 token 的 `list` 返回 HTTP 200 且 `data` 含三键 ③ 新增闹钟后测试库 `t_reminders(kind='alarm')` 恰增 1 行且 `sound` 与请求一致 ④ 重新发 `list` 返回该行且移动端列表出现 `HH:MM` ⑤ 用户 B 的 `list` 不含用户 A 的闹钟（真实落库隔离）⑥ 非法参数返回 `ok=false,code='INVALID_PARAM'` 且库行数不变 ⑦ 删除后库行数减 1 且移动端行消失 ⑧ 既有 `POST /xiaozhi/alarm/add` 仍返回 `success:true` 平铺体（零回归）。
- 为什么单元测试抓不到：客户端消费单测与 handler 单测各自绿，但「真实 JWT 能否通过中间件」「真实响应体形状与错误码是否由服务端产出」「迁移后的库能否被真实端点写入」只有对运行中的真实服务端跑一次才知道。
- 装配同构声明：断言⑤跨用户上下文、断言③⑦跨真实落库维度；服务端装配与生产同构（同一 `create_auth_middleware` + 同一路由表 + 同一迁移链），测试库只换文件路径、不换 schema；移动端装配与生产同构（`net` 通道真实 URL 指向动态端口），不得用 sim 或直喂响应；环境不具备时 `SKIPPED(env)` 如实登记、不得判 PASS。
- 测试类：`RemindRealLinkIT`（`tests/test_remind_real_link_it.py` + `__tests__/remind/it/RemindRealLinkIT.test.tsx`）——已回填：**PASS**（2026-11-13，双侧实跑：服务端段 `TestRemindRealLinkIT::test_it7_real_server_link` 1/1（8 断言：生产装配 `SimpleHttpServer` + 真实 JWT 签发校验 + 真实迁移链独立临时库 + 双用户种子，401 统一体/三键 data/落库恰增 1 行/HH:MM 回读/用户 B 隔离/INVALID_PARAM 行数不变/删除减 1/`/xiaozhi/alarm/add` 平铺体零回归）；移动端段 `RemindRealLinkIT` 4/4（`MOECAT_REAL_SERVER_BASE_URL` env 门控 + standalone 真服务端动态端口 45783，真实 `/xiaozhi/user/login`（13800000001/2 + 验证码 123456）取真 token → 真实统一请求封装 → 真实根装配渲染 08:05 行/隔离/INVALID_PARAM 失败态/删除行消失）。起服方式：`tests/test_remind_real_link_it.py --standalone --port-file`（bind 0 动态端口、/tmp 临时库、测毕自清进程与库文件）；双侧实跑合计 5 用例全 PASS，IP-7 真实链路档闭环）。
- 种子数据初始化：脚本在独立库先跑迁移（含 `t_alarms` 并入），再注入两名测试用户与一台已绑定默认设备；幂等可重复执行；用后清理库文件与自启服务进程。

### IP-8 `self.reminder.add` MCP 工具 ↔ `RemindHandler` ↔ 单表 `t_reminders` ｜ P1 ｜ `TestRemindMcpAddIT`【装配链档·真实 handler + 独立临时库】

- 链路：对话系统调用 `self.reminder.add` → 真实 `RemindHandler` 落库编排（与 HTTP 端点同源）→ 单表 `t_reminders` → 尝试设备下发 → 统一响应 ｜ [← 20261102_moecat-remind]
- 真实依赖：真实 MCP 工具注册出口 + 真实 `RemindHandler` 编排 + 真实迁移库；设备连接桩同 IP-5（不下发设备）。
- 断言（6 条）：① `self.reminder.add` 已注册且可由对话侧调用 ② 添加 `kind=alarm` 落库 `t_reminders(kind='alarm')` 且字段与入参一致 ③ 添加 `kind=custom` 落库 `kind='custom'` 且字段一致 ④ 非法参数（hour 越界 / startTime>=endTime）返回错误且不落库、行数不变 ⑤ 携带他人 `user_id` 调用返回隔离失败、不为他人建行（AC-34）⑥ 与对应 HTTP 端点共用同一落库逻辑（参数校验分支一致，由代码同构保证）。
- 为什么单元测试抓不到：MCP 工具与 HTTP 端点各自单测都绿，但「语音入口是否与 UI 入口同源、参数校验是否一致、隔离是否生效」只有串起来才知道。
- 装配同构声明：MCP 工具注册出口与鉴权须与生产同构（同一用户会话绑定），不得把 `user_id` 写死进桩；库为独立临时文件。
- 测试类：`TestRemindMcpAddIT`（`tests/test_remind.py`）——待 ③ 回填。

## 子工程：xiaozhi-esp32-embedded2

### IP-9 服务端下发 → 固件工具 → 本地副本 → 排程响铃 ｜ P1 ｜ `AlarmFirmwareIT`【QEMU 档 · 真实固件 + sim 服务端】

- 链路：服务端下发链调用 `self.alarm.add`（含 `server_now_epoch_ms`）→ 固件工具落盘 littlefs 副本并回包 `{slot}` → 服务端回填 `device_slot` → 设备本地推算下一次触发 → `RtcDevice::SetAlarm` 排程 → RTC 到点进 `kAlarmRinging`（亮灯/铃声/表情）→ 触摸关闭/贪睡 ｜ [← 20261102_moecat-remind]
- 真实依赖：QEMU（`run_qemu_5557.sh` 复用镜像，`-DBUILD_TESTS=1` Unity 注入）真实固件 + 真实 littlefs/NVS + 真实状态机；服务端侧下发链以 MCP 消息桩直连固件 WebSocket（或 QEMU 网卡 hostfwd 至桩服务端），不桩固件任何一层。
- 断言（8 条 + 第 7 轮新增 2 条）：① 四个 `self.alarm.*` 工具已注册且 `add` 落盘后回包携带合法 slot（0–9）② `update`/`delete` 按槽位生效、非法参数（越界时间/掩码）回错误且本地副本不变（AC-35）③ `sync` 全量覆盖后本地副本与服务端下发列表一致且墙钟按 `server_now_epoch_ms` 校正（AC-36）④ 到点（注入时间触发 RTC）进入 `kAlarmRinging` 且铃声选择与配置一致（AC-37；离线口径）⑤ 触摸关闭后恢复抢占前状态（AC-38）⑥ 不触摸 5 分钟后重响一次、再未关闭本轮结束（AC-38）⑦ 断网（下发链不可达）期间到点照常响铃（AC-39）⑧ add/update 后 NVS 元数据（副本版本/最后同步时间）随之更新（DM-7）。
- 第 7 轮新增断言（AC-47 在线循环叫床）：⑨ 在线叫床后进入循环——每次判停纯函数步进按 **15 秒**节奏判「应重发」，重发经共享 worker 投递（`SubmitUrgent` 前插）且文本与首叫一致；步进至 **5 分钟上限**即静默停止、不再重发、不进响铃态（AC-47）。⑩ 循环期间注入**唤醒词**（`kWakeWordDetected`）或**触摸**（`kVoiceListening`）任一事件即立即停止循环、后续步进不再重发（AC-47）；循环内 `SendUserText` 失败回退离线响铃（AC-37 离线口径联动）。
- 为什么单元测试抓不到：固件工具、存储、RTC、状态机各自单测都绿，但「下发→落盘→排程→到点真的响→关闭/贪睡」的闭环只有 QEMU 真实固件串起来才知道；特别是墙钟校正与 repeat 本地推算的时序正确性。
- 装配同构声明：须以 QEMU 跑真实固件镜像（与交付同源构建），不得用宿主桩替身；时间注入仅允许作用于 RTC 虚拟时钟（QEMU 能力），不得改固件代码里的墙钟逻辑；sim/桩只替换服务端网络层。
- 测试类：`AlarmFirmwareIT`（`test/alarm/test_alarm_firmware_it.c`，ESP-IDF Unity，QEMU fork）——已回填：**PASS**（2026-11-13，`test/boot/run_alarm_it9.sh` 实跑：真实固件 UT 镜像经 `gen_qemu_flash.sh` 复用、QEMU fork `-serial file:` + UART1 端口 5590（5590–5599 纪律段，未占用 5555/5557），Unity 汇总 `31 Tests 0 Failures 0 Ignored`，其中 IT-9 八用例 `alarm_it_*` 全 PASS——①四工具注册+add 回包槽位+littlefs 本体 ②按槽位增删改+非法参数拒改副本 ③sync 全量覆盖+墙钟 set→get 往返一致+last_sync_ms 记录 ④到点 kAlarmRinging（真实状态机 Clock→AlarmRinging 迁移）+嘀嘀嘀蜂鸣音（DEC-13 统一到点提示音） ⑤触摸关闭恢复抢占前状态 ⑥贪睡恰 1 次后本轮结束 ⑦离线（除 setup 外零 MCP 交互）响铃 ⑧NVS 元数据随落盘 +1 与 last_sync 读回；20261114 缺陷修复回归锁增补第 9 用例 `reminder_it_real_timer_callback`——**真实一次性 esp_timer 到期路径**（不经 ForceTriggerForTest）：注入墙钟至网格点前 1.2s 真实等待到期，断言离线播报/屏显在真实回调上下文触发（旧实现在 esp_timer 回调同步跑 SendUserText→StartChat 真机栈溢出、用户报「到点无响应」，Force seam 测不到本路径））。

### IP-10 服务端下发 → 固件 `self.reminder.*` → 自定义提醒本地副本 → 间隔触发播报 ｜ P1 ｜ `ReminderFirmwareIT`【QEMU 档 · 真实固件 + sim 服务端】

- 链路：服务端下发链调用 `self.reminder.add`/`update`/`delete`/`sync`（含 `server_now_epoch_ms`、≤10 上限）→ 固件工具落盘 littlefs `/reminder/reminders.json` 并回包 `{slot}` → 服务端回填 `device_slot` → 设备本地按墙钟 + interval + 生效时间段 + 重复日本地推算触发 → 在线经小智服务/大模型返回提示、离线本地铃声+表情+屏显文字（DEC-12a） ｜ [← 20261102_moecat-remind · 第 5 轮新增]
- 真实依赖：QEMU 真实固件（与 IP-9 同源构建）+ 真实 littlefs/NVS + 真实 `self.reminder.*` 工具；服务端侧下发链以 MCP 消息桩直连固件 WebSocket，不桩固件任何一层。
- 断言（8 条）：① 四个 `self.reminder.*` 工具已注册且 `add` 落盘后回包携带合法 slot（0–9）② `update`/`delete` 按槽位生效、非法参数（interval 越界 / days 掩码越界 / 起止时间非法）回错误且本地副本不变（AC-41）③ `sync` 全量覆盖后本地副本与服务端下发列表一致且墙钟按 `server_now_epoch_ms` 校正（AC-42）④ 超 ≤10 上限拒绝并回错误（DEC-12b）⑤ 本地按墙钟 + interval + 生效时间段 + 重复日推算的触发时刻正确（AC-42）⑥ 在线触发经小智服务/大模型返回提示链路、离线触发本地铃声+表情+屏显文字（DEC-12a，离线零依赖）⑦ 断网期间照常触发（AC-42）⑧ 落盘后 NVS 元数据（副本版本/最后同步时间）随之更新（DM-7.1）。
- 为什么单元测试抓不到：固件工具、存储、墙钟推算、触发与播报各自单测都绿，但「下发→落盘→本地推算→到点真的触发播报→在线/离线双路径」的闭环只有 QEMU 真实固件串起来才知道。
- 装配同构声明：须以 QEMU 跑真实固件镜像（与交付同源构建），不得用宿主桩替身；时间注入仅允许作用于 RTC 虚拟时钟；sim/桩只替换服务端网络层。
- 测试类：`ReminderFirmwareIT`（`test/alarm/test_reminder_firmware_it.c`，ESP-IDF Unity，QEMU fork）——已回填：**PASS**（2026-11-14，`test/boot/run_reminder_it10.sh` 实跑：真实固件 UT 镜像经 `gen_qemu_flash.sh` 复用、QEMU fork `-serial file:` + UART1 端口 5591（5590–5599 纪律段，未占用 5555/5557），Unity 汇总 `45 Tests 0 Failures 0 Ignored`，其中 IT-10 八用例 `reminder_it_*` 全 PASS——①四工具注册+add 回包槽位+littlefs 本体 ②按槽位增删改+非法参数（interval 0/1441、days 128、start≥end）拒改副本 ③sync 全量覆盖+墙钟 set→get 往返一致+last_sync_ms 记录 ④铺满 10 条后第 11 条 add 拒绝 ⑤间隔网格正/负例+生效时间段越界不触发+重复日（days=明日位）当日不触发 ⑥在线触发走 SendUserText（notify_sends+1、DEC-13 模板包装文案、不再离线播报）/离线触发本地嘀嘀嘀（kToneBeep）+屏显文字（tone_renders+1） ⑦断网（除 setup 外零 MCP 交互）照常触发 ⑧NVS 元数据随落盘 +1 与 last_sync 读回；20261114 缺陷修复回归锁增补第 9 用例 `reminder_it_real_timer_callback`——**真实一次性 esp_timer 到期路径**（不经 ForceTriggerForTest）：注入墙钟至网格点前 1.2s 真实等待到期，断言离线播报/屏显在真实回调上下文触发（旧实现在 esp_timer 回调同步跑 SendUserText→StartChat 真机栈溢出、用户报「到点无响应」，Force seam 测不到本路径））。

### IP-11 服务端下发 → 固件 `self.pomodoro.*` → 本地运行屏显/阶段/结束提醒/上行 ｜ P1 ｜ `PomodoroFirmwareIT`【QEMU 档 · 真实固件 + sim 服务端】

- 链路：服务端下发链调用 `self.pomodoro.config`（含 `focus_minutes`/`rest_minutes`/`rounds`/`server_now_epoch_ms`）→ 固件落盘 `/pomodoro/config.json` 并回包 `{ok}` → 服务端经下发链触发 `self.pomodoro.start`/`stop`（DEC-12c）→ 设备本地状态机跑专注/休息阶段、独立全屏 app 状态屏显倒计时/阶段/轮次（DEC-12d）→ 阶段结束设备提醒 + 经 app WS 上行 `evt:pomodoro` 帧（AC-46） ｜ [← 20261102_moecat-remind · 第 5 轮新增]
- 真实依赖：QEMU 真实固件 + 真实 littlefs + 真实 `self.pomodoro.*` 工具 + 真实阶段状态机；服务端侧以 MCP 消息桩直连固件 WebSocket，不桩固件任何一层。
- 断言（6 条）：① 三个 `self.pomodoro.*` 工具已注册且 `config` 落盘后回包 `{ok}` ② `config` 参数（focus/rest/rounds）正确写入本地配置副本（DM-7.2）③ `start` 驱动设备进入番茄钟运行态、屏显倒计时/阶段/轮次（DEC-12d，AC-45）④ 阶段切换（专注→休息、休息→下一轮）本地推算正确、阶段结束设备提醒（铃声/表情）（AC-45）⑤ `stop` 终止运行态（DEC-12c）⑥ 阶段变化/结束经 app WS 上行 `evt:pomodoro` 帧（含 phase/round/remaining），上行失败不影响本地运行（AC-46）。
- 为什么单元测试抓不到：工具、配置存储、阶段状态机、屏显、上行帧各自单测都绿，但「config→运行→阶段切换→结束提醒→上行帧」的闭环只有 QEMU 真实固件串起来才知道。
- 装配同构声明：须以 QEMU 跑真实固件镜像（与交付同源构建），不得用宿主桩替身；sim/桩只替换服务端网络层。
- 测试类：`PomodoroFirmwareIT`（`test/alarm/test_pomodoro_firmware_it.c`，ESP-IDF Unity，QEMU fork）——已回填：**PASS**（2026-11-14，`test/boot/run_pomodoro_it11.sh` 实跑：真实固件 UT 镜像经 `gen_qemu_flash.sh` 复用、QEMU fork `-serial file:` + UART1 端口 5592（5590–5599 纪律段，未占用 5555/5557），Unity 汇总 `45 Tests 0 Failures 0 Ignored`，其中 IT-11 六用例 `pomodoro_it_*` 全 PASS——①三工具注册+config 落盘回包 {ok}+littlefs 本体 ②config 参数（45/10/3）写入本地配置副本+非法档位拒改 ③start 真实状态机 Clock→kPomodoro 迁移（main_saved 保存）+幂等 start 重绘屏显「专注/1/4轮」 ④专注→休息（DEC-13：在线触发小智语音提醒=SendUserText 模板文案成功即语音、不再本地嘀嘀嘀/表情；上行帧 phase/round/remaining 齐）→休息→下一轮专注（round+1） ⑤stop 迁出 kPomodoro 恢复抢占前状态、空闲态 stop 幂等 ⑥上行帧 sender 捕获+出口解绑 drops+1 且本地运行照常推进；20261114 缺陷修复回归锁增补第 7 用例 `pomodoro_it_real_timer_alert`——**真实 1s 周期 esp_timer 回调路径**（经生产 Start() 拉起周期节拍、不经 ForceTickForTest）：墙钟越过专注终点后真实等待到期，断言阶段切换提醒/上行帧在真实回调上下文完成（旧实现在回调同步跑表情装载链读 littlefs + codec 阻塞写，真机栈溢出）；20261114_remind-screen-fix 增补第 8 用例 `pomodoro_it_screen_pixels`——**直读帧缓冲像素级回归锁**：①整帧像素全部落在底色↔白色文字混合带内（噪声/残留=样式错乱锁）②顶带/中带文字像素存在（布局无截断）③2.2s 后中带字形变化（倒计时每秒重绘锁——原实现在 Tick 事件分支之后才 RenderFrame，阶段未切换时直接 return，屏幕恒停 Start 首帧=用户报「倒计时不走」；且原直绘板级 display 绕过 REQ-22 显示门面，与 clock/数字人渲染管线并发写帧缓冲=「样式错乱」根因，已改经 EmoteView 事务绘制、表情持有/数字人接管态放弃本拍）。

## 4. 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做 |
| --- | --- | --- |
| （已交付·第 5 轮）番茄钟设备屏显与 `evt:pomodoro` 上报（AC-21）、自定义提醒 `self.reminder.*` 注册与设备执行（AC-27） | 第 5 轮用户裁定「三者设备端完整执行」 | 已由 IP-10 / IP-11 覆盖真实链路档 IT，本期做 |
| `xiaozhi-esp32-embedded2` / 真机扬声器物理听感与真机目视 | 硬件听感属 ⑤ 人工验收，非机器断言 | ⑤ UAT 真机执行 |
| 跨子工程 / app WS 多端变更推送同步（AC-31） | 本期仅进页拉取，无推送事件登记 | 需要多端实时一致时补推送事件登记、帧契约与真实链路档 IT |
| 跨子工程 / 语音 MCP 的 `query` / `delete` 工具 | 用户原话仅「添加」；本期只做 `self.reminder.add` | 需要语音查/删时按同模板扩展工具，复用同一 `RemindHandler` |
| `xiaozhi-esp32-mobile` / iOS 真机与原生构建 | 本环境为 Linux，iOS 构建仅 macOS 可达 | 具备 macOS + Xcode 后补 L3 目标环境验证，按 `SKIPPED(env)` 登记 |
| 真机目视与原型像素级观感 | 属 ⑤ 人工验收，非机器断言 | ⑤ UAT 人工执行 |

- **执行**：③ 阶段 C 交付闸门前实跑 `IT-1~IT-9`；mobile 用 `pnpm test -- --testPathPattern=remind/it`，server 用 `pytest tests/test_remind.py tests/test_remind_real_link_it.py -v`，固件 IT-9 用 QEMU（`gen_qemu_flash.sh` 复用镜像）跑 `test/alarm/`。
- **跳过 ≠ 通过**：IT-7 环境不满足时 `SKIPPED(env)` 并在交付报告写「跳过 N 条 + 原因」；IP-7 按缺口计，不得据此宣称外部契约已验证。
- **端口隔离（强制）**：IT-7 起服务用 `bind 0` 动态分配空闲端口，严禁占用 8000 / 8003 / 8013 / 8081；测毕关闭服务并释放端口。
- **独立测试库（强制）**：不得复用 `data/xiaozhi.db`；用临时文件库（`/tmp/<场景>.db`），迁移实跑后注入种子，结束清理。
- **数据卫生**：业务表只写测试业务键；不向主干库写任何测试数据；不写用户运行期 `data/.config.yaml`。

## 变更记录

- `20261102_moecat-remind` 集成测试设计建立（TC-CHA-01，`batchId=20261110_moecat_remind_spec_01`）：IP-1~IP-7 / IT-1~IT-7，矩阵缺口 0；IP-6 为装配链档、IP-7 为真实链路档（覆盖外部系统产出义务）；本期不做 6 项均给升级条件；状态 `pending-impl-sync`。（受影响 AC-1, AC-4~AC-6, AC-8~AC-10, AC-15~AC-20, AC-23~AC-25, AC-28~AC-30）
- `20261102_moecat-remind` [设计 第 1 轮修订 · 用户纠偏] 单表 + 语音 MCP（TC-CHA-02）：集成点矩阵增 IP-8（MCP 工具 `self.reminder.add` → 单表落库/隔离）、IT 计数 7→8；IP-4/IT-4 改「单表 `t_reminders`」、旧 `t_alarms` 并入断言；IP-5/IT-5 扩展覆盖 `reminder/save` 下发；IP-7/IT-7 落库表名改 `t_reminders`；本期不做表增「语音 MCP 的 query/delete 工具」；状态 `pending-impl-sync`。（受影响 AC-7~AC-13, AC-15, AC-16, AC-20, AC-22~AC-26, AC-28~AC-30, AC-32~AC-34）
- `20261102_moecat-remind` [设计 第 5 轮范围升级 · 用户裁定] 三种提醒设备执行（TC-CHA-03）：集成点矩阵增 IP-10（固件 `self.reminder.*` → 自定义提醒本地副本/间隔触发播报，QEMU 档）、IP-11（固件 `self.pomodoro.*` → 本地运行屏显/阶段/结束提醒/上行，QEMU 档），IT 计数 8→11；IP-5 扩为 `pomodoro/save` 与三种 `self.*` 下行、断言新增「番茄钟下行 + 提醒不再静默降级」；本期不做表两项（番茄钟屏显/上报、自定义提醒执行）收口为「第 5 轮已交付」；状态 `pending-impl-sync`。（受影响 AC-21, AC-27, AC-41~AC-46, IP-1~IP-11 矩阵缺口 0）
- `20261102_moecat-remind` [设计 第 2 轮修订 · 用户纠偏] 编辑器弹层改导航子屏（TC-CHA-03，`batchId=20261112_moecat_remind_editor_page_01`）：IP-1 耦合改「注册表含 `RemindEditor` + 导航 params 逐跳」；IT-1 链路断言⑥⑦由「弹层回填/取消弹层」改「编辑页读导航 params 回填 / 取消返回后无残留」；装配同构声明改「经 `navigateTo` 跳转，不得直喂 props」；矩阵缺口仍为 0；状态 `pending-impl-sync`。（受影响 AC-10, AC-11, AC-24, AC-25, AC-28）
- `20261102_moecat-remind` [设计 第 4 轮修订 · 扩范围] 固件 QEMU 档（TC-CHA-04）：集成点矩阵增 IP-9（服务端下发链 ↔ 固件 `self.alarm.*` ↔ littlefs 副本 ↔ RTC 排程 ↔ `kAlarmRinging` 响铃）、IT 计数 8→9（`AlarmFirmwareIT`，8 条断言覆盖 AC-35~39 + DM-7 元数据）；本期不做表改写（闹钟响铃升级为 IT-9 承接；保留番茄钟屏显、`self.reminder.*` 注册与 TTS 播报、真机听感三项不做）；执行口径补固件 QEMU 跑法；矩阵缺口仍为 0；状态 `pending-impl-sync`。（受影响 AC-14, AC-35, AC-36, AC-37, AC-38, AC-39, AC-40）
- `20261102_moecat-remind` [设计 第 7 轮提示词角色设定化 + 在线循环叫床 · 用户裁定] （TC-CHA-06，`batchId=20261130_remind-voice-loop`）：IT-9 新增断言⑨⑩（在线循环叫床 15s 重发节奏 / 5 分钟上限 / 唤醒词·触摸判停 / 失败回退离线响铃，AC-47）；IP-9 耦合描述扩「在线循环叫床」；IT-10⑥ / IT-11④ 涉及的模板文案口径随 DEC-14 角色设定化更新（断言结构不变——仍断言在线走 SendUserText / 离线嘀嘀嘀回退）；IT-1~IT-8、IT-10、IT-11 编号与矩阵缺口 0 不变；断言⑨⑩的实跑结论随本轮阶段 B 回填。状态 `pending-impl-sync`。（受影响 AC-37, AC-47；IT-9）
- `20261102_moecat-remind` [设计 第 6 轮播报形态升级 · 用户裁定] （TC-CHA-05，`batchId=20261114_remind-voice_fix`）：DEC-13 断言适配——IT-9④ 到点提示音由「铃声 meow」改「统一嘀嘀嘀 kToneBeep（`sound` 转扩展位）」；IT-10⑥ 改「在线触发小智语音提醒（模板包装 content、notify_sends+1、不再离线播报）/ 离线嘀嘀嘀 + 屏显文字」双路径；IT-11④ 阶段结束改「在线触发小智人文关怀语音提醒（SendUserText 模板成功即语音、不再本地嘀嘀嘀/表情）」，并保留离线回退与 `evt:pomodoro` 上行帧断言；IP-1~IP-11 与 IT-1~IT-11 编号、矩阵缺口 0 不变；三条「测试类：PASS」行的日期/用例数为上一轮实跑留档，DEC-13 断言的 QEMU 实跑结论由本轮阶段 B 统一回填；状态 `done`（2026-11-14 第 6 轮交付：QEMU 全量 UT 二进制 53 Tests 0 Failures 0 Ignored，IT-9/10/11 三组用例全 PASS）。（受影响 AC-27, AC-37, AC-42, AC-45；IT-9/IT-10/IT-11）
