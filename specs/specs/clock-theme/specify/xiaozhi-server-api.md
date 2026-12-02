# 接口设计：xiaozhi-server 子工程（现状）

- 契约来源：本文件即服务端侧契约定义处（设备侧消费口径见 `embedded2-api.md` §1.11/§1.12）
- 宪法符合性：通过（沿用既有下发通道与工具注册机制，不新增消息类型）
- 分层：对外契约见 §1；代码落点（文件结构）见 §0

## 0. 功能代码文件结构（代码落点）

> 本节列本功能在 `xiaozhi-esp32-server/` 的**代码落点**（as-built，2026-10-27 逐文件核对）；标注约定：`★` = 本需求新增/修改，其余为复用不改动。接口契约见 §1；本节非对外契约，变更不触发跨子工程评审。

```text
xiaozhi-esp32-server/
├── core/
│   ├── api/
│   │   ├── clock_handler.py         ★ 新增：ClockHandler（§1.3 全部移动端 HTTP 路由）——
│   │   │                               handle_list(L423) / handle_update(L154，异步分支 _push_task L311 经 MCP 工具
│   │   │                               `self.clock.update_and_reload`（MCP_CLOCK_TOOL L23）下发) /
│   │   │                               handle_progress(L395) / handle_download(L509，§1.2 下载路由实际在此) /
│   │   │                               handle_asset(L556)；含 JWT→用户→默认设备解析与业务码全集
│   │   ├── clock_task_store.py      ★ 新增：异步下发进度任务存储（create_task/update_progress/
│   │   │                               update_clock_progress/finish_task/get_task/drop_task，§1.3 progress 数据源）
│   │   ├── timezone_handler.py      ★ 新增：TimezoneHandler（§1.5 移动端 `POST /xiaozhi/timezone`）：鉴权→默认设备解析→写 `t_devices.timezone_offset`（data-model §5.3.4）→对在线设备经 MCP 工具 `self.device.set_timezone` 下发；含业务码全集（UNAUTHORIZED / NO_DEVICE / BAD_REQUEST / DEVICE_OFFLINE）
│   │   ├── xiaozhi_handler.py       复用：通用连接与会话通道（不改动；见文末变更记录——旧清单误记本文件为 ★ 修改）
│   │   └── base_handler.py          复用：BaseHandler（_json / CORS / logger.bind，不改动）
│   ├── utils/
│   │   ├── clock_container.py       ★ 新增：容器/清单校验与遍历（validate_container_bytes L37 /
│   │   │                               validate_container_file / iter_registered_themes / validate_manifest_bg，
│   │   │                               与 data-model.md §1 格式口径对齐，供 handler 与测试复用）
│   │   └── textUtils.py             复用：send_xiaozhi(conn, url, action) 支持任意 action 字符串（不改动）
│   └── http_server.py               ★ 修改（L9 import ClockHandler；L28 实例化；L162~216 注册时钟路由：
│                                   update / download/{id} / download/{id}/{filename} / asset/{id}/{rel} / list / progress + 各自 options）
├── plugins_func/
│   ├── functions/
│   │   └── update_clock_theme.py    ★ 新增：MCP 函数工具 update_clock_theme（§1.1，L50 注册，ToolType.SYSTEM_CTL；
│   │                                 L38 纯函数 is_valid_clock_theme_url 白名单校验；报文经 send_xiaozhi 携带
│   │                                 action=update_clock_theme，与数字人/睡眠共用 xiaozhi 通道仅动作名区分）
│   │   └── set_device_timezone.py    ★ 新增：MCP 函数工具 set_device_timezone（§1.5，L? 注册，ToolType.USER_CTL；报文经 send_xiaozhi 携带 action=self.device.set_timezone，参数 timezone_offset，与时钟主题共用 xiaozhi 通道仅动作名区分）
│   ├── register.py                  复用：register_function / ToolType / ActionResponse（不改动）
│   └── loadplugins.py               复用：functions 目录自动扫描加载（零注册表改动）
├── data/clock/                      主题托管目录（as-built）：
│   ├── index.json                   ★ 新增：清单（clocks[]：id/name/path/cover）
│   └── default/ · tuesday/          ★ 新增：各主题目录（manifest.json + clock.bin + 封面 gif；口径见 ../data-model.md）
└── tests/
    ├── test_update_clock_theme.py   ★ 新增：UT-37~UT-39（§1.1 工具：url 校验纯函数 + 报文 action 断言）
    └── test_clock_containers.py     ★ 新增：容器/清单校验往返回归（core/utils/clock_container 消费侧护栏，
                                      即 scripts-api.md §0.1 曾建议的"打包→解析往返"校验的服务端落地）
```

- **落点纪律**：
  1. HTTP 接口落在新建 `core/api/clock_handler.py`（子类化 BaseHandler），路由注册进 `core/http_server.py` 既有注册块；不借用 `xiaozhi_handler` 承载时钟路由。
  2. 函数工具按 `plugins_func/functions/` 目录约定新增（装饰器注册 + loadplugins 自动加载），url 校验为**纯函数**可 pytest 直测；下发复用 `send_xiaozhi`，不新增消息类型。
  3. 容器格式校验集中一处（`core/utils/clock_container.py`），handler 与测试共同消费，防止双口径漂移。
  4. 服务端验证走 pytest（`tests/test_*clock*.py`），不引入设备侧测试框架。
- 变更记录：
  - 20261027_rebuild-clock-theme 按规范补 as-built 代码文件结构：逐文件核对——补入漏列的 `clock_task_store.py`、`clock_container.py`、`http_server.py` 路由注册、`data/clock/` 托管目录与 `test_clock_containers.py`；**纠正不实条目**：`xiaozhi_handler.py` 实际零 clock 引用、未改动（旧清单记 ★ 修改），§1.2 下载路由真实落点为 `clock_handler.handle_download`
  - 20261027 同日按用户要求将本节由 §3.1 前移至 §0（目录结构放前面）
  - 20261109_device-http-auth（跨组件增量，需求主档在 framework）§1.4 补今日主题路由授权语义：设备端路由接受用户 JWT 或设备 token（HMAC，`AuthHttp` 自动注入），设备身份经绑定关系解析归属用户；业务口径与 AC-17 失败语义零改判。关联 AC：framework AC-95/96；batchId：`20261109_device-http-auth-B1`。
  - 20261114_device-timezone 增量：§0 代码落点新增 `core/api/timezone_handler.py`（§1.5 `POST /xiaozhi/timezone`）、`plugins_func/functions/set_device_timezone.py`（MCP 工具 `self.device.set_timezone`，ToolType.USER_CTL）；`core/http_server.py` 注册块新增 `/xiaozhi/timezone`（POST）；`t_devices.timezone_offset` 列需新增迁移（data-model §5.3.4）。关联 AC：F-3 AC-30~AC-33；batchId：`20261114_tz-b1`。

## 1. 对外契约接口

### 1.1 `update_clock_theme`（系统控制类工具）—— 下发时钟主题更新 [覆盖 AC-11] [稳定性：契约不变]

- 用途：向指定设备下发一次时钟主题更新通知，携带主题包下载地址。
- 入参：
  - `url:string` —— 主题包下载地址（来源 AC-11）；须落在既有的地址白名单校验口径内。
  - 连接上下文由既有会话框架注入，不作为入参。
- 出参：下发成功返回确认文本；地址不合法返回拒绝文本。
- 失败语义：地址为空或不落在白名单 → 拒绝下发、不产生报文；会话未就绪 → 既有通道路由拒绝，不抛未处理异常。
- 兼容策略：复用既有通用下发函数（类型恒定、靠动作名区分），不新增消息类型；动作名 `update_clock_theme` 与既有的其它动作互不误判（UT-39）。
- 处理逻辑：
  1. 校验地址非空且落在白名单；
  2. 组装报文：`type` 沿用既有通用类型，新增 `action` 取值为 `update_clock_theme`，携带下载地址；
  3. 经既有异步下发通道投递；
  4. 返回确认文本。

### 1.2 下载路由 —— 提供主题包文件 [覆盖 AC-11] [稳定性：契约不变]

- 用途：让设备能实际取到主题包。
- 入参：主题包文件名（受限字符集，仅允许容器文件名形态）。
- 出参：文件字节流。
- 失败语义：文件不存在或后缀不在白名单 → 返回 404；不做目录穿越。
- 处理逻辑：白名单后缀校验 → 读取文件 → 返回。

### 1.4 今日主题解析 —— 节假日 > 星期 > 默认 [覆盖 AC-16 / 新本领] [稳定性：新增]

- 用途：供设备每日零点拉取当日应展示的时钟主题；**「今天该用哪张」的判定权在服务端**，设备只取回并呈现。
- 入参：`date:string`（设备本地日期，可选；缺省按服务端当日解析）；用户所选主题包由「用户→默认设备→所选包」的既有绑定关系推导，不另行入参。
- 授权语义（20261109_device-http-auth 增量 · 方案 A · **已冻结 2026-11-09**）：本路由属**设备端路由**——设备每日零点调用，鉴权接受两类凭证：① 用户 JWT（移动端/既有链路不变）；② **设备 token**（OTA 下发的 HMAC `websocket.token`，经 framework `AuthHttp` 自动注入；中间件校验后注入设备身份，handler 按「设备 → 绑定用户」解析归属用户，业务口径零改判）。无凭证或凭证失效 → 既有 `UNAUTHORIZED` 401 语义；设备侧按 AC-17 保持当前主题。
- 出参：今日主题的下载地址（`ClockItem.url` 形态）与其标识。
- **包类型分支（`API-CHA-01`，覆盖 AC-20 / AC-21）**：`package_type='normal'` 恒返回包内默认主题、不读星期/节假日槽位；`package_type='week'` 走下方三级优先级。存量行默认 `normal`，旧调用行为不变；包的字段定义以 `data-model.md` §5（索引文件真源） 为唯一真源。
- 解析优先级（**仅 `week` 包，自上而下，命中即止**）：
  1. **节假日**：当日命中包内某节假日主题的生效日期 ⇒ 返回该节假日主题；
  2. **星期**：返回包内对应当天星期（周一~周日）的主题；
  3. **默认**：以上均无匹配 ⇒ 返回包内默认主题。
- 失败语义：未绑定任何主题包 / 包内无可用主题 → 返回明确错误码，设备侧按 AC-17 保持当前主题不变、仅记一次失败（不得黑屏）。
- 兼容策略：复用 §1.2 下载路由与 §1.1 既有下发通道的设备侧消费口径；不新增消息类型。

### 1.3 面向移动端的时钟 HTTP 路由 [关联 AC-11 发起侧；由 `mobile-api.md` 调用]

- 用途：为移动端 **`Watch` 屏**（本组件 mobile 份唯一时钟入口）提供主题清单、下发触发、进度轮询与资源预览（与 §1.1 的函数工具互补：§1.1 供大模型调用，本节供移动端 HTTP 调用，两者最终都触发设备侧更新）。旧 `ClockScreen` 已废弃，不再作为时钟入口。
- 路由清单（实现见 `core/api/clock_handler.py`）：
  - `GET /xiaozhi/clock/list` —— 返回主题清单（`success/count/data:ClockItem[]`）；**每个包条目携带 `package_type`（`normal` / `week`）**，移动端据此呈现「按星期自动切换」与「普通表盘」两类入口；携带 `Authorization: Bearer <token>` 时，把该用户默认设备当前使用的主题标记 `is_default=true` 并置顶。字段口径见 `data-model.md` §5（索引文件真源），`ClockItem` 见 `mobile-api.md` §3。旧客户端忽略新增字段即可，`API-CHA-01` 兼容策略。
  - `GET /xiaozhi/clock/update/{clock_id}` —— 解析 JWT→用户→默认设备，经 MCP 工具转发设备侧 `update_clock_theme` 动作（携带下载地址，与 `embedded2-api.md` §1.11 对齐）；返回 `ClockPushResponse`。异步下发时返回 `task_id`，由下方进度接口轮询。
  - `GET /xiaozhi/clock/progress?task_id=<id>` —— 返回该任务的实时下载进度（`ClockProgressTask`：`progress` 0..100，`-1`=未知总量；`status`：pending/downloading/completed/failed），供移动端轮询驱动进度条。
  - `GET /xiaozhi/clock/asset/{clock_id}/{rel_path}` —— 返回包内预览/封面资源（PNG 等），供移动端封面图拼接 `${API_BASE_URL}/xiaozhi/clock/asset/{id}/{cover}`。
  - `GET /xiaozhi/clock/download/{clock_id}[/{filename}]` —— **无 `filename` 段：返回该主题的 CLKP 容器字节**（设备侧 `ClockUpdater` 下载的就是这一个文件，`clock_id` = 主题 id，传包 id 时按今日解析兜底，id 语义与定位顺序见 `data-model.md` §5.5 / §5.6）；**有 `filename` 段：返回包目录内具体文件**（`manifest.json` / 封面等，防穿越）。即 `ClockItem.url` 与 `handle_update`/`handle_today` 下发的 `download_url` 都指向本路由的无 `filename` 形态。
- 失败语义：未携带/失效令牌 → `UNAUTHORIZED`；无默认设备 → `NO_DEVICE`/`NO_DEFAULT_DEVICE`；设备离线/未就绪/不支持 → `DEVICE_OFFLINE`/`DEVICE_NOT_READY`/`DEVICE_NOT_SUPPORTED`；主题不存在 → `NOT_FOUND`；其余 → `PUSH_FAILED`/`BAD_REQUEST`/`ERROR`。业务码全集与移动端 `ClockPushResponse.code` 共用（见 `mobile-api.md` §3）。
- 路由清单补充：`GET /xiaozhi/clock/today` —— 今日主题解析（§1.4），设备每日零点调用，返回当日应展示主题的下载地址。
- 数据口径：**主题包与时钟主题的索引文件 / 文件布局 / 今日解析规则以 `data-model.md` §5 为唯一真源，本文件不复制字段**。要点回链：① 〔20261108 裁定〕主题包真源以 `data/clock/index.json` 为准（`packages[]` 含 `package_type`），**不迁入库表、不引入 `t_clock_package_themes`**；原「迁库表、index.json 降级为导入源」口径作废（§5.2）；② 用户选择单位是包——`/xiaozhi/clock/list` 与 `update/{id}` 的 id 为**包 id**，`download/{clock_id}` 与 `asset/{clock_id}/{rel}` 的 id 为**主题 id**（§5.5）；③ 今日解析按 节假日 > 星期 > 默认 命中即止（仅 `week` 包参与星期/节假日分支，`normal` 包恒取默认），未绑定包或包内无可用主题 → 错误码、设备保持当前主题（§5.6）。
- 衔接注：服务端内部 MCP 工具名为 `self.clock.update_and_reload`（见 `clock_handler.py` 的 `MCP_CLOCK_TOOL`），其最终必须以设备侧动作名 `update_clock_theme`（携带下载地址）下行，方能被设备端 `ClockThemeField` 认领（与 `embedded2-api.md` §1.11/§1.12 一致）；若两者命名尚未对齐，须作为契约回查项确认。

### 1.5 设备时区设置（移动端 → 服务端存储 → 设备下发）〔20261114_device-timezone 增量 · 覆盖 F-3 AC-30~AC-33〕

- 用途：承接移动端 `moecat-me`「时区设置」保存请求——把设备时区偏移持久化到 `t_devices.timezone_offset`，并对在线设备经 MCP 工具 `self.device.set_timezone` 下发生效；设备每次上线由服务端补发（仿闹钟 `t_alarms` sync 模式）。
- 移动端 HTTP 路由（实现见新增 `core/api/timezone_handler.py`，路由注册进 `core/http_server.py` 既有注册块）：
  - `POST /xiaozhi/timezone` —— 请求体 `{"timezone_offset": <int 分钟，东为正>}`；鉴权 `Authorization: Bearer <token>`；解析 JWT→用户→默认设备，把 `timezone_offset` 写入 `t_devices.timezone_offset`（落点 `data-model.md` §5.3.4，需迁移 `sql/migrations/V<yyyymmddHHMMSS>__add_devices_timezone_offset.sql`）；对在线设备经 MCP 工具 `self.device.set_timezone` 下发；返回 `{"success": true, "timezone_offset": <int>}`。
  - 失败语义：未携带/失效令牌 → `UNAUTHORIZED`；无默认设备 → `NO_DEVICE`/`NO_DEFAULT_DEVICE`；`timezone_offset` 越界（不在 [-86400, 86400]）或非法 → `BAD_REQUEST`（不写库、不下发）；设备离线 → 仅落库、上线补发。
- 设备上线补发（代码落点见 §0）：设备经 WebSocket 上线握手完成后，服务端读取该设备 `timezone_offset`（缺省 480），经 MCP 工具 `self.device.set_timezone` 下发一次（仿闹钟 sync）。
- MCP 函数工具（实现见新增 `plugins_func/functions/set_device_timezone.py`，装饰器注册，复用 `send_xiaozhi`，不新增消息类型）：动作名 `self.device.set_timezone`，参数 `timezone_offset`（分钟，东为正）；与时钟主题共用 xiaozhi 通道仅动作名区分。设备侧认领契约见 `embedded2-api.md` §1.13。
- 数据口径：`timezone_offset` 单位为分钟、东为正（480 = UTC+8）；设备侧据此构造 newlib `TZ` 字符串 `UTC<inverted-sign><hh>[:<mm>]`（AC-30）。

## 2. 跨接口 / 全局流程

- **触发源**：运营或上层调用工具函数。
- **入口方法**：`update_clock_theme`。
- **关键调用链**：工具函数 → 地址校验 → 既有通用下发函数（类型恒定 + 动作名区分）→ 设备侧按动作名判定 → 设备侧更新流程（见 `embedded2-api.md` §2.2）。

## 3. 内部模块边界说明（非对外契约）

- 工具注册沿用既有插件注册机制（装饰器 + 工具类型），不新增注册通路。
- 报文组装复用既有通用函数，不另写一套序列化。
- 代码落点（文件结构、落点纪律、变更记录）见 §0（唯一真源）。
