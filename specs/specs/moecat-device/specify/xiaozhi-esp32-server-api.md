# 接口设计：xiaozhi-esp32-server — moecat-device 依赖契约

## 20261111_device-switch-online 增量：`set-default` 成功后的推送副作用

- **既有契约零变更**：`POST /xiaozhi/device/set-default` 入参 `{device_id}`、统一响应体 `{ok:true,data}` / `{ok:false,code,message}` 与错误语义不变。
- **新增副作用（成功路径）**：`is_default` 落库提交成功后，服务端向该用户 app 连接重推一帧新默认设备的 `state` 快照（`moecat-home` server 份 API-5 的 `snapshot_state` 单点）；调用数恰 1，帧数恰 1（无绑定设备时 0 帧）。
- **失败语义**：参数非法 / 无绑定记录 / 数据库异常 → 零推送；推送失败不影响切换成功响应体（推送为旁路，不回滚已提交的 `is_default`）。
- **兼容策略**：不新增路由、不新增错误码、不改 `/device/list` 的 `online_ids` / `is_default` 现算语义；app 重连多设备快照的 `is_default` 降序排列见 `moecat-app` server 份 §3.4。
- **覆盖 AC**：AC-17、AC-18。
- **变更记录**：`20261111_device-switch-online/API-CHA-08`｜状态 `done`｜方向：用户纠偏→接口契约｜batchId `20261111_switch-b1`｜对端需求份：F-6 / AC-17, AC-18。

> 子工程：`xiaozhi-esp32-server`。本份登记**移动端 moecat-device 依赖的服务端契约**（事实源：`xiaozhi-esp32-server/core/user/device_handler.py` + `device.py`）。服务端接口**语义本期不新增、路径按冻结契约注册**——`/xiaozhi/device/{bind,list,set-default,unbind}`；其中 `set-default` 契约路径 2026-11-07 交付时生产路由表实际未注册（仅旧版 App 遗留路径 `/xiaozhi/device/default` 在册），2026-11-08 UAT 暴露后补注册（见 S-3）；**响应体本期统一化改造**（2026-11-07 用户拍板：四接口从 legacy `{success,message}` 升级为统一响应体 `{ok,data}` / `{ok,code,message}`，对齐同服务器 login/sms 的 CHK-19 先例；service 层与语义零改动，仅 handler 层映射）；移动端对接口径在 `xiaozhi-esp32-mobile-ui.md` §4.3.1（模块契约附录）。〔20261108_device-rebind〕`bind` 契约**增量扩展**：跨账号占用失败响应补 `code`、请求体加可选 `force` 抢绑通道（service 层归属判定 + force 分支，见 S-1 bind 行与抢绑语义注记；无新增路由）。
> 基线符合性：**通过（响应体改造经用户 2026-11-07 拍板；20261108_device-rebind 扩展为 handler+service 层增量，无路由/迁移变更）**。契约状态：**20261108_device-rebind 已裁定、契约冻结（DEC-1 选候选 A / DEC-2 不做额外校验，均采纳 AI 推荐）**；20261107 批次已冻结交付。

## S-1 服务端设备接口契约（本期统一化改造）

统一响应体口径（与 moecat-app 机制层 `normalizeResponse` / AC-41 对齐）：成功 `{"ok":true,"data":{...}}`；失败 `{"ok":false,"message":<原因>}`（`code` 可缺省）；HTTP 状态沿用原语义（业务失败 400/500、未登录 401）。

| 能力 | 方法/路径 | 请求体 | 成功响应 | 失败响应 | 说明 |
| --- | --- | --- | --- | --- | --- |
| 绑定/注册 | `POST /xiaozhi/device/bind` | `{device_id:str, device_name:str, force?:bool}` | `{"ok":true,"data":{"device":{device_id,device_name,is_default,created_at}}}` | `{"ok":false,"message":'设备ID和设备名称均不能为空'}`；跨账号占用 `{"ok":false,"code":"DEVICE_BOUND_BY_OTHER","message":"该设备已被其它账号绑定"}`；同账号占用 `{"ok":false,"message":"该设备已绑定在当前账号下"}`（均 HTTP 400） | device_id 全局唯一；**仅在用户尚无默认设备时**自动设为默认；`force:true` 抢绑语义见下注；需登录（Bearer） |
| 列表 | `GET /xiaozhi/device/list` | — | `{"ok":true,"data":{"devices":[{device_id,device_name,is_default,created_at}]}}` | `{"ok":false,"message}`（HTTP 500） | 在线状态由 WS 推导；需登录 |
| 切换当前设备 | `POST /xiaozhi/device/set-default` | `{device_id:str}` | `{"ok":true,"data":{}}` | `{"ok":false,"message":'未找到该设备的绑定记录'\|'设备ID不能为空'}`（HTTP 400） | 清除该用户所有默认标记后设目标为默认 |
| 解绑 | `DELETE /xiaozhi/device/unbind/{device_id}` | — | `{"ok":true,"data":{}}` | `{"ok":false,"message":'未找到该设备的绑定记录'}`（HTTP 400） | 解绑默认设备自动顺延下一个为默认 |

- 未登录分支统一返回 `{"ok":false,"message":"未登录或登录态已失效"}`（HTTP 401）。
- 鉴权：Bearer JWT（移动端 `comm.request` 已自动注入）；未登录返回 401（业务上不触发，因入口在登录后界面）。
- `data.device` 字段定义（`core/user/models.Device`）：`device_id`(全局唯一) / `device_name` / `is_default` / `created_at` / `role_*` / `current_emoji_id` / `current_clock_id` / `current_clock_package_id`。本组件仅用 `device_id`/`device_name`/`is_default`。
- **改造边界**：仅 handler 层响应体映射（`device_handler.py` 四 handler + 错误分支）；`DeviceService`（`device.py`）内部 `{success}` 结果形状零改动、路径零改动；同文件 `handle_update_role` 不在本期契约内、保持 legacy 体不动。
- **绑定默认的既有语义与用户裁定**：服务端 `bind` 只在用户**尚无**默认设备时自动设默认（`device.py` `bind_device` 中 `has_default is None` 分支），已有设备再绑定不会自动默认。用户 2026-11-07 裁定「绑定成功后自动设置成默认」；本期**不改服务端该语义**，由移动端在 `bind` 成功后追加一次 `set-default`（DEC-8）实现。`set-default` 幂等，对首台自动默认的情形重复调用无副作用。
- **抢绑语义（20261108_device-rebind，DEC-1 已裁定选候选 A）**：`bind` 遇 device_id 已绑定时按占用者归属区分——① 占用者为**其它账号**且未携 `force` → 失败响应携带 `code='DEVICE_BOUND_BY_OTHER'`（供移动端弹重绑确认框，F-5）；② 占用者为**当前用户自己** → 失败、文案「该设备已绑定在当前账号下」、不带该 code（CHK-1 已裁定：维持拒绝）；③ 携 `force:true` 且占用者为其它账号 → **同一事务**删除旧绑定行 + 按请求参数插入新绑定行（原账号自动解绑；旧绑为原账号默认设备时，复用解绑顺延语义把原账号剩余设备中最近绑定一台设为 `is_default`）；④ `force` 对同账号占用不生效（仍按②失败，不删不建）；⑤ 空字段校验优先于占用判定；⑥ `force` 抢绑成功响应与普通 bind 成功同形（含 `data.device`）；⑦ 改造边界：service 层 `bind_device`（归属判定 + force 分支 + 同事务删建）+ handler 层（失败 `code` 透传），其余接口与 `update_role` 零改动、**无新增生产路由**（S-3 教训零复现面）。
- **硬件规格（型号 / MCU / 固件 / MAC）不在本契约**：台账无此类字段，`bind`/`list` 均不返回；详情屏展示时从机制层 `device` 实时状态分区（设备连接上报、WS 推送）只读消费，本组件只引用不定义，不新增服务端接口。
- **详情屏呈现口径**：`list` 返回全量设备供移动端镜像与切换选择器使用，但详情页**只展示 `is_default` 项**，服务端不提供也不要求「设备列表页」（DEC-9）。

## S-2 移动端依赖映射（回 mobile-ui §4.3.1）

| 移动端封装 | 服务端调用 | 备注 |
| --- | --- | --- |
| `bindDevice(id,name,force?)` | `POST /xiaozhi/device/bind` | `device_id=device_id`, `device_name=device_name`；`force` 仅调用方显式传 `true` 时携带；成功后由页面编排追加 `setDefaultDevice`；失败透传 `code`（F-5 弹框判据） |
| `listDevices()` | `GET /xiaozhi/device/list` | 取 `devices` 映射为 `DeviceRecord[]{id,name,isDefault}` |
| `setDefaultDevice(id)` | `POST /xiaozhi/device/set-default` | body `{device_id:id}`；两处用途：注册后设默认、切换选择器选中 |
| `unbindDevice(id)` | `DELETE /xiaozhi/device/unbind/{id}` | 路径参数 |
| `getDeviceFirmware(id)`（20261202 第二轮） | `GET /xiaozhi/device/firmware` | 契约定义见本份 S-4.1 |
| `triggerDeviceUpgrade(id)`（20261202 第二轮） | `POST /xiaozhi/device/upgrade` | 契约定义见本份 S-4.2 |
| `factoryResetDevice(id)`（20261202 第二轮） | `POST /xiaozhi/device/factory-reset` | 契约定义见本份 S-4.3 |

## S-3 变更记录

- 2026-11-07 新建本份，引用既存 `/xiaozhi/device/*` 契约（`device_handler.py`）；本期无服务端新增/改动；移动端对接口径见 `xiaozhi-esp32-mobile-api.md`。
- 2026-11-07 用户裁定（前端不出独立 api 设计份）：`xiaozhi-esp32-mobile-api.md` 删除、模块契约并入 `xiaozhi-esp32-mobile-ui.md` §4 附录（内容等价迁移）；本份三处引用同步改指 §4.3.1 / §4.4。
- 2026-11-07 用户裁定「绑定成功后自动设置成默认」：补充 S-1 中 `bind` 仅首台自动默认的既有语义与 DEC-8 的移动端追加 `set-default` 方案（不改服务端）；S-1 补详情屏只展示默认设备信息、硬件规格不在本契约两条口径；S-2 `setDefaultDevice` 备注补两处用途。
- 2026-11-07 实现前设计质疑拍板（用户裁定「服务端升级统一体」）：S-1 整表从 legacy `{success,message}` 改写为统一响应体 `{ok,data}` / `{ok,code,message}`（对齐同服务器 login/sms 的 CHK-19 先例；机制层 `normalizeResponse` 只认 `{ok}` 体，legacy 体经 `comm.request` 必被判失败且丢载荷——原「api.ts 层翻译」口径不可实现）；改造边界锁定 handler 层映射、service 层与路径零改动、`update_role` 不动；S-2 消费口径同步（`res.ok`/`res.data`）。
- 2026-11-08 UAT 缺陷回流（切换设备 / 注册后设默认 404 静默失败）：2026-11-07 交付时生产路由表（`http_server.py`）仅注册旧版 App 遗留路径 `/xiaozhi/device/default`，冻结契约路径 `/xiaozhi/device/set-default` 漏注册——本份头部「路径本期不新增——已存在」声明与事实不符，已修正；用户拍板「契约不动、服务端补注册」：`http_server.py` 补注册 `POST /xiaozhi/device/set-default` + OPTIONS（同 `handle_set_default`），`/xiaozhi/device/default` 保留为旧版 App（`src/services/api.ts`）遗留别名（双路同 handler）；`tests/test_http_server_routes.py` 新增 `/xiaozhi/device` 家族生产路由表回归断言（漏网根因：原 pytest 在测试自建路由表上验证 handler，未断言生产注册路径）。移动端零改动。
- `API-CHA-01`｜状态 `done`｜需求 `20261108_device-rebind`（2026-11-08）｜变更项：S-1 bind 行（请求体加可选 `force`、失败响应区分跨账号 `code='DEVICE_BOUND_BY_OTHER'` / 同账号明确文案）、新增「抢绑语义」注记七条、S-2 `bindDevice` 签名与备注｜原因：新需求——跨账号占用从「一律拒绝」改为「确认后可抢绑、原账号自动解绑」；通道选型 DEC-1 已裁定选候选 A、DEC-2 已裁定不做额外校验、无新增生产路由｜对端同步：`spec.md`（F-CHA-03）、`design.md`（D-CHA-01）、`data-model.md`（DM-CHA-01）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-01）、`integration-test.md`（TC-CHA-01）。
- `API-CHA-09`｜状态 `done`｜batchId `20261202_device-info-align-03`｜需求 `20261202_device-info-align` 第二轮（2026-12-03）｜变更项：S-2 依赖映射新增三行；**新增 S-4 节**（版本查询 / 触发升级 / 恢复出厂三接口契约 + 命令下发编排 + 推送转发副作用 + `t_devices` 版本落库）｜原因：用户裁定真做立即升级 + 恢复出厂（方案 A）；切分方案（用户 2026-12-03 确认）：App 接口与命令下发归本组件（`/xiaozhi/device/*` 契约事实源），固件帧契约归 `ota` / `device-reset`，App 推送帧归 `moecat-app` 机制层｜对端同步：`xiaozhi-esp32-mobile-ui.md`（UI-CHA-08 / §4.3.1 三封装签名）、`data-model.md`（DM-CHA-01 迁移）、`ota`（其 F-CHA-01 / embedded2-api §5：`ota_trigger` 帧）、`device-reset`（其 F-CHA-01 / embedded2-api C-1：`factory_reset` 帧）、`moecat-app`（推送帧旁路登记）。

## S-4 20261202 第二轮：设备维护三接口与命令下发契约（7a 全按推荐裁定通过，契约已冻结）

> 通用口径：统一响应体 `{ok,data}` / `{ok,code,message}`；JWT 鉴权（`/xiaozhi/device/*` 前缀既有保护范围，白名单零新增）；每路由配对 OPTIONS 预检；路由注册进 `http_server.py` 既有 add_routes 块（S-3 漏注册教训：生产路由表回归断言一并补）。命令下发复用「按 device_id 找连接 + `websocket.send` + future 等待超时」既有模式（先例 `device_handler.py` 唤醒词下发、`mcp_handler.py` future+timeout），零新框架。

### S-4.1 查询设备固件版本

- **consumer**：`moecat-device` `getDeviceFirmware(deviceId)`；**readChain**：business。
- **请求**：`GET /xiaozhi/device/firmware?device_id=<id>`（Bearer）。
- **处理逻辑**：① JWT 取 user_id + 归属校验（失败 → 404 `{ok:false,code:"DEVICE_NOT_FOUND"}`）；② `current_version` = `t_devices.firmware_version`（NULL → null）；③ `latest_version` = 按 `t_devices.model` 取固件仓库（`data/bin`）最高版本（复用 OTA 既有缓存逻辑，无匹配型号 → null）；④ `has_update` = 两者非 null 且 latest 数值比较更高（复用 `_is_higher_version`）。
- **响应**：`{ok:true,data:{current_version:string|null, latest_version:string|null, has_update:boolean}}`（升级过程状态不走本接口——CHK-1 用户裁定推送帧）。
- **版本落库**：设备 OTA POST（`ota_handler` 既有流程）末尾按 device_id 覆盖更新 `t_devices.model`/`firmware_version`（迁移 `V<时间戳>__add_devices_model_firmware_version.sql`，见 data-model DM-CHA-01）。
- **覆盖 AC**：AC-45（OTA 卡标题）、AC-52（success 后重查）。

### S-4.2 触发固件升级

- **consumer**：`moecat-device` `triggerDeviceUpgrade(deviceId)`；**readChain**：business。
- **请求**：`POST /xiaozhi/device/upgrade`，Body `{device_id}`。
- **处理逻辑**：① 归属校验（同 S-4.1①）；② 在线判定（WS 连接不存在 → `{ok:false,code:"DEVICE_OFFLINE"}`，零下发）；③ 下发 `{"type":"ota_trigger","payload":{}}`（帧字段契约事实源＝`ota` 组件 embedded2-api §5，本份引用不重定义）；④ 等待上行 `ota_trigger_result`（超时 10s（7a 采纳推荐））——accepted → 响应 `{ok:true,data:{status:"triggered"}}`；rejected → `{ok:false,code:"DEVICE_REJECTED"}`；超时 → 清理 future + `{ok:false,code:"DEVICE_NO_RESPONSE"}`。
- **推送副作用**：设备上行 `ota_progress`/`ota_result` 帧 → 服务端经绑定用户的 App 连接推送 `moecat-app` 机制层 `ota` 推送帧（`n="ota"`，`kind:"upgrade"`；帧形状与登记归 `moecat-app` 机制层增量）；推送失败不影响已受理升级（旁路语义，同 API-CHA-08 口径）。
- **失败码**：`DEVICE_NOT_FOUND` / `DEVICE_OFFLINE` / `DEVICE_REJECTED` / `DEVICE_NO_RESPONSE`。
- **覆盖 AC**：AC-52、AC-53。

### S-4.3 触发恢复出厂

- **consumer**：`moecat-device` `factoryResetDevice(deviceId)`；**readChain**：business。
- **请求**：`POST /xiaozhi/device/factory-reset`，Body `{device_id}`。
- **处理逻辑**：① 归属校验；② 在线判定（离线 → DEVICE_OFFLINE）；③ 下发 `{"type":"factory_reset","payload":{}}`（帧字段契约事实源＝`device-reset` 组件 embedded2-api C-1）；④ 等待上行 `factory_reset_result`（同 S-4.2 超时）——accepted → 响应 `{ok:true,data:{status:"issued"}}`（设备随后自行清空并重启、离线属预期，服务端不对断连做失败标记）；failed → `{ok:false,code:"DEVICE_RESET_FAILED"}`；超时 → DEVICE_NO_RESPONSE。
- **推送副作用**：`reset_accepted`/`reset_failed` 经 App 连接推送 `ota` 帧（`kind:"factory_reset"`）。
- **覆盖 AC**：AC-55。
