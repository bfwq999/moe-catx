# 设计主纲：moecat-home — Moe-Cat 首页

## 20261203_mood-init 增量：心情初值 100 写入时机改定（缓存建立即写）

- **结论**：心情初值 100（CHK-9）的写入时机由「新设备首次绑定时写入」改定为「服务端设备状态进程内缓存**首次建立时**写入」——`_ensure_cache` 创建缓存即 `mood=100`，设备绑定后首次连接 / 首次上报 / 首次互动任一路径、以及进程重启后缓存重建均回到初值 100；绑定用户收到的 `state` 快照自此恒含 `mood` 字段，首页心情卡不再因「快照缺 mood」呈现未知态（移动端零改动）。DEC-1 经用户 2026-12-03 答复「1」裁定取 A（缓存建立即写），结论已落本段、`xiaozhi-esp32-server-api.md` §1.6/§5 与需求份 AC-48。
- **理由**：用户 2026-12-03 报「首页当前心情一直没值（心情未知）」——排查确认：原契约「绑定时写入初值」在 2026-11-08 DEC-5 推翻落库（`t_device_state` → 进程内缓存）后失去实现载体，绑定 handler 不触缓存，`MOOD_INITIAL=100` 仅作 `_sync_bump_mood` 首次互动的累加基准；绑定后首次互动前快照恒缺 `mood`，server 重启后静默设备长期未知。实现单点 = `core/api/moecat_home_forward.py` `_ensure_cache`（新建缓存即写初值），效果与「绑定 handler 写 + 上线钩子兜底」等价且少两处改动，经 DEC-1 用户裁定取 A。
- **落点**：`xiaozhi-esp32-server-api.md` §1.6（初始值 / 越界与未知两行改写）与 §5 验证⑧；`integration-test.md` IT-7 断言④补 mood 初值；server 侧实现 `_ensure_cache` 单点 + pytest（AC-48）；`xiaozhi-esp32-mobile` 零改动。
- **基线符合性门禁（I-5）**：已核对 `xiaozhi-esp32-server/AGENTS.md`（异步优先、loguru `bind(tag)`、测试与验证隔离——干净临时库 / 动态端口 / 避开常驻 8000/8003/8013）；**本需求零 DDL、零 vp-config**，不新增实体 / 字段 / 表，workspace「自建表、禁用 VP 实体配置」规则不触发 vp-config 前置查询。
- **本期不做（升级条件）**：心情互动史 / 衰减的持久化（CHK-7 每日衰减本期不做照旧；若启用衰减须先解决缓存重启丢互动史，另立需求）；多进程部署下的状态共享（DEC-5 既有边界照旧）。
- **变更记录**：`20261203_mood-init/D-CHA-04`｜状态 `done`（DEC-1 经用户 2026-12-03 答复「1」裁定取 A，结论已回流需求份与设计份；待 7c 二次确认进 ③ IMPLEMENT）｜方向：实现暴露缺口→设计｜batchId `20261203_moodinit-b1`｜对端需求份：F-10 / AC-48（F-CHA-03）。

## 20261201_offline-reconnect 增量：离线态「重新连接」真实重连

- **结论**：「重新连接」由 `RECONNECT_DEMO_MS=2500` 纯前端演示态改为真实重连——点击经 `home/reconnect.ts` 语义化 helper 触发三步：① `syncDevicesFromServer()` 刷新设备台账校正 `currentId`（解 `20261111_device-switch-online` 归属判定卡住的假离线）；② `stopPush()` + `startPush()` 重连 app WS 推送通道；③ 服务端认证成功经 `push_user_snapshot` 重推当前 `state` 快照，经既有帧解码 / `deviceId` 归属判定写 `device` 分区 → 首页按快照 `online` 如实收敛形态（真在线回常规、真离线保持离线）。busy 以「当前默认设备 `state` 快照帧到达」为结束判据 + 超时兜底（DEC-2 定稿 8000 ms），非当前设备帧不结束 busy。机制层 `moecat-app` 与服务端零改动、零新增接口。CHK-1（快照帧为判据）、CHK-2（真离线如实保持）、CHK-3（动作限两步）、DEC-1（`home/reconnect.ts` 语义化 helper）经用户 2026-12-01「确认」全部按推荐口径裁定，结论已落本段与需求份 F-8 / AC-45~AC-47。
- **理由**：用户 2026-12-01 报「设备在线但首页弹离线框、点重新连接不管用」——原因是双数据源（首页读 `device.online` 推送帧、详情/切换页读 `devices` 台账 `status`）+ 归属丢帧 / 通道断连使 `device` 分区残留 `online=false`；原按钮是演示态（零网络），无法纠正。方案复用两条既有链路（台账刷新、app WS 重连快照）即可让服务端真相重达首页，不改冻结契约、不新增 DDL。
- **落点**：`xiaozhi-esp32-mobile-ui.md` UI-P2 按钮行改写、`integration-test.md` IP-9 / IT-9；页面实现只动 `src/moecat/home/OfflineForm.tsx` + 新增 `src/moecat/home/reconnect.ts` helper；`moecat-app` 机制层与 `xiaozhi-esp32-server` 零改动。
- **基线符合性门禁（I-5）**：已核对 `xiaozhi-esp32-mobile/AGENTS.md`（RN 0.86 三端同代码、状态中心分区唯一写入口、页面零色值 / 零文案字面量、测试端口纪律）——本需求零 DDL、零 vp-config、不新增实体 / 字段 / 视图 / 字典 / 菜单，workspace「自建表、禁用 VP 实体配置」规则不触发 vp-config 前置查询。
- **本期不做（升级条件）**：服务端进程内 `_state_cache` 真值修正（若设备真离线，重连只如实呈现离线，不臆造在线——须设备侧重连或服务端缓存重建，另立需求）；app WS 断连自动清 `device` 分区（现口径保持最后已知值，改变语义须另立需求）。
- **变更记录**：`20261201_offline-reconnect/D-CHA-03`｜状态 `done`（③ IMPLEMENT 已按设计落 `home/reconnect.ts` + `OfflineForm` 改写，AC-45~47 单测 3/3 + IT-9 5/5 passed）｜方向：用户纠偏→设计｜batchId `20261201_reconnect-b1`｜变更项：方案之纲 + 落点 + 本期不做 + 裁定结论固化｜对端需求份：F-8 / AC-45~AC-47（F-CHA-02）。

## 20261111_device-switch-online 增量：方案之纲与基线符合性

- **结论**：设备事实按「当前默认设备」归属收口在三处——① 服务端切换默认设备成功后立即重推新默认设备一帧 `state` 快照；② app 重连多设备快照按 `is_default` 降序，末帧必为当前默认设备；③ 机制层 `device` 分区唯一写入点按帧 `deviceId` 与当前默认设备 id 比对，`state` 帧不等即整帧丢弃。首页与离线形态零代码改动（仍只读 `device` 分区）；AI 页上线自动重取归 `moecat-ai` 增量。
- **理由**：既有冻结契约「按用户推全部绑定设备」与「单设备摘要分区」并存，末帧覆盖使切换后旧设备 `online:false` 恒胜，设备 / App 重连只会重放覆盖；改推送范围会破坏冻结契约，故以「客户端单点过滤 + 服务端补一帧 + 确定性排序」三处收口，不改 `online` 生产路径与进程内缓存结构。
- **落点**：`data-model.md` §3 增量（`device` 分区归属口径）、`xiaozhi-esp32-server-api.md` API-5（切换后快照重发与顺序）、`xiaozhi-esp32-mobile-ui.md` 本需求增量（状态条归属与未知态）、`integration-test.md` IP-8 / IT-8；跨组件契约见 `moecat-app` 机制层与 `moecat-device` set-default 增量。
- **基线符合性门禁（I-5）**：已核对宿主 `AGENTS.md`（需求 worktree 分支命名 `xiaozhi-esp32-{主组件spec名}`、测试端口纪律、零根目录构建）、`xiaozhi-esp32-mobile/AGENTS.md`（RN 0.86 三端、状态中心分区、零色值 / 零文案字面量）、`xiaozhi-esp32-server/AGENTS.md`（异步优先、pytest、干净临时库与动态端口）；三者均无「跨工程基线」小节，按 I-5 只核对工程特有条款。**本需求零 DDL、零 vp-config**（workspace 规则「自建表、禁用 VP 实体配置」），不新增实体 / 字段 / 视图 / 字典 / 菜单，故不触发 specify skill 的 vp-config 前置查询，实现期亦禁止调用。
- **复杂度 / 自研举证**：复用既有 `snapshot_state` 单点、状态中心分区与帧解码链，未引入第三方基础设施、未自研新机制，无需 DEC 选型对比。
- **本期不做（升级条件）**：设备 WS 握手 `device-id` 与绑定 id 归一化（改变绑定 / 鉴权语义，须另立需求）；`mcp_client` 就绪窗口与移动端 5s ↔ 服务端 30s×3 超时倒挂（另一条链路缺陷，须先取服务端日志）；`_state_cache` 旧设备条目淘汰（本期无内存风险，多设备规模上升后再评估）。
- **变更记录**：`20261111_device-switch-online/D-CHA-02`｜状态 `done`｜方向：用户纠偏→设计｜batchId `20261111_switch-b1`｜变更项：方案之纲 + 基线结论 + 本期不做｜对端需求份：F-13 / AC-41~AC-44（F-CHA-01）。

> 子工程：`xiaozhi-esp32-mobile`（三端同代码）+ `xiaozhi-esp32-server`（设备事实受理与 app 推送）+ `xiaozhi-esp32-embedded2`（电量采集与上报）。本份是组件**总体技术方案之纲**（结论 + 理由）；数据结构在 `data-model.md`、界面与模块契约在 `xiaozhi-esp32-mobile-ui.md`（§1~§7 界面 / §8 模块契约附录，原 `xiaozhi-esp32-mobile-api.md` 份 2026-11-07 并入删除）、服务端契约在 `xiaozhi-esp32-server-api.md`、设备侧契约在 `xiaozhi-esp32-embedded2-api.md`、跨单元测试在 `integration-test.md`、命令在 `quickstart.md`。
> 基线符合性：**通过**（三份子工程 `AGENTS.md` 逐条核对结论见 §4——mobile 落 `src/moecat/home/`、server 走既有 `core/handle/` 分发与 Flyway 迁移纪律、embedded2 守 `main → board_<x> → framework` 依赖方向；三端均零第三方新依赖、不触碰旧屏与设备通道握手）。
> 契约状态：**已冻结**（2026-11-06 契约冻结——11 项 CHK/DEC 由用户拍板全按推荐口径答复并回写，`checklists.md` 分节已删，四份契约评审冻结；基线复检结论见 §4）。

## 1. 总体方案与设计思想

**一句话方案**：首页（`Main` 屏）与离线形态（`Offline`）是机制层之上的内容屏；本组件**自带三端能力闭环**——embedded2 采集电量/充电与互动事实上报、server 受理并维护心情后按冻结通道推 `state`/`imu`/`touch`、mobile 读分区呈现（「轻触我，和我互动吧」只是引导用户触摸终端的**普通提示文字，零点击事件**）；**moecat-app 机制层八份零修改、零第三方新依赖**。〔第 3 轮〕「纯消费方」是 AI 自封定位、非用户拍板，已废止。

### 1.2 设计结论（结论 + 理由，各条对端有落点）

1. **机制层复用 + 本组件三端业务闭环**：mobile 侧通信（统一请求封装 / 推送帧）、状态（分区）、导航、令牌、资源、文案全部复用 `moecat-app` 已定稿契约（API-1/2/4/5/8/11），**对其零修改**；但本组件不止消费——按子工程在本组件 `specify/` 各出一份设计份：server 份定义设备事实受理、心情维护与 app 推送（承接 moecat-app server 份 §3.3 留的「转写映射表随归属需求定稿」口子），embedded2 份定义 PMU 采集、互动事件化与两类上行报文。理由：用户 2026-11-05 质疑「怎么没有 server 端和 embedded 端能力」并追问「谁说 moecat 是纯消费方的」——「纯消费方」为 AI 自封边界、非用户拍板（用户只拍板「单独建 spec + 复用机制层」）；且同一组件 `specify/` 按子工程分份是既有惯例（`sleep` 组件即同时有 `-server-api.md` / `-embedded2-api.md` / `-mobile-ui.md`）。
2. **MOOD 档位单点纯函数**（DEC-1 定稿 A）：`src/moecat/home/mood.ts` 导出 `mood → 档位` 纯函数（边界 90/70/40/20、五档互斥并集完备 [0,100]），宿主 jest 逐点可测；标签 / 提示语 / 表情缩略 / 配色四要素同取该函数输出。理由：INV-2 单点口径 + 边界值可自动判定；五档并集完备性由 AC-9 十点扫描证明。
3. **互动提示零交互 + 设备事实帧驱动**（用户 2026-11-05 裁定 / CHK-2 / DEC-2）：「轻触我，和我互动吧」是普通 `Text` 文案、引导用户去**触摸终端设备**，移动端无按钮、无 `onPress`、无上行请求、无失败态 / 防抖；互动事实由设备上报，服务端推送 `touch`/`state(mood)` 帧后由 `events.ts` 与机制层分别写入 `home` / `device` 分区，首页只消费。理由：REQ-4 原文「按钮发 `{"cmd":"interact"}` 帧」被误读为 App 侧按钮，用户明确纠正作用对象是终端；与机制层 INV-3/AC-34 单一事实源口径一致，且不再需要服务端互动端点；服务端侧的三事件推送义务由本组件 `xiaozhi-esp32-server-api.md` 闭环（第 3 轮）。
4. **入口卡纯导航零请求**（CHK-8；2026-11-08 设备台账口径除外）：表情库 / 时钟表盘 / 重新配网三个入口全部只调 `navigateTo()`，不发任何请求（原「添加设备」入口 2026-11-07 移除，改由首页顶部设备快捷入口承接）。**例外（2026-11-08 用户裁定）**：首页挂载每次主动 `GET /xiaozhi/device/list` 拉取设备台账刷新镜像（`syncDevicesFromServer`），入口点击经 `navigateToDeviceManagement()` 分发前也先拉一次——登录后首页直接反映服务端绑定状态；台账拉取的接口契约归 `moecat-device`。理由：REQ-5「下发 `open_page` 帧」属演示装置；跳转目标屏自身的请求归各目标屏需求（expr-watch / device / pairing）。
5. **事件条搬运模块**（DEC-3 定稿 A）：`src/moecat/home/events.ts`（登记/装配侧模块，非页面）经机制层 `comm.subscribe` 订阅推送帧，把 `imu`/`touch` 事件累积为条目写入本组件注册的 `home` 分区；页面只读分区。理由：让「帧 → 分区」搬运收敛在登记处一处，页面保持零帧感知（INV-4）；机制层「写入入口收敛在 owner 登记处」的口径（其 `data-model.md` §2.2）据此落地。
6. **离线 = 页面内形态分支**（CHK-6 推荐）：`Main` 屏组件内部按 `device.online` 值分支呈现常规形态 / 离线形态，不发生导航切屏；`online` 缺失按未知态不误切。理由：机制层拓扑中 `Offline` 的入边即「首页离线分支」（其 `data-model.md` §7 第 2 行），两形态共用 home 栈位、底部导航均呈现，与原型一致。
7. **未知态先于零值**（CHK-1 推荐）：`device` 分区各字段以「是否收到过」区分已知 / 未知——数值元素未知显示 `--`、连接态显示「未连接」；首帧到达即恢复。理由：0 是合法业务值（心情 0 档「想你了」、电量 0%），用 0 冒充未知会造成误导；机制层分区初始值不含字段级「收到过」标记，本组件以「字段是否出现过在合并值中」判定（`data-model.md` §3）。
8. **文案与视觉零字面量**：首页全部文案经 `t()`/`useText()`（键集 `home.*` 域，本组件在 `i18n/schema.ts` 与 `locales/` 登记，语种范围按 CHK-4 附带口径定稿：zh + en）；全部色值 / 间距 / 圆角取令牌键；全部图片经 `asset(id)`（DEC-4 定稿 A）。理由：机制层 INV-4/INV-12/AC-12/AC-15/AC-37 在本组件的落地义务。
9. **零持久化**：`home` 分区 `persist:'none'`——事件条为会话内流水，冷启动重置为空态；心情 / 电量等设备事实随 `device` 分区（机制层，不持久化）冷启动回未知态。理由：requirement 无持久化诉求；流水属「实时事实流水」，持久化反而造成离线期间过期数据误导。

### 1.3 数据流

```
【上游：本组件 embedded2 份】
AXP2101 / 触摸 / 姿态（板级 Poll）
  └→ EmitBatt / EmitCharger* / 语义互动事件（framework 既有事件面，零业务语义）
       └→ main/ ReportToCloud → SendTyped("device_state" | "device_event")
            └→ 既有设备通道（信封 {"session_id","type","payload"}，零协议改动）

【中游：本组件 server 份】
core/handle/ 类型分发点 +2 分支（不改 ConnectionHandler 握手/索引）
  └→ 校验钳制 → 设备状态当前值（进程内缓存；DEC-5 定稿 A「落库」已于 2026-11-08 被推翻）
       ├→ 心情维护：mood = min(mood+1, 100)（固件不上报 mood）
       └→ 转写映射表（§1.5 单点）→ app 转发层（moecat-app 冻结通道）
            └→ 按 t_devices 绑定用户推 state / imu / touch 帧（d 必带 deviceId）

【下游：移动端消费】
服务端推送帧（state/imu/touch）
  └→ 机制层 comm（frame.ts 单点解码 → 登记校验）
       ├→ state 帧载荷 → store.write('device', patch)（机制层单点） ─→ useStore('device') ─→ 状态条 / 心情卡 / 绑定入口 / 离线分支
       └→ imu/touch 帧 → home/events.ts（本组件登记模块，DEC-3）
            └→ store.write('home', 追加条目)（owner 登记处单点） ─→ useStore('home') ─→ 事件条列表

用户按首页提示去「触摸终端设备」（App 之外，零点击事件、零上行请求）
  └→ 走上游三段 → 中游转写/累加 → 下游 touch 帧（事件条）与 state(mood) 帧（心情卡回填，页面零本地 +1）
```

### 1.4 控制流（首页装配与切换）

1. **挂载**：导航容器首屏 `Main`（机制层路由）→ `HomeScreen` 渲染 → 读 `device` / `home` 分区 → 读本地设备台账 `devices` 分区：台账为空即自动 `navigateTo('DeviceRegister')`（2026-11-07 改，F-2/AC-6），台账非空则停留首页、按 `online` 呈现常规 / 离线形态（同一次渲染内分支，无中间态）。已无「按 `bound` 呈现/隐藏添加设备入口」逻辑。
2. **帧驱动重渲染**：分区写入 → `useStore` 订阅触发重渲染 → 各元素按最新合并值更新；跨档切换四要素同帧完成。
3. **形态切换**：`online` 翻转 → 形态分支切换（同帧完成、无闪烁）；往返不丢 `home` 分区流水。
4. **台账重判**：`devices` 分区写入（注册 / 删除设备）→ `HomeScreen` 订阅重判，台账由空变非空后停止跳转、首页各区块正常呈现（AC-8）。
5. **交互**：三个导航入口（表情库 / 表盘 / 重新配网）→ `navigateTo()`；「添加设备」手动入口已移除（改由上面的自动跳转承接）；「轻触我，和我互动吧」为纯提示文字、**不是交互控件**（零事件、零请求）；无任何演示装置控件。

### 1.5 跨子工程依赖与缺口

| 依赖 | 现状 | 缺口与归属 |
|---|---|---|
| 机制层契约（API-1/2/4/5/8/11） | `specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-api.md` 已冻结 | 无缺口 |
| App 侧互动端点 | 用户 2026-11-05 裁定移动端无互动请求、提示文字零点击事件 | **无缺口**（原「互动端点未定义」依赖缺口取消）：本组件零上行请求，无需服务端互动端点；互动事实走既有 `state`/`imu`/`touch` 推送链 |
| 推送事件源（`state`/`imu`/`touch` 实帧） | 「既有外部事实」定性已被推翻：moecat-app server 份只冻结通道且明确不预置事件清单 | **本组件内闭环**：`xiaozhi-esp32-server-api.md` §1.3~§1.5 登记三事件名、载荷与转写映射；通道/鉴权/帧形状仍引用冻结契约、零修改 |
| 设备侧电量采集与上报 | framework 有 PMU 事件面，AXP2101 板级 `Poll()` 空、`EmitBatt` 无生产调用、上行类型无 `device_state`/`device_event` | **本组件内闭环**：`xiaozhi-esp32-embedded2-api.md` §1.1~§1.4 定义采集、事件化与两类报文；守 `main → board_<x> → framework` |
| 心情每日衰减 | requirement 边界为「模拟演示即可、本 change 不实现真实定时」 | 按 B 默认口径**心情由服务端维护**（server 份 §1.6），衰减属服务端可扩点、本期不做；首页零实现（CHK-7 定稿） |

### 1.6 平台配置判定

**N/A**：本组件无实体 / 字段 / 视图 / 字典 / 菜单等平台配置要素（`vp-config` 前置查询判定为「无数据模型要素」——本组件为 React Native 移动端屏，不涉低代码平台；同 `specs/specs/moecat-app/specify/data-model.md` §11 判定口径），无「复用/扩展/新增」判定项。

## 2. 技术上下文

- 运行环境：React Native 0.86 + React 19 + TypeScript；三端同代码；Jest + `@react-native/jest-preset`。
- **零第三方新依赖**（复杂度基线内）：所需能力（状态订阅 `useStore`、请求封装 `request`、导航 `navigateTo`、令牌 `tokens`、资源 `asset()`、文案 `t()`）全部来自机制层既有交付。
- 测试环境：宿主 jest（档位纯函数 / events 搬运）+ `react-test-renderer` 真装配（屏渲染 / 帧注入 / 导航）；`sim` 装配 + 假定时器，全程零真实网络（与机制层 IP-2 同一套装配纪律）。

## 3. Project Structure（源码落点树）

```
xiaozhi-esp32-mobile/src/moecat/home/
├── HomeScreen.tsx            # Main 屏组件：状态条 / 心情卡 / 互动提示文字 / 入口卡 / 事件条 + 离线形态分支（UI-P1）
├── OfflineForm.tsx           # 离线形态子树：插画 / 提示文案 / 重新配网入口 / 低电量警示条（UI-P2）
├── StatusBar.tsx             # 顶部状态条（连接态徽标 / 电量 / 电池 / Wi-Fi）
├── MoodCard.tsx              # 心情分卡片（值 / 标签 / 提示语 / 表情缩略 / 档位配色）
├── EventBar.tsx              # 底部事件条（流水列表 / 时间 / 空态）
├── mood.ts                   # MOOD 档位单点纯函数（DEC-1）：mood → 档位（标签键 / 提示语键 / 资源 id / 配色键）
├── events.ts                 # 事件条搬运模块（DEC-3）：comm.subscribe → home 分区累积（登记/装配侧，非页面）
└── slices.ts                 # home 分区注册 def（owner=20261102_moecat-home，persist:'none'）

> 单测落点（〔2026-11-06 拆任务前对齐〕按 mobile `AGENTS.md` 测试条款与 ③ implement skill「源码目录内不放用例」铁律修正：**不在 `src/moecat/home/` 内建 `__tests__/`**）：单测落根级 `__tests__/moecat/home/`（镜像 `src/moecat/home/` 树，与既有 `__tests__/moecat/` 平级同构），测试名带 AC 号；IT 落 `__tests__/it/`（机制层同目录分文件，不变）。
```

登记处增量（**机制层文件只追加登记行、不改机制代码**）：

| 登记处（机制层文件） | 本组件增量 | 内容 |
|---|---|---|
| `src/moecat/comm/registry.ts` | 推送事件 +3 | `state` / `imu` / `touch`（owner=`20261102_moecat-home`，载荷形状见 `data-model.md` §6） |
| `src/moecat/store/slices.ts`（装配侧增量） | 分区 +1 | `home`（事件条流水；`device` 分区仍由通信层装配注册） |
| `src/moecat/assets/registry.entries.ts` | 资源 +12 | 电池 / Wi-Fi / 充电标识 / 添加设备图标、五档表情缩略、离线插画（DEC-4；计数 2026-11-06 对齐 data-model §7 枚举 12 项） |
| `src/moecat/i18n/schema.ts` + `locales/zh.ts` / `locales/en.ts` | 文案键 +`home.*` 域 | 键集零字面量 + zh/en 译文（语种范围 zh + en，CHK-4 附带口径定稿） |
| `src/moecat/nav/registry.ts` | 组件接线 2 行 | `Main` / `Offline` 的 `component` 由 `null` 接线到本组件屏组件（owner 原即本需求 ID，零语义变更） |

> `Main` / `Offline` 两屏在机制层 22 屏拓扑（其 `data-model.md` §7 第 1/2 行）的 `owner` 本即 `20261102_moecat-home`——本条只接线 `component`，拓扑零变更；**不对 `specs/specs/moecat-app/` 做任何修改**。
>
> **另两个子工程的代码落点**（第 3 轮，详见各自设计份 §2）：server → `xiaozhi-esp32-server/core/handle/` 分发点 +2 分支、转发/状态模块、（`DEC-5` 定稿后）`core/user/models.py` + `sql/migrations/`；embedded2 → `components/board_waveshare_amoled_175c/waveshare_pmu.cc` `Poll()`、`main/xiaozhi/{xiaozhi_app,xiaozhi_protocol}.cc`、`test/<module>/`。三端目录互不混放，符号按子工程各自单点。

## 4. 基线符合性门禁（`xiaozhi-esp32-mobile/AGENTS.md` 逐条核对）

| 工程条款 | 结论 |
|---|---|
| 「统一封装：所有后端调用集中在 `src/services/api.ts`，UI 层不要直接 fetch」 | **被机制层取代**：Moe-Cat 屏的统一出口是机制层统一请求封装（API-1，其 C-0 已声明「旧 `src/services/` 不动、可作 `net` 实现参考」）；本组件页面零 `fetch`（AC-14/INV-4） |
| 「接口前缀 `/xiaozhi/`」 | **不适用**：本组件零上行请求（互动提示为纯文字，CHK-2 用户裁定），无接口路径需定 |
| 「新增页面落 `src/screens/`」 | **不适用（机制层已裁定）**：Moe-Cat 屏落 `src/moecat/`（机制层 DEC-7 口径——新外壳唯一根入口）；旧屏不动（AC-25 语义） |
| 「主题色集中 `src/theme.ts`」 | 落地口径更新：Moe-Cat 屏取机制层令牌（`theme/values.ts` 唯一取值表），`src/theme.ts` 为旧屏兼容别名；本组件零色值字面量 |
| 测试约定（Jest、用例在 `__tests__/`） | 适用（〔2026-11-06 对齐〕按该条款字面执行）：单测落根级 `__tests__/moecat/home/`（与 `src/` 平级、镜像源码树，源码目录内不放用例）、IT 落 `__tests__/it/`（与机制层 `integration-test.md` 执行策略同源） |
| Node ≥ 22.11 / RN 0.86 / 三端同码 | 适用，无新增偏离 |
| `xiaozhi-esp32-server/AGENTS.md`：异步优先 / 日志 loguru / Flyway 纯 SQL 迁移 / 表名 `t_` / 字段避保留字 / 敏感信息走配置 | 适用：见 `xiaozhi-esp32-server-api.md` §2/§3/§6，零第三方新依赖、不新增 HTTP 端点 |
| `xiaozhi-esp32-embedded2/AGENTS.md`：依赖方向 `main → board_<x> → framework` / 选板 `BOARD` 单一变量 / 板参数走板组件 / `test/<module>/` 测试 / QEMU 端口纪律 | 适用：见 `xiaozhi-esp32-embedded2-api.md` §1.5/§2/§5/§6；AI 自验 QEMU 用 5590–5599，避开用户 5555/5557 |

违反 `MUST` 项：无。冻结后基线复检：**已执行（2026-11-06 契约冻结时）**——三份子工程 `AGENTS.md`（含各自工程特有条款）逐条重读核对，上表结论全部维持成立；实现期须持续守住的复检项转 ③ IMPLEMENT 阶段 C 核验：mobile 登记处增量只含登记行、`src/moecat/home/` 外零新增文件；server 侧不改 `ConnectionHandler` 握手/连接索引/`broadcast` 与既有 HTTP 路由、迁移走 SQLite 方言纯 SQL 前向-only；embedded2 侧框架零业务语义、板级不直发网络帧、AI 自验 QEMU 端口走 5590–5599；三端零第三方新依赖。

## 5. 复杂度与自研举证

| 项 | 是否超基线 | 举证 |
|---|---|---|
| 第三方依赖 | 否 | 零新增（§2） |
| 自研基础设施 | 否 | 机制层已交付全部基础设施；本组件仅 `mood.ts`（约 30 行纯函数）与 `events.ts`（约 40 行搬运模块），均为需求级业务代码 |
| 持久化适配器 | 否 | `persist:'none'`，不实现任何适配器（机制层声明位不启用） |
| 跨组件改动 | 否 | 机制层文件仅追加登记行（§3 登记处增量表）；`specs/specs/moecat-app/` 零修改（INV-7） |
| server 侧自研基础设施 | 否 | 复用既有 `core/handle/` 分发、aiohttp WS 转发层与设备 WS 连接生命周期钩子；设备状态走进程内缓存，不新增表与迁移 |
| embedded2 侧自研基础设施 | 否 | 复用 framework PMU 事件面、状态机投影与消息信封；只填板级 `Poll()` 与 `main/` 上报编排 |

## SPEC 增量日志

- `20261107_device_manage` 增量（2026-11-07 用户裁定入口归位）：首页设备管理卡归本组件（`spec.md` F-11 / AC-36、AC-37、`ui.md` §3.8、`integration-test.md` IP-6/IT-6），按压只调 `moecat-device` 导出的 `navigateToDeviceManagement()`；本组件**不新增**事件登记 / 分区 / 资源 / 屏接线 / 文案键（`-api.md` §5 增量说明），`device.entry` 键定义归 `moecat-device`。既有 §1~§5 冻结设计零改写。
- `2026-11-09` 缺陷回流：`D-CHA-20261109_online-hook-01`｜状态 `done`｜方向「设计→需求回流」｜§1 数据流图去「持久化 `t_device_state`（DEC-5 定稿 A）」残留、§5 复杂度表去「（可选）一张 `t_device_state`」；对端需求份 `spec.md` 变更记录同步，接口份 §1.8 落点改为「认证通过后、长驻 `handle_connection` 之前」，集成测试份 IP-7/IT-7 回填实跑。根因：上线钩子挂在长驻协程返回之后，在线期间不推 `state{online:true}`；`TC-CHA-20261109_online-hook-01` 记录测试设计回填。（受影响 AC-34, AC-38, AC-39, AC-40）

- `20261107_home-device-entry` 用户纠偏（2026-11-07）：撤销「未绑定自动跳转」——`HomeScreen` 移除挂载跳转 effect；顶部（状态条下方）新增设备快捷入口（`Pressable`，读 `devices` 台账二态文案：空 → `device.add` / 非空 → `currentId` 对应 `name`，按压调 `navigateToDeviceManagement()`）；`EntryCards` 移除底部「设备管理」卡。`device.add` 键定义归 `moecat-device` 文案域；资源 / 分区 / 屏接线零新增。受影响：`spec.md` F-2/F-11、AC-6~AC-8/AC-36~AC-37、P-1/P-4/P-6，`ui.md` §3.8，`integration-test.md` IP-1/IP-2/IP-6。

- 2026-11-05 [需求→设计] 全部结论首轮定稿；原因：`20261102_moecat-home` 进 SPEC、用户拍板新建独立组件；对端同步：`spec.md` F-1~F-8 / AC-1~AC-28（见需求份增量日志第 1 条）。
- 2026-11-05 [需求→设计] REQ-5「发帧」口径改写为「纯导航」（结论 4）；原因：与机制层第 7 轮已定稿的「上行不套帧、页面对帧零感知、演示装置不抄」冲突；对端同步：`spec.md` F-5 变更记录与增量日志。
- 2026-11-05 [需求→设计] 第 2 轮用户纠偏（结论 3 / 数据流 / 控制流 4 / §1.5 / §3 / §4）：「轻触我，和我互动吧」是**触摸终端**的引导文案，移动端普通提示文字、零点击事件；原因：REQ-4 被误抽取为 App 侧可点击互动按钮，用户明确纠正；对端同步：`spec.md` F-4 及 AC-13~AC-16、`api.md` §2.3 改为零接口、`ui.md` §3.7/§3.8 删互动按钮、`data-model.md` §2.1/§5/§8 删 `interact` 条目与新增 `home.hint.interact`、`integration-test.md` IP-3 重写、`quickstart.md` §3/§4、`checklists.md` CHK-2/DEC-2 裁定回写（受影响 AC-13~AC-16）；原「互动端点」依赖缺口同步取消。
- 2026-11-05 [需求→设计] 第 3 轮用户拍板「按 B 落盘」（结论 1 / 一句话方案 / 数据流 / §1.5 / §3 / §4 / §5）：补齐 server / embedded2 能力，新增两份子工程设计份；原因：用户质疑「怎么没有 server 端和 embedded 端能力呢」并追问「谁说 moecat 是纯消费方的？」——「纯消费方」为 AI 自封边界、非用户拍板，且把上游三段当既有事实属设计缺口；对端同步：`spec.md` F-9/F-10 + AC-29~AC-35 + INV-6/INV-7 + P-5 + SC-4、`data-model.md` §1/§6/§9、`mobile-api.md` C-0、`integration-test.md` IP-5、`quickstart.md` §1/§5、`checklists.md` CHK-7/CHK-9/DEC-5、`specs.md` 索引、`changes.md`、报告第 3 轮（受影响 AC-29~AC-35）。
- 2026-11-06 [澄清/决策回写→契约冻结] 设计出口卡点闭环（头部契约状态 / 结论 2 / 5 / 8 / 数据流 / §1.5 / §3 登记处增量表）：11 项 CHK/DEC 由用户拍板全按推荐口径答复回写，四份契约冻结；基线复检结论回写 §4；对端同步：`spec.md` 状态与增量日志、`checklists.md` 留痕索引、`data-model.md`、`mobile-api.md`、`mobile-ui.md`、`server-api.md`、`embedded2-api.md`、`quickstart.md`、`changes.md`、报告第 4 轮（受影响 AC-1~AC-35，AC 口径不变）。
- 2026-11-06 [设计份对齐→阶段 A 前置] §3 Project Structure 与 §4 测试条款行的单测落点修正：`src/moecat/home/__tests__/` → 根级 `__tests__/moecat/home/`；原因：拆任务时发现与 mobile `AGENTS.md`「用例统一放 `__tests__/`（与 `src/` 平级）」及 ③ implement skill「源码目录内不放用例」铁律冲突，按 I-4.1 先改文档后实现；AC / 契约零变更。
- 2026-11-07 [用户裁定→行为变更+设计回流] 「进入首页时未绑定设备，自动进入设备绑定界面」（结论 4 / §1.4 控制流 / §3 登记处增量表）：F-2 由「未绑定渲染添加设备入口、不自动跳转」改为「本地 `devices` 台账为空即自动 `navigateTo('DeviceRegister')`、移除手动入口」；§1.4 挂载步骤改读台账 + 新增台账重判步骤、交互入口四改三，CHK-8 条目同步。实现暴露既有装配缺口：`device/assemble.ts` 缺模块级自调用致生产 `devices` 分区永不注册（判据恒为空、真机永远跳注册屏），经用户批准本次一并补 `assembleDevices()` 自调用 + `DeviceAssembly.test.ts` 装配链回归。按 I-4.3.1「顺带修既有缺陷」报备后执行。对端同步：`spec.md` F-2/AC-6~AC-8/P-1/P-4、`integration-test.md` IP-1/IP-2、`mobile-ui.md` §1/§3/§4、`data-model.md` §3/§8/§11、`quickstart.md`、单测与 IT。
