# data-model.md — ota 公共·数据模型

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./data-model.md` 平移；历史看 git。）

> 本组件**无数据库表、无 NVS 键**（绑定缓存写入经 `Binding` 落 framework storage，键语义真源在 xiaozhi-service / framework 组件，本组件只调用、不定义）。本文承载：构建期配置项、OTA 请求/响应字段契约、重试常量与内存态结构。

## 1. 构建期配置项（设备侧 Kconfig）

### `CONFIG_OTA_URL`
- 落点：`xiaozhi-esp32-embedded2/main/Kconfig.projbuild`（菜单 "Xiaozhi Assistant"）· 类型：string · 板级无关（所有板共用）

| 项 | 值 |
| --- | --- |
| 默认值 | `http://192.168.1.3:8003/xiaozhi/ota/`（私有部署地址；公有云地址不作为默认） |
| 消费方 | `OtaTask` 拼请求 URL（`CONFIG_OTA_URL` + query） |
| 红线 | 其中不得出现任何板级参数符号（framework AC-12 修订口径 / spec AC-7）；业务源码不得再出现云端地址字面（spec AC-1） |

**变更记录**
- 20261020_ota 迁移登记；默认值已由旧 `design.md` §3 记载的 `https://api.xiaozhi.me/ota/` 改为私有部署地址（实现对齐修正，记 embedded2-api 偏差⑤；无需迁移，构建期取值）

## 2. OTA 响应 JSON 字段契约（服务端下发，本组件只读）

| 字段路径 | 类型 | 缺省语义 | 消费去向 | 来源 |
| --- | --- | --- | --- | --- |
| `websocket.url` | string | 缺失/非串 ⇒ 留空 | 空 ⇒ 不建连告警（F-2）；非空 ⇒ `WebSocketConfig.url` | AC-3/4 |
| `websocket.token` | string | 缺失/非串 ⇒ 留默认 | `WebSocketConfig.token` | AC-3 |
| `close_connection_no_voice_time`（回退顶层 `no_voice_time`） | number | 皆缺失 ⇒ 保持默认 30000ms | `SetVoiceTimeoutMs` ⇒ `GetVoiceTimeoutMs()`（供会话服务读取，F-6） | AC-16 |
| `binding.bound` | bool | 对象/字段缺失或类型不符 ⇒ 完全不动作（兼容旧服务端） | `Binding::SetBound(bound)` + 投 `kAppEventBase/kBindStateSynced`（F-6） | AC-17 |

- 解析实现：`cJSON_Parse` 整段解析 + `cJSON_GetObjectItemCaseSensitive` 逐层取用 + 类型校验；非 JSON / 缺 websocket 对象 ⇒ `ESP_LOGE` 明确报错并留空，落「无地址不建连」分支（弃用手写字符串提取，偏差②）。
- 服务端侧字段产生逻辑（`binding` 查库、响应组装）契约真源在 `specs/specs/xiaozhi-service/plan/xiaozhi-esp32-server-api.md`，本表只声明设备侧消费口径。

**变更记录**
- 20261020_ota 迁移登记；新增 `close_connection_no_voice_time` 与 `binding.bound` 两行（旧 design 未承载、代码已落地的现状字段，对齐补录）

## 3. 请求契约（设备 → 服务端 OTA 接口）

- 方法：**POST** `{CONFIG_OTA_URL}?version={真实版本}&mac={设备标识}`（query 为服务端历史约定，保留不影响判定）
- 请求头：`Device-Id: {mac 12位小写十六进制}`、`Client-Id: {同}`、`Device-Version: {esp_app_get_description()->version}`
- 请求体：`{}`；超时 10s（`kOtaTimeoutMs`）
- MAC 取用：优先 `ESP_MAC_ETH`，失败回退 `ESP_MAC_WIFI_STA`
- 真源与判定口径详见 `xiaozhi-esp32-embedded2-api.md` §请求契约（偏差⑤记录了由 GET 到 POST 的演进）。

## 4. 重试常量与内存态结构

| 名称 | 值/类型 | 含义 | 口径 |
| --- | --- | --- | --- |
| `kOtaTimeoutMs` | 10000 | 单次 HTTP 超时 | 文件内常量 |
| `kOtaRetryBaseDelayMs` | 1000 | 退避基数 | 与 `ws_config.h` reconnect_base_delay_ms 同口径（单一真源在 websocket2 组件 plan，本组件按值对齐） |
| `kOtaRetryMaxDelayMs` | 30000 | 退避封顶 | 同上 |
| `kOtaTaskStack` | 16384 | 任务栈（HTTP over TLS 需要） | FreeRTOS 任务参数 |
| 任务优先级 | `tskIDLE_PRIORITY + 5` | 不抢占音频等高优任务 | — |
| `voice_timeout_ms_` | int，默认 30000 | 语音静默超时内存态 | `SetVoiceTimeoutMs(ms>0 才覆盖)` |
| `ota_running_` | `std::atomic<bool>` | 取址任务防重入标志 | `ClaimOtaTask()` CAS 抢占 / `ReleaseOtaTask()` 复位 |
| `WebSocketConfig` | `{url, token, ...}` | 连接参数注入结构 | 类型定义真源在 websocket2 组件（`ws_service.h`），本组件填充后经 `Start(net, cfg)` 传入 |

**变更记录**
- 20261020_ota 迁移登记（原 design §9.1）；`voice_timeout_ms_` 行为对齐补录（代码已有、旧 design 仅以 REQ-15 引用外部台账）

## 5. 迁移与回滚

- N/A：本组件无数据库/NVS 结构迁移；配置项与常量均为构建期/内存态，改动随固件重编译生效，回滚即回退代码与 `sdkconfig` 默认值。
