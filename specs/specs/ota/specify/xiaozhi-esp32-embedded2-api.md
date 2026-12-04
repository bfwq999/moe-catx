# xiaozhi-esp32-embedded2-api.md — ota（xiaozhi-esp32-embedded2）接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./embedded2-api.md` 平移；历史看 git。）

**宪法符合性：通过**（与 `plan.md` 同源，以 `xiaozhi-esp32-embedded2/AGENTS.md` 核对；constitution 生成后复检）

- 契约来源：本文件即 embedded2 侧 `app::OtaService` 接口契约的定义处（其余子工程文档只引用；字段口径看 `data-model.md`）。
- 落点：`xiaozhi-esp32-embedded2/main/ota/`（`include/ota_service.h` + `ota_service.cc`；旧首轮曾落 `main/services/`，后按"每个功能模块独立建目录"迁至 `main/ota/`——历史 AC 判据路径以现路径为准）。
- 分层：对外契约见 §1；跨接口流程见 §2；内部模块边界见 §3（非对外契约，不触发跨子工程评审）。

## 1. 对外契约接口（`app::OtaService`）

### `OtaService::Start(framework::App* app)` —— 订阅注册  [覆盖 AC-6, AC-18]  [稳定性：契约不变]
- 入参：`app`（借用应用上下文取板级网络接口，只借用不持有）
- 出参：`esp_err_t`（订阅结果）
- 失败语义：订阅失败返回错误码，不影响其他订阅者；不崩溃
- 兼容策略：签名跨轮次不变；必须在网络就绪前调用
- 处理逻辑：置 `app_` → 订阅 `kNetworkEventBase / kAnyEventId`
- 变更记录：
  - `20261020_ota` 迁移登记（现状仅订阅网络事件；主状态事件订阅为 F-5 门控目标设计、未落地，见 §4 偏差⑥）

### `OtaService::OnEvent(base, id, payload)` —— 链路就绪触发  [覆盖 AC-6, AC-18, AC-14]  [稳定性：契约不变]
- 入参：事件三元组（非 `kNetworkEventBase/kNetworkUp` 直接忽略）
- 出参：无
- 失败语义：无可用网络接口 ⇒ `ESP_LOGW` 跳过；防重入抢占失败 ⇒ `ESP_LOGW` 忽略本次（同一时刻至多一个取址任务）；任务创建失败 ⇒ `ESP_LOGE` 并复位标志
- 兼容策略：配网态不投 `kNetworkUp` 的板级既有约束保留（不请求云端配置的语义由该约束保证）
- 处理逻辑：判事件 → 现取 `::NetworkInterface*` → `ClaimOtaTask()` CAS 抢占 → `xTaskCreate(OtaTask, "ota", 16384, tskIDLE_PRIORITY+5)`
- 变更记录：
  - `20261020_ota` 迁移登记（含 REQ-13 防重入守卫，2026-09-27 落地）

### `OtaService::GetVoiceTimeoutMs() const` / `SetVoiceTimeoutMs(int ms)` —— 静默超时读取/覆盖  [覆盖 AC-16]  [稳定性：契约不变]
- 入参：`ms`（仅 >0 覆盖，否则忽略）
- 出参：`int`（毫秒；初值 30000）
- 失败语义：字段缺失轮次不覆盖、保持当前值
- 兼容策略：读取入口为 xiaozhi-service 会话服务的消费点（其 AC-20 对端），签名稳定
- 处理逻辑：内存态 `voice_timeout_ms_` 读写（不落存储）
- 变更记录：
  - `20261020_ota` 迁移登记（REQ-15 能力 2026-09-25 已落地、旧 ota 清单未承载，本次对齐补录）

### `OtaService::GetNetworkInterface() const` —— 板级网络接口取用点  [覆盖 AC-12, AC-13]  [稳定性：内部可变]
- 入参：无；出参：`::NetworkInterface*`（可空）
- 失败语义：任一环缺失返回 `nullptr`（重试循环据此停止）
- 处理逻辑：`app_->GetBoard()->GetNetwork()->GetNetworkInterface()` 逐级判空
- 变更记录：
  - `20261020_ota` 迁移登记

### `OtaService::ClaimOtaTask()` / `ReleaseOtaTask()` —— 取址任务防重入  [覆盖 AC-14]  [稳定性：契约不变]
- 入参：无；出参：`bool`（Claim：抢到返回 true）
- 失败语义：抢占失败表示已有任务在跑，调用方（OnEvent）忽略本次事件
- 处理逻辑：`ota_running_.exchange(true)` / `store(false)`；`OtaTask` 退出前（含不建连早退路径）必须 Release
- 变更记录：
  - `20261020_ota` 迁移登记（REQ-13，2026-09-27 落地）

## 2. 跨接口/全局流程

> **运行主链路（触发源 → 入口方法 → 调用链 → 终态）**
> - **触发源**：`XiaozhiApp::Init()` 在网络就绪前调用 `OtaService::Start(app)`（见 §1 `Start`）；板级网络就绪后 framework 事件总线广播 `kNetworkEventBase / kNetworkUp`，配网态不投该事件（语义由板级约束保证）。
> - **入口方法**：`OtaService::OnEvent(base, id, payload)`（§1，覆盖 AC-6/AC-18/AC-14）。
> - **关键调用链**：`OnEvent` 判事件 → 现取 `::NetworkInterface*`（非 `kNetworkUp` 直接忽略）→ `ClaimOtaTask()` CAS 抢占（失败则忽略本次事件，防重入）→ `xTaskCreate(OtaTask, …, 16384, tskIDLE_PRIORITY+5)` → `OtaTask` 退避取址循环 → 取得非空 url 后**先** `MessageChannel::Start(make_unique<WebsocketTransport>())` **后** `WebSocketService::Start(net_if, cfg)` 起连（顺序约束见 §2.1）；空 url 不建连仅告警；`OtaTask` 退出前必 `ReleaseOtaTask()`。

### 2.1 取址重试循环（`OtaTask`，现状）  [覆盖 AC-2, AC-3, AC-4, AC-5, AC-12, AC-13, AC-15, AC-16, AC-17, AC-18]
```
拼 URL（CONFIG_OTA_URL + version/mac）与 mac_str（ESP_MAC_ETH 回退 WIFI_STA）
for (attempt = 1; ; ++attempt) {
    net_if = GetNetworkInterface();  if (nullptr) 告警并 break;   // REQ-12 停止条件
    cfg = {};                       // 每轮清空防残留
    if (FetchOtaConfig(...)) break;                                // 取得非空 url
    ESP_LOGW("第 N 次取址失败，X ms 后重试（上限 30000）");
    vTaskDelay(delay); delay = min(delay*2, 30000);
}
ReleaseOtaTask();
if (cfg.url.empty()) { ESP_LOGW("未取得 WebSocket 地址（url=…），不建立连接"); 退出任务; }  // REQ-4
// 交棒点（顺序约束，先装配后起连）：
MessageChannel::Instance().Start(make_unique<xiaozhi::WebsocketTransport>());            // REQ-14
WebSocketService::Instance().Start(net_if, cfg);                                          // REQ-3 注入
```
- **顺序约束（契约级）**：`MessageChannel::Start` 必须先于 `WebSocketService::Start`——传输启动内部注册收数回调与连接状态订阅，真实层启动才触发首次起连；颠倒会丢早期连接事件/首批数据。
- 单次取址失败（含 `CreateHttp()` 空 / `Open()` 失败 / 响应无 url / 解析报错）均计一次失败进退避，错误级别见 F-2（创建/请求 `ESP_LOGE`，无 url `ESP_LOGW`）。

### 2.2 请求契约（现状，服务端约定）  [覆盖 AC-1, AC-2, AC-18]
- `POST {CONFIG_OTA_URL}?version={esp_app_get_description()->version}&mac={mac_str}`
- Header：`Device-Id: {mac_str}`、`Client-Id: {mac_str}`、`Device-Version: {真实版本}`；Body：`{}`；超时 10s。
- 服务端不读 URL query，版本以 header 为准；query 保留为历史约定，删除须先核对服务端兼容（记 §4 对齐观察）。

### 2.3 生命周期门控流程（目标 · **未落地**）  [对应 AC-8~AC-11]
- `Start()` 增订阅 `kStateEventBase::kMainStateChanged`；`OnEvent` 以 `PrimaryStateOf(to/from)` 判进入/退出运行态：进入 ⇒ `armed_=true` + 按 `Ctx().wifi==kWifiUp` 事实补发 `TryStartOta()`；退出 ⇒ `armed_=false` + `WebSocketService::Stop()`（websocket2 REQ-19 能力，其至今未落地，为本门控阻塞依赖）+ 置假 `ota_running_` 令在途重试退出。
- 依赖声明：本流程为 F-5（spec 中标注未落地）的设计口径，落地时须同步 websocket2（Stop/门控）与 wifi-provisioning（退出配网不自伤断网，其 REQ-22 自愈时序见该组件文档）。

## 3. 内部模块边界说明（非对外契约）

- 文件内匿名命名空间三函数：`ParseOtaResponse`（cJSON 解析，产出 cfg + 超时 + 绑定三元）、`FetchOtaConfig`（单次取址单元）、`OtaTask`（任务体）——变更不触发跨子工程评审；`ParseOtaResponse` 输出参数集合的字段口径以 `data-model.md` §2 为准。
- 可测性：三者当前依赖 ESP/cJSON 类型、不可 host 编译（改进候选见 plan.md §4 说明项）。

## 4. 偏差与对齐记录

- **偏差①（2026-09-18，构建期）**：`esp_app_desc.h` 属 `esp_app_format` 组件，`main/CMakeLists.txt` 追加 `PRIV_REQUIRES esp_app_format`。属 REQ-2 必要依赖，不改契约与 AC。
- **偏差②（2026-09-22，解析换代）**：弃用手写字符串提取（`ReadQuoted`/`FindFieldInObject`），改 `espressif/cjson` 组件（`idf_component.yml` 声明 + `REQUIRES cjson`）：整段解析 + 类型校验 + 失败明确报错留空。REQ-3 落地方式改进，"参数以服务端为准、空地址不建连"口径不变。
- **偏差③（2026-09-27，范围裁定）**：退避重试轮不做门控（`armed_`/`Stop` 依赖未落地），停止条件退化为"网络接口不可用"；门控落地后 `Exit()` 置假 `ota_running_` 即可让在途重试退出（契约已预留）。
- **偏差④（2026-10-16，REQ-14 落地）**：交棒点先 `MessageChannel::Start(WebsocketTransport)` 后 `ws.Start`，顺序约束固化（§2.1）；不建连分支不创建传输。
- **偏差⑤（2026-10-20，迁移对齐 · 请求形态）**：旧 `design.md` §4 记载 `GET ?version=&mac=`；当前代码为 **POST + `Device-Id`/`Client-Id`/`Device-Version` 头 + body `{}`**（服务端 OTA 约定：POST 才返回 JSON、不读 query）。本次按实现对齐修正契约（§2.2），AC 判据以可观测结果表述不受影响；`CONFIG_OTA_URL` 默认值同步改记私有部署地址。query 参数保留待后续与服务端核对是否移除。
- **偏差⑥（2026-10-20，迁移对齐 · 门控未落地）**：核实 `Start()` 仅订阅网络事件、代码无 `armed_`/`Enter()`/`Exit()`、websocket2 无 `Stop()`/`enabled_`——REQ-7~10 设计定稿但从未落地，spec F-5 如实标注"未落地"（人工裁定保留需求，见 checklist.md DEC-1），本节 §2.3 保留为目标设计。
- **补录（2026-10-20）**：语音静默超时（REQ-15 落点，2026-09-25）与绑定事实解析投递（REQ-30/D20 设备侧，2026-09-26）两能力已在 `ota_service.cc` 落地但旧清单未承载——本次入 spec F-6/AC-16/AC-17 与 `data-model.md` §2。
- **补录（2026-11-09，20261109_device-http-auth 跨组件增量，需求主档在 framework）**：OTA 响应解析成功且 `websocket.token` 非空时，新增消费动作——调用 framework 凭证单点 `DeviceToken::SetToken()`（写穿透 NVS `dvc_auth`/`ws_token`，空令牌不覆盖，见 framework `data-model.md` §12）；OTA 仍为该凭证的**生产唯一写入方**，`user_token`→sleep 的既有投递零改判。关联 AC：framework AC-91；batchId：`20261109_device-http-auth-B1`。

## 5. 20261202_device-info-align 第二轮增量：服务端触发的固件升级（F-7 契约）

> batchId `20261202_device-info-align-03`。命令帧经既有消息通道分发（`type`+`payload` 信封，框架零改动）；上行载荷构造沿用 `device_report_policy` 单点纯函数惯例（非法/缺字段 ⇒ 返回空串 ⇒ 不出帧）。

### 5.1 命令帧协议（WS，服务端↔设备）

| 方向 | type | payload | 语义 |
| --- | --- | --- | --- |
| 服务端→设备 | `ota_trigger` | `{}` | 请求设备执行一次 OTA 检查与固件升级 |
| 设备→服务端 | `ota_trigger_result` | `{status:"accepted"\|"rejected"[,reason]}` | 受理（accepted 先行回报，先于升级流程）/ 拒绝（升级进行中防重入） |
| 设备→服务端 | `ota_progress` | `{stage:"downloading"\|"verifying"\|"writing", progress:0-100}` | 升级过程阶段与进度 |
| 设备→服务端 | `ota_result` | `{status:"success"\|"failed"\|"no_update"[,reason][,from_version][,to_version]}` | 终态（failed/no_update 不重启；success 重启前回报） |

### 5.2 触发入口与升级本体

- **触发入口**：`app::OtaService` 新增公开「命令触发」入口——订阅 `ota_trigger` 命令；防重入判定与既有取址防重入同源（升级/取址进行中一律 `rejected`）；`kNetworkUp` 既有触发源零改动，两源互斥由同一防重入保证。
- **升级本体**（新建 `main/ota/` 内固件升级模块，声明头 `main/ota/include/`）：消费 F-1 取址响应中的固件 URL（现状未消费字段，本增量接通）——版本高于当前（比较取响应 `firmware.version` 与运行版本）→ 经官方 `esp_https_ota` 组件执行下载/校验/写 OTA 分区（DEC-1 选型），逐阶段回调映射为 `ota_progress` 帧（downloading → verifying → writing），成功回报 `ota_result success` 后 `esp_restart`；无 URL / 版本不更高 → `no_update`；任一环节失败 → `failed[,reason]`、不重启。
- **资源红线**：下载与写分区走既有共享下载 worker（20KB 片内栈）；不新增 PSRAM 栈任务承载 Flash 写操作。
- **覆盖 AC**：AC-19、AC-20、AC-21。

### 5.3 变更记录

- `20261202_device-info-align/API-CHA-01（本组件 embedded2-api）`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新建第 5 节（命令帧协议 + 触发入口 + 升级本体契约）；对端：`spec.md` F-CHA-01（F-7 / AC-19~21）、`design.md` 增量节、`integration-test.md` IP-20/IT-20。
