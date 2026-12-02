# 数据模型：moecat-ai（设备状态唯一真源 · 三端状态口径）

> 公共一份、不加子工程前缀。本份是「四类设置项状态」在**设备端 / 服务端 / 移动端**三处口径的唯一事实源；`xiaozhi-esp32-server-api.md` 与 `-ui.md` 只按 `TBL-n.F-m` 引用，不重复定义字段（移动端不设 `-api.md`，其呈现分区与响应载荷以本份为准）。
> **零存储红线**：服务端不新增表、不新增列、不新增迁移、不缓存设备状态值（INV-1 / AC-16）。`sql/schema.sql`、`sql/migrations/`、`core/user/models.py` 三处本期零改动。
> **vp-config 前置结论**：本特性不引入任何平台配置要素（无实体 / 字段 / 视图 / 字典 / 菜单），方言 7 选项为移动端前端枚举常量，无需 vp-config 查询，登记「N/A（无配置对象）」（CHK-5 用户答复「不进平台字典」）。
> **状态**：**frozen（契约冻结 2026-11-07，闭环轮 DM-CHA-05）**。

## 1. 状态分布总览

| 位置 | 是否持久化 | 角色 | 条目 |
|---|---|---|---|
| 设备端 `xiaozhi-esp32-embedded2` | 是（NVS，独立组件交付） | **唯一真源** | TBL-1 |
| 服务端 `xiaozhi-esp32-server` | **否**（零表、零列、零迁移、零缓存） | 纯转发管道 | TBL-2 |
| 移动端 `xiaozhi-esp32-mobile` | 否（运行期内存分区，`persist:'none'`） | 呈现镜像 | TBL-3 |
| 三端契约载荷 | 否（运行时消息） | 字段契约 | TBL-4 |

## 2. 表 / 结构条目

### TBL-1 设备端设置状态（唯一真源；**已由独立组件交付，本组件零改动**）

- 用途：承载四类设置项的当前值；写入工具调用时更新，冷启动按此恢复；设备身份由设备通道握手信息给出、不入本结构。
- **归属注记（闭环轮）**：存储载体与读写语义归 `20261106_split-device-settings` 批 1 交付的独立组件（`sound-volume` / `screen_brightness` / `ambient_light` 模块 + 既有 `volume` 键兼容）；**方言无设备端存储**（批 3 升级点，INV-6②）。本组件只按 TBL-1 键名消费（经服务端工具调用读回），不重定义。

| 编号 | 键（NVS） | 类型 | 含义·口径 | 交付归属 | 默认（无键时） |
|---|---|---|---|---|---|
| TBL-1.F-1 | `volume` | `int` | 音量，0–100 | `sound-volume`（既有键零迁移，默认 60） | 60 |
| TBL-1.F-2 | `screen_brightness` | `int` | 屏幕亮度，0–100 | `screen-brightness` | 100 |
| TBL-1.F-3 | `ambient_light_r` / `ambient_light_g` / `ambient_light_b` | `int`×3 | 氛围灯三通道各 0–255（独立三键，非打包值） | `ambient-light`（批 B3 单值口径未冻结，本期按已交付三键契约） | 0,0,0 |
| TBL-1.F-4 | —（无） | — | 方言：设备端无工具、无键（批 3 升级点） | — | — |

- 约束：写入前逐项做范围与枚举校验（设备端工具内实现，AC-6 / AC-12）；同值重复写入结果不变。
- 迁移与回滚：**无数据库迁移**（NVS 键）；本组件零改动。
- 变更记录：闭环轮改写为已交付键名口径（DM-CHA-05；原 `moe_ai` 命名空间四键口径随 D-CHA-04 / CHK-2 作废）。

### TBL-2 服务端状态（显式零持久化声明）

- 用途：声明服务端对设备设置状态的**全部**持有范围为零，供实现与评审按编号核对（AC-16 / AC-22）。
- 字段清单：**无**。不新增模型字段、不新增 `t_devices` 列、不新增迁移脚本、不改 `sql/schema.sql`；不建立以 `deviceId` 为键的内存字典 / 缓存 / 最近值快照。
- 允许的临时量（不构成状态存储）：单次 HTTP 请求内解析出的用户与默认设备标识、单次设备回包处理内的局部载荷变量、连接对象上用于发请求的句柄。三者生命周期均不超过单次调用，进程重启后不存在。
- 与既有落库先例的边界：`t_devices.current_emoji_id` / `current_clock_id` 等「最近一次下发成功」列属其它组件既有口径，本特性**不沿用、不扩列**；设备在线态继续由实时连接推导（既有口径），不因本特性改变。
- 迁移与回滚：零迁移；回滚无需数据操作。
- 变更记录：`20261102_moecat-ai` 纠偏轮新增（DM-CHA-03，受影响 AC-16, AC-22）；闭环轮零变更。

### TBL-3 移动端呈现分区 `aiSettings`（owner: moecat-ai）

- 用途：AI 设置屏的运行时呈现镜像；写入来源恰两类（INV-3，20261115 增量）——**服务端响应 `data` 回填**（值语义唯一来源）与**设备切换复位**（`currentId` 变化时整分区复位为初始态，清除态零造值）；`persist:'none'`，冷启动为「未知」。
- 注册项：`registerSlice({ id:'aiSettings', initial:{...}, merge:浅合并, persist:'none', owner:'moecat-ai' })`。

| 编号 | 字段 | 类型 | 含义·口径 | 必填 | 初值 | 来源与回写 |
|---|---|---|---|---|---|---|
| TBL-3.F-1 | `volume` | `number \| undefined` | 音量 0–100；`undefined` = 未知态 | 否 | `undefined` | GET 聚合响应 / volume 设置应答 |
| TBL-3.F-2 | `brightness` | `number \| undefined` | 亮度 0–100 | 否 | `undefined` | GET 聚合响应 / brightness 设置应答 |
| TBL-3.F-3 | `rgb` | `{r,g,b} \| undefined` | 三通道各 0–255 | 否 | `undefined` | GET 聚合响应 / rgb 设置应答；缺任一通道的载荷不写入（AC-9） |
| TBL-3.F-4 | `dialect` | `Dialect \| undefined` | 方言枚举，取值集见 §4 | 否 | `undefined` | **仅 dialect 设置应答回显**（骨架，会话内选中态，重进屏回落未知——INV-6②） |
| TBL-3.F-5 | `reachable` | `boolean` | 设备可达性：最近一次服务端交互成功与否 | 是 | `false` | GET 聚合 / 任一设置成功 → `true`；失败态响应体 → `false`（离线只读，CHK-1/CHK-6） |

- 写入路径唯一：本组件登记模块经响应校验后 `store.write('aiSettings', patch)`（值写入）或整分区复位 patch（切换复位，AC-31）；页面零直写（AC-14 / AC-24）。
- 未知态表达：字段为 `undefined` 即未知态，屏显示未知占位，**不以 0 / 出厂默认值冒充**（AC-21 / AC-23）。
- 索引 / 约束：浅合并；非法响应与缺字段载荷不产生对应写入（AC-9 / AC-27）。
- 迁移与回滚：无持久化、无迁移；删分区注册即回滚。
- 变更记录：`20261102_moecat-ai` 纠偏轮重做（DM-CHA-03）；闭环轮改响应回填来源、原 `deviceId` 字段删除（无帧，单设备口径 INV-4）、新增 `reachable`（DM-CHA-05）。

### TBL-4 跨三端契约载荷（运行时结构，非持久化）

| 编号 | 字段 | 类型 | 含义·口径 | 必填 | 来源与去向 |
|---|---|---|---|---|---|
| TBL-4.F-1 | GET 聚合响应 `data` | `{volume:int, brightness:int, rgb:{r,g,b}}` | 进屏取值载荷；三值齐全（任一读取失败则整体失败态，无部分返回）；**无 dialect**（INV-6②） | 成功必填 | 服务端 → 移动端 → TBL-3.F-1~F-3 |
| TBL-4.F-2 | volume 设置应答 `data` | `{volume:int}` | 设备确认值（`device.set_volume` 回包） | 成功必填 | 服务端 → 移动端 → TBL-3.F-1 |
| TBL-4.F-3 | brightness 设置应答 `data` | `{brightness:int}` | 设备确认值 | 成功必填 | 同上 → TBL-3.F-2 |
| TBL-4.F-4 | rgb 设置应答 `data` | `{rgb:{r,g,b}}` | 设备确认值三通道整体 | 成功必填 | 同上 → TBL-3.F-3 |
| TBL-4.F-5 | dialect 设置应答 `data` | `{dialect:string}` | 受理回显（骨架，无设备调用） | 成功必填 | 同上 → TBL-3.F-4 |
| TBL-4.F-6 | 设置请求体 | volume/brightness: `{v:int}`；rgb: `{r,g,b}`；dialect: `{dialect:string}` | 上行请求载荷（端点校验前移动端已夹紧） | 是 | 移动端 → 服务端 |
| TBL-4.F-7 | 统一响应体 | `{ok, code?, message?, data?}` | 上行应答结构；失败态 `code:'SERVER_ERROR'\|'INVALID_PARAM'\|'UNAUTHORIZED'` | 是 | 服务端 → 移动端；形状与码表归 moecat-app 已冻结契约 |

- 帧形状单点真源：本特性**无推送帧**（拉取口径 INV-2）；统一响应体形状归 `moecat-app/specify/data-model.md`，本表只登记本特性载荷字段与取值来源，不另立第二套。
- 错误码取值：本特性只用 moecat-app 已冻结码表中的既有码（`INVALID_PARAM` / `UNAUTHORIZED` / `SERVER_ERROR`），**不新增码**（CHK-8）。
- 变更记录：`20261102_moecat-ai` 纠偏轮新增（DM-CHA-03）；闭环轮改写为响应载荷口径、原设备上报帧 `scope` 与 app 推送帧 `n/d/s` 字段（F-1/F-8~F-11 旧编号）删除（DM-CHA-05）。

## 3. RGB 通道口径（单点口径）

- 设备端存储：独立组件交付的三键 `ambient_light_r|g|b`（各 0–255，TBL-1.F-3），写入前逐通道夹紧（设备端工具内实现）。
- 请求 / 响应载荷：`{r,g,b}` 三通道整体（TBL-4.F-4 / F-6）；缺任一通道的载荷视为非法，不写入 TBL-1 也不写入 TBL-3（AC-9）。
- 规则实现位置：设备端归 `ambient-light` 组件（已交付），服务端归 `ai_settings_fetch.py` 解析、移动端归呈现模块，本份只定口径。
- 变更记录：闭环轮按已交付三键口径改写（原 `moe_ai/rgb` 打包值口径作废，DM-CHA-05）。

## 4. 方言取值集（前端枚举常量 · 非平台字典）

| 显示名 | 存储值 | 是否默认 | 排序 |
|---|---|---|---|
| 普通话 | `mandarin` | 是 | 1 |
| 粤语 | `cantonese` | 否 | 2 |
| 上海话 | `shanghai` | 否 | 3 |
| 四川话 | `sichuan` | 否 | 4 |
| 长沙话 | `changsha` | 否 | 5 |
| 吴语 | `wu` | 否 | 6 |
| 闽南话 | `minnan` | 否 | 7 |

- 判定：前端枚举常量（移动端）＋服务端端点字符串校验（骨架），**不进平台数据字典**、不调 vp-config 落库（CHK-5 用户答复；与 moecat-app 既有 N/A 结论一致）。
- 变更记录：验收纠偏轮（2026-11-07，DM-CHA-06，用户拍板「改回原型方言集」）：7 值集由 `normal/cantonese/sichuan/hunan/henan/shaanxi/northeast`（标准/粤语/四川/湖南/河南/陕西/东北）改回原型 `AI.dc.html` 口径 `mandarin/cantonese/shanghai/sichuan/changsha/wu/minnan`（普通话/粤语/上海话/四川话/长沙话/吴语/闽南话）——已交付素材图 `dialect-1..7` 本按原型 7 值绘制，改回后图与值一一对应；TBL-3.F-4 未知态口径、TBL-4.F-5 受理回显、API-1 端点形状零变更。纠偏轮重做（DM-CHA-03，受影响 AC-10, AC-12）；闭环轮零变更。

## 5. 跨份一致性自检

- `spec.md` 的 F-1~F-4 字段口径 ↔ TBL-1 / TBL-3 / TBL-4 逐编号一致；`-api.md` 的请求体与响应载荷一律写 `TBL-n.F-m` 编号；`-ui.md` 的控件取值只引 TBL-3 字段编号。
- 本期不做：多设备分桶分区、设备状态历史、服务端任何形式的状态留存、方言设备端存储（升级条件见 `spec.md` INV-6）。

## 6. 变更记录

- `20261115_ai-switch-recover/DM-CHA-05`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→数据模型｜batchId `20261115_ai-switch-b1`｜变更项：TBL-3 用途行与「写入路径唯一」注记——写入来源由单一「响应回填」扩为两类（响应回填 + 设备切换复位清除态）｜原因：设备切换后旧设备值与可达性残留冒充新设备状态（AC-31 切换复位）｜契约影响：字段形状与初值零变更、无持久化无迁移；对端同步：`spec.md`（F-CHA-01 / INV-3）、`design.md`（D-CHA-03）。

- `20261102_moecat-ai` ⑤ 用户验收纠偏回流（2026-11-07，DM-CHA-06）：§4 方言取值集改回原型 `AI.dc.html` 7 值（`mandarin/cantonese/shanghai/sichuan/changsha/wu/minnan`），用户拍板「改回原型方言集」；移动端枚举 / i18n 键 / 素材图映射、服务端校验值集同步，端点与载荷形状零变更。（受影响 AC-10, AC-12；详见 §4 变更记录）
- `20261102_moecat-ai` 闭环轮（2026-11-07，DM-CHA-05）：TBL-1 改写为独立组件已交付键名口径（`volume` / `screen_brightness` / `ambient_light_r|g|b`；方言无键——批 3）；TBL-3 改响应回填来源、删 `deviceId` 字段（无帧）、新增 `reachable`（CHK-1/CHK-6 离线只读）；TBL-4 改写为响应载荷口径、删推送帧字段；§3 改三键口径。受影响 AC-2, AC-5, AC-8, AC-9, AC-11, AC-18~AC-23, AC-27。
- `20261102_moecat-ai` 用户纠偏（2026-11-05）：移动端不设 `-api.md`，本份 header / §3 / §5 份数口径改为单份 api 份，移动端呈现分区与帧字段归本份为单点真源。（D-CHA-03，受影响 AC：无）
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05，用户拍板「按推荐口径重做」）：由「仅移动端 `aiSettings` 分区」扩为三端状态口径；新增 TBL-1 设备端唯一真源、TBL-2 服务端零持久化声明、TBL-4 三端契约载荷与 §3 打包规则；TBL-3 初值改为「未知」（`undefined`）；方言取值集逐项写全。（DM-CHA-03，受影响 AC-1~AC-3, AC-6, AC-9, AC-10, AC-12, AC-15~AC-23）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅移动端状态分区；该轮产物已按上条整份重做，历史看 git。

## 20261121_ai-settings-relocate 数据分区增量（SPEC 步骤 4 · CHK 待裁定）

- **DM-CHA-09**：`aiSettings` 分区增 `language` 字段（`zh`/`en`，写入来源同 INV-3 两类：服务端响应回填 + 设备切换复位；零乐观更新），删除 `dialect` 字段与方言 7 值集合；角色/唤醒词值不写入 `aiSettings`（归 device 域镜像）。
- 语言清单 `{id,name,icon}` 为服务端静态定义（见 xiaozhi-service data-model §7.3），移动端只消费、不内置词表；图标经既有 asset registry 的 `asset(id)` 解析。关联 AC-10/AC-36。
