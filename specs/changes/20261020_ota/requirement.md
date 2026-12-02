# OTA / 云端配置获取需求台账（合并总工单 20261020_ota）

> 本工单聚合 ota 组件（`specs/specs/ota/`）2026-09-18 ~ 2026-10-20 共 4 个同源原始需求轮 + 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/ota/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_ota_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/ota/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/ota/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / 工程约束 / 基线归属。原文中指向 `services/ota_service.cc` 的旧路径判据为历史事实（模块后迁至 `main/ota/`），现判据以组件 quickstart 为准。

## 20260918_ota 云端配置获取规范化（REQ-1~6）

- 需求 ID：`20260918_ota`
- 创建时间：2026-09-18
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：ota 初版（`app::OtaService` 已存在但无 spec 兜底，specs-constitution 初始化时建 spec）
- 组件现状入口：`specs/specs/ota/spec/spec.md`（F-1 / F-2 + 基线 AC-6/AC-7 + 工程约束）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 的应用侧已有 `app::OtaService`：网络链路就绪（`kNetworkEventBase / kNetworkUp`）后请求服务端 OTA 接口，取回 WebSocket 连接配置（`websocket.url` / `websocket.token`）并注入 `framework::WebSocketService`，随后启动 WS 传输层建连。

当前实现存在三处与目标不符的地方：

1. **OTA 接口地址硬编码**在源码里（`constexpr char kOtaUrl[]`，指向公有云），本地/私有部署无法改地址，只能改代码。
2. **请求携带占位版本**：源码内写死 `kFirmwareVersion = "1.0.0"`，并非设备真实固件版本，服务端无法据此正确比对升级。
3. **存在内置兜底地址**（`kFallbackWebSocketUrl`）：OTA 接口不可达或未返回 `url` 时，会回退到一个硬编码的云端地址强行建连——这违背「连接参数以服务端返回为准」的既有约定，也把「未取得地址」这种应当显式告警的情况伪装成正常连接。

目标：让**服务端地址**成为唯一需要本地配置的信息（其余 ws 连接参数均由服务端下发）；请求携带**真实固件版本**；**去掉一切兜底地址**，未取得 ws 地址时**不建连**并输出**明确警告日志**。

#### 范围（原文留档）

- 在范围内：服务端地址可配置（构建期配置，带可用默认值）；OTA 请求携带真实固件版本；响应解析取得 WebSocket 连接参数并注入传输层；删除内置兜底地址，未取得 ws 地址不建连并告警；保留失败可观测性（记录错误并放弃本次建连，不崩溃、不阻断启动）。
- 不在范围内（非目标）：固件下载与升级刷写本身；`framework::WebSocketService` 传输层契约（归 `specs/specs/websocket2/`）；配网模式与凭据管理（归 wifi-provisioning 组件）；设备绑定 / 激活码 / 云端会话协议。

#### 原始需求（原文留档）

- **REQ-1（服务端地址可配置）**：系统须使「获取云端配置所用的服务端地址」成为**可配置项**（构建期配置，含可用默认值），不得把该地址硬编码在业务源码中；所有板型共用同一配置项（地址不随板型硬件而异）。
- **REQ-2（携带真实固件版本）**：系统请求云端配置时须携带设备的**真实固件版本**（取自运行固件的版本描述），不得使用硬编码占位版本。
- **REQ-3（连接参数以服务端为准）**：系统须从服务端响应中解析 WebSocket 连接参数（地址、令牌）并据此配置传输层；本地不预置任何 WebSocket 地址作为连接依据。
- **REQ-4（无地址不建连并告警）**：当未从服务端取得 WebSocket 地址时，系统**不得**发起 WebSocket 连接，且须输出**警告级别**的日志说明未取得地址；系统**不得**回退到任何内置默认 WebSocket 地址。
- **REQ-5（失败可观测且不阻断启动）**：当 HTTP 客户端创建失败或服务端接口请求失败时，系统须记录**错误日志**并放弃本次建连；此类失败不得导致崩溃或阻断设备启动。
- **REQ-6（接口行为回归）**：云端配置获取仍须在网络链路就绪后异步执行（不在事件回调内阻塞）；配网态不主动联网不请求云端配置的既有约束不变。

> 后续修订（以组件 spec 现状为准）：请求形态于 20261020_ota 迁移轮按现码对齐为 **POST + `Device-Id`/`Client-Id`/`Device-Version` 头 + body `{}`**（旧 design 记 GET query，偏差⑤）；REQ-3 解析方式 2026-09-22 换代 cJSON（偏差②）。

#### 完成报告

见同目录 `20261020_ota_report.md`（首轮 VERIFY V-OTA-1：AC-1~7 全 PASS，构建 0）。

## 20260921_ota-gating 生命周期状态门控（REQ-7~10，设计定稿 · 未落地）

- 需求 ID：`20260921_ota-gating`
- 创建时间：2026-09-21
- 状态：implementing（**规格已 sign-off，实现从未落地**——20261020_ota 迁移核实，见组件 checklist DEC-1）
- 涉及子工程：xiaozhi-esp32-embedded2（跨组件依赖 websocket2 / wifi-provisioning）
- 组件现状入口：`specs/specs/ota/spec/spec.md`（F-5 未落地条目 + P-2 目标流程）、`plan/embedded2-api.md` §2.3

#### 原始需求（原文留档）

- **REQ-7（OTA 仅于运行态激活）**：系统须仅在主轴一级状态为「运行（Running）」时初始化 OTA 并连接 WebSocket；处于配网（Provisioning）等其它一级状态时不得初始化 OTA、不得建立 WebSocket 连接（延续 REQ-6「配网态不主动联网」）。
- **REQ-8（进入运行态即启动 OTA，并按网络状态补发）**：系统须在进入运行态时初始化 OTA；若此刻网络状态已为「就绪（Up）」，则立即连接 OTA 及 WebSocket，不依赖后续 kNetworkUp 事件重投——防止配网期内已投出的 kNetworkUp 被忽略后无补发、导致 OTA 永不启动。
- **REQ-9（退出运行态即销毁 OTA）**：系统须在离开运行态（含退回配网、熄屏、故障等任一路径）时销毁 OTA——停止并拆除已建立的 WebSocket 连接、禁用其基于网络事件的自动连接与后台重连，不得残留连接或后台重连。
- **REQ-10（重新进入运行态重新初始化）**：系统须在再次进入运行态时，按 REQ-8 重新初始化 OTA（重新获取云端配置并重新建立 WebSocket 连接），使 OTA/WS 能力可随状态反复启停而持续可用。

#### 追加轮 changelog（原文留档）

- 2026-09-21：同源追加（回原 spec，status 由 done 回 implementing）。新增 OTA 生命周期状态门控 REQ-7~REQ-10。跨 spec 依赖：① wifi-provisioning 须修复「退出配网切模式致虚假 kNetworkDown、自伤断网」根因（该项后于 2026-09 闭环）；② websocket2 须为 `WebSocketService` 补显式 `Stop()` 与启停门控（其 REQ-19，**至今未落地**，为本门控阻塞依赖）。设计张力：REQ-6「离开配网须关闭热点」与「退出配网不自伤 STA 断网」在 design 阶段以方案 C（切模式关 AP + framework 观测断线后自愈 + 时序前置）定夺。

## 20260927_ota-retry 取址失败退避重试（REQ-11~13）

- 需求 ID：`20260927_ota-retry`
- 创建时间：2026-09-27
- 状态：done（结构/构建面；AC-12/13 运行级 BLOCKED 待补跑，见 tasks 未闭环节 V2）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/ota/spec/spec.md`（F-3）

#### 原始需求（原文留档）

- **REQ-11（取址失败退避重试）**：当云端配置获取失败（HTTP 客户端创建失败、接口请求失败、响应未含 WebSocket 地址）时，系统**不得**终止取址流程，须按**指数退避**重复尝试获取，直至取得 WebSocket 地址；退避以 1 秒为基数逐次翻倍、上限 30 秒（与 WebSocket 传输层重连退避同一口径）。
- **REQ-12（重试的终止条件与可观测性）**：重试须可观测——每次失败输出**警告日志**，含尝试次数与下次退避时长（退避本身即节流，不得刷屏）；板级网络接口不可用（链路已断开）时须停止重试并结束本次取址，交由后续链路就绪事件重新触发；重试期间仍**不得**引入任何内置兜底地址，取得地址前仍**不得**发起 WebSocket 连接（沿用 REQ-3 / REQ-4）。
- **REQ-13（取址任务防重入）**：取址重试期间若再次收到链路就绪事件，系统**不得**叠加启动第二个取址任务（同一时刻至多一个取址流程），避免重试任务无限增生。

#### 追加轮 changelog（原文留档）

- 2026-09-27：同源追加。背景（实测缺陷）：REQ-4「无兜底、不建连」+ REQ-5「失败放弃本次」叠加，使「链路正常、服务端不可达」成为**单发机会**——服务端未起/重启/晚于设备就绪时设备永久停在「未取得 WebSocket 地址」，只能重启；WS 传输层既有指数退避重连因 `Start()` 从未被调用而无从生效。用户裁定：按指数退避**持续重试**直至取到地址（与 WS 重连同口径）；**不**额外投应用事件（保持只有日志可观测）。范围裁定：本轮不改触发方式、不引入 Running 门控（REQ-7~10 未落地，属另一改动集），「离开 Running 即停止重试」待门控落地后由 `Exit()` 追加（偏差③）。
- 2026-09-27：实现轮 VERIFY（**PARTIAL**，未收敛）。已落地：`OtaTask` 退避重试循环（`FetchOtaConfig` 抽出、每轮现取接口、每轮清 cfg）、`ota_running_` 防重入（`ClaimOtaTask`/`ReleaseOtaTask`）、`CreateHttp()` 失败同样计一次失败。AC-14 PASS；AC-12/13 运行验证 BLOCKED——宿主 QEMU 实例占用 5555/5557/8088、AI 侧实例卡 boot 无输出（已知宿主环境劣化，与固件无关）。

## 20261016_ota-assembly 传输装配职责（REQ-14）

- 需求 ID：`20261016_ota-assembly`
- 创建时间：2026-10-16
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（主 spec 为 transport 组件 REQ-8~12）
- 组件现状入口：`specs/specs/ota/spec/spec.md`（F-4）、`plan/embedded2-api.md` §2.1 顺序约束

#### 原始需求（原文留档）

- **REQ-14（传输装配职责）**：OTA 取得 WebSocket 连接参数后，除启动真实传输层外，还须负责**创建逻辑传输（WebSocket 适配器）并注入框架消息通道**（启动监听），成为传输生命周期的唯一装配点；小智会话应用不再创建或持有传输实例（transport 组件 REQ-10）。未取得连接参数（不建连）时不得创建传输、消息通道不得发起发送。

#### 追加轮 changelog（原文留档）

- 2026-10-16：同源追加 REQ-14。用户拍板把逻辑传输的创建与注入由小智应用移到 OTA。
- 2026-10-16：实现轮 VERIFY（AC-15 PASS）。构建 0；OTA 命中 `MessageChannel`+`WebsocketTransport` 且先于 `ws.Start`（顺序约束：先装配传输注册回调，再触发真实层起连，防早期事件丢失，偏差④）；`main/xiaozhi` 与 `main/application.cc` 无装配符号。跨 spec 联动：transport AC-11、xiaozhi-service AC-47 同步 PASS。

## 20261020_ota 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_ota`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing，F-5 增量未落地）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「按新spec规范，将ota、mcp、transport、websocket2重写」——经裁定：范围=迁移+重新对齐实现；台账=新建 `20261020_<组件>`；旧目录=迁移后删除并更新索引。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；AC-1~15 原号保留，新增 AC-16~18。
- 对齐修正（口径变更点）：① 请求形态按现码改记 POST+header（旧 GET 记载废止）；② REQ-7~10 状态从「done 时代遗留表述」校正为「未落地·保留」；③ 补录 REQ-15 语音静默超时、REQ-30 绑定事实两条已落码未在册的现状能力（需求动因在 `20260922_xiaozhi-service` 台账，本组件承载装配落点）。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `main/ota/ota_service.{h,cc}` 现码为行为事实源（POST 头、重试常量、cJSON、装配顺序、timeout/binding 解析逐项 grep 核实）。
- U-2：websocket2 `WebSocketService` 无 `Stop()`/`enabled_`（F-5 阻塞依赖成立的核实项）。
- U-3：wifi-provisioning REQ-22（退出配网不自伤）已闭环——旧 tasks C/D 节 [x] 项 + framework 侧 `exiting_` 时序为证；该部分任务归档于本组件 tasks T5（旁邻登记），判据归 wifi-provisioning 组件。

#### 完成报告

见同目录 `20261020_ota_report.md`。

## 验收标准原文留档（AC-1~15，旧 `spec.md` 逐条命令原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/ota/plan/quickstart.md`；本节保留旧文原始命令作追溯。`services/ota_service.cc` 为历史路径（首轮落点，后迁 `main/ota/`）。

- **AC-1**：`test -f main/Kconfig.projbuild` 且命中 `config OTA_URL`/`string "Default OTA URL"`/`default`；`grep -nE "CONFIG_OTA_URL" main/services/ota_service.cc` 命中；`grep -rInE "api\.xiaozhi\.me" main/services` 空；构建 0 且 `grep -E '^CONFIG_OTA_URL=' sdkconfig` 命中。
- **AC-2**：`esp_app_get_description\(\)` 命中且同处拼 `->version`；`kFirmwareVersion|"1\.0\.0"` 返回空。
- **AC-3**：`cJSON_Parse\(` 命中；`cJSON_GetObjectItemCaseSensitive\([^,]+, "websocket"\)` 命中；`FindFieldInObject|ReadQuoted` 空；`espressif/cjson` 在 `idf_component.yml`；`REQUIRES.*cjson` 在 CMakeLists；`ws\.Start\(net_if, cfg\)` 命中。
- **AC-4**：`kFallbackWebSocketUrl|device\.xiaozhi\.me` 空；`cfg.url.empty()` 分支 `ESP_LOGW` 且早退（无 `Start(`/`TriggerConnect`，审查 `OtaTask`）；构建 0。
- **AC-5**：「创建 HTTP 客户端失败」「ota 接口请求失败」两处 `ESP_LOGE` 命中；两分支不含 `cfg.url` 兜底赋值。
- **AC-6**：`kNetworkEventBase|kNetworkUp|xTaskCreate` 三项命中；构建 0 产出 `embedded2.bin`，`nm` 检查 `CreateBoard()` 唯一强符号。
- **AC-7**：framework spec 的 AC-12 修订含「不得出现任何板级参数符号」；`BOARD_QEMU|BOARD_WAVESHARE|BOARD_TYPE` 在 `Kconfig.projbuild` 返回空。
- **AC-8~11（未落地，原文保留）**：`kStateEventBase|kMainStateChanged|PrimaryStateOf` 三项命中 + `armed_` 门控标志 + `kNetworkUp` 分支守卫（AC-8）；`Ctx\(\)\.wifi|kWifiUp` 命中、`ws.Start` 前 `armed_` 检查（AC-9）；`Exit\(\)|WebSocketService::Instance\(\)\.Stop` 命中 + 运行日志 `stopped` 后不再自动建连（AC-10）；`Enter\(\)` 位于 `PrimaryStateOf(to)==Running` 分支 + QEMU 模拟离开再进入重新启动（AC-11）；双板构建 0。
- **AC-12**：`kOtaRetryBaseDelayMs|kOtaRetryMaxDelayMs` 命中且值 1000/30000；`vTaskDelay` 退避点在循环内；构建 0；运行（服务端不可达）≥3 次尝试且间隔递增约 1s/2s/4s。
- **AC-13**：失败分支 `ESP_LOGW` 含次数与下次退避；每轮现取接口 `nullptr` 即退（审查）；兜底字面仍空且空地址仍早退；运行重试期间无建连日志。
- **AC-14**：`ota_running_` 在 `{h,cc}` 命中，`OnEvent` 起任务前置位守卫、任务退出前置假；构建 0。
- **AC-15**：`MessageChannel|WebsocketTransport` 在 `main/ota/ota_service.cc` 命中且位于交棒点（审查先装配后起连）；`WebsocketTransport|xiaozhi::Transport` 在 `main/xiaozhi` 与 `main/application.cc` 返回空；构建 0。

> 新增（20261020_ota）：**AC-16** 超时字段双形取用 + 读取入口缺省 30000ms（判据见 quickstart）；**AC-17** 绑定字段解析写缓存 + 投 `kBindStateSynced`，缺失不动作；**AC-18** 事件回调仅起任务、HTTP/TLS 全在任务体。
