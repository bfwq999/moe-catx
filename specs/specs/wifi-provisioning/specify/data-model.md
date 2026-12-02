# 数据模型：wifi-provisioning 组件（现状）

> 本文承载：本地凭据键、配置页 HTTP 协议面（端点 / 字段 / 响应形态 / 页面状态机）、事件契约（订阅与投递）、常量与内存结构。**符号真源在此**——`./spec.md` 与 `./integration-test.md` 只引用不定义，执行命令只在 `quickstart.md`。

## 1. 本地凭据键（NVS，经统一存储门面）

真源：`xiaozhi-esp32-embedded2/components/framework/state/include/provision.h` + `state/provision.cc`（`framework::Provision`）。

| 键 | 类型 / 值 | 语义 | 读写方 |
| --- | --- | --- | --- |
| `wifi_cred`（`kWifiCredKey`） | `uint8_t` = `1` | 「已配网」存在标记；**唯一**决定启动是否进配网态的事实源 | 写：`Provision::SaveWifiCredential`；读：`Provision::HasWifiCredential`（被 `App::NeedsProvisioning` 无板回落分支与各板 `RequiresProvisioning()` 消费） |
| `wifi_ssid`（`kWifiSsidKey`） | string | 用户提交的热点名（供 STA 连接使用） | 写：同上；读：板级 STA 配置 |
| `wifi_pass`（`kWifiPassKey`） | string | 用户提交的密码 | 同上 |

- 写入语义：三键**全部成功**才返回真（只写标记不写明细会让后续 STA 拿不到可用凭据）；清除语义：三键全 erase 成功才真。`HasWifiCredential` 只判 `wifi_cred` 存在（口径自 round 1 未变）。
- 凭据不进日志；配置页响应不回显密码。

**变更记录**
- `20261020_wifi-provisioning` 迁移登记（原 `design.md` C2 + 字段产出契约行）；口径与现码一致，无对齐修正。

## 2. 配置页 HTTP 协议面（对外契约，配网态内）

真源：`components/framework/provision/provision_service.cc` 的 `Enter()`（服务与端点注册）与匿名命名空间页面常量。

### 2.1 服务参数

| 项 | 值 |
| --- | --- |
| 承载组件 | `esp_http_server`（依赖登记在 **framework** 的 `REQUIRES`，round 6 起） |
| 端口 | `80` |
| URI 匹配 | 通配（`httpd_uri_match_wildcard`） |
| 收发等待 | `recv_wait_timeout` / `send_wait_timeout` = **15 s**（覆盖扫描端点内 1~4 s 阻塞扫描） |
| 端点注册 | 4 个：`/`、`/scan`、`/save`、`/status`（`user_ctx` 传服务实例） |
| 生命周期 | 进入配网态且热点开启成功后注册；离开配网态（退出动作）先 `httpd_stop` 后关热点 |

### 2.2 端点契约

| 方法 · 路径 | 请求 | 响应 | 失败/退化语义 |
| --- | --- | --- | --- |
| `GET /` | — | `text/html; charset=utf-8`，由 `BuildConfigPage(error)` 生成的配置页（含状态条容器、表单、内嵌脚本）；`error` 非空 ⇒ 红条「WiFi 连接失败：<原因>，请重新输入」；`error` 空且 `connecting_` ⇒ 蓝条「正在连接 WiFi…」 | 无 |
| `POST /save` | `application/x-www-form-urlencoded`，字段 `ssid` / `password`；体上限 1024 B | 成功：`200` + 同配置页（`BuildConfigPage("")`，前端转「正在连接」）；失败：`400 Bad Request` + `kSaveFailHtml`（自带 `<meta charset>` 的「配网失败，请重试」） | 越界/空 ssid/解析失败/NVS 写失败 ⇒ 判失败并投 `kProvisionFail`；**不**截断、**不**投成功（成功由连接事实驱动） |
| `GET /scan` | —（前端带 `?t=<Date.now()>` 防缓存） | `application/json; charset=utf-8`：`{"aps":[{"ssid":"<转义>","rssi":<int>,"authmode":<int>}, …]}` | 设备空 / 不支持 / 扫描失败 / 空列表 ⇒ `{"aps":[]}` + HTTP 200（页面退化为手动输入，不报错码） |
| `GET /status` | —（前端带 `?t=` 防缓存） | `application/json; charset=utf-8`：`{"connecting":<bool>,"error":"<JsonEscape 后的原因>"}` | 服务已随退出配网关闭 ⇒ 请求不可达（前端据此**推断连接成功**，见页面状态机） |

### 2.3 配置页前端状态机（`phase`，现状）

`var phase='idle'`，取值 `idle | connecting | success | reprovisioned | error`；轮询 `setInterval(poll,3000)`；请求一律经页面内 **`ajax(method,url,body,cb)` XHR 封装**（不用 `fetch`/`Promise`——部分移动端浏览器内核不支持）。

| 触发 | 迁移 | 呈现 |
| --- | --- | --- |
| 提交（阻止默认，`btn.disabled=true`） | → `connecting` | 蓝条「正在连接 WiFi…，请稍候。」+ `startPoll()` |
| `/status` 可达且 `error` 非空 | → `error` | 红条「WiFi 连接失败：<原因>，请重新输入」+（按钮恢复由失败分支决定） |
| `/status` 可达、`connecting=true`、无原因 | 保持 `connecting` | 蓝条 |
| `/status` **不可达**（请求失败） | → `success` | 绿条「WiFi 配置成功，请确认设备是否已经连网。如设备已联网可关闭本页。」；**不清定时器** |
| 已 `success` 后 `/status` 复可达 | → `reprovisioned` | 橙条「设备已重新进入配网模式，上次 WiFi 连接可能失败，请重新配置。」 |
| 提交响应非 2xx | → `error` + `stopPoll()` | 红条「保存失败，请重试。」+ `btn.disabled=false`（允许重填） |
| 扫描回调 | — | `<datalist>` 填充 + 可点击按钮列表（`textContent`，点选填 `#ssid`）+ 引导语「已扫描到 N 个 WiFi，点击下方任一名称即可自动填入：」+ `aplistbox` 文字态 |

- 状态条唯一容器 `#statusbar`；提示注入点常量 `kStatusMarker`（服务端首屏注入、前端后续 `setStatus` 续更），**不重建表单**（round 8 偏差 16 的整页 reload 已废止）。

### 2.4 配网入口信息呈现

| 面 | 内容 |
| --- | --- |
| 日志（`printf`，两板均可见） | `[provision] 配网模式：热点 "<ssid>"，浏览器访问 <url>`；不支持分支 `[provision] 设备不支持配网，跳过配网入口`；退出 `[provision] 退出配网模式`；失败 `[provision] 连接失败：<原因>`（经 `Present`） |
| 屏幕（`DisplayDevice`，判空保护） | 三行：`WiFi Setup` / `AP: <ssid>` / `Open <url 去协议前缀>`（`StripScheme`），行首 x、逐行 y 递增；真机字体由框架 `display_font` 矢量引擎光栅化（旧板级 8×8 字形子集已移除） |
| 热点名规则 | `Xiaozhi-` + 设备 MAC 末 2 字节**大写**十六进制（`BuildApSsid`）；开放热点、`max_connection=4` |
| 配置页地址 | 真机取 AP netif 网关 IP 拼 `http://<ip>`，取不到（netif 空 / `0.0.0.0`）回落常量 `kDefaultApUrl = "http://192.168.4.1"`；虚拟板固定 `"http://127.0.0.1:8088"`（宿主经 hostfwd 可达） |

**变更记录**
- `20261020_wifi-provisioning` 迁移登记（原 `design.md` C5/C15/C21 + 字段产出契约）。**对齐修正**：页面请求载体已由 `fetch(...)` 换代为 XHR 封装（偏差⑰），故旧 `spec.md` 中 `fetch('/scan')` / `fetch('/status')` / `setInterval(fetch` / `if(!r.ok)` 四类字面锚点废止，判据改指本表的端点集合与状态机语义；`Xiaozhi-QEMU` 地址在 round 3 由 `192.168.4.1` 修正为 `127.0.0.1:8088`（原偏差 8，现状一致）。

## 3. 事件契约（订阅 / 投递）

| 方向 | `(base, id)` | 载荷 | 语义与消费方 |
| --- | --- | --- | --- |
| 订阅 | `kStateEventBase` / `kAnyEventId` | `framework::MainStateChange{from,to,primary_from,primary_to}` | 进/离配网态判定（`to==kProvisioning` / `from==kProvisioning && to!=kProvisioning`） |
| 订阅 | `kNetworkEventBase` / `kAnyEventId` | 见下行 | 连接事实观测（仅 `active_` 期间生效） |
| — 事实 | `kNetworkEventBase::kNetworkUp` | 无 | 首个 ⇒ 关热点 + 置 `exiting_` + 武装兜底（暂不投成功）；`exiting_` 期间的第二个 ⇒ 投 `kProvisionOk` |
| — 事实 | `kNetworkEventBase::kNetworkDown` | `NetworkDownInfo{uint8_t wifi_reason; NetworkFailureKind kind;}`（POD，经 `PostPayload` / `PayloadAs`） | `exiting_` 期间 ⇒ 判自伤、直接 `ConnectWifi()` 自愈；否则据 `kind` 决策（确定性 ⇒ 投失败；临时/未知 ⇒ 有限重连，`payload==nullptr` 按 `kUnknown` 走重连） |
| — 事实 | `kNetworkEventBase::kNetworkConnectFailed` | 无 | 服务取 `GetLastConnectError()` 存 `last_connect_error_` + 清 `connecting_` + 重 `Present()`（保持配网态）；主轴仅「运行态 ⇒ 回退配网」既有分支消费 |
| 投递 | `kProvisionEventBase::kProvisionOk` | 无 | 框架服务事件域（`event/include/provision_event.h`，round 6 上提）；`main/state/app_state_machine.cc:74` 消费 ⇒ 运行入口态 |
| 投递 | `kProvisionEventBase::kProvisionFail` | 无 | 同上 `:81` ⇒ 停留配网态重试 |
| 板级输入（非本组件定义，本组件消费其结果） | `kBoardEventBase::Board::kEnterProvision` / `kSkip` | 无 | 手动重配网（仅运行态生效）与跳过（配网/绑定停留态 ⇒ 运行入口态），经主轴迁移后由本组件的进出分支统一响应 |

- `NetworkFailureKind` 枚举取值序：`kUnknown=0, kPassword, kAuth, kNoAp, kTimeout, kTemporary`（确定性失败 = `kPassword`/`kAuth`/`kNoAp`/`kTimeout`）。
- 主工程应用事件域**不再**承载配网出口 id（`main/include/app_events.h` 已清理）。

**变更记录**
- `20261020_wifi-provisioning` 迁移登记（原 `design.md` C12/C17/C23/C25/C26 的事件面）。

## 4. 常量与内存结构（真源）

| 名称 | 值 / 类型 | 落点 | 含义 |
| --- | --- | --- | --- |
| `kSsidMaxLen` | 32 | `framework/provision/provision_service.cc` | 提交热点名字节上界 |
| `kPassMaxLen` | 64 | 同上 | 密码字节上界 |
| `kBodyMaxLen` | 1024 | 同上 | `POST /save` 表单体上界（超出判失败，不截断） |
| `kStaMaxRetry` | 5 | 同上（round 10 由板级上移） | 临时断线有限重连上限（框架侧计数 `sta_retry_count_`） |
| `kExitingTimeoutMs` | 5000 | 同上 | 退出配网自愈兜底超时（`exiting_timer_`，`xTimerCreate("prov_exit")`，单次） |
| `kStaConnectTimeoutMs` | 30000 | `board_waveshare_amoled_175c/waveshare_network.cc` | STA 连接总超时看门狗（`esp_timer`，仅对建立中的连接武装） |
| `kDefaultApUrl` | `"http://192.168.4.1"` | 同上 | AP 网关未就绪时的地址回落 |
| `kConfigPageHtml` | raw string（`R"HTML(...)"`） | `framework/provision/…cc` | 配置页模板（含 `<script>`） |
| `kSaveFailHtml` | `"<html>…<body>配网失败，请重试</body></html>"` | 同上 | `POST /save` 失败结果页（自带 charset） |
| `kStatusMarker` | `"<div id=\"statusbar\">"` | 同上 | 服务端首屏提示注入锚点 |
| `WifiApInfo` | `{std::string ssid; int rssi; int authmode;}` | `framework/device/network.h`（框架命名空间级） | 扫描结果条目（不暴露无线栈类型；`authmode` 框架不解释） |
| `NetworkDownInfo` / `NetworkFailureKind` | POD / `uint8_t` 枚举 | 同上 | 断开事实的结构化原因（见 §3） |
| 服务私有成员 | `app_`（借用）、`httpd_`、`active_`、`connecting_`、`exiting_`、`exiting_timer_`、`last_connect_error_`、`sta_retry_count_` | `framework/provision/include/provision_service.h` | 进出配对守卫 / 连接中标记 / 退出门控 / 兜底定时器 / 失败原因 / 重连计数 |
| 板级私有成员（真机） | `ap_ssid_` / `ap_netif_` / `ap_up_` / `sta_netif_` / `up_` / `sta_configured_` / `wifi_inited_` / `last_error_` / `connect_timer_` | `board_waveshare_amoled_175c/include/waveshare_devices.h` | AP 面 / STA 面 / 幂等与看门狗支撑 |
| 板级私有成员（虚拟板） | `up_` 等以太网既有成员 | `board_qemu/include/qemu_devices.h` | 模拟面（热点空实现，无 AP 成员） |

## 5. 配置项与注册

| 项 | 落点 | 现状值 | 备注 |
| --- | --- | --- | --- |
| `CONFIG_BOARD_QEMU_PROVISIONING` | `components/board_qemu/Kconfig`（`bool`，`default y`）→ `include/config.h` 映射 `BOARD_QEMU_PROVISIONING` 宏 → `qemu_network.cc` `#ifdef` 分支 | Kconfig 默认**开**；板级 `sdkconfig.defaults` 的显式行现为注释；**入库主 `sdkconfig` 现为「is not set」** | 默认值由 Kconfig `default y` 提供（defaults 行为重复注释）；入库 `sdkconfig` 的历史取值使虚拟板当前构建产物**不进**配网模式 ⇒ 需 `XIAOZHI_BOARD=qemu idf.py reconfigure` 从默认值重建，或 menuconfig 显式打开（见 embedded2-api 偏差㉘、tasks V3） |
| `esp_http_server` 依赖 | `components/framework/CMakeLists.txt` `REQUIRES` | 在位 | round 6 由 `main` 移入框架 |
| `esp_wifi` 依赖 | `components/board_waveshare_amoled_175c/CMakeLists.txt` `REQUIRES` | 在位 | 仅真机板；框架内符号计数 0 |
| 板级 Flash 容量 | `components/board_waveshare_amoled_175c/sdkconfig.defaults`（4MB） | 在位 | 旧偏差 1 顺带补齐的既有缺陷（分区表阶段即失败），与本组件语义无关 |
| 主状态 / 分区表 / 版本号 | — | **无新增** | 配网出口事件 id 由应用域迁至框架域（不改状态集） |

## 6. 迁移与回滚

- 数据结构无迁移：三键形态自 round 1 未变（旧固件写入的凭据在新实现下仍可读）；配置页端点集合的增量（`/scan`、`/status`）为新增只读/提交面，无历史数据兼容负担。
- 回滚口径：本组件行为改动均为「代码 + 板级配置」面，回退固件即回退；NVS 已写入凭据不会因回退而失效（判定口径始终是 `wifi_cred` 存在）。
- 关闭配网模式的运营手段：虚拟板可关 `CONFIG_BOARD_QEMU_PROVISIONING`（直连、永不进配网态）；真机板无「不支持配网」开关——若需不联网运行，走配网页跳过输入语义（`kSkip` ⇒ 离线降级进运行入口态）。
