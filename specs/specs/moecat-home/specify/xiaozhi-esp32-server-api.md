# 接口设计：xiaozhi-esp32-server 子工程（moecat-home · 设备事实受理与 app 推送）

## 20261111_device-switch-online 增量 · API-5 切换默认设备后快照重发

- **用途**：`POST /xiaozhi/device/set-default` 成功后，除既有统一响应体外，向该用户 app 连接重推**新默认设备**的一帧 `state` 快照（服务端契约副作用；`set-default` 端点定义仍归 `moecat-device` server 份）。
- **入参 / 出参**：对外零新增字段；内部钩子输入 = 新默认设备 `device_id` + 当前 `user_id`，经既有 `snapshot_state(device_id)` 单点。
- **错误·失败语义**：切换失败（无绑定 / 参数非法 / DB 异常）零推送；`snapshot_state` 对未绑定设备返回 0 帧，不影响切换成功响应体；不新增错误码、不新增路由。
- **处理逻辑**：① 既有校验与 `is_default` 落库提交 → ② `await snapshot_state(new_device_id)`（恰 1 次）→ ③ 从进程内缓存读该设备已知 `online` / `battery` / `charging` / `mood` 与 `bound` 组帧（无缓存时 `online` 由连接表现算）→ ④ 推给该用户全部 app 连接。
- **兼容策略**：`push_user_snapshot(user_id)` 设备 id 列表按 `is_default` 降序排列，保证末帧为当前默认设备；保留「按用户推全部绑定设备、一帧一事件」冻结口径（`moecat-app` server 份 §3.4 同步登记）。
- **覆盖 AC**：AC-41、AC-43。
- **变更记录**：`20261111_device-switch-online/API-CHA-04`｜状态 `done`｜方向：用户纠偏→接口契约｜batchId `20261111_switch-b1`｜对端需求份：F-13 / AC-41, AC-43。

> 组件：`moecat-home`（独立聚合根）｜子工程：`xiaozhi-esp32-server`（Python 3.10 / aiohttp）。本份是本组件的 **server 份子工程设计**，随 `20261102_moecat-home` 第 3 轮（用户 2026-11-05 拍板「按 B 落盘」）新增。
> **状态：已冻结**（2026-11-06 契约冻结——11 项 CHK/DEC 由用户拍板全按推荐口径答复并回写，`checklists.md` 分节已删）；**2026-11-08 第 8 轮回流（用户纠偏）：DEC-5 落库被推翻改为进程内缓存、新增 §1.8 设备 WS 钩子（F-12/AC-38/AC-39），§3 改写、§1.3/§1.5/§5 回流改动中**。
> **单点真源边界**：app 侧下行通道（`GET /xiaozhi/app/ws`）、首帧认证、`{t:'evt',n,s,d}` 帧形状、`d.deviceId`、按用户推全部绑定设备、重连快照重推、心跳与背压，**全部已冻结在** `specs/specs/moecat-app/specify/xiaozhi-esp32-server-api.md` §3（含 §3.3「转写映射表⟪随归属需求的事件登记定稿⟫」）；本份**只引用不复制**，只定义本组件作为归属需求的**业务侧产出义务**。
> **红线**：`specs/specs/moecat-app/` 八份零修改（用户 2026-11-05 拍板的组件归属口径）；设备通道（`/xiaozhi/v1/`、`device-id` 握手、`AuthManager`、`ConnectionHandler` 连接索引、`broadcast`）零改动；设备→app 事实转发为**旁路新增**（moecat-app server 份 §3.3/§5 已留的口子，由本份接住）。
> 设备侧采集与上报契约见同目录 `xiaozhi-esp32-embedded2-api.md`；移动端消费与三事件登记见 `xiaozhi-esp32-mobile-ui.md` §8（模块契约附录，原 `xiaozhi-esp32-mobile-api.md` 2026-11-07 并入）/ `data-model.md` §6。

## C-0 契约分层

| 边界 | 口径 |
|---|---|
| 对外（设备 → 服务端） | 既有设备通道内新增两类报文受理：`device_state`（电量/充电/在线事实）、`device_event`（触摸/拿起/摇晃事实）；信封 `{"session_id","type","payload"}` 沿用 `components/framework/message/include/message_envelope.h`，不新增顶层协议 |
| 对外（服务端 → app） | 三个推送事件 `state` / `imu` / `touch` 的业务载荷与产出时机；通道/帧形状/鉴权/推送范围归 moecat-app server 份 |
| 不属本份 | 设备通道握手与会话栈、app WS 路由与认证、统一响应体与错误码表、用户绑定关系模型（`t_devices` 既有）、心情档位呈现（mobile 侧 `mood.ts`） |
| 永久不属本份 | 引导移动端直连设备；把 app 帧语义反向注入设备通道；在固件侧维护 `mood`（按 B 默认口径心情由服务端维护） |

## 0. 现状取证（2026-11-05 核对）

| 事实 | 落点 | 对本份的约束 |
|---|---|---|
| 设备通道 WS 独立端口 8000，握手要 `device-id`；app 通道是 aiohttp 同端口 8003 的 `GET /xiaozhi/app/ws` | `core/websocket_server.py`、`core/http_server.py`；moecat-app server 份 §0/§3.1 | 两条通道互不复用的既有事实保持；本份只在设备消息处理链加分支 |
| 设备消息按 `type` 分发（`core/handle/`），信封 `{"session_id","type","payload"}`；既有 `sleep-state-changed` 是状态上报先例 | `core/handle/`、`components/framework/message/include/message_envelope.h` | 新增 `device_state` / `device_event` 沿用同一分发点与信封，不新建协议层 |
| 服务端向设备推送句柄由各 handler 持有；设备→app 转发层是 moecat-app server 份 §3.3 声明的旁路新增 | `core/http_server.py` 各 handler | 本份的转写映射表即该转发层在本需求下的定稿内容 |
| DB 演进为 Flyway 风格纯 SQL 迁移，表名 `t_` 前缀、字段避保留字、迁移前向-only | `sql/migrations/`、`sql/schema.sql`、`core/user/models.py` | §3 若引入持久化，必须走迁移链，禁止代码内 `CREATE TABLE`/`ALTER TABLE` |
| app 侧帧 `d` 必带 `d.deviceId`（已定稿），按 `t_devices.user_id → device_id` 决定推送范围 | moecat-app server 份 §3.1/§3.2/§3.3 | 本份所有 app 帧载荷都带该字段；`deviceId` 属**帧公共字段**，不进 mobile 侧登记项的 `params` 业务载荷描述 |

## 1. 对外契约接口

### 1.1 受理 `device_state`  [覆盖 AC-30 / AC-32（F-10）]  [稳定性：新增]

- **用途**：设备上报电量、充电状态与在线事实，服务端据此更新设备状态并推 `state` 帧。
- **入参**：设备通道消息 `{"session_id":<str>,"type":"device_state","payload":{"battery":<0-100 int>,"charging":<bool>}}`；`online`/`bound` 由连接生命周期与 `t_devices` 关系推导，**不由设备自报**。
- **出参**：设备侧无业务应答（沿用既有设备通道应答语义）；副作用 = 向该设备绑定用户的全部 app 连接推一帧 `state`（§1.3）。
- **失败语义**：`battery` 越界/非整数 → 钳制到 [0,100] 并留一条可观察日志（不中断处理）；`payload` 非 JSON / 缺 `battery` → 整条丢弃、不推帧、不抛异常；未绑定设备 → 不推 app 帧（§1.7）。
- **处理逻辑**：`core/handle/` 的类型分发点新增 `device_state` 分支 → 校验/钳制 → 更新服务端设备状态（`§3` 存储或进程内当前值） → 组帧交转发层。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.2 受理 `device_event`  [覆盖 AC-31 / AC-32（F-10）]  [稳定性：新增]

- **用途**：设备上报触摸 / 拿起 / 摇晃等互动事实，服务端累加心情并推业务帧。
- **入参**：`{"session_id":<str>,"type":"device_event","payload":{"action":"touch"|"picked"|"shaken"}}`。
- **出参**：无业务应答；副作用 = 推一帧 `touch` 或 `imu`（§1.4）+ 一帧 `state`（仅 `mood` 增量，§1.6）。两帧顺序固定：先事件帧、后 `state`，便于首页事件条先于心情卡刷新。
- **失败语义**：`action` 非法/缺失 → 整条丢弃、不累加 `mood`、不推帧；同一 `session_id` 在合并窗口（120 ms）内的重复同类事件只处理一次（与移动端防抖口径同宽，去重键 = `session_id + action`）。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.3 app 推送事件 `state`  [覆盖 AC-32 / AC-34（F-10）]  [稳定性：新增事件登记]

- **帧**：`{"t":"evt","n":"state","s":<连接内单调>,"d":{"deviceId":<str>,"online"?:<bool>,"battery"?:<number>,"charging"?:<bool>,"mood"?:<number>,"bound"?:<bool>}}`（帧形状/`s`/`deviceId` 归 moecat-app server 份 §3.2，本份只给业务载荷）。
- **载荷**：五字段**全部可选**，逐字段增量合入移动端 `device` 分区（mobile 份 `data-model.md` §3/§6）；`mood` ∈ [0,100] 整数。
- **产出时机**：① 收到 `device_state` 后（同时更新进程内缓存，§3）；② 互动导致 `mood` 变化后（`d` 只带 `deviceId` + `mood`）；③ **设备 WS 连接建立（上线）/ 断开（下线）由 server 连接生命周期钩子驱动**（F-12/AC-38/AC-39，本份 §1.8 落点），置缓存 `online` 并推 `state`；④ **app 连接建立/重连时从进程内缓存重推一次当前快照**（F-12/AC-34，含 `online`/`battery`/`charging`/`mood` 已知字段，`online` 不再缺失）；绑定关系变化后重推（同③/④）。
- **不产出**：设备未上报过 `battery` 时不臆造电量字段（移动端按未知态呈现，AC-4）。

### 1.4 app 推送事件 `imu` / `touch`  [覆盖 AC-32（F-10）]  [稳定性：新增事件登记]

| 事件名 | `d` 载荷 | 触发 | 移动端消费 |
|---|---|---|---|
| `touch` | `{ deviceId }` | `device_event.action='touch'` | `events.ts` → `home` 分区 → 事件条 `home.event.touch` |
| `imu` | `{ deviceId, action:'picked'\|'shaken' }` | `device_event.action='picked'/'shaken'` | 事件条 `home.event.imu.*`（映射见 `data-model.md` §5） |

- 事件名与载荷形状与 mobile 份 `data-model.md` §6 登记项**逐字一致**（含 `deviceId` 作为公共字段）；跨侧一致性由 `integration-test.md` IP-5 断言。

### 1.5 设备事实 → app 帧转写映射表（本组件单点，moecat-app server 份 §3.3 口子）

| 来源 | 来源字段 | app 事件 | app `d` 字段 | 备注 |
|---|---|---|---|---|
| `device_state` | `battery` | `state` | `battery` | 越界钳制 [0,100] |
| `device_state` | `charging` | `state` | `charging` | 布尔 |
| 设备 WS 连接/断开 | 连接生命周期 | `state` | `online` | 服务端推导，非设备自报 |
| `t_devices` 绑定关系 | `user_id → device_id` | `state` | `bound` | 有绑定记录即 true |
| 服务端心情状态（§1.6） | `mood` | `state` | `mood` | 服务端维护，固件不上报 |
| `device_event` | `action='touch'` | `touch` | `deviceId` | 附 `state{mood}` |
| `device_event` | `action='picked'/'shaken'` | `imu` | `deviceId`, `action` | 附 `state{mood}` |

> 本表是 `moecat-app/specify/xiaozhi-esp32-server-api.md` §3.3 所留「随归属需求定稿」的**定稿内容**；扩展新事件须回本表加行 + 在 mobile 份登记项同步加行，不得在实现里私造事件名。
> 〔④ Q1 注记 2026-11-06 · 2026-11-08 回流〕`online` 事实的生产挂点本应在设备 WS 断开钩子，此前空置；**本次回流（F-12）已接入**：设备 WS 连接建立 → `set_device_online(device_id, true)` + 推 `state{online:true}`（AC-38）；设备 WS 断开 → `set_device_online(device_id, false)` + 推 `state{online:false}`（AC-39）；落点见本份 §1.8。受理链不再仅被动产出 `online=true`，断连侧 `online=false` 现由钩子主动下推；`sim`/桩验收不受影响（AC-35）。

### 1.6 心情值维护规则（按 B 默认口径：服务端维护）

- **来源唯一**：`mood` 只由服务端维护，固件**不上报** `mood`，移动端**不本地累加**（AC-15 / INV-6）。
- **初始值**：100（CHK-9 定稿）；有效域 [0,100] 整数。〔`20261203_mood-init` 改写写入时机〕写入时机 = 服务端设备状态进程内缓存**首次建立时**即写入 100（原「新设备首次绑定时写入」口径在 DEC-5 推翻落库、改进程内缓存后失去持久载体——绑定 handler 不触缓存，该口径实际从未落地，属 `20261203_mood-init` 实现暴露缺口回流）：设备绑定后首次连接 / 首次上报 / 首次互动任一路径建立缓存即得初值；进程重启后缓存重建同样写回 100（互动史不持久，回到初值，与 CHK-7 衰减本期不做一致）。
- **互动累加**：每处理一条有效 `device_event` → `mood = min(mood + 1, 100)`；合并窗口内重复事件不重复累加（§1.2）。
- **每日 0 点 -5 衰减**：requirement 边界为「模拟逻辑演示即可，本 change 不实现真实定时」；本期**不实现真实定时任务**（CHK-7 定稿），仅在服务端状态维护模块留出可扩点；若要启用，按增量需求登记触发时机与持久化口径（升级条件：衰减启用前须先解决缓存重启丢失互动史）。
- **越界与未知**：服务端写回前钳制 [0,100]；缓存建立后 `mood` 恒已知——绑定设备的 `state` 快照**恒带 `mood` 字段**（移动端心情未知态仅剩「设备从未接触」场景）；仅缓存不存在（设备从未连接 / 上报 / 互动）时不带该字段。

### 1.7 推送范围、顺序与快照（引用冻结契约）

- 按用户推其全部绑定设备：`t_devices` 按 `user_id` 查询（moecat-app server 份 §3.3 定稿）；未绑定设备的事实**不推**给任何 app 连接。
- 一帧一事件、不合并多设备到同一帧；`s` 每连接单调递增，重连从头计（冻结契约，不在本份重述理由）。
- 重连后重推一次当前快照（`state` 全字段 + 该设备当前已知事实），引用 moecat-app server 份 §3.4；本份只登记「`state` 属于快照重推事件集」。

### 1.8 设备 WS 连接生命周期钩子（F-12 / AC-38 / AC-39）

- **落点**：`core/websocket_server.py` 的 `_handle_connection`——**认证通过后、`await handler.handle_connection(...)` 之前**立即执行上线钩子；`finally` 断开分支执行下线钩子。`handle_connection` 是长驻收包协程，设备在线期间不返回，钩子挂在其返回之后等于永不推上线帧（2026-11-09 缺陷回流）。`device_id` 取握手头 `device-id`（`ConnectionHandler` 构造期该值尚未赋值；query 回退分支已写回 headers）。
- **动作**：建立成功 → `await fwd.set_device_online(device_id, True)`（内部置缓存 `online=true` 并向绑定用户 App 推 `state{online:true}` + 缓存已知 `battery`/`charging`/`mood`，尚无 battery 时仅 `online=true`）；`finally` 断开 → `await fwd.set_device_online(device_id, False)`（置缓存 `online=false` 并推 `state{online:false}`）。上线推送异常只记日志、不阻断设备会话主链路。
- **不破坏面**：不改设备通道握手 / `AuthManager` / 连接索引 / `broadcast`；钩子只调用既有 `moecat_home_forward.py` 暴露的 `set_device_online`（该函数在 2026-11-06 已加 `async def`，此前无调用方，本次接入）。

## 2. 代码落点（`xiaozhi-esp32-server/`，全部新增/追加，不改框架文件）

| 落点 | 增量 | 约束 |
|---|---|---|
| `core/handle/` 类型分发点 | 新增 `device_state` / `device_event` 两个分支 | 经既有分发注册；**不改** `ConnectionHandler` 握手、`AuthManager`、连接索引、`broadcast` |
| `core/api/` 或 `core/handle/` 内新增转发/状态模块 | 转写映射表（§1.5）、心情维护（§1.6）、设备状态当前值 | 异步 `async/await`，零阻塞事件循环（server AGENTS.md）；日志用 `setup_logging()` + `logger.bind(tag=...)` |
| moecat-app server 份 §3.3 已声明的 app 转发层 | 注册本组件三事件名与载荷 | 只登记，不改通道代码 |
| `config.yaml` 默认模板 | 可选：合并窗口（缺省 120 ms）、推送开关 | 密钥/地址一律来自 `data/.config.yaml`，不写死 |
| 设备 WS 连接生命周期钩子 | `core/websocket_server.py` / `core/connection.py` | 接 `set_device_online(device_id, true/false)`（建立=true / 断开=false），推 `state{online}`；不改握手/索引/`broadcast` |

> 不新增第三方依赖；不新建 HTTP 端点（app 侧本期零上行请求，F-4 已定稿）。

## 3. 设备状态存储（DEC-5 推翻，2026-11-08：进程内缓存）

- **推翻（DEC-5 定稿 A 被 2026-11-08 用户纠偏推翻）**：原定稿「落库 `t_device_state`（Flyway 迁移）」不再采用；新口径 = **server 进程内缓存**（模块级 `dict[device_id, _DeviceStateCache]`），设备状态只在内存维护、不写库。
- **被否候选反转**：原「仅进程内字典不落库」被否理由（重启丢状态、多进程不一致）——本次用户拍板接受该代价：单进程部署前提下，重启后状态由设备重连 / 上线钩子 / `device_state` 上报自动重建；若后续多进程部署再评估外部缓存（Redis 等，按 I-8.2 优先第三方）。
- **实现**：`core/api/moecat_home_forward.py` 内置 `_state_cache`；`handle_device_state` / `set_device_online` / 快照读取均读写该缓存（原 `_sync_upsert_device_state` / `_sync_read_state` / `_sync_set_online` 改为操作缓存，函数签名保留以最小化改动）；`t_device_state` 表结构（迁移 V...）保留不删（前向-only 纪律），但业务不再写入。

## 4. 不破坏面与回归范围

| 对象 | 约束 |
|---|---|
| moecat-app server 份（已冻结） | **零修改**：通道、认证、帧形状、`d.deviceId`、推送范围、心跳、背压、错误码表全部引用不复制 |
| 设备通道（8000） | 零改动：握手/鉴权/连接索引/`broadcast`/既有 handler 推送形态 |
| 既有 HTTP 路由 | 零改动（本期不新增端点） |
| 移动端契约 | 零改动：三事件名与载荷本就由 mobile 份登记，本份对齐不重定义 |

## 5. 验证手段（机判，不挂人工）

- **单测（pytest）**：`tests/test_moecat_home_state.py`——① `device_state` 越界钳制与缺字段整条丢弃；② `device_event` 非法 `action` 不累加 `mood`；③ 心情 +1 上界钳制与 120 ms 去重；④ 转写映射表逐行产出帧名与 `d` 字段（AC-30~AC-32）；⑤ 只推绑定用户、未绑定零帧（AC-33）；⑥ 重连重推一次 `state` 快照（AC-34）；⑦ **设备 WS 建立 → 绑定用户 App 收到 `state{online:true}`（AC-38）、断开 → 收到 `state{online:false}`（AC-39）**；⑧ **app 连接建立/重连 → 从进程内缓存收到含 `online` 的 `state` 快照（AC-34/AC-40），缓存无设备状态时仅带 `bound`；缓存建立即写 mood 初值 100、绑定设备快照恒带 `mood` 字段（AC-48，`20261203_mood-init`）**。
- **命令**：`python -m pytest tests/test_moecat_home_state.py -q`；迁移链路 `python -m core.db_migrate` 查看状态。
- **跨端集成**：`integration-test.md` IP-5 / `MoeCatHomeDeviceStateIT`（服务器 + 固件 + 移动端三侧同构装配），本期以 `sim` 装配 + 真实帧断言为主，真机联调列升级条件。

## 6. 基线符合性（`xiaozhi-esp32-server/AGENTS.md` 逐条核对）

| 工程条款 | 结论 |
|---|---|
| 异步优先（新增 IO 用 `async/await`） | 适用：转发与推送全异步，不在事件循环内做同步 DB/网络阻塞 |
| 配置驱动、Provider 可插拔 | 适用：合并窗口等取值走配置；本份不新增 provider、不硬编码厂商 |
| 日志统一 loguru + `bind(tag)` | 适用 |
| DB 演进 Flyway 风格纯 SQL 迁移、表名 `t_`、字段避保留字 | 不再适用：§3 已改为进程内缓存（DEC-5 被推翻），业务不落库；既有 `t_device_state` 迁移保留不删（前向-only 纪律） |
| 敏感信息来自配置 | 适用：不新增密钥 |
| PEP 8 / 同目录风格 | 适用 |
| 编码规范：注释中文 | 适用：本份及后续实现注释一律中文 |

## 7. 变更记录

- `20261102_moecat-home` 第 3 轮（2026-11-05，用户拍板「按 B 落盘」）：新增本份。背景：此前 `design.md` §1.5 把 `state`/`imu`/`touch` 当作既有外部事实，用户指出「server 端要推送电池、心情这些数据」，且「moecat 是纯消费方」为 AI 自封定位、非用户拍板；本份补齐服务端受理、心情维护、转写映射与推送义务（F-10 / AC-30~AC-34 / INV-6~INV-7）。对端同步：`xiaozhi-esp32-embedded2-api.md`、`spec.md`、`design.md`、`data-model.md`、`integration-test.md`、`quickstart.md`、`checklists.md` CHK-9、`specs.md`、`changes.md`、报告第 3 轮。
- `20261102_moecat-home` 契约冻结（2026-11-06，11 项 CHK/DEC 全按推荐答复）：头部状态改已冻结；§1.6 心情初值 100 定稿（CHK-9）、衰减本期不做定稿（CHK-7）；§3 持久化按 DEC-5 定稿 A 落库 `t_device_state`（删「进程内过渡」口径）；本份随四份契约一并冻结（受影响 AC-30~AC-34——口径不变，仅定稿）。
- `2026-11-08` 第 8 轮回流（用户纠偏，推翻 DEC-5 落库）：§3 持久化由「落库 `t_device_state`」改为「进程内缓存」；新增 §1.8 设备 WS 连接生命周期钩子（F-12/AC-38/AC-39，接 `set_device_online`）；§1.3 产出时机增强（设备上线/下线由钩子驱动、App 连接从缓存读含 `online`）；§1.5 Q1 注记更新（`online` 挂点已接入）；§2 落点表补设备 WS 钩子行；§5 验证手段补⑦⑧（设备上下线帧、App 缓存读）；§6 基线符合性同步（DB 演进条款改为「不再适用，业务走进程内缓存」）。DEC-5 定稿 A 被推翻，`t_device_state` 迁移保留但业务不再写入。
- `2026-11-09` 缺陷回流（QEMU 在线但 App 首页离线）：`API-CHA-20261109_online-hook-01`｜状态 `done`｜§1.8 落点由含糊的「`handle_connection` 建立成功分支」改为「认证通过后、长驻 `handle_connection` 之前」，明确 `device_id` 取握手头、上线推送异常只记日志不阻断主链路；根因是上线钩子挂在长驻协程返回之后，设备在线期间永不推 `state{online:true}`，与 `/device/list` 按活跃连接推导 `online` 形成双事实源不一致。对端同步：`integration-test.md` IP-7/IT-7 回填、`spec.md` / `design.md` 变更记录、`loop-state.json`。（受影响 AC-34, AC-38, AC-39, AC-40）
- `20261203_mood-init` 实现暴露缺口回流（用户报「首页当前心情一直没值」）：`API-CHA-20261203_mood-init-01`｜状态 `done`（DEC-1 经用户 2026-12-03 答复「1」裁定取 A——缓存建立即写初值；待 7c 二次确认进 ③ IMPLEMENT）｜§1.6 心情初值 100 的写入时机由「新设备首次绑定时写入」改定为「服务端设备状态进程内缓存首次建立时写入」（原口径在 DEC-5 推翻落库后失去实现载体、实际从未落地）；「越界与未知」改为缓存建立后 mood 恒已知、绑定设备快照恒带 `mood` 字段；§5 验证⑧补 mood 初值断言。对端同步：`spec.md` AC-48、`design.md` 增量段、`integration-test.md` IT-7、`checklists.md` DEC-1（留痕索引）、`loop-state.json`。（受影响 AC-34, AC-40, AC-48）
