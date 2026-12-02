# 服务端 app 通道契约：moecat-app — 移动端统一请求端点与 app 推送通道（xiaozhi-esp32-server 侧设计份）

## 20261111_device-switch-online 增量：§3.4 多设备快照顺序

- **既有冻结口径不变**：app 连接建立 / 重连后按当前绑定设备逐台重推一次 `state` 快照（一帧一事件，`s` 每连接单调）；推送范围仍为该用户**全部绑定设备**，帧形状与 `d.deviceId` 字段零变更。
- **增量**：`push_user_snapshot(user_id)` 取设备 id 列表时按 `is_default` 降序排列（默认设备排在最后），保证末帧必为当前默认设备；`set-default` 成功后的单设备补推见 `moecat-home` server 份 API-5（不在此重复定义）。
- **理由**：客户端 `device` 分区为单设备摘要，既有顺序无 `order_by` 保证时旧设备离线帧可能成为末帧；客户端归属过滤是最终防线，服务端顺序是确定性补充。
- **错误·失败语义**：无绑定设备 → 0 帧；未绑定设备不推帧（既有 AC-33）；不新增错误码与路由。
- **覆盖 AC**：`moecat-home` AC-43（跨组件）、本组件 F-10 / AC-55 的推送侧前提。
- **变更记录**：`20261111_device-switch-online/API-CHA-12`｜状态 `done`｜方向：用户纠偏→接口契约｜batchId `20261111_switch-b1`｜对端需求份：`moecat-app` F-10 / AC-55, AC-56；`moecat-home` F-13 / AC-43。

> 组件：`moecat-app`（聚合根）｜子工程：`xiaozhi-esp32-server`。本份是该聚合根的 **server 份子工程设计**，随需求条目 `20261104_moecat-server-channel` 落盘（〔第 9 轮〕该需求并入本聚合根、不再单列组件）。
> **状态：已冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）——CHK-19①（服务端统一改造）/ CHK-11②（首帧认证）/ CHK-11③（按用户推全部绑定设备）/ CHK-18（纯下行）/ DEC-9（帧与响应体键名命名）与定稿轮五项全部按推荐口径闭环，裁决记录见 §6，答复留痕见 `checklists.md` shell 分节。
> **单点真源边界**：下行推送帧的**形状**单源在 `../data-model.md` §3.1（`{t:'evt', n, s, d?}`，键名已由 DEC-9 定稿），本份只写**服务端产出义务**，不另立第二套；统一响应体的**形状**单源在 `../data-model.md` §3.7（`{ok, code?, message?, data?}`，键名已由 DEC-9 定稿），**错误码表与改造义务单源在本份**（§4）。mobile 侧消费契约见 `xiaozhi-esp32-mobile-api.md`（API-1/API-9）。
> **红线**：server 侧改动不触碰服务端既有组件（`websocket2` / `xiaozhi-service` / `transport` 等）的 spec；本份不定义设备通道语义（§5 不破坏面）。

## 0. 现状取证（服务端侧事实，2026-11-04 核对）

| 事实 | 落点 | 对本份的约束 |
|---|---|---|
| HTTP 框架为 aiohttp，`UserHandler` 子类化 `BaseHandler`（含 `_json`/CORS），路由注册进 `core/http_server.py` 既有块（`POST /xiaozhi/user/register`、`POST /xiaozhi/user/login`） | `core/http_server.py`、`core/user/user_handler.py` | 新增端点沿用同一落点纪律（§2.3） |
| 现有 app 侧端点响应格式 `{"success": bool, "message": str, ...}`（register/login 失败为 `{success:false,message}`；login 成功多 `token`/`user`），**不含** `{ok, code?, message?, data?}` 统一响应体 | `core/user/user_handler.py` `_json()`（L29~L36）、`core/user/login.py` `login()` 返回结构 | §2.1 改造义务（CHK-19） |
| JWT 能力**已存在**：`jwt.encode(payload, secret_key)`，secret 取 `auth.jwt_secret`（缺省回落），payload 含 `exp`；login 成功返回 `token` | `core/user/login.py` `_issue_token()` | 下行握手鉴权复用同一 JWT 体系（CHK-11② 已定稿：首帧认证复用本体系） |
| 设备通道 WebSocket 用 `websockets.serve` 跑在 `server.port`（缺省 8000）独立端口；握手要求 `device-id` 头（缺则从 query 取，仍无则拒），`AuthManager` 校验 `authorization`，连接由 `ConnectionHandler` 持 `device_id` 索引 | `core/websocket_server.py`（L74~L118、L248+） | **不得混入 app 语义**：app 通道走 aiohttp 侧（§3.1 候选 A），设备连接索引/会话栈零改动 |
| 服务端向**设备**的推送句柄为 `websocket_server`（emoji/theme/clock/sleep/alarm/device 各 handler 持有） | `core/http_server.py` 各 handler | 设备→app 事实转发的**来源面**（§3.3），本份不改其推送形态 |
| aiohttp 原生支持同端口的 WebSocket 升级（`web.WebSocketResponse`），且自带协议层 ping/pong（`autoping`） | aiohttp 能力 | §3.1 候选 A 的可行性依据；心跳服务端义务零自研 |

## 1. 对外契约边界（C-0 同构）

| 边界 | 口径 |
|---|---|
| 对外（应用 ↔ 上行端点） | 移动端经统一请求封装访问的本服务端 HTTP 端点集合：**全部返回统一响应体**（§2.1）；现有 `register`/`login` 改造（§2.2）；新端点按登记约定增量（§2.3） |
| 对外（应用 ↔ 下行推送） | app 侧 WebSocket 推送通道（§3）：握手/鉴权（首帧认证 + JWT 复用）、帧产出义务（§3.2）、设备绑定与推送范围（`d.deviceId`、按用户推全部绑定设备）、心跳与连接生命周期（§3.4） |
| 对外（页面 ↔ 文案/状态等） | **不属本份**——mobile 侧机制见 `xiaozhi-esp32-mobile-api.md`；本份不含任何界面语义 |
| 不属本契约 | 设备通道的握手/会话/推送语义（`/xiaozhi/v1/`、`device-id`、`server.port`）；具体业务端点的语义清单（**服务端侧同样不预置**，由归属需求增量登记，§2.3）；设备→服务端协议（embedded2 侧，`xiaozhi-service`/`transport` 组件辖域）；用户绑定关系的 DB 模型**不在本份定义**——绑定映射取数复用既有 `t_devices` 表（`sql/schema.sql`：`user_id` → `device_id` 列表，含 `is_default` 标记；定稿轮已取证 `data/xiaozhi.db` 同构），本份零 DDL |
| 永久不属本契约 | 任何引导移动端直连设备的能力（与 mobile 侧 AC-34 同构红线）；把 app 帧语义反向注入设备通道 |

## 2. 上行：统一请求端点契约（应用 → 服务端）

### 2.1 统一响应体（改造义务，AC-41 服务端侧）  [稳定性：破坏性变更，CHK-19① 已裁定]

- **口径（推荐①，CHK-19）**：服务端 app 侧端点（含现有 login/register）**统一改造**为 `{ok, code?, message?, data?}`——`ok`（成功/失败单一判定源）、`code`（失败时机器可判码，§4.2 码表）、`message`（失败时人可读描述）、`data`（业务载荷，成功时可空/缺省）。键名 `ok` / `code` / `message` / `data` 已由 **DEC-9** 定稿（2026-11-04，与 `../data-model.md` §3.7、mobile 份 API-1 同一套，不再有第二套命名）。
- 被否候选（CHK-19②）：客户端 `net` 通道封装内映射 `{success,message}` → 统一响应体——「统一」只存在于客户端、服务端格式继续漂移，`sim`/`net` 两装配位行为不一致。
- **改造面**：`core/user/user_handler.py` 的 `_json()` 为**单点改造处**——该 handler 全部响应经 `_json()` 输出，改一处即覆盖 register/login 全部出口；成功/失败语义映射：现状 `result["success"]` → `ok`、`message` → `message`（失败时）+ `code`（按 §4.2 归类）、业务字段（`token`/`user` 等）→ `data`。
- **消费者盘点（已核，2026-11-04；2026-11-14 复核）**：`/xiaozhi/user/login`、`/xiaozhi/user/register` 的 UI 消费者为 Moe-Cat 登录需求（`20261103_moecat-auth` 真实接口接入时；旧版 UI 已物理删除）；未发现其它调用方 ⇒ **直接切换、不留 `success` 兼容字段**（`20261104_moecat-server-channel` 用户拍板按推荐口径定稿）。风险登记：若后续发现未登记的外部调用方（如 Web 面板直调），另立增量需求回补兼容双发。
- **改造范围界定（定稿）**：本份辖域内端点 = `register`/`login`（Moe-Cat 现阶段端点面）；服务其它业务域的端点（alarm/clock/device/emoji/sleep 等）**不在本期改造范围**、保持现状格式，随各归属需求登记时按 §2.3 约束增量纳入统一响应体。

### 2.2 现有端点改造清单（契约定稿态）

| 端点 | 现状响应 | 改造后（统一响应体） | 备注 |
|---|---|---|---|
| `POST /xiaozhi/user/register` | `{success, message}` | `{ok, code?, message?, data?}` | 成功 `data = { user }`（`core/user/register.py` 返回 `user.to_dict()`，定稿已核）；失败 `data` 缺省 |
| `POST /xiaozhi/user/login` | `{success, message, token?, user?}` | `{ok, code?, message?, data?}`；成功 `data = { token, user }` | `token` 即 JWT（`core/user/login.py` `_issue_token`，`auth.jwt_secret` 签发）——**下行握手鉴权复用同一凭据**（CHK-11② 已定：首帧认证，§3.1） |
| 失败语义 | HTTP 400/401/500 + `{success:false}` | HTTP 状态码**沿用**（400/401/500），响应体统一为失败态 `{ok:false, code, message}` | HTTP 码与 `code` 双轨并存：HTTP 码供网络层/调试，`code` 供页面机判（AC-41 单一判定源是 `ok`） |

### 2.3 新增端点登记约定（服务端侧不预置，同 mobile 侧 AC-30 同构）

- 服务端**不预置任何具体业务端点**；归属需求交付业务屏时，在其需求条目内登记「端点 + 请求参数 + `data` 载荷 + 错误码取值」，本份只定**登记时的契约形状约束**：
  1. 路径前缀 `/xiaozhi/`（与现状 app 侧端点同前缀；不新增顶级前缀）；
  2. 响应体一律统一响应体（§2.1），错误码取值出自 §4.2 码表（扩展须回本份加行，不得私造字面量）；
  3. 鉴权形态同既有（`Authorization: Bearer`；新增端点若需登录态，校验复用 `AuthManager` 的 JWT 校验逻辑，**不另写第二套解析**；本期不新增全局鉴权中间件——login/register 本身无登录态需求，归属需求引入受保护端点时随其增量把校验抽为可注入单点）；
  4. handler 落点沿用 `core/api/`（或 `core/user/` 同级）+ `BaseHandler` 子类 + `core/http_server.py` 注册块，**不新建框架文件**。

## 3. 下行：app 侧 WebSocket 推送通道契约（服务端 → 应用）

### 3.1 连接与握手（通道承载与鉴权）  [稳定性：新增]

- **候选 A（推荐）**：app 推送通道承载在 **aiohttp `core/http_server.py` 同一 app** 内，新增 WS 路由 **`GET /xiaozhi/app/ws`**（定稿：与 app 侧 HTTP 端点同 `/xiaozhi/` 前缀树；初稿示例 `v1` 段弃用，避免与设备通道 `/xiaozhi/v1/` 前缀混淆——两者不同端口不同 server，零共享）——同一端口 `server.http_port=8003`、`web.WebSocketResponse` 承载、与上行端点同源（mobile 侧 `http.baseUrl` 与 `ws.url` 同 host 即可注入，API-9 options 形状不变）。依据：aiohttp 原生支持同端口 WS 升级（取证 §0）；设备通道保持 `websockets.serve` 独立端口完全不动。
- 候选 B（被否）：扩 `core/websocket_server.py` 按连接类型分叉——设备握手（`device-id` 必需）/`AuthManager`/`ConnectionHandler` 会话栈全部要加 app 分叉，污染设备连接索引；且设备通道端口语义被稀释。
- **鉴权（CHK-11② 已定：首帧认证，复用 Bearer JWT 体系）**：连接建立后客户端**第一条消息**必须为认证帧 `{"t":"auth","d":{"token":"<JWT>"}}`（token 即 §2.2 login 签发的 JWT）；服务端校验（复用 `auth.jwt_secret` 的 JWT 校验单点）通过后**直接开始推业务帧**——认证成功**不回任何帧**（保持客户端解码面纯净：`frame.ts` 只需按 `t==='evt'` 识别业务帧，无 ack 帧污染忽略计数）；认证失败或超时 **5s**（定稿取值）未认证即断开（客户端走既有重连退避，AC-32）。另两候选被否：① HTTP 头 `Authorization: Bearer`（Web 浏览器 WS 不可自定义头，三端不一致）；② query 传 token（token 落 URL 泄露面，requirement.md 合规行明令禁止）。认证帧属**通道控制帧**，不属 PushFrame 业务帧契约（`data-model.md` §3.1 单源不收 `t:'auth'`）。
- **连接索引**：认证通过后按 `user_id` 登记连接（同用户多端连接并存，推送面见 §3.3）；连接断开即注销。绑定设备映射取数 = **`t_devices` 表按 `user_id` 查询**（`sql/schema.sql` 定稿轮已取证；`is_default` 标记可用作归属需求的默认设备语义，本期不预置消费）。

### 3.2 推送帧产出义务（帧形状单源在 `../data-model.md` §3.1）

| 义务 | 口径 |
|---|---|
| 帧结构 | 服务端产出的每帧必须为 `{"t":"evt","n":<事件名>,"s":<序号>,"d":<载荷>}`（JSON 文本，一条 WS 消息一帧）；**缺必填键/非 JSON 的服务端侧产出视为契约缺陷**（客户端会整帧丢弃 + 忽略计数，AC-22/AC-35 的服务端侧镜像） |
| `t` 取值 | 仅 `'evt'`（与客户端收窄一致）；WS 通道**上行无业务帧类型**——客户端仅有的上行帧为认证帧（§3.1）与心跳帧（§3.4），均为**通道控制帧**、不属本表辖域；服务端不得期待任何 `t:'req'` 类业务帧（CHK-18 已定：纯下行，`t` 业务取值集仅 `'evt'`，未来扩展走增量需求） |
| `n` 取值集 | 事件名**必须在客户端推送事件登记集内才有效**；服务端侧**不预置事件清单**（与客户端 AC-30 同构：事件由归属需求在两侧各自登记，跨侧一致性断言归 `integration-test.md` 真实联调 IT） |
| `s` 序号 | 服务端赋号；**每连接单调递增**；重连后新连接序号从头计（客户端不解释序号、不做跨重连续性断言。观察项：若后续需求要求跨重连去重，升级为全局单调 + 重连快照帧，随增量需求走） |
| `d` 载荷 | 逐字段增量合入客户端分区（AC-20）；**设备来源事实须带设备标识 `d.deviceId`**（字段名定稿，camelCase 与客户端 TS 惯例一致；§3.3） |

### 3.3 设备绑定与推送范围（CHK-11③ 已定）

- **推荐（CHK-11③ 已定）**：帧 `d` 内带设备标识（**定稿：`d.deviceId`**，取值 = `t_devices.device_id`）；服务端按**用户**推送其**全部绑定设备**的事实（映射取数 `t_devices` 按 `user_id` 查询，§3.1）——即 app 连接订阅的是「该用户名下设备事实流」，单帧内以设备标识区分来源；客户端 `device` 分区形状（单设备摘要 vs 按设备 id 索引）由归属需求登记（mobile 侧零内置分区，AC-28）。
- **事实来源面（零改动约束）**：设备事实仍在设备通道（`websocket_server` 句柄，各设备 handler 持有）产生；服务端新增**转发层**把设备事实转成 app 帧（设备→app 的转写是本份唯一的新增链路，转写映射表⟪随归属需求的事件登记定稿⟫）；**不改各设备 handler 的既有推送形态**。
- 安全：按用户鉴权 + 只推该用户绑定设备（requirement.md 合规行）；禁止把 token 写入 URL query 落日志（§3.1 候选②被否的同源理由）。

### 3.4 心跳与连接生命周期（AC-32 服务端侧配合）

- **心跳**：客户端 30s 心跳 + 指数退避重连（mobile 侧 AC-32）。服务端义务：① aiohttp `WebSocketResponse` 自带协议层 ping/pong（`autoping` 缺省开启，零自研）兜底；② 客户端应用层心跳（mobile 侧 AC-32，30s 可配）为上行控制帧 `{"t":"ping"}`——**服务端不回显**（定稿，保持客户端解码面纯 `t:'evt'`；mobile 契约 `data-model.md` §3.3/AC-32 未定死回显，本定稿零 mobile 侧变更），仅刷新连接活性；连接活性判定 = **60s（2 个心跳周期）无任何客户端帧即断开**。
- **未认证期**：握手后认证帧前不推帧（§3.1）；认证超时断开。
- **服务端重启/断连语义**：事实类推送为「最新值覆盖」、不做补发队列（requirement.md U-6 假设沿用）；重连后由服务端**重推一次当前快照**（机制位定稿：按该用户当前绑定设备重推各事件当前值一次；具体事件名与形态随归属需求的事件登记增量产出）。
- **推送背压（定稿）**：单连接发送队列 + 慢消费者断开（aiohttp `drain` 语义——发送缓冲积压超限即断开该连接，客户端走重连退避；不做补发队列，与「最新值覆盖」断连语义一致）。

## 4. 统一响应体错误码表（码表单源，CHK-19① 已裁定）

### 4.1 码表（最小集，扩展须回本份加行）

| code | 含义 | HTTP 状态 | 触发面（现状映射） |
|---|---|---|---|
| `OK` | 成功（`ok:true` 时可缺省） | 200 | — |
| `INVALID_PARAM` | 参数缺失/格式非法 | 400 | 现状 register/login「缺少 username 或 password」「请求体需为 JSON」（`user_handler.py` L44/L53/L76/L83）；register 校验失败（「用户名和密码不能为空」「用户名需为 3-32 位…」「邮箱格式不正确」，`register.py` `_validate`） |
| `UNAUTHORIZED` | 凭据缺失/无效/过期 | 401 | 现状 login 失败（L90 status=401）；未来受保护端点 Bearer 校验失败 |
| `CONFLICT` | 资源冲突（如用户名已存在） | 400 | 已核对 `register.py`：`用户名已存在`/`邮箱已被注册`/`用户名或邮箱已存在`（IntegrityError）三类归 CONFLICT |
| `SERVER_ERROR` | 服务端内部错误 | 500 | 现状异常兜底（L68/L93「服务器错误」；`register.py` 兜底「注册失败: …」） |
| `NOT_FOUND` | 目标资源未登记/不存在 | 404 | `20261106_dh-expr-pack-ui` 数字人主题下发端点未登记 `theme_id`（`xiaozhi_handler.py`，归属份 `specs/specs/digital-human/specify/xiaozhi-esp32-server-api.md` §1.8） |
| `NO_DEVICE` | 用户未绑定设备 | 200 | 同上（数字人主题下发：无绑定设备，不下发） |
| `NO_DEFAULT_DEVICE` | 用户未设置默认设备 | 200 | 同上（数字人主题下发：未设默认设备，不下发） |
| `DEVICE_OFFLINE` | 默认设备离线 | 200 | 同上（数字人主题下发：默认设备不在线，不下发） |
| `PUSH_FAILED` | 下发通道发送失败 | 200 | 同上（数字人主题下发：`send_xiaozhi` 通道异常，不下发不持久化） |

- **判据**：页面只看 `ok` 判成败（AC-41），`code` 供机判分支与埋点；`message` 供呈现不参与判定。
- **新增取值纪律**：归属需求需要新码 → 回本表加行（含 HTTP 状态与触发面），不得在端点实现里私造字面量（与客户端「码表归服务端契约」单源闭环）。

## 5. 不破坏面与兼容（服务端侧回归范围）

| 对象 | 约束 |
|---|---|
| 设备通道（`/xiaozhi/v1/`、`server.port` 8000） | **零改动**：握手（`device-id` 必需、query 回退）、`AuthManager`、`ConnectionHandler`、连接索引、`broadcast` 全部不动；app 通道不得复用其端口与连接索引 |
| 设备 handler 推送（emoji/theme/clock/sleep/alarm/device） | 零改动；app 侧事实转发为**旁路新增**（§3.3） |
| 既有 HTTP 路由（sleep/download 等） | 零改动（`user_handler` 响应格式改造除外，§2.1 已裁定） |
| mobile 侧契约 | 注入面只有 API-9 options（`http.baseUrl`/`ws.url`）；本份定稿**不改**页面、不改统一请求封装签名、不改注册表（mobile 份 §4 兼容策略同句） |
| 配置 | 新增配置项（最小集，定稿）：app WS 路径（缺省 `/xiaozhi/app/ws`）、认证超时（缺省 5s）、连接活性判定（缺省 60s）；JWT 复用 `auth.jwt_secret` 不新增密钥配置 |

## 6. 待确认项裁决记录（2026-11-04 用户拍板「按推荐口径全部定稿」，全部按推荐口径闭环）

| # | 项 | 指向 | 裁决（推荐口径，已生效） |
|---|---|---|---|
| 1 | 统一响应体改造与过渡策略 | CHK-19① | 服务端统一改造（§2.1）；消费者盘点仅旧 LoginScreen/RegisterScreen（不可达）→ **直切**、不留兼容字段 |
| 2 | 下行握手鉴权形态 | CHK-11② | 首帧认证 `{"t":"auth","d":{"token":"<JWT>"}}` + JWT 复用，成功不回帧、失败/超时 5s 断开（§3.1） |
| 3 | 设备绑定与推送范围 | CHK-11③ | `d.deviceId` 带设备标识、按用户推全部绑定设备、取数 `t_devices`（§3.1/§3.3） |
| 4 | WS 是否存在上行 | CHK-18 | 业务帧纯下行；控制帧仅认证/心跳（`t:'auth'`/`t:'ping'`，服务端不回显心跳）（§3.1/§3.4） |
| 5 | 定稿轮细节 | — | 路径 `/xiaozhi/app/ws`、认证超时 5s、活性 60s、`s` 每连接单调重连从头计、背压 = 发送队列 + 慢消费者断开、快照 = 重连事件重推（各节已回写） |
| 6 | 帧与响应体键名命名 | DEC-9 | 推送帧类型定 `'evt'`（字段 `t/n/s/d`）、响应体键定 `ok/code/message/data`，与 `data-model.md` §3.1/§3.7、mobile 份 API-1 同一套 |

## 7. 变更记录

- `20261106_dh-expr-pack-ui`（digital-human 归属需求纳入，SP-CHA-28 对应）：§4.1 码表按「扩展须回本份加行」纪律新增 5 行——`NOT_FOUND`(404) / `NO_DEVICE` / `NO_DEFAULT_DEVICE` / `DEVICE_OFFLINE` / `PUSH_FAILED`（均 200 + `ok:false`），触发面为数字人主题下发端点（契约单源在 digital-human 组件 `specs/specs/digital-human/specify/xiaozhi-esp32-server-api.md` §1.8，本份只承载码表登记）；同增量 `/xiaozhi/xiaozhi/list`·`download`·`asset` 三路由按其归属份声明免 JWT 白名单放行（`update` 保持受保护）。
- `20261104_moecat-server-channel` 初稿（2026-11-04，〔第 9 轮〕该需求并入 `moecat-app` 聚合根后落盘）：§0 现状取证（aiohttp/JWT/设备通道/`{success,message}` 格式）；§1 契约边界；§2 上行端点契约（统一响应体改造义务 + login/register 改造清单 + 新端点登记约定）；§3 下行 app 推送通道契约（候选 A 承载 + 首帧认证 + 帧产出义务 + 设备绑定推荐口径 + 心跳生命周期）；§4 错误码表初稿；§5 不破坏面；§6 待确认项汇总。契约未冻结（CHK-11②③ / CHK-18 / CHK-19 及 server 定稿轮待定项未闭环）。
- `20261104_moecat-server-channel` **定稿冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）：CHK-19①（服务端统一改造，`_json()` 单点 + 消费者盘点仅旧不可达屏 → 直切）、CHK-11②（首帧认证 + JWT 复用，成功不回帧）、CHK-11③（`d.deviceId` + 按用户推全部绑定设备，取数 `t_devices`）、CHK-18（纯下行业务帧，控制帧仅认证/心跳且心跳不回显）、DEC-9（键名 `t/n/s/d` 与 `ok/code/message/data` 定稿）与定稿轮五项（路径 `/xiaozhi/app/ws`、认证超时 5s、活性 60s、`s` 每连接单调重连从头计、背压 = 发送队列 + 慢消费者断开、快照 = 重连事件重推）全部按推荐口径回写；§6 改为裁决记录；对端同步：`checklists.md` CHK-11/18/19/DEC-9 答复回写、`data-model.md` §3.1/§3.7 待定注记清账、`integration-test.md` 新增 IP-11（真实服务端联调 IT）、`design.md` 契约状态行与增量日志、`spec.md` 增量日志、`changes.md`/`specs.md`/`.loop-state.json` 状态同步。
