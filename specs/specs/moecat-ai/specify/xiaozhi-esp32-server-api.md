# 服务端接口设计：moecat-ai（按需拉取 · 响应回填 · 零存储）

> 子工程：`xiaozhi-esp32-server`。本份是服务端为本特性新增的 HTTP 端点与设备工具调用映射的**唯一定义处**；载荷字段引 `data-model.md` 的 `TBL-2` / `TBL-4`，设备侧契约见 `sound-volume` / `screen-brightness` / `ambient-light` 各自的 `xiaozhi-esp32-embedded2-api.md`（**已交付**，本组件 embedded2 份已删，见 `design.md` D-CHA-04；方言无设备端工具——批 3 升级点，见 `spec.md` INV-6），移动端呈现见 `xiaozhi-esp32-mobile-ui.md`（移动端不设 `-api.md`，五个上行端点的移动端调用方引本份 API-1）。
> **状态**：**frozen（契约冻结 2026-11-07，闭环轮按 CHK-3「主动拉取」/CHK-7「进页请求」改写，API-CHA-05；真实链路轮 2026-11-08 API-CHA-07 补全 API-2 回包尾注解析口径——端点契约形状零变更）**。
> **基线符合性：通过**（`AGENTS.md`：异步优先、HTTP handler 落 `core/api/`、provider 可插拔、loguru 标签、DB 演进走纯 SQL 迁移且 `models.py`/迁移/`schema.sql` 三处同步；本期**零 DB 演进**，结论见 `design.md` §4）。
> **复用边界**：统一响应体 `{ok,code?,message?,data?}`、错误码表、设备 WS 通道与 MCP 请求-响应机制（`call_mcp_tool`）、默认设备查询与连接解析范式 —— 全部复用既有实现；本份只登记本特性端点、工具映射与响应载荷，不改机制、不新增错误码、**不建任何推送桥 / 帧扇出**（拉取口径，无推送事件）。
> **零存储红线**：不新增表 / 列 / 迁移、不改 `sql/schema.sql` 与 `core/user/models.py`、不建立以设备为键的状态缓存（TBL-2 / AC-16 / AC-22）。

## 0. 包级源码目录结构（先总）

```
core/
├── api/ai_settings_handler.py                 [新增] 5 个上行端点（1 GET 聚合 + 4 POST 设置）
├── providers/tools/device_mcp/ai_settings_fetch.py [新增] 设备取值/写入聚合（沿 volume_fetch.py 范式）
├── providers/tools/device_mcp/volume_fetch.py [复用不动] 音量读取范式（可复用其 call_mcp_tool 用法）
├── http_server.py                             [修改] 注册 5 条路由
├── user/models.py                             [复用不动] 零字段变更
├── user/device.py                             [复用不动] 复用绑定设备列表（默认设备从中选取）
└── websocket_server.py                        [复用不动] 设备通道零改动
sql/{migrations/,schema.sql}                   [复用不动] 零新增迁移
tests/test_ai_settings.py                      [新增] 端点 / 聚合 / 零存储测试
```

## 1. API-0 契约边界

| 边界 | 口径 |
|---|---|
| 对外（移动端 → 服务端） | 1 个 `GET /xiaozhi/ai/settings` 聚合端点 + 4 个 `POST /xiaozhi/ai/settings/<x>` 设置端点，一律返回统一响应体 |
| 对外（服务端 → 移动端） | 无推送；一切取值都由移动端请求发起、服务端即时应答（INV-2 / CHK-3） |
| 对外（服务端 ↔ 设备） | 复用既有设备通道 MCP 请求-响应（`call_mcp_tool`）：下发读取 / 写入工具调用、等待回包；**握手 / 会话 / 保活零改动、无 notification 分发改动** |
| 内部 | 默认设备解析、在线连接解析、命令与取值转写、回包文本解析 |
| 不属本契约 | 设备通道协议语义；app WS 通道（`moecat_home_forward.py` 本组件零改动）；`t_devices` 表结构；设备状态历史 / 查询接口 |
| 永久不属本契约 | 任何形式的设备状态持久化或缓存；把设备值写入 `t_devices.current_*` 类既有列 |

## 2. API-1 对外契约

### API-1 五个上行端点（移动端 → 服务端）

- **用途**：把移动端一次取值 / 设置意图转成对当前默认设备的读取或写入工具调用，等待设备回包后以统一响应体返回解析结果；**不写库、不缓存**。

| 路径 | 方法 | 入参 | 设备工具调用 | 成功 `data` | 覆盖 AC |
|---|---|---|---|---|---|
| `/xiaozhi/ai/settings` | GET | 无 | `device.get_volume` + `device.get_brightness` + `device.get_ambient_light` 各 1 次（依次 await） | `{volume:int, brightness:int, rgb:{r,g,b}}`（TBL-4.F-1；**无 dialect**——设备端方言工具未落地，INV-6） | AC-18, AC-21 |
| `/xiaozhi/ai/settings/volume` | POST | `{v:number}` 0–100 夹紧 | `device.set_volume(v)` | `{volume:<设备确认值 int>}` | AC-1, AC-3 |
| `/xiaozhi/ai/settings/brightness` | POST | `{v:number}` 0–100 夹紧 | `device.set_brightness(v)` | `{brightness:<设备确认值 int>}` | AC-4, AC-6 |
| `/xiaozhi/ai/settings/rgb` | POST | `{r,g,b}` 各 0–255 夹紧 | `device.set_ambient_light(r,g,b)` | `{rgb:{r,g,b:<设备确认值>}}` | AC-7 |
| `/xiaozhi/ai/settings/dialect` | POST | `{dialect:string}` 7 枚举校验 | **无（骨架）**：校验后不下发设备、不持久化（INV-6②，批 3 升级点） | `{dialect:<受理回显>}` | AC-10, AC-12 |

- **出参**：统一响应体 `{ok:true, data:{...}}`（成功＝设备回包已解析，值为设备确认值）；形状与码表引 moecat-app server 份 §2.1 / §4。
- **错误·失败语义**：缺参 / 类型非法 / 非枚举 → `{ok:false, code:'INVALID_PARAM', message}`，不下发工具调用（dialect 非枚举同样拒绝）；未登录或令牌无效 → `UNAUTHORIZED`；无默认设备 / 设备离线 / 工具不存在 / 回包错误（`isError`） / 回包解析失败 / 超时 → `{ok:false, code:'SERVER_ERROR', message:'设备离线或不可达'}`，**不排队、不重试、不落库、不造值**（AC-3 / AC-23）；GET 聚合中任一读取调用失败 → 整体失败态（不部分返回、不造缺项值）。HTTP 状态码沿用既有 400 / 401 / 500 口径。
- **兼容策略**：路径前缀 `/xiaozhi/` 沿用既有 app 侧端点约定；鉴权复用全局 JWT 中间件与既有 `_current_user_id` 解析单点，不另写第二套；错误码只用 moecat-app 已冻结码表既有值，**不新增码**（CHK-8：不新增 `DEVICE_OFFLINE`，统一 `SERVER_ERROR` + `message`）。
- **处理逻辑**：① `request["user_id"]`（鉴权中间件注入）→ ② 绑定设备列表取 `is_default` 一台（复用 `core/user/device.py::list_devices` 既有选取范式）→ ③ 经 `ws_server.get_online_device_ids()` 与连接表按 `device_id` 解析在线连接与 `mcp_client`（复用 `_resolve_default_conn_async` 同构范式），离线即失败态 → ④ 调 `ai_settings_fetch` 对应函数（GET＝逐项读取聚合；POST＝单写入）→ ⑤ 解析回包进统一响应体立即返回；确认值以设备回包为准（如 `device.set_volume` 回传实际音量），服务端不改写。
- **变更记录**：`20261102_moecat-ai` 纠偏轮新增（API-CHA-04，4 端点）；闭环轮改写：新增 GET 聚合端点（CHK-7）、set 端点改「等待回包 + 返回设备确认值」（CHK-3 拉取口径）、dialect 端点定骨架语义（API-CHA-05）。

### API-2 设备工具调用与回包解析（服务端 ↔ 设备，内部契约）

- **用途**：封装本特性对设备读取 / 写入工具的调用与回包文本解析；唯一新增落点 `core/providers/tools/device_mcp/ai_settings_fetch.py`（沿 `volume_fetch.py::fetch_device_volume` 同构范式）。
- **工具名映射**：设备端注册名为 `device.get_volume` / `device.get_brightness` / `device.get_ambient_light` / `device.set_volume` / `device.set_brightness` / `device.set_ambient_light`；`call_mcp_tool` 按 sanitize 后键（`device_get_volume` 等）寻址，下发帧经既有 `name_mapping` 映射回原名——本模块只传 sanitize 键，不碰映射机制。
- **回包解析口径**：工具回包为 `content[0].text` 文本——`get_volume` / `set_volume` / `get_brightness` / `set_brightness` 为十进制整数字符串；`get_ambient_light` / `set_ambient_light` 为 `"<r>,<g>,<b>"`（可能带尾注后缀，解析时剥除：`" (default)"` 未显式设置标注，及 set 回执的 `" (light=applied|held:session|no-lamp|failed)"` 硬件生效状态标注——数值本体恒在标注之前，API-CHA-07 按真实固件回执补全）。解析失败 / 越界 / 缺 text → `ValueError`，由端点层转失败态，**不造值**。
- **错误·失败语义**：`RuntimeError`（MCP 未就绪 / 回执 isError）、`ValueError`（工具不存在 / 解析失败）、`TimeoutError`（超时，默认 30s）→ 端点层统一转 `SERVER_ERROR` 失败态；服务端零留存（无缓存 / 落库 / 文件）。
- **覆盖 AC**：AC-15（读回验证）, AC-18, AC-19。
- **变更记录**：闭环轮新增，替代原「API-2 设备上报 → app 推送帧转写」（该推送桥随 CHK-3 拉取口径作废删除，API-CHA-05）；真实链路轮（2026-11-08，API-CHA-07）回包解析口径补全 set_ambient_light 的 ` (light=…)` 尾注——IT-9 真实三端联调实测 QEMU 真固件回执 `"51,77,102 (light=no-lamp)"`，原仅剥 `" (default)"` 的解析对真实回执必失败（误报 SERVER_ERROR），已修复并以真实回执格式单测回归（`tests/test_ai_settings.py::TestRealReceiptParseUnit`）。

## 3. API-3 编排（时序 · 失败传播）

| 场景 | 顺序 | 失败传播 |
|---|---|---|
| 聚合取值 | GET 端点 → 解析用户 → 默认设备 → 在线连接 → 逐项读取工具调用（volume → brightness → ambient，任一失败即止） → 聚合 `data` 返回 | 任一环失败即失败态响应体，无部分返回、不造值（AC-18 / AC-23） |
| 单项设置 | POST 端点 → 参数夹紧 / 枚举校验 → 默认设备 → 在线连接 → 写入工具调用 → 确认值解析 → 返回 `{ok:true,data:{<项>:确认值}}` | 缺参 / 非枚举即 `INVALID_PARAM` 且调用数 0；设备侧失败即 `SERVER_ERROR`（AC-3） |
| 方言受理 | POST 端点 → 枚举校验 → 受理回显 `{ok:true,data:{dialect}}`（骨架，无设备调用、无持久化） | 非枚举即 `INVALID_PARAM`（AC-12） |

- **零状态时序**：三条链路中服务端持有的都只是单次调用内的局部变量，函数返回即消失；进程重启后不读取任何本地状态，移动端重进屏即重新拉取（AC-22）。

## 4. API-4 内部模块（物理落点与职责）

| 落点 | 职责 | 依赖 |
|---|---|---|
| `core/api/ai_settings_handler.py` | 5 个上行端点、参数校验与夹紧、默认设备解析、失败态转写、统一响应体 | `BaseHandler` 响应辅助、`core/user/device.py`、`ws_server` 连接解析 |
| `core/providers/tools/device_mcp/ai_settings_fetch.py` | 读取聚合（三工具）与单项写入、回包文本解析 | 既有 `call_mcp_tool`、`volume_fetch.py` 范式 |
| `core/http_server.py` | 注册 5 条路由 | aiohttp |
| `tests/test_ai_settings.py` | 端点参数/失败态、聚合解析、离线不造值、零落库断言 | pytest |

## 5. 零存储核对清单（AC-16 判据）

| 核对项 | 期望 | 核对方式 |
|---|---|---|
| 新增迁移脚本数 | 0 | `sql/migrations/` 差异 |
| `core/user/models.py` 新增字段数 | 0 | 模型差异 |
| `sql/schema.sql` 改动 | 0 | 文件差异 |
| 以 `deviceId` 为键的状态缓存 / 最近值字典 | 0 | 静态扫描 + IT 落库桩调用数 0 |
| 服务端重启后可取得设备三值 | 由按需拉取提供 | 重启重放 IT（IP-8 / IT-8） |

## 6. 变更记录

- `20261102_moecat-ai` ⑤ 用户验收纠偏回流（2026-11-07，API-CHA-06）：dialect 端点枚举校验值集随 `data-model.md` §4（DM-CHA-06）改回原型 7 值 `mandarin/cantonese/shanghai/sichuan/changsha/wu/minnan`（用户拍板「改回原型方言集」）；端点路径 / 请求体 / 受理回显形状 / 骨架语义零变更。端点与载荷契约零变更。（受影响 AC-10, AC-12）
- `20261102_moecat-ai` 闭环轮（2026-11-07，API-CHA-05，CHK-3/CHK-7/CHK-8 用户答复回写）：链路改「按需拉取 + 响应回填」——**新增** API-1 GET 聚合端点（`GET /xiaozhi/ai/settings`，CHK-7「进入页面就主动请求设备数值」）、**改写** 4 个 set 端点为「等待设备回包 + 返回设备确认值」、dialect 端点定骨架语义（INV-6②）；**删除**原 API-2（上报转写推送帧）与 API-3（认证触发快照）与 API-4（`settings` 事件登记）——拉取口径下无推送事件，`moecat_home_forward.py` / app WS 通道零改动；新增 API-2 设备工具调用与回包解析（内部契约）；错误码按 CHK-8 统一 `SERVER_ERROR`。工具名按已交付设备端契约（独立组件批 1）落定。
- `20261102_moecat-ai` 用户纠偏（2026-11-06）：本组件 `xiaozhi-esp32-embedded2-api.md` 整份删除、内容不迁移——设备端契约分散到 `sound-volume` / `screen-brightness` / `ambient-light` / `multilingual` 各自 embedded2 份（`20261106_split-device-settings`）；header 与 API-1 / API-3 引用改指独立组件，正文保留的四合一工具名为本份登记口径，实际设备工具名归批 2 聚合时对齐。端点、转写映射与 AC 零变更。（D-CHA-04）
- `20261102_moecat-ai` 用户纠偏（2026-11-05）：移动端不设 `-api.md`；header 的「移动端消费」改指 `-ui.md`，API-4 的事件登记口径改指 `moecat-app` 已冻结 `registerEvent` 机制；服务端端点、转写映射与 AC 零变更。（D-CHA-03）
- `20261102_moecat-ai` 纠偏轮新增（2026-11-05，用户拍板「按推荐口径重做」）：服务端由「未写」补齐为「请求转命令 + 上报转推送 + 零存储」；新增 API-1~API-4、编排、内部落点与零存储核对清单；明确 app 通道复用 moecat-app 已冻结契约、错误码不新增、设备通道零改动。（API-CHA-04，受影响 AC-1, AC-3, AC-4, AC-6, AC-7, AC-10, AC-12, AC-16, AC-18~AC-23, AC-27）

## 20261128_ai-settings-switch-timeout 服务端接口内部判据增量（取证后定稿）

> 对外 HTTP 契约零变更：五个端点路径 / 入参 / 响应体 / 错误码 / 状态码在本需求中**一字不改**；本增量只约束 WS 连接注册时的内部判据（不碰任何 HTTP handler 代码）。

- **API-CHA-09-a 重连时旧连接失效**：`WebSocketServer.register_connection`（`core/websocket_server.py`）注册新连接时，锁内收集同 device_id 旧连接快照 → append 新连接 → 锁外 `await old.mcp_client.mark_suspect()`（120s 冷却）。不改 `ready`、不关 WS、不删索引、不触发设备重连；不同 device_id 不受影响（AC-37 / AC-40）。
- **API-CHA-09-b 连接选择自然受益**：`select_device_connection`（`base_handler.py:83-101`）既有 `is_suspect()` 跳过逻辑无需改动——旧连接 suspect 后，新连接未 ready 时倒序遍历不再回退选中旧连接 → 返回 `None` → 五个端点既有 `_device_fail()` 立即返回 `{ok:false, code:'SERVER_ERROR', message:'设备离线或不可达'}`，工具调用数 0、无 30s 等待（AC-38）。
- **API-CHA-09-c 正常路径零变更**：新连接 MCP ready 后取值仍走既有链路三工具各 1 次；`call_mcp_tool` 超时自愈等既有行为不变（AC-39 / AC-41）。
- **覆盖 AC**：AC-37 / AC-38 / AC-39 / AC-40 / AC-41。
- **变更记录**：`20261128_ai-settings-switch-timeout/API-CHA-09`｜状态 `synced`（取证后定稿，实测已验）｜batchId `20261128_switch-timeout-b1`｜对端需求份：F-13 / AC-37~AC-41（F-CHA-10）；对端设计主纲：D-CHA-11。

## 20261121_ai-settings-relocate 服务端接口引用更新（SPEC 步骤 4 · CHK 待裁定）

- **API-CHA-08**：本组件服务端端点引用改写——方言端点 `POST /xiaozhi/ai/settings/dialect` 删除（原骨架），改指 xiaozhi-service server-api §1.15 的语言清单端点与语言设置端点（经 `device.set_language`）；角色绑定/唤醒词更新端点引用既有（归 xiaozhi-service / moecat-device），本组件零新接口、零服务端改动。关联 AC-10/AC-12/AC-34~36。
