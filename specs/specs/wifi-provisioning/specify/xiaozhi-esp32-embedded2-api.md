# 接口设计：xiaozhi-esp32-embedded2 子工程 · wifi-provisioning 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件是 embedded2 侧配网契约（`framework::ProvisionService` / `framework::NetworkDevice` 配网能力面 / `framework::Provision` 凭据面）的定义处；其余子工程文档只引用。字段与载荷口径看 `data-model.md`，执行命令看 `quickstart.md`。
- 落点（现状）：`xiaozhi-esp32-embedded2/components/framework/provision/`（`include/provision_service.h` + `provision_service.cc`）；能力接口 `components/framework/device/network.h`；凭据事实 `components/framework/state/{include/provision.h, provision.cc}`；出口事件 `components/framework/event/{include/provision_event.h, event_bases.h/.cc, event_names.cc}`；板级实现 `components/board_waveshare_amoled_175c/waveshare_network.cc`、`components/board_qemu/qemu_network.cc`。旧 round 1~5 曾落 `main/services/`，round 6 上提框架后 **`main` 侧零残留**（历史 AC 的判据路径一律以本段现路径为准）。
- 分层：§1 对外契约接口；§2 跨接口流程；§3 内部模块边界（非对外契约）；§4 偏差与对齐记录（历史 ①–㉑ + 迁移轮 ㉒–㉞）。
- 符号纪律：F 正文零实现符号；本文件与 `data-model.md` 是符号/常量的单点真源；命令只出现在 `quickstart.md`（本文件不复述命令，只给锚点符号与判定要点）。

## 1. 对外契约接口

### A. `framework::ProvisionService`（`components/framework/provision/`，类声明继承 `framework::Subscriber`）

#### `ProvisionService::Start(App* app)` —— 订阅注册 + 兜底定时器创建  [覆盖 AC-2, AC-13, AC-16, AC-36]  [稳定性：契约不变]
- 入参：`app`（只借用取板级，不持有）；出参：`esp_err_t`
- 失败语义：任一订阅失败即返回该错误码；装配点收到非 `ESP_OK` 只打印降级日志（`[framework] provision service start failed: …`），不阻断启动
- 处理逻辑：置 `app_` → 订阅 `kStateEventBase/kAnyEventId`（`.cc:271`）→ 订阅 `kNetworkEventBase/kAnyEventId`（`.cc:275`）→ `xTimerCreate("prov_exit", pdMS_TO_TICKS(kExitingTimeoutMs), pdFALSE, this, ExitingTimerCb)`（`.cc:278`）
- 兼容策略：**时序契约**——必须由 `framework::App::Init()` 在应用侧订阅钩子之前调用（`app.cc:83 provision_svc_.Start(this)` 早于 `app.cc:90 SetupEventListeners()` 早于 `app.cc:99 board_->Init()`），保证订阅早于 `kBootComplete` 广播，「无凭据启动直接进配网态」这一次迁移不漏（AC-16 判据即该行号对）
- 变更记录：`20261020_wifi-provisioning` 迁移登记（round 1 建立、round 6 上提框架、round 8 增网络域订阅、round 14 增兜底定时器）

#### `ProvisionService::OnEvent(base, id, payload)` —— 进出配网态 + 连接事实消费  [覆盖 AC-2, AC-5, AC-18, AC-20, AC-26, AC-27, AC-31, AC-32]  [稳定性：契约不变]
- 入参：事件三元组；两域分支：`kStateEventBase`（仅 `kMainStateChanged`，`PayloadAs<MainStateChange>`）与 `kNetworkEventBase`（仅 `active_` 期间消费）
- 出参：无（动作经总线/板级接口副作用完成）
- 失败语义：载荷取空即返回；板级/网络指针逐级判空后才调用（任一环缺失只打印、不崩溃）
- 处理逻辑：
  - 进入：`to == kProvisioning && !active_` ⇒ 置 `active_` → 清 `last_connect_error_` / `connecting_` / `exiting_` → `xTimerStop(exiting_timer_)` → `Enter()`
  - 离开：`from == kProvisioning && to != kProvisioning && active_` ⇒ `Exit()` → 清 `active_`（成功/跳过/失败三路共用同一出口，AC-5）
  - `kNetworkUp`：两段式（§2.3）；`kNetworkConnectFailed`：取 `GetLastConnectError()`（空则「未知原因」）存因 + 清 `connecting_` + `Present()`；`kNetworkDown`：`exiting_` 期间走自愈，否则 §2.2 决策
- 变更记录：迁移登记（旧 AC-2 文述「应用侧服务在 `App::SetupEventListeners()` 内订阅」已随 round 6 承载层次上提失效，判定语义不变——见 §4 ⑭）

#### `ProvisionService::Enter()`（私有 entry 动作）  [覆盖 AC-1, AC-6, AC-13, AC-14, AC-17]  [稳定性：内部可变]
- 前置判定：`net == nullptr || !net->SupportsProvisioning()` ⇒ 打印 `设备不支持配网，跳过配网入口` 并返回（REQ-7 落点；`board_moe` 无网络设备亦走此分支）
- 动作序列：`net->StartConfigAp()`（非 `ESP_OK` ⇒ 打印开启失败并返回，失败可判定）→ `httpd_start`（`server_port = 80`、`uri_match_fn = httpd_uri_match_wildcard`、`recv_wait_timeout = 15`、`send_wait_timeout = 15`；失败 ⇒ 打印 + `net->StopConfigAp()` 回滚）→ 注册 **4** 个 URI handler（`/` GET、`/scan` GET、`/save` POST、`/status` GET，`httpd_register_uri_handler` 调用次数 = 4）→ `Present()`
- 变更记录：迁移登记（`/status` 为 round 8 同源修复新增第 4 端点，注册计数判据随此更新；`recv_wait_timeout` 放宽因 `/scan` 内阻塞扫描 1–4s）

#### `ProvisionService::Exit()`  [覆盖 AC-5, AC-6, AC-31]  [稳定性：内部可变]
- 顺序契约：`httpd_stop(httpd_)` **先于** `net->StopConfigAp()`（热点关掉后页面本已不可达）
- 语义：`StopConfigAp()` 在此为**幂等安全网**——正常退出路径已由 §2.3 的前置调用把 `ap_up_` 置 false，板级实现随即返回，不再二次切模式（偏差⑳ 的良性偏差结论，AC-5/AC-31 均据此判）
- 日志：`[provision] 退出配网模式`
- 变更记录：迁移登记

#### `ProvisionService::Present()`  [覆盖 AC-3, AC-6, AC-9, AC-11]  [稳定性：契约不变]
- 两路呈现（互不替代）：① 日志全量中文 `printf("[provision] 配网模式：热点 \"%s\"，浏览器访问 %s\n", GetApSsid(), GetApWebUrl())`（`.cc:496`）；② `board->GetDisplay()` 判空后 `Clear()` + **3 次 `DrawText`**（`"WiFi Setup"` / `"AP: " + ssid` / `"Open " + StripScheme(url)`，`kX = 0` 左对齐、`kLineH = 64`、起笔 `y = 120`）+ `Refresh()`
- 依赖：只经 `DisplayDevice` 接口；文本字形由框架矢量字体引擎承载（见 §4 ㉖）
- 变更记录：迁移登记（round 1 两行平铺 → round 5 步骤式三行 + 去协议前缀；旧「板级内嵌字形集覆盖」判据已换代）

#### 配置页四端点（静态回调，经 `user_ctx` 回本实例）
| 端点 | 回调 | 覆盖 | 契约要点 |
| --- | --- | --- | --- |
| `GET /` | `IndexHandler` | AC-14, AC-17, AC-19 | 返回 `BuildConfigPage(last_connect_error_)`；服务缺失时回落裸 `kConfigPageHtml` |
| `GET /scan` | `ScanHandler` | AC-17, AC-27 | `{"aps":[{"ssid","rssi","authmode"}…]}`；设备缺失/不支持/扫描失败/空 ⇒ 合法空数组 + 200；SSID 经 `JsonEscape` |
| `POST /save` | `SaveHandler` | AC-3, AC-4, AC-18, AC-33, AC-37 | 长度上界校验 → `UrlDecode` → `FormValue` → `Provision::SaveWifiCredential`；成功：清因/清计数/置 `connecting_`/`net->ConnectWifi()`（`ESP_ERR_NOT_SUPPORTED` ⇒ `net->Init()` 回落，AC-33）+ 返回含表单页；失败：`400 Bad Request` + `kSaveFailHtml` + 投 `kProvisionFail`。**不投成功出口** |
| `GET /status` | `StatusHandler` | AC-22, AC-23, AC-24 | `{"connecting":<bool>,"error":"<JsonEscape 后原因>"}`；供前端 3s 轮询 |
- 共同契约：`httpd_resp_set_type` 显式带 `charset=utf-8`（HTML/JSON 皆然）；失败响应不用 `httpd_resp_send_err`（其 `text/plain` 无 charset 必乱码）
- 变更记录：迁移登记（round 7 加 `/scan`、round 8 加 `/status`，注册计数 2→3→4；旧 AC-14「计数 = 2」判据随契约演进更新，语义「端点集合齐备」不变）

#### `ProvisionService::BuildConfigPage(const std::string& error)`  [覆盖 AC-19, AC-22]  [稳定性：内部可变]
- 注入锚点：`kStatusMarker = "<div id=\"statusbar\">"`；`error` 非空 ⇒ 其后插入红色「WiFi 连接失败：<原因>，请重新输入。」；`error` 空且 `connecting_` ⇒ 插入蓝色「正在连接 WiFi…，请稍候（页面会自动刷新）。」
- 变更记录：迁移登记（注入位置由 `<body>` 改为状态条容器，round 8 偏差⑯）

#### `ProvisionService::ExitingTimerCb` / `OnExitingTimeout` / `~ProvisionService`  [覆盖 AC-31, AC-32, AC-36]  [稳定性：契约不变（时序）]
- `ExitingTimerCb`：`pvTimerGetTimerID` 回实例，转 `OnExitingTimeout()`
- `OnExitingTimeout`：`!exiting_` 即返回（被 post-heal `kNetworkUp` 抢先）→ `net->IsUp()` ⇒ 跳过重连、清门控、投 `kProvisionOk`（AC-32 第三重守卫）→ 否则 `net->ConnectWifi()` 尽力自愈后同样投 `kProvisionOk`（有界，AC-36）
- 析构：先 `xTimerStop` + `xTimerDelete` 再在 `active_` 时 `Exit()`（避免回调访问已析构成员；宿主销毁兜底回收）
- 变更记录：迁移登记（round 14 引入定时器、round 15 引入 `IsUp()` 守卫）

### B. `framework::NetworkDevice` 配网能力面（`components/framework/device/network.h`，板级无关）

| 成员 | 基类默认 | 覆盖 | 契约 |
| --- | --- | --- | --- |
| `SupportsProvisioning() const` | `false` | AC-1, AC-7 | 「是否**能够**配网」，与「是否需要」职责分离；直连设备零改动 |
| `StartConfigAp()` / `StopConfigAp()` | `ESP_ERR_NOT_SUPPORTED` | AC-1, AC-5, AC-31 | 热点启停；`main`/框架均不直接触达无线栈 |
| `GetApSsid()` / `GetApWebUrl() const` | 空串 | AC-1, AC-6, AC-11 | 入口信息取用点（未开启时为空） |
| `RequiresProvisioning() const` | `!Provision::HasWifiCredential()` | AC-10, AC-12, AC-35 | 「是否需要配网」，直连设备覆写 `false` |
| `ConnectWifi()` | `ESP_ERR_NOT_SUPPORTED` | AC-18, AC-26, AC-31, AC-33 | 仅**发起**连接；返回 `ESP_OK` = 已发起；返回不支持 ⇒ 服务走重初始化回落 |
| `GetLastConnectError() const` | 空串 | AC-19 | 板级映射的人类可读原因，框架只透传 |
| `ScanWifiAps(std::vector<WifiApInfo>*)` | 清空 + `ESP_ERR_NOT_SUPPORTED` | AC-17, AC-27 | 板级无关扫描接口，**不暴露无线栈类型** |
| `IsUp()` | `false` | AC-32, AC-36 | 链路事实读点（健康链路守卫） |
| `EmitNetworkUp/Down/Connecting/ConnectFailed`（protected） | — | AC-21, AC-26, AC-27 | 事件自产自发；`EmitNetworkDown(const NetworkDownInfo&)` 重载承 POD 载荷机制 |
| `NetworkFailureKind` / `NetworkDownInfo` / `WifiApInfo` | — | AC-27, AC-17 | 枚举顺序与结构字段见 `data-model.md` §3/§4 |

- 变更记录：迁移登记（round 1 五能力；round 7 扫描；round 8 `ConnectWifi`/`GetLastConnectError`；round 10 结构化 reason 重载）

### C. `framework::Provision` 凭据 API（`components/framework/state/`）  [覆盖 AC-3, AC-4, AC-12, AC-37]
- `kWifiCredKey = "wifi_cred"` / `kWifiSsidKey = "wifi_ssid"` / `kWifiPassKey = "wifi_pass"`（键语义与类型见 `data-model.md` §1）
- `HasWifiCredential()`：只判 `wifi_cred` 是否存在（口径单点，启动分支与 `RequiresProvisioning()` 默认实现共用）
- `SaveWifiCredential(ssid, password)`：三键全写成功才 `true`；任一失败即 `false`（不落半成品）
- `ClearWifiCredential()`：三键擦除，**本组件无调用点**（恢复出厂复用；不作未落地登记，属跨组件预留）
- 变更记录：`20261020_wifi-provisioning` 迁移登记（round 1 落码）

### D. `framework::App` 默认装配（`components/framework/app/`）  [覆盖 AC-13, AC-16]
- `app.h:117 ProvisionService provision_svc_{}` 成员 + `app.h:105 ProvisionService& Provision()` 访问器；`app.cc:83` 启动调用（时序见 §A `Start`）
- 兼容策略：`main` 侧不声明、不启动、不持有配网服务（符号计数 0 判据）
- 变更记录：迁移登记（round 6）

### E. 出口事件域与消费点  [覆盖 AC-4, AC-15, AC-31, AC-32]
- 定义：`kProvisionEventBase`（`event_bases.h/.cc`）+ `enum class ProvisionEventId { kProvisionOk, kProvisionFail }`（`event/include/provision_event.h:18`）+ `event_names.cc` 登记（日志可读性）
- 投出方：仅 `ProvisionService`（成功出口 = 连接事实/兜底；失败出口 = 保存失败分支）
- 消费点：`main/state/app_state_machine.cc:72` 起判该域——`kProvisionOk` ⇒ 配网态下 `RunningEntryState()`；`kProvisionFail` ⇒ 停留 A2 不新增状态；`main/include/app_events.h` 不再含配网出口 id
- 相关但不同域：`kNetworkEventBase::kNetworkConnectFailed` 在**运行态**触发回退配网（该分支未被本组件改动，AC-20 判据）；`framework::Board::kEnterProvision`（`board.h:55`）/`kSkip`（`board.h:53`）由 `app_state_machine.cc:154`/`:147` 消费（P-4 手动重配网与跳过入口）
- 变更记录：迁移登记（round 6 上提事件域；round 4/后续轮真实输入入口落地，旧演示桩删除——见 §4 ㉙）

### F. 板级覆写（契约的另一侧）

#### `board_ws175c::WifiNetworkDevice`（`components/board_waveshare_amoled_175c/waveshare_network.cc`，真实 WiFi）  [覆盖 AC-1, AC-9 对照, AC-17, AC-19, AC-21, AC-26, AC-27, AC-31, AC-32, AC-34]
- `Init()`：`wifi_inited_` 重入守卫（重入只 `TryStartSta()`，不重复 `esp_wifi_init`）；**首次路径在 `esp_wifi_start()` 前预建 `sta_netif_`**（缺失会导致 netif input 为空、收首个包跳 0 崩溃——AC-34）
- `StartConfigAp()`：`ap_up_` 幂等；**恒 `WIFI_MODE_APSTA`**（AP-only 下扫描不可用）；开放热点、`channel = 1`、`max_connection = 4`、`beacon_interval = 100`
- `StopConfigAp()`（AC-31 判据核心）：`!ap_up_` 即返回；已配网 ⇒ `esp_wifi_set_mode(WIFI_MODE_STA)` 且**仅当 `!up_` 才 `esp_wifi_connect()`**（已连接保留连接与 IP，不同步重连）；未配网 ⇒ `esp_wifi_stop()` + `WIFI_MODE_NULL`
- `TryStartSta()`（AC-32 第一重守卫）：需配网 ⇒ 不启 STA；`up_` ⇒ 打印 skip reconnect + `EmitNetworkUp()` + return（早于 `StartConnectTimeout()` / `esp_wifi_connect()`）；否则下发凭据、置 `sta_configured_`、必要时 `esp_wifi_start()`、武装总超时后连接
- `WifiEventHandler`：got-IP ⇒ `up_ = true` + `StopConnectTimeout()` + `EmitNetworkUp()`；`WIFI_EVENT_STA_START` ⇒ **不**连接（`sta_configured_` 守卫，防 APSTA 副作用）；`STA_DISCONNECTED` ⇒ 仅置 `up_ = false` + 存文案 + `EmitNetworkDown(NetworkDownInfo{reason, MapToFailureKind(reason)})`，**不含** `esp_wifi_connect()` / `EmitNetworkConnectFailed()` / 重连计数（AC-26 板级须空判据）
- `ConnectTimeoutHandler`（AC-21 + AC-32 第二重守卫）：`IsUp()` ⇒ 告警自清 return（不投断开、不设 `last_error_`）；否则设「连接超时」+ `EmitNetworkDown(info{kind = kTimeout})`
- `ScanWifiAps()`：`!wifi_started_` ⇒ `ESP_ERR_INVALID_STATE`（页面退化手动输入）；阻塞扫描 + 记录回填；`GetApWebUrl()`：`kDefaultApUrl = "http://192.168.4.1"` 三重回落；`BuildApSsid()`：`Xiaozhi-%02X%02X`（MAC 末两字节，读不到回落 `Xiaozhi-AB`）
- 常量：`kStaConnectTimeoutMs = 30000`（板级）；`NetworkFailureKind` 分类映射函数 `MapToFailureKind`、文案映射 `MapDisconnectReason`
- 变更记录：迁移登记（round 1/5/7/8/10/13/14/15 逐轮增量；`esp_wifi` 符号只在此类出现）

#### `board_qemu::QemuNetworkDevice`（`components/board_qemu/qemu_network.cc` + `include/qemu_devices.h`，模拟）  [覆盖 AC-1, AC-9, AC-10, AC-17, AC-35]
- 覆写：`SupportsProvisioning() → true`（`:128`）、`GetApSsid() → "Xiaozhi-QEMU"`（`:131`）、`GetApWebUrl() → "http://127.0.0.1:8088"`（`:135`，宿主经 hostfwd 可达，非 softAP 网关）；`StartConfigAp`/`StopConfigAp` 空实现（仅日志 + `ESP_OK`）
- `ScanWifiAps()`：固定三条模拟 AP（`Xiaozhi-Demo-2G/-5G`、`HomeWiFi`）
- `ConnectWifi()`：已配网 ⇒ `EmitNetworkUp()` 模拟连接成功；否则 `ESP_FAIL`
- `RequiresProvisioning()`：受 `#ifdef BOARD_QEMU_PROVISIONING` 分支——开启 `!HasWifiCredential()`、关闭 `false`；**宏可见性依赖 `qemu_network.cc:12` 的 `#include "config.h"`**（历史偏差⑪：仅源码字面量存在不代表宏真被定义，判据须核构建产物配置头）
- `GotIpEventHandler`（AC-35）：置 `up_ = true` 后若 `RequiresProvisioning()` ⇒ 打印「配网态：保留链路…不投递 kNetworkUp」并 return（源头抑制，防被投影 `WifiUp` 触发云端配置）
- `Init()` 重入：`eth_handle_ != nullptr` ⇒ 已配网则补投 `EmitNetworkUp()`、仍需配网则保持不投（AC-34 的板级分支）
- 配置面：`Kconfig:8 config BOARD_QEMU_PROVISIONING`（`bool`、`default y`）；`sdkconfig.defaults:42` 该行现为**注释**；入库主 `sdkconfig:3009` 现为 `# CONFIG_BOARD_QEMU_PROVISIONING is not set`（差异登记见 §4 ㉘ 与 tasks V3）
- 变更记录：迁移登记（round 2/3/4/7/9 增量；旧硬编码「走 NVS 口径」已包进开关）

#### `board_moe`（`components/board_moe/`）  [覆盖 AC-1 的默认继承面]
- 无网络设备实现（`framework::Board::GetNetwork()` 默认 `nullptr`，`board.h:75`）⇒ 进配网态走 `Enter()` 的「设备不支持配网」分支，即 REQ-7「不支持配网」的第三个落点（本轮补登记，非行为变更；见 §4 ㉛）

## 2. 跨接口 / 全局流程

### 2.1 主链路（现状，对应 spec P-1）  [覆盖 AC-2, AC-6, AC-8, AC-16, AC-18, AC-31]
```
进配网态（启动无凭据 / 手动 kEnterProvision / 运行态连接失败回退）
 → OnEvent 进入分支（幂等 + 清 last_connect_error_/connecting_/exiting_ + 停兜底定时器）
 → Enter：支持判定 → StartConfigAp → httpd_start(80, wildcard, 15s) → 注册 4 端点 → Present
 → 用户 GET / → 可选 GET /scan（点选填入或手输）→ POST /save
 → SaveHandler：上界校验 → UrlDecode/FormValue → Provision::SaveWifiCredential（三键全成功）
    成功：清因 + sta_retry_count_=0 + connecting_=true + net->ConnectWifi()
          （不支持 ⇒ net->Init() 回落补投链路就绪，AC-33）→ 返回含表单页（状态条「正在连接」）
    失败：400 + kSaveFailHtml + Post(kProvisionEventBase::kProvisionFail)
 → 观测 kNetworkUp → §2.3 退出自愈时序 → Post(kProvisionOk) → 主轴切运行入口态
 → OnEvent 离开分支：Exit（httpd_stop → StopConfigAp 幂等安全网）→ 退出日志
```
- **顺序约束（契约级）**：① 服务启动早于应用侧订阅钩子、早于 `kBootComplete`；② 成功出口只由连接事实驱动（保存不算成功）；③ 关热点早于成功出口投递（§2.3）；④ `Exit()` 内停服务早于关热点；⑤ `SaveHandler` 必须先结束 HTTP 响应再投递事件（否则服务在 handler 未返回时被停）。

### 2.2 失败判定与有限重连（REQ-20/21，对应 AC-26/AC-27）
```
观测 kNetworkDown（active_ 且 !exiting_）
  info = PayloadAs<NetworkDownInfo>(payload)；kind = info ? info->kind : kUnknown
  deterministic = kind ∈ {kPassword, kAuth, kNoAp, kTimeout}
  deterministic || sta_retry_count_ >= kStaMaxRetry(5)
      ⇒ Post(kNetworkEventBase::kNetworkConnectFailed)      ← 投出方在框架，不在板级
  否则 ⇒ ++sta_retry_count_；net->ConnectWifi()             ← 有限重连，计数在框架
kNetworkConnectFailed → 存 GetLastConnectError() + Present()（不退出、服务仍在线）
```
- 密码错误（`WIFI_REASON_AUTH_FAIL` / `4WAY_HANDSHAKE_TIMEOUT`）第一次断开即判失败：体验由旧「5 次重连 + 30s ≈ 44s」降为即时。
- 兼容：无载荷断开（以太网/QEMU 链路断开、旧消费者）分类 `kUnknown` ⇒ 走临时重连分支，向后兼容。
- 新一轮连接（`POST /save` 成功）清零 `sta_retry_count_`。

### 2.3 退出配网自愈时序（REQ-22/23，对应 AC-31/AC-32/AC-36 · 跨组件关键）
```
首个 kNetworkUp（active_、!exiting_）
  → connecting_=false
  → net->StopConfigAp()            【先】板级仅 set_mode(STA)；up_==true 时不重连（保留连接与 IP）
  → exiting_ = true；xTimerStart(exiting_timer_ /* 5000ms, 单次 */)
  → 【暂不投 kProvisionOk】
异步自伤 kNetworkDown（exiting_ 期间）
  → 判为自伤：直接 net->ConnectWifi()（纯 STA，ap_up_==false ⇒ 不重开热点）
  → **不走** §2.2 决策、不计入 sta_retry_count_（明知非真失败，防被 MapToFailureKind 误判）
post-heal kNetworkUp
  → exiting_=false + xTimerStop → printf「自愈完成」→ Post(kProvisionOk) → 切运行态
兜底到期（5s，仍无 post-heal up）
  → net->IsUp() ⇒ 跳过重连、直接 Post(kProvisionOk)（REQ-23 第三重守卫）
  → 否则 net->ConnectWifi() 尽力自愈 + Post(kProvisionOk)
```
- 不变量：虚假 `kNetworkDown` 与自愈 `kNetworkUp` 都**落在切 Running 之前** ⇒ `app::OtaService` 读到已恢复链路，WebSocket 不被误杀。
- **禁止实现方式（契约级）**：不得在 `StopConfigAp()` 内同步 `esp_wifi_connect()`（与 `set_mode` 异步断线竞态，驱动拒为空操作 ⇒ 自愈失效）——见 §4 ⑲。
- 健康链路三重守卫：① `TryStartSta()` `up_` 短路（早于武装超时与连接）；② `ConnectTimeoutHandler` `IsUp()` 静默自清；③ `OnExitingTimeout()` `IsUp()` 跳过重连。
- 跨组件一致性：本时序即 `specs/specs/ota/` 登记的「退出配网不自伤断网」前置依赖（ota 侧 tasks T5、台账 U-3、review 归档）；两侧结论一致，本组件判**已落地**。

### 2.4 虚拟板模拟链路（REQ-9/10，对应 AC-9/AC-10/AC-35）
```
QEMU：RequiresProvisioning()（受 BOARD_QEMU_PROVISIONING 宏）
  无凭据 → 主轴进配网态 → Enter 走完整分支（模拟热点名/地址 + 真实 httpd + 模拟扫描）
  以太网 got-IP → 抑制 kNetworkUp（配网态不外联）
POST /save → 凭据写入 → ConnectWifi()（已配网 ⇒ 立即补投 kNetworkUp）
  → 首个 kNetworkUp → StopConfigAp()（空实现，无副作用）+ exiting_ → 兜底 5s 内无自伤 down
  → OnExitingTimeout()：IsUp()==true ⇒ 跳过重连、直接 kProvisionOk → 运行态
  （或 Init 重入补投路径）
```

### 2.5 手动重配网与跳过（对应 AC-6/AC-8/AC-12、spec P-4）
- 入口为真实板级输入语义：虚拟板控制台 `prov` / `skip` / `ok`（`qemu_console_repl.cc:290/:308` 等命令项归一后 `Board::EmitInput`）→ `kEnterProvision`（运行态强制 A2；停留态幂等保持）/ `kSkip`（配网/绑定停留态离线降级进运行入口态）。
- 旧的「进配网态自动投 `kProvisionOk` / `kNetworkUp`」演示桩（历史偏差⑤、round 8 C22）已从代码消失；AC-8/AC-23 中「演示桩」措辞按现状对齐（§4 ㉙）。

### 2.6 启动分支：能否配网的前置判定（REQ-24 / AC-38，20261025_skip-provision-unsupported）

- 判定承载：`main/state/app_state_machine.cc` 的 `NeedsProvisioning()`（覆写框架默认 NVS 口径）；判定逻辑抽为**零依赖纯函数** `app::provision_branch(...)`（符号单点真源：`main/state/include/app_provision_need.h`，host 可直编）。
- 顺序：① 网络设备存在 **且** `SupportsProvisioning()` ⇒ 才问 `RequiresProvisioning()` 决定进不进配网态；② 网络设备为空（未接入 / 未覆写）或 `SupportsProvisioning()==false` ⇒ **直接返回 false**（不进配网停留态），并打印跳过原因（与既有「启动模式: 配网模式/非配网模式」诊断同单点、return 之前）。
- 为什么必须前置（死锁根因）：配网态是停留态，出口仅有成功出口（连接就绪事实）/ 板级跳过输入 / 失败重配；而 `ProvisionService::Enter()` 对「设备为空或不支持配网」按既有口径只打印 `[provision] 设备不支持配网，跳过配网入口` 即 return、**不投任何出口事件**，无输入源的设备将永久停留（moe 真机实测：状态停在 Provisioning、画面停在 boot screen）。该服务分支**保持不变**（不伪造成功出口）。
- 影响面：虚拟板与 1.75C 真机板 `SupportsProvisioning()==true` ⇒ 行为零变更。

## 3. 内部模块边界（非对外契约，变更不触发跨子工程评审）

- `provision_service.cc` 匿名命名空间：`UrlDecode`（`+`/`%XX` 单层解码）、`FormValue`（`&` 分隔取字段）、`JsonEscape`（引号/反斜杠/控制字符）、`StripScheme`（去 `http(s)://` 前缀适配小屏行宽）、`kConfigPageHtml`（内联整页，含 `<script>`）、`kSaveFailHtml`。
- 常量单点（口径见 `data-model.md` §4）：框架侧 `kSsidMaxLen 32` / `kPassMaxLen 64` / `kBodyMaxLen 1024` / `kStaMaxRetry 5` / `kExitingTimeoutMs 5000`；板级侧 `kStaConnectTimeoutMs 30000` / `kDefaultApUrl`；`Present()` 内呈现参数 `kInk` / `kLineH 64` / `kX 0` / 起笔 `y 120`。
- 页面 HTML 内联于框架源（而非分区资源文件）的理由与代价见 `plan.md` §4（体积敏感、进配网即需可达、无 assets 依赖）。
- 可测性债：`UrlDecode` / `FormValue` / `JsonEscape` 现为纯字符串函数但住在 `.cc` 匿名 ns，host 侧不可直接单测（候选改进，登记于 `tasks/tasks.md` 未闭环节 V4；本轮不动码）。
- 状态与动作分离不变：主轴状态机不执行配网动作；服务不新增主状态、不改迁移表（只消费/投递事件）。

## 4. 偏差与对齐记录

> ①–㉑（+ round 8 局部项 R8-a~R8-e）为历史轮次偏差留档，编号对齐旧 `design.md` 实现偏差记录 1–21（round 8 局部列表 5 项以 R8-x 标注，round 11/12/13 属需求台账的同源交互项、旧偏差表未编号），按当前代码复核，**其中标注「已失效/已废止」者不再作为判据**；㉒–㉞ 为迁移轮 `20261020_wifi-provisioning`（2026-10-21）按现码对齐新增；㉟ 为 `20261025_skip-provision-unsupported` 增量轮新增。

### 历史留档（round 1~15）
- **①（round 1，构建期）**：切板构建 waveshare 时 `CONFIG_ESPTOOLPY_FLASHSIZE` 回落 2MB、分区表 2.1MB 放不下 ⇒ 该板 `sdkconfig.defaults` 补齐 4MB。属必要依赖，不改契约。
- **②（round 1）**：`framework::App::Bus()` 为 protected ⇒ 服务改用 `EventBus::Instance()` 全局取用点，语义等价；「持 `App*`、回调内现取板级」不变。
- **③（round 1，已被 ⑦ 推翻）**：QEMU 当时为以太网设备（不支持配网），AC-6 口径临时降为「结构断言 + 不支持分支日志」，热点名/URL 呈现留真机。
- **④（round 1）**：1.75C 引入 `esp_wifi` + `esp_http_server` 后固件 0xdcd40（约 904KB / 1MB app 分区，余约 14%）；退路（板级条件编译）未启用。**留档为体积敏感性依据，非本轮判定项。**
- **⑤（round 1，已废止）**：`App::OnEvent` 两段演示桩（进运行态投 `kEnterProvision`、进配网态投 `kProvisionOk`）为验证链路临时引入，真实入口落地后删除。**现状：桩已不存在，真实 REPL/`kEnterProvision` 入口落地（见 ㉙）。**
- **⑥（round 1）**：单行覆写（`SupportsProvisioning` / `GetApSsid`）内联板级声明头 ⇒ 验收按「头看覆写声明 + `.cc` 看实现」两处合判。
- **⑦（round 2，同源增量 REQ-9）**：QEMU 改为覆写支持模拟配网（空实现 AP 启停 + 模拟热点名/URL）⇒ ③ 的降级口径回正；REQ-7 的「不支持」落点改由以太网真机/4G 继承。
- **⑧（round 3）**：QEMU 配置页地址由真机 softAP 网关 `http://192.168.4.1` 改为 `http://127.0.0.1:8088`（guest 80 经 `hostfwd` 转发到宿主），否则浏览器必然打不开 ⇒ AC-1/AC-6/AC-9/UT-2 地址期望同步回正。
- **⑨（round 4，同源增量 REQ-10）**：新增 `CONFIG_BOARD_QEMU_PROVISIONING`（Kconfig `default y` + defaults + `config.h` 宏映射），`RequiresProvisioning()` 受宏分支；「不联网」口径确认为「不主动连云端、以太网保留 up 供配置页」。
- **⑩（round 4）**：QEMU 屏为 8×8 点阵 ASCII（字高 32px、约 19 字/行）⇒ 呈现从两行改步骤式三行 + 去协议前缀；字形扩展当时仅落 QEMU 板（该前提由 round 5 补齐、后由 ㉖ 换代）。
- **⑪（round 4，修复 + 纪律）**：`qemu_network.cc` 未 include `config.h` ⇒ 宏恒不可见、`RequiresProvisioning()` 恒 `false`；round 4 结构断言只查字面量存在、未验宏真被定义，行为验证（C-2r3）标可选未跑故漏检。**固化为纪律：板级宏判据必须核对构建产物配置头（见 spec 验收原则）。**
- **⑫（round 4/5，修复）**：QEMU 配网态 got-IP 无条件投 `kNetworkUp` ⇒ 被投影 `WifiUp`、触发云端配置，违反 REQ-10。修复落设备侧源头（`GotIpEventHandler` 需配网时不投），并配套「保存后重初始化 → 补投」闭环 + waveshare `wifi_inited_` 重入守卫。现状即 AC-35/AC-34。
- **⑬（round 5，三处呈现缺陷修复）**：① 真机字形子集只覆盖 `hello world` ⇒ 补 `C D 3 4 5 6 9` 等（当时的载体）；② `GetApWebUrl()` 未回落默认网关致地址为空 ⇒ 按 C3 补回落；③ QEMU `Refresh()` 去重丢帧 ⇒ 改「脏标记 + 收尾补帧」，判定以面板停留内容为准。**现状：①的载体已被矢量字体引擎取代（㉖）；②③ 仍在码。**
- **⑭（round 6，同源增量 REQ-11/REQ-12）**：配网服务由应用侧 `main/services/` 上提框架 `framework::ProvisionService`，由 `App` 默认装配、订阅早于 `SetupEventListeners()`；出口事件随承载者上提为框架服务域 `kProvisionEventBase`（`main/include/app_events.h` 移除配网 id）；AC-7「框架内 `httpd` 计数 0」被修订为「框架内 `esp_wifi` 计数 0 + 不引主工程头 + `main` 零残留」；`esp_http_server` 依赖由 `main` 移到 `framework` 的 `REQUIRES`；新增析构回收。**行为契约（时机/端点/长度/判定/呈现文案）当时声明一字不变。**
- **⑮（round 7，同源增量 REQ-13）**：`WifiApInfo` 定为框架命名空间级结构；`ScanWifiAps` 基类默认清空 + 不支持；真机板 `StartConfigAp` 由「APSTA 或 AP」改**恒 APSTA**（否则扫描不可用）；新增 `sta_configured_` 守卫 `WIFI_EVENT_STA_START`（防无凭据时走满重试误报失败）；框架注释首版含无线栈字样致 AC-14 计数非 0，改措辞后回 0；QEMU 返回固定三条模拟 AP。**验证留档：当时 `GET /scan` 实测返回三条模拟 JSON、`GET /` 页面含 `<datalist>` 与 `fetch('/scan')`（该字面量后被 ㉓ 换代）。**
- **R8-a（round 8，同源增量 REQ-14~17）**：连接验证闭环落地（订阅网络域、`ConnectWifi`/`GetLastConnectError`、`MapDisconnectReason`、30s `esp_timer`、`BuildConfigPage(error)`、QEMU 补投 `kNetworkUp`）；当时默认板为 waveshare，结构断言全命中。
- **R8-b（round 8）**：设计 C22 演示桩「进配网态投 `kNetworkUp`」**未落地** ⇒ 成功退出改由真实连接路径驱动（`POST /save` → `ConnectWifi()` → 真/QEMU 补投 `kNetworkUp`），UT-5 口径随之改为「经提交触发闭环」。现状见 ㉙。
- **R8-c（round 8，环境约束）**：QEMU 板编译当时 DEFERRED（默认板为 waveshare，须 `XIAOZHI_BOARD=qemu` 覆盖，用户决策只验真机板）；结构断言已过、编译未验。**注**：默认板后被 ㉒ 翻转为 qemu，该约束反转为「真机板需切板」。
- **R8-d（round 8，真机回归修复）**：`StopConfigAp` 已配网分支无条件切模式 + 重连 ⇒ 打断刚建立的连接与 OTA 握手；修复为 `up_==true` 时只切模式不重连。**这是 AC-31「板级不同步重连」与 REQ-23 的由来。**
- **R8-e（round 8，同源修复）**：失败提示浏览器不可见（服务端无法推送 + 5s 硬跳转抢跑）⇒ 加 3s 整页自刷新 + `connecting_` 蓝条 + `BuildConfigPage` 注入红/蓝条、删除独立「正在连接」跳转页。
- **⑯（round 8 偏差记录第 16 条，同源 bug 修复）**：R8-e 的整页 `location.reload()` 清空用户输入 ⇒ 新增 `GET /status`（`{"connecting","error"}`）+ `#statusbar` 容器 + 前端周期只更状态条；**注册 URI 计数 3 → 4**（AC-17②/AC-22 计数判据由此而来）。
- **⑰（round 9，同源增量 REQ-18/19，偏差记录第 17 条）**：成功不可达改由前端推断显绿条（取代 R8 的静默忽略）、成功后继续轮询、复可达显橙条、提交改不整页跳转（`preventDefault` + 异步 POST）；`POST /save` 契约不变。
- **⑱（round 10，同源增量 REQ-20/21，偏差记录第 18 条）**：重连与失败判定上移框架；板级断开/超时改为仅广播带 `kind` 的 `kNetworkDown`、删除 `kStaMaxRetry`/`retry_count_` 与重连；`kNetworkConnectFailed` 契约保留、仅投出方变更（向后兼容）；密码错误体验由约 44s 降为即时。**⇒ 旧 AC-21「板级投连接失败」的措辞与锚点自此失效（见 ㉚）。**
- **round 11/12/13 同轮交互留档（未入旧偏差编号，见需求台账）**：400 响应显式红条「保存失败，请重试。」并停轮询（AC-28①）；提交按钮禁用/失败恢复（AC-29）；round 11 曾移除可点列表、round 13 因实测 `<datalist>` 不弹出而恢复并存（`b.onclick` 填入、`textContent` 防注入、数量引导语，AC-30）。**现判据为「两套点选机制并存」，旧「不得出现按钮渲染」判据废止（AC-28② 已按此重述）。**
- **⑲（round 14，同源增量 REQ-22，偏差记录第 19 条）**：关 AP 必须切模式（拒绝保持 APSTA 的方案）；自愈**不在** `StopConfigAp()` 内同步连接（与 `set_mode` 异步断线竞态会被驱动拒为空操作），改由框架在 `exiting_` 期间观测自伤 down 后 `ConnectWifi()`；据用户裁定「StopConfigAp 完成后再切状态」⇒ 时序前置，使虚假 down 与自愈 up 都落在 Running 之前（AC-31）。
- **⑳（round 14，实现偏差，偏差记录第 20 条）**：`Exit()` 保留 `StopConfigAp()` 作**幂等安全网**（正常路径 `ap_up_==false` 立即返回，不会二次切模式误杀 WS）——与设计原措辞的良性偏差，验收仍绑 AC-31。
- **㉑（round 15，验证口径修正 · 流程级，偏差记录第 21 条）**：既往「`XIAOZHI_BOARD=qemu idf.py build`」在 build 目录已有产物时**不触发 reconfigure**、实际仍编 waveshare ⇒ QEMU 板构建判定存在**假绿**；修正为 `XIAOZHI_BOARD=qemu idf.py reconfigure`（确认输出 `BOARD = qemu`）+ `idf.py build`，并核对构建产物配置板宏；验后恢复默认板。**本条即 quickstart §1 切板纪律的出处。**同轮行为结论：REQ-23 三处守卫按设计落地，无新增行为偏差（AC-32）。

### 迁移轮（`20261020_wifi-provisioning`，2026-10-21 按现码对齐）
- **㉒ 默认板翻转，旧「验证手段口径」整节失效**：现 `xiaozhi-esp32-embedded2/CMakeLists.txt:11` 为 `set(BOARD "qemu")`（旧文记「硬编码 waveshare_amoled_175c」）。影响：AC-8「默认 `idf.py build` 即真机板」、AC-17④「默认 QEMU + 1.75C 需备份删 `sdkconfig`」等表述按现状重述；双板判定 = 默认板（现 qemu）build + 另一板真实切板（`XIAOZHI_BOARD=<x> idf.py reconfigure` 确认后 build，见 ㉑ 假绿防线）。**本轮不执行构建**，历史构建结果照旧留档、不虚构新结果。
- **㉓ 配置页请求载体换代（`fetch` → 统一 XHR 封装 `ajax()`）**：因部分移动端浏览器内核不支持 `fetch`/`Promise`，页面改用 `XMLHttpRequest` + 回调（全 ES5）。**受影响字面锚点**（AC 编号与语义全部不变，仅锚点替换，新锚点归 quickstart §4）：AC-17②/⑤ 的 `fetch('/scan')`；AC-22 的 `setInterval(fetch('/status'),3000)`（现为 `setInterval(poll,3000)` + `ajax('GET','/status?t='…`）；AC-25 的 `fetch('/save'` / `fetch('/status'`（现为 `ajax('POST','/save',…`）；AC-28① 的 `if(!r.ok)`（现为封装内成功位判定 `if(!ok){`）。历史留档 ⑮/⑯/⑰ 中的 `fetch` 措辞保留原文并标注已被本条替换。
- **㉔ AC-29 按钮锚点现状**：现码为提交时 `btn.disabled=true;`（局部引用 `btn`）+ 失败/重配分支 `submitBtn.disabled=false;`（成员引用）。旧 AC-29 的 `btn.disabled=false` 字面**不存在**；判据重述为「置 true 于提交前、置回 false 于失败与重配分支」，语义（防重复点击、失败可重填、成功保持禁用）不变。
- **㉕ AC-12 诊断日志文案换代**：现码为 `ESP_LOGI("app", "启动模式: %s", need ? "配网模式" : "非配网模式")`（`app_state_machine.cc:194`），旧文要求 `是否需要进入配网模式: 是/否`。同为返回前单点、两分支共用、纯观测；判据按现文案重述。
- **㉖ AC-11① 字形覆盖判据被框架矢量字体取代**：真机板不再内嵌点阵字形子集（历史 ⑩/⑬ 的字形集已移除，见 font-render 组件 REQ-11/D-FONT-06），文本经框架矢量字体引擎运行时光栅化（板级 `kFontScale = 40`，`waveshare_display.cc:40`）。⇒ 历史 ⑬① 的字形覆盖取证脚本判据**废止**；AC-11① 现判据为「三行文案完整可见、走框架字体入口」；QEMU 板仍保留 8×8 点阵作回落字形集（`qemu_display.cc:55 kGlyphs`，非本组件契约）。
- **㉗ AC-31 旧措辞与现码冲突 → 按现码对齐并判「已落地」（跨组件自证）**：旧文 ① 写作「`StopConfigAp` 已配网分支内均命中 `esp_wifi_set_mode(WIFI_MODE_STA)` 与 `esp_wifi_connect`（切 STA 关 AP 后由该连接恢复 STA）」——与现码（板级已连接分支**不**重连，`esp_wifi_connect()` 只在 `!up_` 分支）及 round 14 裁定（自愈上移框架、规避 `set_mode` 竞态）**冲突**。现按实现重写判据：板级只切模式；框架 `exiting_` 门控观测自伤 down ⇒ `ConnectWifi()` 自愈 ⇒ post-heal up 才投成功；`Exit()` 内 `StopConfigAp()` 为幂等安全网（偏差⑳）。**跨组件一致性**：与 `specs/specs/ota/` 已归档的同项结论（tasks T5、台账 U-3、review 归档、证据 `provision_service.cc` 的 `exiting_`/`ConnectWifi`/兜底超时）逐条对齐 ⇒ 判定 **已落地（结构断言 + 双板构建历史 PASS；运行级 UT-24 条件项未跑，记 SKIPPED 不构成未落地）**。
- **㉘ `CONFIG_BOARD_QEMU_PROVISIONING` 取值漂移**：Kconfig 仍 `default y`（`Kconfig:8-10`），但 `sdkconfig.defaults:42` 该行现为**注释**（默认值由 Kconfig 提供），且入库主 `sdkconfig:3009` 为 `# … is not set`（历史 menuconfig 选择被保留；`.gitignore` 中 `# sdkconfig` 为注释 ⇒ 该文件确被跟踪）。⇒ AC-10 判据重述为「Kconfig 默认开启 + 宏映射在位 + 实现受宏分支 + 构建产物配置头核对宏定义」，「默认即开启」在 `idf.py reconfigure` 从默认值重建后成立；入库取值差异属**配置态差异、非实现缺失**，列 tasks 未闭环节 **V3** 供人工裁定是否恢复（本轮不改码、不改配置）。
- **㉙ 手动重配网真实入口已落地，旧演示桩措辞失效**：历史 ⑤ 的 `App::OnEvent` 自动投递桩、以及 R8-b 中「C22 未落地」的桩路径，在现码中均不存在；真实入口为板级输入归一（虚拟板 REPL `prov`/`skip`/`ok`、`framework::Board::kEnterProvision`/`kSkip`）。⇒ AC-8（端到端可观测）与 AC-23（「演示桩或 `ConnectWifi` 补投」）中的「演示桩」表述按现状重述为「真实输入入口 + `ConnectWifi` 补投」；REQ-1/REQ-2/REQ-6 语义不变。
- **㉚ AC-21 超时投递形态（承 ⑱ round 10）**：旧文「板级超时即投 `kNetworkConnectFailed`」及其锚点 `EmitNetworkConnectFailed` 已失效——现板级 `ConnectTimeoutHandler` 广播 `kNetworkDown(info{kind = kTimeout})`，由框架据确定性分类投失败。AC-21 编号、超时量级（30s）与「同一失败闭环」语义不变，判据锚点替换为「板级含 `kTimeout` 分类投递 + 框架含确定性分支」。
- **㉛ REQ-7「不支持配网」默认落点补登记第三板型**：新增 `components/board_moe/`（无网络设备实现，`Board::GetNetwork()` 默认 `nullptr`）⇒ 该板继承默认不支持分支。AC-1 补记该继承面（现状登记，非行为变更；不改判据符号集合）。
- **㉜ 实现已落码但旧清单无 AC 承载 → 新增 AC-33~AC-37**：① AC-33 `ConnectWifi()` 返回 `ESP_ERR_NOT_SUPPORTED` ⇒ `net->Init()` 回落补投（旧仅存于设计契约）；② AC-34 板级 `Init()` 重入幂等 + STA netif 预建（防收首包跳 0 崩溃，源自 ⑫/⑮ 的落地细节）；③ AC-35 配网态 got-IP 抑制 `kNetworkUp`（源自 ⑫，此前只在偏差记录）；④ AC-36 退出自愈 5s 有界兜底（源自 ⑲，此前只在偏差记录）；⑤ AC-37 SSID/密码/表单体三处长度上界（源自 round 1 契约，此前只在 `data-model` 类字段表）。**均为「实现在码、清单未载」的对齐补录，不改动任何既有 AC/UT 编号。**
- **㉝ 结构迁移口径登记**：REQ-1~23 按**能力域**单一维度重切为 F-1~F-10（映射表见 `spec/spec.md`）；AC-1~32 原号保留、新增 AC-33~37；TP-1~20 原号保留、新增 TP-21~25；实现符号从 F 正文与 AC 判定句剥离（符号真源归本文件与 `data-model.md`），执行命令统一归 `quickstart.md`；跨组件引用改指新路径 `specs/specs/<组件>/`。
- **㉞ 旧文件矛盾（迁移轮复核结论）**：① 旧 `tasks.md` 中 round 5/6 若干任务（T-11~T-18、C-3 的 r5~r8 项）未勾选，但现码可证对应能力已落地（真机字形/回落/补帧 → ㉖ 换代；框架上提 → ⑭ 全量在码）；② 旧 `spec.md`/`requirements.md` 头 `status: done` 与上述未勾项并存；③ 旧 `spec.md`「验证手段口径」的默认板表述与现 `CMakeLists.txt:11` 冲突（㉒）。处置：迁移后按现码判「已落地」并把矛盾与条件项（TP-4/TP-10/TP-14/TP-17/TP-20、C-2r3 可选未实跑）如实登记于 `../.loop-state.json` 与 `../tasks/tasks.md` 未闭环节，不改动旧文件、不伪造执行结果。
- **㉟ 启动分支缺「能否配网」前置 ⇒ 无配网能力设备永久停留配网态（20261025_skip-provision-unsupported，REQ-24 / AC-38）**：旧判定只问「是否需要配网」（有设备问 `RequiresProvisioning()`、无设备回落 `!HasWifiCredential()`），从不问「能否配网」；moe 真机（无网络设备 + 无凭据）因此进配网态，而服务在不支持分支只打印、不投出口事件 ⇒ 状态永久停留、画面停在 boot screen。处置：判定抽纯函数 `app_provision_need.h` 并前置能力判定（不支持 ⇒ 不进配网态，打印跳过原因），服务分支与服务承载层次**均不改动**、不伪造成功出口；可配网的虚拟板 / 1.75C 行为零变更。属口径补全（spec 原未覆盖「配不了网不该进配网态」），非纯缺陷恢复。
