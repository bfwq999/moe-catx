# server-api.md — digital-human 服务端接口设计（按子工程：xiaozhi-esp32-server）

> 范围：`xiaozhi-esp32-server`（main/xiaozhi-server）。遵循 server AGENTS.md：异步优先、配置驱动、`logger.bind(tag)`。本文件是该子工程接口契约的**唯一定义处**；设备侧 `xiaozhi-esp32-embedded2-api.md` 只引用，不复制；结构契约见 `./data-model.md`。所有路径相对 `xiaozhi-esp32-server/`。
>
> **契约分层（C-0）**：§1 为**对外契约接口**（下发函数 / MCP 工具 / HTTP 路由 / 跨仓映射声明，带稳定性标注 + 变更记录）；§2 为**跨接口/全局流程**（主题更新下发 → 设备下载 → 校验闭环）；§3 为**内部模块边界说明**（服务端内部实现，非对外契约）。

## 1. 对外契约接口（C-1）

> 稳定性标注：`契约不变`（跨轮次基线）/ `换代不回归`。

### 1.1 `send_xiaozhi(conn, url, action="update")`  [覆盖 AC-27, AC-28]  [稳定性：契约不变]
- 文件：`core/utils/textUtils.py`。
- 入参：`conn`（设备 WebSocket 连接）；`url:string`（主题包下载地址）；`action:string`（默认 `"update"`，缺省即 update）。
- 出参：无（副作用：经 `conn.websocket.send` 下发 `{"type":"xiaozhi","url":<url>,"action":<action>,"session_id":...}`）。
- 失败语义：发送抛异常时仅 `logger.warning`、**不上抛**（会话不中断，同 `send_emote` 口径）。
- 兼容策略：消息结构（`type`/`url`/`action`/`session_id`）与缺省 action 语义跨轮次不变（F-8/数据模型 §4）。
- 处理逻辑：构造消息 → 发送 → 异常仅告警。
- 变更记录：
  - `20261018_asset-restructure-rename` 消息 type 由 `dh_theme` 改为 `xiaozhi`
  - `20261016_server-push-hot-reload` 增加 action 字段（缺省 update、未知忽略）

### 1.2 `send_emote(conn, emotion)`  [覆盖 AC-15, AC-16, AC-35]  [稳定性：语义换代]
- 文件：`core/utils/textUtils.py`。
- 入参：`conn`；`emotion:string`（**当前主题的表情形象名**，取值域 = 该主题声明的形象名；由服务端按「LLM 符号 → 当前主题卡 → 形象」解析得到，见 §1.11）。
- 出参：无（下发 `{"type":"emote","emotion":<emotion>,...}`）。
- 失败语义：发送异常仅告警不上抛（同 1.1）。
- 兼容策略：消息结构与字段名零变更；载荷语义定为「当前主题的表情形象名」（设备侧按主题名直接播放）；既有 `get_emotion` 提符号环节保留；`EMOJI_MAP` 不再作为下发语义的解析依据（退役，AC-113），其符号集仅保留为标准表情符号兜底映射的数据来源（§1.5）。
- 处理逻辑：由 `get_emotion` 从 LLM 回复首段提取表情符号 → 按**当前主题卡清单**（§1.11）解析为卡 → 得到形象名与标准表情 → 下发 emote 消息（F-3 双通道之一）；主题外符号 → 忽略（不换表情、不改心情，AC-108）；标准表情解析结果供心情值加权（AC-109，计算实现属 `20261116_mood-value-system`）。
- 变更记录：`20261018_dynamic-expression-count` 映射目标由预设名改为主题表情名（设备侧两段式解析）。`20261116_standard-emotion-set`（API-CHA-05/06/07）载荷语义定为**当前主题的表情形象名**（按「符号 → 主题卡 → 形象」解析；设备侧按名直接播放、硬编码表退役；AC-105 / AC-110）。

### 1.3 `update_xiaozhi` MCP 工具  [覆盖 AC-27]  [稳定性：契约不变]
- 文件：`plugins_func/functions/update_xiaozhi.py`；经 `plugins_func/register.py` + `loadplugins.py` 自动加载；config.yaml 注释声明"请勿重复加载"。
- 入参：必填 `url:string`（主题包下载地址）；其余参数按工具 schema。
- 出参：`ActionResponse`（成功/失败）。
- 失败语义：非法/空 url → 返回失败 ActionResponse 且**不下发**（不调 `send_xiaozhi`）。
- 兼容策略：工具名与必填参数跨轮次不变（F-8）。
- 处理逻辑：校验 url → 调 `send_xiaozhi` → 返回 ActionResponse；ToolType 取既有资源类（对齐 emoji/clock 更新工具）。
- 变更记录：`20261018_asset-restructure-rename` 工具名由 `update_dh_theme` 改为 `update_xiaozhi`。

### 1.4 `GET /xiaozhi/xiaozhi/download/{filename}`  [覆盖 AC-27]  [稳定性：契约不变]
- 文件：`core/api/xiaozhi_handler.py` + `core/http_server.py` 注册。
- 入参：`filename:string`（路径 basename，仅允许 `.bin` 后缀白名单；`.dhpack`→`.bin` 口径转换）。
- 出参：存在 → 200 + 字节一致；不存在 → 404。
- 失败语义：路径穿越（`../`、绝对路径）→ 403/404 且不越出 `data/xiaozhi/`；filename 校验 basename only + 后缀白名单。
- 兼容策略：路由路径与白名单口径跨轮次不变（F-8/数据模型 §5）。
- 处理逻辑：从 `data/xiaozhi/` 返回资源文件字节；越界拦截。
- 鉴权：**免 JWT 中间件**（设备侧下载链路，设备无 JWT 凭据；经 `auth_middleware.py` 白名单前缀放行，恢复 F-8 既有匿名下载语义）。
- 变更记录：`20261018_asset-restructure-rename` 路由由 `/xiaozhi/dh_theme/download` 改为 `/xiaozhi/xiaozhi/download`。`20261106_dh-expr-pack-ui` 补记鉴权口径：moecat-auth 统一鉴权中间件上线后本路由须白名单放行（设备无 JWT；未放行则设备主题下载 401，破坏 F-8/AC-27 链路，SP-CHA-29）。

### 1.5 标准表情清单跨仓契约声明（服务端持有，仅心情值）  [覆盖 AC-15, AC-18, AC-35, AC-106, AC-109, AC-113]  [稳定性：语义换代]
- 文件：**标准表情清单**的跨仓唯一真源（落点已裁定 CHK-5：资源工具链共享数据目录，服务端与工具链读同一份）；服务端读取侧随清单装配。
- 结构：固定小集合，缺省 6 档——`love +4 / joy +3 / surprise +1 / calm 0 / sad −4 / angry −5`（权重为有界整数，区间 `[-5, +4]`；取值口径见 `data-model.md` §9）。
- 用途边界：**仅用于心情值计算**（卡 → 标准表情 → 权重，AC-109）——不进提示词渲染结果、不参与形象驱动、设备不感知（AC-106）。
- 符号兜底映射：随清单同源维护（存量 23 符号 → 6 档的归类表，数据来源为原 `EMOJI_MAP` 符号集）；卡未标 `standard` 时按符号查此表，仍未知按中性。
- 失败语义：清单项缺权重 → 判清单非法（AC-106）；兜底映射缺符号 → 该符号按中性（不判非法）。
- 兼容策略：服务端 `EMOJI_MAP` 不再作为下发语义的解析依据（退役，AC-113），其符号集仅保留为兜底映射的数据来源。
- 处理逻辑：server pytest `tests/test_standard_emotion_truth.py` **直读清单真源**：6 档齐备 + 权重区间合法 + 符号兜底映射齐备（每符号恰归一档或明确中性），任一不符即 FAIL（AC-106 / AC-109）。
- 变更记录：
  - `20261018_dynamic-expression-count` 映射目标改主题表情名
  - `20261018_asset-restructure-rename` 随通用化命名承接
  - `20261116_standard-emotion-set`（API-CHA-05/06/07）定稿：服务端唯一固定持有**标准表情**（仅心情值）；`EMOJI_MAP` 下发语义退役；LLM 菜单真源移交主题包（§1.11）。
  - `20261116_standard-emotion-set`（API-CHA-08 · 实现对齐）：真源直读守护测试落点由 `tests/test_server_emotion_sync.py` 刷新为 `tests/test_standard_emotion_truth.py`（该文件改写为跨仓退役互证，见 §4；AC-113 退役口径连带、契约内容零变更）｜ batchId `20261116_standard-emotion-set-01`。

### 1.6 `GET /xiaozhi/xiaozhi/list`  [覆盖 AC-75]  [稳定性：契约不变（字段增补 + 响应包络换代，键语义不回退）]
- 文件：`core/api/xiaozhi_handler.py` + `core/http_server.py` 注册。
- 入参：无必填；可选 `Authorization: Bearer <JWT>`（带登录态时解析 `t_user_theme` 该用户当前应用主题：命中项置顶并 `is_default=true`，其余为假；无登录态或无记录时全部为假、清单顺序与索引登记顺序一致）。
- 出参（统一响应体，`20261106_dh-expr-pack-ui` 起）：`{"ok":true,"data":[{id,name,cover,cover_url,url,is_default,expressions,status,member_only,download_progress}]}`——`data` 为清单项数组（项数即 `len(data)`）；`download_progress` 仅带登录态且该用户有进行中的下载时为 0~100，否则为 null；`expressions` 每项 `{id,name,icon,icon_url}`（`icon` 为预览图相对路径——数据契约；`icon_url` 为按 §1.7 asset 路由拼好的绝对地址——移动端 `<Image>` 直接可用，与 `cover/cover_url` 同款约定）。
- 失败语义：索引文件缺失或不可解析 → `ok=true`、`data=[]`、HTTP 200（不 500、不抛栈）；仓库目录不存在同理。
- 鉴权：**免 JWT 中间件**（清单为公开目录数据、无用户敏感字段；经 `auth_middleware.py` 白名单前缀放行），可选登录态由 handler 内部解析（沿用 `_current_user_id`，不另写第二套 JWT 解析）。
- 兼容策略：清单来源由「目录文件名扫描」改为「索引登记」，未被登记的资源文件不再出现在清单；本次新增的 `expressions` / `status` / `member_only` / `download_progress` 为**字段增补、键语义不回退**。响应包络由 `{success,count,data,themes}` 换代为统一响应体 `{ok,data}`（moecat-app server 份 §2.3 归属需求纳入义务）：`themes` 同义兼容键**随之退役**（唯一旧消费方为已不可达旧屏，其余消费方为零），`count` 由 `len(data)` 承载。
- 处理逻辑：读索引 → 逐项构造清单项（`url` 指向下载路由；`expressions` 取自索引登记的表情对象数组、`status` 取 `factory`/`free`/`coming_soon`、`member_only` 取布尔）→ 有登录态则查 `t_user_theme` 解析该用户当前应用主题并置顶标记、附 `download_progress` → 返回统一响应体。
- 变更记录：`20261030_dh-multi-theme` 清单改为按 `data/xiaozhi/index.json` 登记项返回，增 `id/cover/url/is_default` 字段、保留 `themes` 兼容键；无索引时返回空清单而非报错。`20261106_dh-expr-pack-ui` 出参项增 `expressions`（本主题包含的表情对象数组，见 `data-model.md` §5）/ `status`（出厂自带/免费下载/即将上线）/ `member_only`（是否会员专属）/ `download_progress`，承载 `spec.md` F-16 移动端主题包预览与选择界面；带登录态的 `is_default` **真实解析自 `t_user_theme`**（用户当前应用主题持久化，AC-92），不再恒为假；响应包络换代为统一响应体（`{ok,data}`，`themes` 键退役，SP-CHA-28）。

### 1.7 `GET /xiaozhi/xiaozhi/asset/{theme_id}/{rel_path}`  [覆盖 AC-76]  [稳定性：新增]
- 文件：`core/api/xiaozhi_handler.py` + `core/http_server.py` 注册。
- 入参：`theme_id`（须为索引登记项）、`rel_path`（相对主题根目录的路径）。
- 出参：存在 → 200 + 文件字节；未登记标识 / 文件不存在 → 404；缺 `rel_path` → 400；归一化后越出主题资源根目录 → 403。
- 失败语义：任何情况不得<｜hy_place▁holder▁no▁813｜>出 `data/xiaozhi/` 之外的路径。
- 兼容策略：与既有同类（表情/时钟）资源的取资源范式一致（「按 id 定位目录 + 相对路径 + 防穿越」），新接口不影响既有下载路由。
- 处理逻辑：按索引解析主题根目录 → 白名单校验 id → 拼接并归一化路径 → 越界拦截 → 返回文件。
- 鉴权：**免 JWT 中间件**（封面/表情预览图由移动端 `<Image>` 直接按 URL 加载，无携带 Bearer 的通道；经 `auth_middleware.py` 白名单前缀放行）。路由只读登记项内静态资产，无用户敏感数据。
- 变更记录：`20261030_dh-multi-theme` 新增。`20261106_dh-expr-pack-ui` 表情预览图（打包工具链生成、随主题部署、不进设备 bin）经本路由读取（CHK-2 裁决，AC-94）；补记免 JWT 口径（图片 URL 无鉴权头通道，SP-CHA-29）。

### 1.8 `GET /xiaozhi/xiaozhi/update/{theme_id}`  [覆盖 AC-77]  [稳定性：新增（响应包络换代）]
- 文件：`core/api/xiaozhi_handler.py` + `core/http_server.py` 注册。
- 入参：`theme_id`（路径参数）；登录态走 `Authorization: Bearer <JWT>`（必需）。
- 出参（统一响应体，`20261106_dh-expr-pack-ui` 起）：成功 `{"ok":true,"data":{"theme_id":<id>}}`；失败 `{"ok":false,"code":<code>,"message":<人可读描述>}`——`code` 取值：`UNAUTHORIZED`(401) / `INVALID_PARAM`(400，缺参) / `NOT_FOUND`(404，未登记) / `NO_DEVICE` / `NO_DEFAULT_DEVICE` / `DEVICE_OFFLINE` / `PUSH_FAILED`（HTTP 200 + `ok:false`，与既有同族主题下发返回码口径一致；`NOT_FOUND`/`NO_DEVICE`/`NO_DEFAULT_DEVICE`/`DEVICE_OFFLINE`/`PUSH_FAILED` 已按 moecat-app server 份 §4.1 码表加行登记）。
- 失败语义：未在索引登记的 `theme_id` → `NOT_FOUND` 且**不下发**；未绑定设备 / 未设置默认设备 / 默认设备离线 → 对应失败码且**不下发**；默认设备在线 → 经 §1.1 `send_xiaozhi` 下发本主题下载地址（仅一次）→ 写入 `t_user_theme` 该用户当前应用主题记录（`20261106_dh-expr-pack-ui` 起，AC-92；原「不持久化」取舍修订）→ 返回成功。
- 兼容策略：下发的消息结构、action 语义、`type` 名一律沿用 §1.1 `send_xiaozhi`（设备侧解析零改动）；失败码取值与既有表情/时钟/睡眠主题下发完全一致（移动端可直接复用同一套错误文案映射）；缺参码由 `BAD_REQUEST` 归一为码表既有 `INVALID_PARAM`（码表单源，不私造字面量）。
- 鉴权：受 `auth_middleware.py` 保护（fail-closed）：无/坏 Bearer 由中间件短路 401 + `{ok:false,code:UNAUTHORIZED,...}`；handler 内保留 `_current_user_id` 兜底判定（纵深防御，语义一致）。
- 处理逻辑：校验登录态 → 按索引定位主题 → 查询用户设备与默认设备 → 取在线连接 → `send_xiaozhi(conn, url)` → 写入 `t_user_theme` 当前应用主题记录（UPSERT，重复应用覆盖更新）→ 返回统一响应体。
- 变更记录：`20261030_dh-multi-theme` 新增（用户端切换的数字人主题下发入口，替代此前「只有裸下载路由、移动端无可用下发入口」的缺口）。`20261106_dh-expr-pack-ui` 下发成功后写 `t_user_theme`（用户当前应用主题持久化，AC-92）；响应包络换代为统一响应体 `{ok,code?,message?,data?}`（SP-CHA-28），缺参码对齐码表 `INVALID_PARAM`。

### 1.9 设备主题下载进度上报（WS 上行受理）  [覆盖 AC-93]  [稳定性：新增]
- 方向：设备 → 服务端，经既有 WebSocket 上行消息通道；消息 `type=xiaozhi_theme_progress`，载荷含 `theme_id` 与 `progress`（0~100）。
- 受理逻辑：校验设备连接与绑定用户 → 校验 `theme_id` 为索引登记项 → 写 `t_user_theme.download_progress`（该用户行；无行则仅记日志不建行）。
- 终态：`progress=100` 或收到失败终态载荷 → 清空 `download_progress`（置 NULL），移动端下次轮询即退出「下载中」态；非当前应用主题的进度消息忽略。
- 失败语义：非法载荷 / 未登记主题 / 非 JSON → 告警并丢弃，不中断连接。
- 变更记录：`20261106_dh-expr-pack-ui` 新增（CHK-1 裁决：下载进度真实跟踪）。

### 1.10 `GET /xiaozhi/xiaozhi/preview/{theme_id}/{expr_id}`  [覆盖 AC-88]  [稳定性：新增]
- 文件：`core/api/xiaozhi_handler.py` + `core/http_server.py` 注册。
- 入参：`theme_id`（须为索引登记项）、`expr_id`（须为该主题包 `expressions[]` 声明的表情 id）；登录态走 `Authorization: Bearer <JWT>`（必需，受 auth_middleware 保护）。
- 出参（统一响应体）：成功 `{"ok":true,"data":{"theme_id":<id>,"expr_id":<expr>}}`；失败 `{"ok":false,"code":<code>,"message":...}`——`UNAUTHORIZED`(401) / `NOT_FOUND`(404，主题或表情未登记) / `NO_DEVICE` / `NO_DEFAULT_DEVICE` / `DEVICE_OFFLINE` / `PUSH_FAILED`（200 + `ok:false`，与 §1.8 同族）。
- 失败语义：未登记主题 / 未登记表情 → `NOT_FOUND` 且**不下发**；设备侧失败分支同 §1.8（均不下发）。
- 处理逻辑：校验登录态 → 按索引定位主题并校验 `expr_id` 在其 `expressions[]` 内 → 查询用户默认设备在线连接 → 经 §1.2 `send_emote(conn, expr_id)` 下发单表情播放（设备侧 `PlayByName`，embedded2-api §1.3.x 对照表）→ 返回成功。
- 兼容策略：不切换主题包、不写 `t_user_theme`、不持久化（AC-88「试看」语义）；设备侧零改动（复用既有 emote 消息）。下发载荷为**主题表情形象 id**（属 `emote` 载荷取值域的第二形态，判定优先级待 DEC-4 裁定）。
- 变更记录：`20261106_dh-expr-pack-ui` 新增。〔实现期补记 SP-CHA-28〕mobile-ui §4 原写「试看不新增路由」，但既有 `/xiaozhi/emoji/preview` 为表情包图片浏览语义（非设备播放）、app 侧无任何可触发单表情下发的既有路由——按「设备侧零改动、复用 send_emote 命令族」的冻结意图落本路由（疑点已记 PR 待定项）。

### 1.11 按当前主题渲染表情卡清单并注入提示词  [覆盖 AC-107, AC-108, AC-112]  [稳定性：新增]
- 用途：提示词中的表情清单段（`agent-base-prompt.txt` 现写死的 23 行「符号 名称 — 描述」）改为**按设备当前主题动态渲染**——模板中的该段替换为占位符（`{{expression_list}}`），渲染时注入当前主题**卡清单**的逐项渲染结果。
- 数据来源：服务端主题索引中该主题条目登记的 `cards[]`（部署时由工具链登记，AC-112）；卡内容随主题包走，服务端不维护。
- 入参：设备当前主题标识（判定口径见 §1.12）。
- 出参：① 该主题的表情卡清单（每项符号 / 语义名 / 描述）；② 渲染好的表情清单文本段。
- 失败语义：主题未登记 → 空清单（渲染空段，可判定）；主题无卡 → 同为空段（该主题无 LLM 表情可用）；卡缺描述 → 部署登记期已校验拒绝（AC-105）。
- 兼容策略：`emoji_enabled` 开关语义不变（关闭时不渲染任何表情清单）；提示词模板其余段落零变更；LLM 侧仍只输出**符号**（不感知主题内部命名与形象）。
- 处理逻辑：读服务端主题索引（`index.json`）→ 取该主题 `cards[]` → 逐项渲染「符号 语义名 — 描述」→ 注入模板占位符；换主题后重渲染（AC-107）；同一清单同时供下发解析使用（§1.2，AC-108）。
- 变更记录：`20261116_standard-emotion-set`（API-CHA-06 / API-CHA-07）新增。

### 1.12 设备当前主题上报与判定  [覆盖 AC-107, AC-108, AC-110]  [稳定性：新增]
- 用途：服务端渲染提示词（§1.11）与解析下发（§1.2）均需知道设备**实际装载**的主题；现状设备不持久化当前主题、服务端仅知 `t_user_theme`（用户当前应用主题），存在偏差。
- 方向（已裁定 DEC-5）：设备经既有 WS 上行通道上报当前主题标识（消息类型与载荷为契约）；服务端以**设备上报为准**、`t_user_theme` 作回退。
- 失败语义：未上报 / 上报未登记主题 → 回退到 `t_user_theme`；仍无 → 空清单 + 不下发主题表情（不得臆造）。
- 兼容策略：不新增连接级握手字段；上报为轻量消息，不影响既有会话链路。
- 变更记录：`20261116_standard-emotion-set`（API-CHA-06 / API-CHA-07）新增。

## 2. 跨接口/全局流程（C-2）

### 2.1 主题更新下发闭环（F-8）
```
MCP update_xiaozhi(url) ──校验──► send_xiaozhi(conn, url, "update")
        │                                  │ WS 下发 {type:xiaozhi,url,action}
        ▼                                  ▼
  失败 ActionResponse(不下发)      设备 human update <url>
                                      │ HTTP GET /xiaozhi/xiaozhi/download/<file>
                                      ▼
                                  下载→校验→翻槽→热替换（见 xiaozhi-esp32-embedded2-api §1.1/§2）
```
- 服务端只负责"提供下载路由 + 下发指令"；**服务端持有标准表情清单**（固定 6 档，仅心情值，§1.5）并按当前主题渲染**主题卡清单**供提示词注入（§1.11，卡内容随主题包走、服务端不维护）；不管理主题包版本仓库（F-8/数据模型 §5/§8/§9）。
- 下发 URL 由调用方（MCP 工具参数/管理端）给绝对地址；服务端不猜设备网络位置（与 OTA 接口同约定）。
- 设备经 slirp 以 `http://10.0.2.2:<port>/...` 访问（联调先例）。

### 2.2 用户端主题切换闭环（F-13）
```
移动端 list ──► http GET list ──► 索引登记项（含 name/cover/url）
      │ 选中 + 点「应用」
      ▼
http GET update/{theme_id}（Bearer）
      │ 校验登录 → 定位登记项 → 查默认设备 → 在线？
      ▼ 否                                    ▼ 是
 NO_DEVICE / NO_DEFAULT_DEVICE /       send_xiaozhi(url=下载路由地址)
 DEVICE_OFFLINE（均不下发）                     │ 成功后写入当前主题记录
                                               ▼
                        设备 UpdateDigitalHumanTheme(url) → 下载→校验→翻槽→热替换（设备侧，F-8）
```
- 服务端在整个链路上只做三件事：**登记**（索引）、**提供地址**（下载路由）、**通知设备**（既有下行消息）；不介入设备侧好坏包判定与槽位决策。
- 清单里的下载地址即切换时下发的同一地址（单一来源，避免两处不一致导致下发后设备拉到别的文件）。
- 变更记录：`20261030_dh-multi-theme` 新增本节（用户端切换闭环），既有 §2.1 MCP 更新闭环语义不变。

## 3. 内部模块边界说明（C-3，非对外契约）

- `core/api/xiaozhi_handler.py` 的路由注册与字节读取、`plugins_func/loadplugins.py` 的自动加载、`logger.bind(tag)` 打标——均为服务端内部实现细节，随实现微调，不触发跨子工程评审。
- 服务端**不在范围内**（防蔓延）：主题包的**上传/管理**界面（manager-web/mobile）只提供下载路由与下发能力；多主题包仓库管理（版本列表/回滚指定历史版本）只做"URL → 下载 → 校验 → 翻槽 → 热替换"单链；服务端持有**标准表情清单**（固定集合，仅心情值）但**不维护任何主题的卡内容**（随主题包走）（F-8/数据模型 §5/§8/§9）。

## 4. 测试契约（server pytest，引用不复制）
| 文件 | 覆盖 |
| --- | --- |
| `tests/test_send_xiaozhi.py` | 消息结构（type/url/action/session_id）/ 默认 action / 连接异常不抛 / MCP 工具注册+schema+调用（AsyncMock `assert_awaited_once_with`）/ 非法 url 不下发 / 路由 200 / 404 / 路径穿越 |
| `tests/test_standard_emotion_truth.py` | 标准表情清单真源存在 / 6 档齐备且权重区间合法 / 符号兜底映射齐备（每符号恰归一档或明确中性）/ 两种读法一致（跨仓漂移守护）（AC-106 / AC-109） |
| `tests/test_server_emotion_sync.py` | 跨仓退役互证：设备侧 `server_emotion_map.h` 已删 + embedded2 `main/` 退役符号零命中扫描 + 下发域=主题形象名（AC-113） |
| `tests/test_xiaozhi_theme_repository.py` | AC-75 清单只认索引登记项（含未登记文件不入清单 / 无索引返回空清单，统一响应体 `{ok,data}` 断言）；AC-76 封面字节一致 + 未登记 404 + 穿越 403 + 缺参 400；AC-77 未登录 401 / 未登记 404 / 成功下发一次且 URL 指向登记表登记的下载路由 / 无设备·无默认设备·离线·下发异常四分支均不下发；AC-78 真实仓库下 robot 主题登记在册且下载字节与仓库文件一致；`20261106_dh-expr-pack-ui` 增：AC-92 应用写 `t_user_theme` + 清单 `is_default` 置顶回显（重复应用覆盖更新）、AC-94 asset 路由读取预览图（200+字节一致）、清单项 `expressions`/`status`/`member_only`/`download_progress` 字段面 |
| `tests/test_xiaozhi_theme_progress.py` | `20261106_dh-expr-pack-ui` 新增：AC-93 进度链受理（合法消息写 `download_progress` / 清单回显 / 终态清空 / 未登记主题与非法载荷丢弃不断连 / 无行用户不建行 / 非当前应用主题忽略）——即 IT-11 服务端侧主断言 |
