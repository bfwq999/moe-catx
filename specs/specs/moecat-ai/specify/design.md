# 设计：moecat-ai（服务端按需拉取 → 响应回填 · 设备状态三端链路）

## 20261128_ai-settings-switch-timeout 增量：重连窗口旧连接失效根治（取证后定稿）

- **结论**（一处核心改动；对外契约 / 移动端 / DB / WS 保活 / byebye 零变更）：
  - **核心：`WebSocketServer.register_connection`（`core/websocket_server.py`）注册新连接时，把同 device_id 的旧连接 `mark_suspect()`**（复用既有 suspect 判据，120s 冷却）。锁内收集同 device_id 旧连接快照，append 新连接后**锁外 await** 逐个标记（避免与 `_connections_lock` 死锁）。不改 `ready`、不关 WS、不删连接索引、不触发设备重连；不同 device_id 的连接不受影响（AC-37/AC-40）。
  - **为何生效**：`select_device_connection`（`base_handler.py:83-101`）倒序遍历已跳过 `is_suspect()` 的连接；旧连接被 suspect 后，新连接未 ready 时不再回退选中旧连接 → 返回 `None` → 端点立即 `SERVER_ERROR`（AC-38），不再对残留旧连接发工具调用等 30s。已发出的 `call_mcp_tool` 不因连接注销而取消是既有行为，本需求从源头避免选错连接，不改该行为。
- **理由（取证后）**：诊断埋点实测 18:08:49 新连接 ready、18:08:58 旧连接注销、18:09:11/13 两次超时（请求发起 18:08:41/43）——证明请求选中了残留旧连接。早期推测的 `set-ready` 后移 / 独立 `settings_ready` 标志 / `set-default` 失效连接 / 保活阈值调整 / byebye 语义改动均已证伪并作废。
- **落点**：`core/websocket_server.py`（`register_connection` 一处）、`tests/test_ai_settings.py`（`TestRegisterInvalidatesStaleConn` 3 例 + 既有 `TestStaleConnectionGuard` 回归）。`mcp_client.py` / `mcp_handler.py` / `base_handler.py` / `device_handler.py` / 固件 / 移动端本需求零改动。
- **验证**：`test_ai_settings.py` 全量 59 例通过（含新增 3 例与 AC-38 集成判据）；`test_ws_serve_keepalive.py` + `test_moecat_home_conn_lifecycle_it.py` 4 例回归通过；`py_compile` 通过。
- **基线符合性**：服务端 `AGENTS.md`——async/await 优先（锁外 await）、DB 演进纯 SQL 迁移；本需求**零 DB 演进**、零 vp-config、零新依赖，suspect 为既有运行时量（TBL-2 零存储红线维持）。三子工程均无 CB-n 小节，按 I-5 只核工程特有条款，不阻塞。
- **本期不做（升级条件）**：① 移动端多处触发合并（focus + 在线沿）；② 首页在线判据 UI 表达统一；③ 已发 `call_mcp_tool` 随连接注销而取消（需改 call_mcp_tool 生命周期，另立需求）；④ WS 保活阈值与 byebye 语义（两端已符合"保活+byebye 不关连接"，无需改）。
- **变更记录**：`20261128_ai-settings-switch-timeout/D-CHA-11`｜状态 `synced`（取证后定稿，实测已验）｜方向：用户缺陷报告→设计｜batchId `20261128_switch-timeout-b1`｜对端需求份：F-13 / AC-37~AC-41 / INV-7（F-CHA-10）；对端接口份：API-CHA-09；对端测试设计：TC-CHA-10。

## 20261115_ai-switch-recover 增量：设备切换后可达性随设备重算

- **结论**（三点，均仅移动端，服务端与设备端零改动；**已按用户 2026-11-16「按推荐全部裁定」冻结**）：
  1. **切换复位**：ai 域登记 `devices` 台账镜像 `currentId` 变化订阅恰 1 处（模块级 `store.subscribe('devices', …)`，沿 comm 机制层同款订阅先例）——`currentId` 变化时经既有唯一写入口 `writeAiSettings` 整分区复位为初始态（四值 `undefined` + `reachable=false`），呈未知态 + 只读视觉；复位是清除态、零造值（INV-3 口径已扩）。
  2. **逐设备在线沿**：收集器（`startAiOnlineRecoverCollector`）的沿记忆由跨设备模块级单值改为**按帧 `d.deviceId` 逐设备记忆**（模块级 Map，设备量级个位数无淘汰）——B 首帧 `online:true` 对该设备必构成沿，A 的记忆不抑制 B 的触发；帧归属过滤已在 comm 机制层完成，本域仍只读消费、不解析 `online`/`deviceId` 以外字段。
  3. **回放可见（机制层，落 `moecat-app`）**：comm 竞态回放合入暂存帧后**补派发帧监听器恰 1 次**（帧内容与暂存帧一致）——使回放帧与正常到达路径完全同构，AI 收集器经既有在线沿判定自然触发重取，AI 域零新增消费面。
- **理由**：真机缺陷「切换到在线设备后首页在线、AI 页仍只读」三因叠加：`reachable` 不随切换复位（旧失败态残留）、沿记忆跨设备共享单值（A 离线沿丢失时 B 的沿不触发）、回放帧对帧监听器不可见。复位保证切换瞬间如实表达未知态；逐设备沿保证切换后必然有一次重取机会；回放派发补齐竞态窗口（B 快照先于镜像更新到达的场景）——三面合起来覆盖"切换后恢复"的全部到达路径。
- **落点**：`src/moecat/ai/events.ts`（沿记忆 Map 化）、`src/moecat/ai/` 域内新增镜像订阅装配（复位）、`src/moecat/comm/comm.ts`（回放后补派发，机制层变更归 `moecat-app`）；`integration-test.md` IP-11 / IT-11；`data-model.md` TBL-3 写入来源注记。
- **本期不做（升级条件）**：服务端可达判据（MCP 就绪）与首页在线判据（WS 连接存在）口径分裂不修——若修复后仍现"稳定只读"，以现场日志另立服务端需求（沿 20261111 增量同口径）。
- **变更记录**：`20261115_ai-switch-recover/D-CHA-03`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→设计｜batchId `20261115_ai-switch-b1`｜对端需求份：F-10 扩写 / AC-31~AC-33（F-CHA-01）；对端机制份：`moecat-app/specify/design.md`（D-CHA-04）。

## 20261111_device-switch-online 增量：上线事件驱动恢复

- **结论**：AI 域登记 `state` 事件只读消费（改 INV-5「本域零推送事件登记」），订阅 `device` 分区 `online`；当前默认设备在线沿（首次 true 或 false→true）触发恰 1 次既有 `fetchAiSettings()`，聚合成功才由既有 `applyAiResponse` 置 `reachable=true` 并恢复可编辑。
- **理由**：既有 `useFocusEffect` 只在聚焦时重取，底部 Tab 常驻不重挂；设备后上线只推 `device.online`，而 AI 域零推送消费 → 失败态永久只读。不按 `device.online` 直接放开 `disabled`（在线 ≠ 设备读取工具就绪），保持 AC-23「不可达不造值」。
- **落点**：`xiaozhi-esp32-mobile-ui.md` 本需求增量、`integration-test.md` IP-10 / IT-10；`data-model.md` TBL-3 的 `aiSettings.reachable` 语义零变更；服务端、设备端与五端点契约零改动。
- **本期不做（升级条件）**：`mcp_client` 未就绪窗口、移动端 5s ↔ 服务端 30s×3 超时倒挂、设备标识归一化（先取现场日志，另立需求）；POST 失败轻提示在恢复后不自动清除（既有行为，非本需求范围）。
- **变更记录**：`20261111_device-switch-online/D-CHA-15`｜状态 `done`｜方向：用户纠偏→设计｜batchId `20261111_switch-b1`｜对端需求份：F-10 / AC-28~AC-30（F-CHA-14）。

> 公共主纲，只写「方案之纲 + 设计思想」；接口 / 状态 / 界面 / 测试契约分别下沉到一份 `-api.md`（`xiaozhi-esp32-server`；**设备端零改动**——契约已由 `sound-volume` / `screen-brightness` / `ambient-light` 各自的 `xiaozhi-esp32-embedded2-api.md` 交付，见 D-CHA-04 与 CHK-2 闭环）、`data-model.md`、`xiaozhi-esp32-mobile-ui.md`、`integration-test.md`，本份一律引用、不重复定义。
> **移动端不设 `-api.md`**（用户 2026-11-05 纠偏）：`xiaozhi-esp32-mobile` 是前端子工程，`-api.md` 按 `specify/SKILL.md` 步骤 5 属后端接口契约；上行端点在 `xiaozhi-esp32-server-api.md` API-1、分区与响应载荷在 `data-model.md` TBL-3 / TBL-4、统一请求封装 / 状态中心机制在 `moecat-app/specify/`，原 `xiaozhi-esp32-mobile-api.md` 整份删除、内容不迁移（编排见 §1、判据见 `spec.md` AC、逐跳见 `-ui.md` §4、装配断言见 `integration-test.md` IP-4 / IP-5）。
> **状态**：**frozen（契约冻结 2026-11-07；闭环轮 D-CHA-05 按 CHK-3「主动拉取」/CHK-7「进页请求」改写链路口径，设计出口卡点已过、进 ③ IMPLEMENT）**；⑤ 验收纠偏回流轮（2026-11-07，D-CHA-08）：呈现层原型保真与只读视觉口径调整，架构 / 三端契约 / 数据流零变更。
> **基线符合性：通过**（2026-11-05 核对，闭环轮复核维持）。三个目标子工程 `AGENTS.md` 均**无「跨工程基线」小节 / 小节为空**，按 constitution I-5 只核对工程特有条款与 `docs/` 的 `MUST`，不阻塞、不新建独立宪法文件；逐条结论见 §4。

## SPEC 增量日志

- `20261128_ai-settings-switch-timeout/D-CHA-11`｜状态 `synced`｜方向：用户缺陷报告→设计（取证后定稿）｜batchId `20261128_switch-timeout-b1`｜变更项：顶部增量节重写为一处核心改动——`register_connection` 注册同 device_id 新连接时把旧连接 mark_suspect（锁外 await），早期 set-ready 后移 / 独立标志 / set-default 失效 / 保活阈值方案作废｜原因：诊断埋点实测根因＝重连窗口选中残留旧连接，非推测的就绪窗口/保活/byebye｜对端同步：`spec.md`（F-CHA-10 定稿）、`xiaozhi-esp32-server-api.md`（API-CHA-09）、`integration-test.md`（TC-CHA-10）、`loop-state.json`。

- `20261115_ai-switch-recover/D-CHA-03`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→设计｜batchId `20261115_ai-switch-b1`｜变更项：顶部新增本需求增量节（切换复位 / 逐设备在线沿 / 回放可见三点结论）、§7 实现偏差零变更、§8 变更记录零新增（增量节自带记录）｜原因：用户报「切换在线设备后 AI 页仍只读」，F-10 未覆盖切换场景｜对端同步：`spec.md`（F-CHA-01）、`data-model.md`（DM-CHA-05）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-06）、`integration-test.md`（TC-CHA-07）、`moecat-app` 设计份（D-CHA-04）。

- `D-CHA-02`｜状态 `synced`｜方向：需求→设计（用户纠偏回流）｜变更项：§1 结论 1~9 / §2 技术上下文 / §3 Project Structure 三端目录树 / §4 基线符合性 / §6 依赖缺口｜原因：用户 2026-11-05 纠正三端链路与「设备状态只在设备端存储」，首轮设计只覆盖移动端｜对端同步：`spec.md`（F-CHA-01）、`data-model.md`（DM-CHA-03）、两份 `-api.md`（API-CHA-04）、`-ui.md`（UI-CHA-05）、`integration-test.md`（TC-CHA-06）。

- `D-CHA-02`｜状态 `synced`｜方向：需求→设计（用户纠偏回流）｜变更项：§1 结论 1~9 / §2 技术上下文 / §3 Project Structure 三端目录树 / §4 基线符合性 / §6 依赖缺口｜原因：用户 2026-11-05 纠正三端链路与「设备状态只在设备端存储」，首轮设计只覆盖移动端｜对端同步：`spec.md`（F-CHA-01）、`data-model.md`（DM-CHA-03）、两份 `-api.md`（API-CHA-04）、`-ui.md`（UI-CHA-05）、`integration-test.md`（TC-CHA-06）。
- `D-CHA-03`｜状态 `synced`｜方向：用户纠偏→设计（设计份结构）｜变更项：header 份数口径 + 移动端不设 `-api.md` 声明｜原因：用户 2026-11-05 指出「移动端不需要 api 设计，只要 ui 设计」｜对端同步：`spec.md`（F-CHA-02）、各设计份引用改指、`.loop-state.json`、`changes.md`。**AC 零变更、CHK/DEC 零变更、集成点矩阵缺口仍为 0、零代码改动**。
- `D-CHA-04`｜状态 `synced`｜方向：用户纠偏→设计（设计份结构）｜变更项：header 份数口径 + 删除 `xiaozhi-esp32-embedded2-api.md` 整份｜原因：用户 2026-11-06 指出「设备端这块逻辑已经分散到独立的 spec 了，这边不需要写了」——`20261106_split-device-settings` 已把音量 / 亮度 / 氛围灯拆成独立组件并各自落 `xiaozhi-esp32-embedded2-api.md`｜处置：删除整份、内容不迁移，设备端工具名 / 参数 / 失败语义 / NVS 键以各独立组件 embedded2 份为单点真源｜对端同步：`xiaozhi-esp32-server-api.md` header / API-1 / API-3 / §6、`quickstart.md` header、`.loop-state.json`、`changes.md`。**AC 零变更、CHK/DEC 零变更、集成点矩阵缺口仍为 0、零代码改动**。
- `D-CHA-05`｜状态 `pending-impl-sync`｜方向：用户答复闭环→设计（2026-11-07 卡点闭环轮）｜变更项：§1 一句话 / 结论 2~4 / 结论 9 / 数据流主干 / 被否项、§3 三端目录树、§6 依赖缺口表、§8 变更记录｜原因：CHK-3「主动拉取」、CHK-7「进入页面就主动请求设备数值」、CHK-1/CHK-6「离线只读」、CHK-2 已拍板拆分聚合口径、DEC-3 推荐采纳｜处置：链路改「服务端按需拉取 + 响应回填」——设备端不主动上报、无推送帧、无 app 推送桥；新增 GET 聚合端点；set 端点等待设备回包返回确认值；设备端零改动；`moecat_home_forward.py` 既有 app WS 通道本组件零改动｜对端同步：`spec.md`（F-CHA-03）、`data-model.md`（DM-CHA-05）、`xiaozhi-esp32-server-api.md`（API-CHA-05）、`-ui.md`（UI-CHA-06）、`integration-test.md`（TC-CHA-07）、`checklists.md` 闭环删节、`.loop-state.json`、`changes.md`。

- `D-CHA-08`｜状态 `synced`｜方向：用户验收纠偏→设计（2026-11-07 ⑤ 验收轮）｜变更项：§7 D-IMP-3 加载期呈现口径（去掉 `ai.offline` 提示、改只读视觉）、§8 变更记录；§1~§6 架构 / 数据流 / 三端目录树 / 依赖缺口**零变更**｜原因：用户拍板「按推荐全量对齐」——原型几何对齐与进度条手势坐标修复均属**呈现层实现保真**，离线/未绑定态由「文案 + disabled」改「降透明度 + disabled 的纯视觉只读」属呈现口径调整，不触端点契约、不触三端链路、不触 `TBL-3`/`TBL-4`｜处置：`ai` 域组新增尺寸/只读令牌（不改全局 `radius`/`space`/`fontSize`，避免连带 home/login/sleep）；文案键 `ai.offline` 从登记处与 locales 删除；集成点矩阵缺口维持 0，IP-5 断言口径同步改写｜对端同步：`spec.md`（F-CHA-05）、`-ui.md`（UI-CHA-08）、`integration-test.md`（TC-CHA-08）、`checklists.md`、`tasks.md`、`.loop-state.json`、`changes.md`。

## 1. 技术方案总览与设计思想

**一句话**：设备端是四类设置项的唯一真源（独立组件交付的 NVS 键与 MCP 工具，本组件零改动）；服务端只做「请求 ↔ 设备工具调用」的按需转写——取值由移动端进屏触发逐项拉取、设置等待设备回包返回确认值——零状态留存；移动端只呈现由服务端响应 `data` 回填的值，不乐观更新、不轮询、无推送帧。

- **结论 1（状态归属）**：状态只落在设备端 NVS（TBL-1，独立组件交付的 `volume` / `screen_brightness` / `ambient_light_r|g|b` 键）。服务端零表、零列、零迁移、零缓存（TBL-2），移动端 `aiSettings` 为不持久化的呈现镜像（TBL-3）。理由：用户口径「设备状态不在服务端存储，只在设备端存储」；服务端既有 `t_devices.current_*` 落库先例明确不沿用，避免第二真源。
- **结论 2（取值来源，CHK-7 用户答复）**：**移动端进入 AI 设置屏即发一次 `GET /xiaozhi/ai/settings`**；服务端向该用户默认设备逐项调用读取工具、聚合三值即时返回。服务端不缓存、不补发；移动端重进屏即重新取值。原「app 连接认证后服务端请求快照」触发点作废（进屏触发更直接，CHK-7）。
- **结论 3（设备上行＝拉取，无主动上报，CHK-3 用户答复）**：设备端**不主动上报**任何设置状态；服务端经既有 MCP 请求-响应机制（`call_mcp_tool`）按需拉取。**无 `notifications/settings-changed`、无推送帧、无 `mcp_handler.py` 分发改动**；`moecat_home_forward.py` 既有 app WS 通道本组件零改动。理由：用户拍板「主动拉取」；两侧都不需要新增分发分支，破坏面最小。
- **结论 4（下行设置命令）**：移动端 4 个上行 set 端点经统一请求封装发出；服务端按用户解析默认设备、解析在线连接、下发一条设备侧写入工具调用、**等待设备回包**并把确认值解析进统一响应体返回。屏值由应答确认值驱动（无乐观更新）；设备不可达 / 回包错误 / 超时统一转 `SERVER_ERROR` 失败态（CHK-8 不新增错误码）。
- **结论 5（时序与顺序）**：同一设备通道内 MCP 请求-响应天然一一对应；本期单设备口径下不引入额外序号/去重机制，连续变更以「最后一次设备确认值」收敛（AC-3 / AC-20）。
- **结论 6（单设备口径）**：服务端只解析**默认设备**并只取值 / 下发于它（INV-4，CHK-4 采推荐）；无推送帧故无 `deviceId` 过滤面。多设备分桶另立需求，不在本期扩分区维度。
- **结论 7（机制消费，零机制改动）**：统一请求封装（含 120ms 同键合并）、状态中心、`t()` / `tokens` 一律引 `moecat-app`；本组件只登记 `aiSettings` 分区与 `ai.*` 文案域，**零推送事件登记**；机制代码零改动（INV-5）。
- **结论 8（本期不做边界）**：亮度 / RGB / 方言的**硬件生效**与**方言设备端存储**本期不做（设备端取证：亮度 / RGB 存取已交付但无硬件生效；方言无工具无键，归批 3）；在 `spec.md` 的 AC-8 / AC-10 / INV-6 就地标「部分不做 + 升级条件」，不静默留缺口。方言 set 端点为骨架（校验 + 受理回显，不转发设备）。
- **结论 9（依赖现状，闭环轮更新）**：原「moecat-app app 侧 WS 通道代码未落地」缺口已消解——该通道已由 `20261104_moecat-server-channel` 落地（`app_ws_handler.py` + `moecat_home_forward.py`）；但拉取口径下**本组件不消费推送通道**（无事件登记、无扇出），通道仅作为既有机制存在。设备端三工具已由 `20261106_split-device-settings` 批 1 交付并有 host 测试，集成测试以桩回放其真实回包文本格式消费契约。

**数据流主干**（两条，均由移动端请求发起）

- 设置：移动端常规事件 → 统一请求封装 → `POST /xiaozhi/ai/settings/<x>` → 服务端转写设备写入工具调用并等待回包 → 设备端写 NVS 并回传确认值 → 服务端解析确认值进统一响应体 → 移动端校验后写入 `aiSettings` → 屏。
- 取值：移动端进屏 → `GET /xiaozhi/ai/settings` → 服务端逐项调用读取工具（volume → brightness → ambient）→ 聚合三值进统一响应体 → 移动端由未知态切到设备真值。

**被否项**

| 被否方案 | 否决理由 |
|---|---|
| 设备端主动上报（notification）+ 服务端转写推送帧 | CHK-3 用户拍板「主动拉取」；两侧都省掉分发分支，且无帧则无需 app 推送消费面 |
| 服务端进程内缓存最新一帧供重进屏取值 | 与「设备状态不在服务端存储」口径冲突，形成第二真源；改由进屏按需拉取 |
| 移动端定时轮询 | 与按需拉取重复且引入无谓请求量（INV-2）；进屏触发 + 设置应答已覆盖 |
| 移动端乐观更新滑块 | 页面自造设备事实，违反 INV-3；设备确认值可能与意图不一致 |
| 服务端自建 app 侧 WS 通道 | 重复造已落地机制；拉取口径下本组件根本不需要推送通道 |
| 四合一设备工具 `device.set_settings` | 设备端契约已由独立组件以 per-field 工具交付（D-CHA-04 / CHK-2），不推翻已交付契约 |

## 2. 技术上下文

| 端 | 语言 / 运行时 | 复用依赖 | 测试框架 | 约束与规模 |
|---|---|---|---|---|
| `xiaozhi-esp32-embedded2` | C++ / ESP-IDF v6.0.2，目标 `esp32s3` | （零改动）既有 `sound_volume` / `screen_brightness` / `ambient_light` 模块与 6 个 MCP 工具 | host 纯逻辑（gcc + Unity + CTest，已交付） | 本组件**零设备端任务**；集成测试以桩回放其回包文本格式 |
| `xiaozhi-esp32-server` | Python 3.10 / aiohttp / websockets 14.2 | `core/http_server.py` 路由、`core/api/base_handler.py` 响应辅助、`core/providers/tools/device_mcp/mcp_handler.py::call_mcp_tool`、`volume_fetch.py` 范式、`core/user/device.py` 绑定设备、JWT 中间件 | pytest（sqlite 临时库 + 桩装配，沿 `test_device_volume_fetch.py` 先例） | 5 个 HTTP 端点 + 1 个取值/写入聚合模块；零 DB 变更、零新依赖、零通知分发改动 |
| `xiaozhi-esp32-mobile` | React Native 0.86 / React 19.2.3 / TypeScript，iOS·Android·Web 三端同码 | `src/moecat/comm`（统一请求封装含 120ms 同键合并 / sim 通道）、`src/moecat/store`（状态中心）、`src/moecat/i18n`、`src/moecat/theme`、`src/moecat/nav`（注册表） | Jest（`@react-native/jest-preset`）、`tsc --noEmit`、ESLint | 1 个主屏 `AI`（注册表占位行替换）、1 个分区、7 个方言枚举、`ai.*` 文案域、自绘滑块 |

## 3. Project Structure（源码目录结构，细化到文件）

> 三处子工程 ID 一致；目录形态逐端遵守其 `AGENTS.md`。标注 `[新增]` / `[修改]` / `[复用不动]` / `[零改动]`。

### 3.1 `xiaozhi-esp32-embedded2`（**零改动**，D-CHA-04 / CHK-2 已拍板口径）

```
main/
├── sound_volume/        [零改动] 独立组件批1交付（device.get/set_volume + volume 键）
├── screen_brightness/   [零改动] 独立组件批1交付（device.get/set_brightness + screen_brightness 键）
└── ambient_light/       [零改动] 独立组件批1交付（device.get/set_ambient_light + 三键；批 B3 单值口径未冻结、不随本批动）
```

> 集成测试消费方式：设备连接桩回放已交付工具的真实回包文本格式（`"60"` / `"100 (default)"` / `"10,20,30"`），见 `integration-test.md` §1。

### 3.2 `xiaozhi-esp32-server`（`core/api` HTTP handler、`core/providers` 设备调用）

```
core/
├── api/ai_settings_handler.py                 [新增] 5 个上行端点：鉴权→参数校验→默认设备→工具调用→统一响应体
├── providers/tools/device_mcp/ai_settings_fetch.py [新增] 读取聚合与单项写入、回包文本解析（沿 volume_fetch.py 范式）
├── providers/tools/device_mcp/volume_fetch.py [复用不动] 既有音量取数范式
├── providers/tools/device_mcp/mcp_handler.py  [复用不动] call_mcp_tool 请求-响应机制零改动（无 notification 分支新增）
├── api/moecat_home_forward.py                 [复用不动] app WS 通道零改动（拉取口径不消费）
├── user/models.py                             [复用不动] 零字段变更
├── user/device.py                             [复用不动] 复用绑定设备列表
├── http_server.py                             [修改] 注册 5 条路由
└── websocket_server.py                        [复用不动] 设备通道零改动
sql/{migrations/,schema.sql}                   [复用不动] 零新增迁移
tests/test_ai_settings.py                      [新增] 端点 / 聚合 / 零存储测试（含 *IT 用例组）
```

### 3.3 `xiaozhi-esp32-mobile`（`src/moecat/<域>/` 域目录）

```
src/moecat/
├── ai/
│   ├── AIScreen.tsx              [新增] AI 设置屏（进屏取值触发 + 分组编排）
│   ├── controls/SettingSlider.tsx [新增] 自绘单值滑块（音量/亮度复用）
│   ├── controls/RgbSliders.tsx   [新增] 三通道滑块组（合成单次请求）
│   ├── controls/DialectCards.tsx [新增] 方言 7 卡 / 非中文提示卡分支
│   ├── state.ts                  [新增] aiSettings 分区注册 + 唯一写入口（TBL-3）
│   ├── events.ts                 [新增] 聚合取值请求与响应校验回填（TBL-4）
│   ├── dialects.ts               [新增] 7 项方言枚举常量（data-model.md §4）
│   ├── i18n-entries.ts           [新增] ai.* 文案键登记
│   └── index.ts                  [新增] 域装配导出（幂等 assembleAi）
├── nav/registry.ts               [修改] AI 占位行 component 换 AIScreen（仅此一处）
├── comm/registry.ts              [复用不动] 零推送事件登记（拉取口径）
├── store/slices.ts               [复用不动] 分区注册归域内（沿 sleep 域先例）
├── i18n/schema.ts                [修改] ai 键集联合追加
├── i18n/locales/{zh,en}.ts       [修改] ai.* 键值补全
└── theme/                        [复用不动] 令牌取值
__tests__/ai/                     [新增] AC 派生单测与 *IT
```

## 4. 基线符合性门禁（逐工程特有条款核对）

| 子工程 | 核对的 `AGENTS.md` / `docs/` 条款 | 结论 |
|---|---|---|
| `xiaozhi-esp32-embedded2` | 依赖方向 `main → board_<x> → framework`；框架零业务语义；功能模块独立建目录；事件 `(base,id)` 两级 | 通过：**本组件零设备端改动**；消费的既有模块符合其交付时基线核对 |
| `xiaozhi-esp32-server` | 异步优先（async/await）；配置驱动、provider 可插拔；HTTP handler 落 `core/api/`；loguru 打标签；**DB 演进走纯 SQL 迁移、禁手工 DDL、`models.py`/迁移/`schema.sql` 三处同步** | 通过：新端点与聚合均为 async；落点沿用 `core/api/` + `core/providers/`；**本期零 DB 演进**，三处零改动；复用既有 `t_devices` 只查询不扩列 |
| `xiaozhi-esp32-mobile` | 三端同码、TS；样式用内联 `StyleSheet` + `tokens`；Moe-Cat 新链路统一封装在 `src/moecat/comm`；测试 Jest 落 `__tests__/`；新增页面只登记注册表一行 + 页面文件、不得改通信层或令牌表；文案经 `t()`、色值经 `tokens`、上行只经 `comm.request` | 通过：新屏落 `src/moecat/ai/` 域目录；注册表仅改 AI 行 component；文案/色值经 `t()`/`tokens`；单测落 `__tests__/ai/`；端点沿用 `/xiaozhi/` 前缀 |

> 三份 `AGENTS.md` 均无「跨工程基线（CB-n）」小节，按 I-5 属正常状态，只核工程特有条款、未因缺小节阻塞、未新建独立宪法文件。

## 5. 复杂度 / 自研举证表

| 项 | 判定 | 举证 |
|---|---|---|
| 自研基础设施（传输 / 存储 / 调度 / 序列化） | **无** | 服务端复用 aiohttp 路由、既有设备 WS 与 `call_mcp_tool` 机制；移动端复用统一请求封装与状态中心。新增的 `ai_settings_handler.py`、`ai_settings_fetch.py`、`src/moecat/ai/` 均为**业务领域模块**，非基础设施 |
| 第三方新增依赖 | **无** | 两端均零新增依赖包（移动端滑块自绘，不引 slider 库） |
| 超出简洁基线的复杂度 | 无 | 服务端 1 个领域模块 + 5 条路由，移动端 1 个域目录；链路为既有机制的转接，无新并发模型 / 无新状态机引擎 |

## 6. 依赖缺口与风险登记

| 缺口 / 风险 | 影响 | 处置 |
|---|---|---|
| ~~moecat-app app 侧 WS 推送通道代码未落地~~（已消解） | — | 已由 `20261104_moecat-server-channel` 落地；拉取口径下本组件不消费推送通道（结论 9），零缺口 |
| 设备端亮度 / RGB / 方言无硬件生效实现 | 状态闭环可交付但硬件行为不变 | `spec.md` INV-6 / AC-8 / AC-10 就地标「部分不做 + 升级条件」；升级＝板级提供统一设置接口后回本组件追加 AC |
| 设备端方言工具与持久化未实现（批 3） | dialect 无设备真源，set 端点只能骨架受理 | `spec.md` INV-6②：骨架语义（校验 + 受理回显，会话内选中态）；升级＝`20261106_split-device-settings` 批 3 落地后接通转发与聚合取值 |
| 氛围灯批 B3（RGB→单值）契约未冻结 | 本组件按现行已交付三键 RGB 契约实现；B3 落地后聚合取值与 rgb 端点需随之调整 | 消费已交付契约（D-CHA-04 单点真源原则）；B3 冻结时按其变更记录同步本组件（登记为风险，不阻塞本批） |
| 服务端既有 `current_*` 落库字段是「状态落库」先例 | 实现期易被误沿用 | `data-model.md` TBL-2 显式声明不沿用、不扩列；AC-16 以「新增列/迁移数 0」机器判定 |
| 服务端统一响应体形状在既有 handler 间不统一（部分旧 handler 为 `{success,...}`） | 新代码易抄错形状 | 新端点一律用 `_ok`/`_fail` 同形状 `{ok,code?,message?,data?}`（moecat-app 已冻结契约）；不回改旧 handler |

## 7. 实现偏差记录

实现轮（2026-11-07）回写，均为「规格没写清按最小合理实现」类，无契约偏离：

- **D-IMP-1 OPTIONS 预检路由**：任务卡只写了「5 条路由注册」，未写 OPTIONS；工程惯例为每条端点配 `web.options`（`http_server.py` 既有 41 条）——收口轮由主代理补 5 条 OPTIONS（复用 `BaseHandler.handle_options` 通用实现），补后 49→50 用例全绿复跑确认。
- **D-IMP-2 语义请求落点**：四类设置请求封装收敛在域内 `events.ts`（`requestAiVolume/Brightness/Rgb/Dialect`，路径单点），屏层事件处理器调用——沿 sleep 域先例，上行仍只经统一请求封装（AC-24 不受影响）。
- **D-IMP-3 `reachable` 初值 false 的加载期呈现**：进屏至聚合应答到达前呈「未知态 + **只读视觉**（整卡降透明度 + `accessibilityState.disabled`，**零状态文案**）」（fail-closed：在未知设备可达性前不放开编辑）；与 CHK-1/CHK-6 离线只读一致，AC-21 未知态断言不受影响（IT-4 交互用例均在聚合回填后驱动）。〔UI-CHA-08 修订：用户 2026-11-07 验收指出未绑定设备时不显示「设备离线，控件只读」提示，只做只读效果；`ai.offline` 文案键随之删除〕
- **D-IMP-4 坏载荷忽略计数**：采用域内最小计数 `getAiIgnoredCount()`（`events.ts`，测试复位辅助 `__resetAiEventsForTest`），未改 comm 机制（保持机制层零修改）。
- **D-IMP-5 氛围灯口径取证**：批 B3 已把 `ambient-light` 的 embedded2 份重写为单值亮度（未冻结），但**已交付固件**与回包格式仍为 r,g/b 三分量——按 D-CHA-04 单点真源原则（消费已交付契约）取 r,g,b 口径，B3 风险已登记 §6。
- **D-IMP-6 既有回归基线**：服务端全量 336 passed / 12 failed + 3 挂起 + 1 收集错误均为既有问题（隔离运行 + import 图零交集取证）；移动端 7 skipped 为既有条件跳过、lint 208 errors 为旧屏既有——本需求零新增失败/错误。

## 8. 变更记录

- `20261102_moecat-ai` ⑤ 用户验收纠偏回流（2026-11-07，D-CHA-08）：用户指出「AI 页没完全按界面来、进度条乱」「未绑定设备不要离线只读提示，做成只读效果」，拍板「按推荐全量对齐」。§7 D-IMP-3 加载期呈现由「未知态 + 只读 + `ai.offline` 提示」改为「未知态 + 只读视觉（降透明度 + disabled）+ 零状态文案」；方案之纲 / 数据流 / 三端目录树 / 依赖缺口 / 端点与分区契约零变更；原型几何对齐与手势坐标修复属呈现层实现保真，尺寸取值落 `ai` 域组令牌（全局令牌不动）。对端同步 F-CHA-05 / UI-CHA-08 / TC-CHA-08。

- `20261102_moecat-ai` 闭环轮（2026-11-07，D-CHA-05）：链路改「服务端按需拉取 + 响应回填」（CHK-3/CHK-7 用户答复）；§1 一句话 / 结论 2~4 / 结论 9 / 数据流 / 被否项、§2 测试框架现状、§3 三端目录树（设备端零改动、服务端无推送桥、移动端域内注册）、§4 复核、§6 缺口表（app 通道缺口消解、新增方言批 3 与氛围灯 B3 风险）改写；契约冻结、进 ③ IMPLEMENT。
- `20261102_moecat-ai` 用户纠偏（2026-11-06）：删除 `xiaozhi-esp32-embedded2-api.md` 整份、内容不迁移；设备端契约归独立组件。（D-CHA-04）
- `20261102_moecat-ai` 用户纠偏（2026-11-05）：移动端不设 `-api.md`；header 与各引用改指；零代码改动。（D-CHA-03）
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05，用户拍板「按推荐口径重做」）：由「只写移动端」扩为三端链路；新增结论 1~9、被否项表、数据流主干、三端 Project Structure、三工程基线符合性核对、依赖缺口登记。（D-CHA-02，受影响 AC-1~AC-27）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅移动端设计；该轮产物已按上条整份重做，历史看 git。

## 20261121_ai-settings-relocate 设计增量（SPEC 步骤 4 · CHK 待裁定）

- **D-CHA-09**：新增"聊天输出语言"能力设计——语言卡组（2 卡，`{id,name,icon}` 来自 `GET /xiaozhi/ai/languages`）、设置链路（移动端→服务端→`device.set_language`→NVS→确认值回填）、按设备渲染 `{{language}}`（服务端侧，本组件只引用契约）；原方言骨架端点与 7 方言图从设计中移除。
- **D-CHA-10**：AI 页新增角色卡（跳角色选择屏 detail 模式 + 绑定 + 刷新镜像）与唤醒词卡（复用详情屏选择弹层 + 设备更新接口）；两卡与既有音量/亮度/氛围灯/语言卡并列，离线态统一只读视觉。
- 设备端 NVS 键与 MCP 工具的设备侧设计归 `xiaozhi-service` embedded2-api §1.25（本组件 earlier 已删 embedded2 份，不重建）。关联 AC-10~12、AC-34~36。
