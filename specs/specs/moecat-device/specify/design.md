# moecat-device · 设计主纲（design.md）

## 20261202_device-info-align 增量：我的设备屏信息展示对齐原型

- **结论**：详情屏按原型 `DeviceInfo.dc.html` 补齐四块展示（设备卡 / OTA 卡 / 七行信息卡 / 底部解绑）。展示数据全部取自既有真相——台账默认设备项（名称 / ID）与机制层 `device` 实时状态分区（online / battery / charging / model / version / mac）；本组件对分区只读、零写入、零新增字段、零新增接口、零 DDL、零 vp-config。
- **分区字段消费**：`online:boolean?` / `battery:number 0-100?`（非数值或越界 → 未知态，`clamp` 口径与 `moecat-home` 一致）/ `charging:boolean?` / `model,version,mac:string?`（缺省 → 未知态）。蓝牙名称与 Wi-Fi 网络两行无数据源 → 渲染行 + 未知态文案，不写死演示值（CHK-2 按推荐裁定：展示行 + 未知态）。
- **本期不做（升级条件登记）**：OTA 升级按钮 / 进度条（需 App 侧版本查询 + 升级触发接口，现存 `/xiaozhi/ota/` 为设备端固件下载）、恢复出厂设置按钮（需 App 侧恢复出厂接口）——两入口渲染树节点数 0（AC-45/AC-46）；底座提供能力后另立需求（CHK-3 按推荐裁定）。
- **资源与文案**：头像新增 `device.info.avatar` 资源登记项（DEC-2 按推荐裁定：新增专属登记项，不复用 `home.hero`）；新增文案键落 `device.detail.*` 域（zh/en 两译文），零色值 / 零文案字面量（AC-48）；充电文本只显示「充电中 / 未充电」状态词、**不显示电池容量**（20261202 用户纠偏 CHK-5：原 2000mAh 固定文案结论作废）。
- **复用既有**：框架外壳标题 + 返回、右上角「切换设备」按钮、名称行级编辑、解绑二次确认、空态注册兜底全部零回退（AC-47）；开发者模式行跳既有 `DevMode` 占位屏，零新屏。
- **基线符合性**：零新增表、零 DDL、零 vp-config、零第三方（workspace 规则）；验证走 mobile jest（单测带 AC 号 + IT sim 回环），端口动态分配；基线见本文件 §5 与各 AGENTS.md。
- **变更记录**：`20261202_device-info-align/D-CHA-06`｜状态 `done`｜方向：新需求输入→设计｜batchId `20261202_device-info-align-01`｜对端需求份：F-10 / AC-42~AC-48（F-CHA-06）。
- **裁定回写**：`20261202_device-info-align/D-CHA-07`｜状态 `done`｜方向：7a 答复→设计（用户 2026-12-02「全部按推荐，进入实现阶段」）｜变更项：CHK-2/3/5、DEC-1/2 结论落定（分区只读 / 未知态 / 本期不做升级与恢复出厂 / 专属头像资源 / 固定容量文案）｜batchId `20261202_device-info-align-01`｜对端需求份：F-10 / AC-42~AC-48。
- **用户纠偏回写**：`20261202_device-info-align/D-CHA-08`｜状态 `done`｜方向：用户纠偏→设计（用户 2026-12-02「CHK-5 不显示充电文本容量」）｜变更项：充电文本由「充电中/未充电 · 2000mAh 电池」改为仅状态词、容量字样全部去除，F-10/AC-42/UI 对账同步｜batchId `20261202_device-info-align-02`｜对端需求份：F-10 / AC-42（F-CHA-08）。

## 20261111_device-switch-online 增量：切换状态衔接

- **结论**：切换默认设备成功后，除既有「刷新台账镜像」外，由服务端补推新默认设备一帧 `state`；移动端切换链路零新增按钮 / 弹层 / 文案，只承接该帧的到达（归属过滤归 `moecat-app` 机制层）。
- **失败路径**：`set-default` 失败态响应体时零推送、镜像不改、`device` 分区保持原设备状态（AC-18）。
- **依赖**：`moecat-home` server 份 API-5（快照重发）、`moecat-app` 机制层 `device` 分区归属过滤；本组件不重定义帧形状与推送通道，绑定 / 解绑 / 抢绑语义零变更。
- **基线符合性**：零新增表、零 DDL、零 vp-config（workspace 规则）；验证走 server pytest + mobile jest / IT，库用独立临时库、端口动态分配。
- **变更记录**：`20261111_device-switch-online/D-CHA-18`｜状态 `done`｜方向：用户纠偏→设计｜batchId `20261111_switch-b1`｜对端需求份：F-6 / AC-17, AC-18（F-CHA-07）。

## 20261117_device-switch-page 增量：切换设备页 / 注册页角色选择 / 编辑设备页

- **结论**：①「切换设备」入口由详情页底部按钮 + 临时选择器弹层改为**右上角小按钮 + 独立切换页**（全部设备平铺 + 逐台开关单选语义 + 页首注册新设备入口）；②注册表单内嵌**角色选择行**（复用角色选择屏「注册暂存」模式，选中仅暂存、注册成功链统一提交），注册成功**返回来源屏**（首次注册跳详情），原「注册成功后跳角色引导」取消（xiaozhi-service 同步增量）；③「编辑设备」由弹层改为**独立编辑页**（行为口径沿存量弹层实现：名称/称呼/角色草稿，保存统一提交）。
- **机制层零修改**：右上角小按钮在本屏内容区自绘（不扩 `ScreenShell` 头部右侧动作位——moecat-app 契约冻结，扩位属机制增量、影响 21 屏外壳，本需求不做）；新增两屏沿用 `ScreenShell` 统一外壳（title-back），标题键落 `device.*` 域（零跨组件键）。
- **服务端零改动**：角色绑定走存量 `POST /xiaozhi/app/roles/bind`（xiaozhi-service server 份 §1.11 事实源）、设备更新走存量既有接口，本组件只编排调用顺序（bind → set-default →〔已选角色〕bindRole）。
- **跨组件增量**：`xiaozhi-service` 角色选择屏改版（逐项「选择」按钮、去底部按钮、暂存模式、bind 模式去留待其 DEC 裁定）+ 注册成功引导行取消；本组件 `screens/role/*` 消费面（`navigateToRoleSelect` 的 mode 参数）随其契约对齐。
- **基线符合性**：零新增表、零 DDL、零 vp-config、零第三方；验证走 mobile jest（单测带 AC 号 + IT sim 回环），端口动态分配。

> 组件：moecat-device；需求 ID：20261107_device_manage（已交付）/ 20261108_device-rebind（增量，已交付）/ 20261111_device-switch-online（增量，已交付）/ **20261117_device-switch-page（增量，SPEC 落盘、CHK/DEC 待裁定）**。
> 机制层只引用 `moecat-app`，不复制、不修改其任何文件。服务端接口事实源在 xiaozhi-esp32-server，不改动。

## 1. 技术上下文

- 运行在三端（iOS / Android / Web via react-native-web），本期以 Web 冒烟为主验收路径。
- **服务端是唯一事实源（绑定台账）**：设备绑定关系存于 xiaozhi-esp32-server（`t_devices` 表 + `DeviceService`），经 `/xiaozhi/device/*` 接口访问；移动端**不**自建设备台账真相，只调用接口并在本地保留一份"镜像"用于入口分发与离线展示。〔2026-11-07 用户拍板〕四接口**响应体本期统一化改造**为 `{ok,data}` / `{ok,code,message}`（handler 层映射、service 层与路径零改动）——机制层 `normalizeResponse`（AC-41）只认 `{ok}` 体，legacy `{success}` 体必判失败且丢载荷。
- **绑定默认的既有语义**：服务端 `bind` 仅在用户**尚无**默认设备时把新设备设为默认；已有设备再绑定不会自动默认。用户裁定「绑定成功后自动设置成默认」，故移动端在 `bind` 成功后**追加一次** `POST /xiaozhi/device/set-default`（DEC-8，不改服务端）。
- **绑定占用的归属区分与抢绑语义（20261108_device-rebind，DEC-10 已裁定选候选 A）**：服务端 `bind` 遇 device_id 已绑定时按占用者区分——占用者为**其它账号** → 失败响应补结构化 `code='DEVICE_BOUND_BY_OTHER'`（机制层 `MoeCatResponse.code` 字段已存在，moecat-app 零改动）；占用者为**当前用户自己** → 失败、明确文案「该设备已绑定在当前账号下」、不带该 code（CHK-1 已裁定：维持拒绝、与跨账号情形明确区分）。请求体加可选 `force:true`：服务端**同一事务**删除旧绑定行 + 插入新绑定行；旧绑为原账号默认设备时，复用解绑顺延语义把原账号剩余设备中最近绑定一台设为默认；`force` 对同账号占用不生效、空字段校验优先于占用判定。原账号不推送通知（CHK-2 已裁定：不做，属跨组件扩围，列为升级条件）。
- **硬件规格来自设备实时连接**：型号/MCU/固件/MAC 不存于绑定台账（`t_devices` 无此类字段），而是设备连接时上报、由 WS 推送至机制层 `device` 实时状态分区；本组件在详情屏**只读消费**该分区的硬件字段用于展示，不获取/不存储。
- 鉴权：Bearer JWT，移动端 `comm.request` 已自动注入 token；设备入口位于登录后界面，业务上不触发未登录 401。

## 2. 方案总览（机制层零修改，只新增本组件文件 + 两处屏注册）

1. **状态分区 `devices`（本地镜像，非真相）**：`{ list: DeviceRecord[]; currentId: string | null }`。〔2026-11-08 用户裁定：`loaded` 字段移除——真相同步不做门控，首页挂载与入口分发每次主动 `list` 拉取〕
   - `DeviceRecord = { id: string; name: string; isDefault: boolean }`，字段来自服务端 `list` 响应（`device_id`/`device_name`/`is_default`）。
   - `currentId` 由镜像中 `isDefault === true` 的项推导（不单独持久化真相）。
   - 分区 `persist` 选 `custom` 仅作**离线镜像缓存**（AsyncStorage key `moecat.devices.cache.v1`）；真相以服务端 `list` 为准，首页挂载 / 入口分发 / 进入详情时实时刷新。AsyncStorage 不可用降级为内存态。
2. **接口封装层 `device/api.ts`**（本组件）：封装四个调用，统一经 `comm.request`，返回 `{ok, data?, message?}`；〔2026-11-07 用户拍板〕服务端四接口响应体已统一化改造（`{ok,data}` / `{ok,code,message}`），api 层直接消费 `res.ok`/`res.data`（与 auth 域同构），不再做 `{success}` 翻译；网络失败兜底 message。
3. **入口分发 helper** `navigateToDeviceManagement()`（本组件 `device/nav.ts`，导出供 `moecat-home` / `moecat-me` 调用）：**每次先 `api.listDevices()` 拉取服务端真相**（2026-11-08 用户裁定，不做 loaded 门控）；拉取后 `list.length === 0` → `navigateTo('DeviceRegister')`；否则 `navigateTo('DeviceDetail')`；拉取失败按当前镜像（含离线缓存）口径判定（AC-12 不白屏）。具体入口 UI（首页卡 / 我的页行）归各自组件，本组件不重复定义（CHK-6）。
4. **注册屏** `DeviceRegister`（注册表已有行）：名称/ID 必填两输入框 + **唤醒词选择行**（进入屏时拉服务端清单 `getWakeWords()`、默认预选你好小智、点击弹选择弹层，20261118_wakenet-switch D-CHA-05）+ **角色选择行**（20261117 增量：点击 → `navigateToRoleSelect(id, 'register')` 进角色选择屏「注册暂存」模式——选中仅写角色草稿分区、零绑定请求；返回后行内回显草稿角色名，草稿按当前输入中的设备 id 暂存、ID 输入变更时随迁重键）+ 注册按钮；非空校验（AC-3）→ `api.bindDevice` → **成功追加 `api.setDefaultDevice`（AC-4，DEC-8）→（表单已选角色）追加 `bindRole(id, draftRoleId)`（角色绑定走 xiaozhi-service `screens/role/api.ts` 存量封装，服务端零改动）** → 刷新镜像 + **`goBack()` 返回来源屏**（注册前台账为空 → `navigateTo('DeviceDetail')`，AC-20）；bind 失败就地提示、不调 set-default（AC-5，含重复 ID）；**角色绑定失败不阻断成功流**（AC-21，CHK-1 待裁定确认）。〔20261108_device-rebind〕失败响应 `code==='DEVICE_BOUND_BY_OTHER'`（跨账号占用）→ 弹**重绑确认弹层**（Alert，标题/正文/两按钮文案见 `data-model.md` 键集）→「重新绑定」→ `bindDevice(id, name, true)` 携 force 重发 → 成功走既有成功流（AC-15/AC-16）；「取消」→ 关弹层停留、零请求；其余失败 code 照旧就地提示、不弹框。〔20261117〕原「bind 成功后跳详情 + 追加角色选择引导」口径**废止**（引导由表单内角色行取代，xiaozhi-service 注册流程入口旁路登记行同步移除）。
5. **详情屏** `DeviceDetail`：进入聚焦调 `api.listDevices()` 刷新镜像（AC-6）；**只显示当前默认设备信息卡 + 角色展示行（只读）+ 硬件规格卡**（只读机制层 `device` 分区，AC-11），**不渲染常驻设备列表**（AC-6）；入口集合（20261117 改版）——**右上角「切换设备」小按钮**（内容区右上自绘、不扩外壳：点按 → `navigateTo('DeviceSwitch')`，AC-10）、「编辑设备」（→ `navigateTo('DeviceEdit')`，跳 F-8 编辑页；原编辑 Modal 弹层移除）、「注册新设备」（→ `navigateTo('DeviceRegister')`，AC-8）、「解绑设备」（二次确认 → `api.unbindDevice`，AC-9）；**原「切换设备」底部按钮与临时选择器弹层移除**（AC-7 断言弹层节点数 0）。
6. **持久化装配** `device/assemble.ts`（在 `moecat/index.ts` 引入）：加载期读 AsyncStorage 镜像预热分区（仅作离线缓存）；订阅变更落盘。失败兜底降级内存态。
7. **设备切换页** `DeviceSwitch`（20261117 新增屏，注册表新增行）：聚焦刷新镜像（与详情屏同口径）→ 平铺渲染镜像 `list` **全部设备**（含默认项，不排除任何一台），每行名称 / ID / 在线状态 + 开关——默认项开关恒开且禁用（单选语义、防「无默认」脏态），拨动非默认项开关 → `api.setDefaultDevice(targetId)` → 成功刷新镜像（`isDefault` 重排、开关状态随之刷新，AC-23），失败开关回弹 + 就地提示（AC-25）；页首「注册新设备」→ `navigateTo('DeviceRegister')`（AC-24）。原详情屏临时选择器弹层移除，`device.detail.switch_title` / `switch_empty` 两键随实现退役。
8. **编辑设备页** `DeviceEdit`（20261117 新增屏，注册表新增行；行为口径沿 2026-11-17 存量编辑弹层实现、形态改独立页）：打开以当前默认设备现状值回填（名称/唤醒词/角色，角色草稿优先）→ 保存：名称 trim 非空校验 → `api.updateDevice(id, {name, wakeWord})`（20261118_wakenet-switch：botName → wakeWord）→（角色草稿存在）追加 `bindRole(id, draftRoleId)` → 成功清草稿 + 刷新镜像 + `goBack()` 返回详情屏；角色绑定失败停留本页就地提示（名称已在服务端生效，不回滚，DEC-1 待裁定确认）；取消/返回零请求、丢草稿（`clearRoleDraft`）。详情屏原编辑 Modal 与「弹层返回重开」编排随页面化移除。

## 3. 服务端接口 ↔ 移动端映射

| 服务端 | 移动端调用 | 移动端动作 |
| --- | --- | --- |
| `POST /xiaozhi/device/bind` | `api.bindDevice(id,name,force?,botName?)` | 成功后追加 set-default（DEC-8）→〔已选角色〕追加 bindRole（20261117）；失败就地提示；跨账号占用 code → 弹重绑确认、确认后携 force 重发（F-5） |
| `GET /xiaozhi/device/list` | `api.listDevices()` | 刷新镜像 `list`/`currentId`；详情屏只取 `isDefault` 项展示；切换页全量平铺（20261117） |
| `POST /xiaozhi/device/set-default` | `api.setDefaultDevice(id)` | 镜像 `isDefault` 重排；用于**注册后设默认**与**切换页开关切换**（20261117 起切换入口由弹层改为切换页）两处 |
| `DELETE /xiaozhi/device/unbind/{id}` | `api.unbindDevice(id)` | 镜像移除该项并刷新；解绑默认设备按服务端顺延结果重定默认 |
| `POST /xiaozhi/app/roles/bind`（事实源：xiaozhi-service server 份 §1.11，零改动） | `bindRole(id, roleId)`（screens/role/api.ts 存量封装，本组件编排层调用） | 20261117 起**注册成功链**（表单已选角色）与**编辑保存链**（存在角色草稿）两处调用；调用点在本组件页面编排层 |
| 设备更新接口（存量既有） | `api.updateDevice(id, {name, botName})` | 编辑设备页保存链（20261117 页面化，口径沿存量弹层实现） |

- 硬件规格**不**经上述接口：型号/MCU/固件/MAC 来自设备实时连接，归机制层 `device` 实时状态分区，本组件只读消费（CHK-5 已裁定：分区扩展携带 model/board/version/mac 四字段，随连接上报经 WS 推送写入；不新增服务端接口）。
- 错误语义：服务端统一体 `{ok:false,message}` → 移动端展示 `message`；网络异常 → 通用"网络异常，请重试"。不抛错、不白屏（AC-12）。〔20261108_device-rebind〕失败体携带 `code` 时移动端按 code 分支：`DEVICE_BOUND_BY_OTHER` → 弹重绑确认框（F-5），其余 code/无 code → 既有就地提示；`api.ts` 透传 `code`（`DeviceApiResult.code?`），场景分支在页面编排层。

## 4. 设计决策（DEC）

- DEC-1 真相在服务端：移动端 `devices` 分区为镜像，非真相；不把 AsyncStorage 当台账真相（推翻旧版 DEC-1 本地存储选型）。
- DEC-2 硬件规格展示归本组件：详情屏自建「硬件规格」区块展示型号/MCU/固件/MAC；不依赖 `moecat-pairing` 的 `DeviceInfo` 屏。硬件字段值来自机制层 `device` 实时状态分区，本组件只读消费。
- DEC-3 入口分发由 helper 提供：`navigateToDeviceManagement()` 是本组件导出的分发能力，供首页/我的页等外部入口调用；入口卡/行的视觉与布局归 `moecat-home`/`moecat-me`，本组件不重复定义（CHK-6）。
- DEC-4 文案域 `device.*`：键集声明 + 按语种全量取值表（含硬件规格键与选择器标题）。
- DEC-5 解绑纳入本期：详情屏提供解绑入口，服务端已具备 `unbind`（用户裁定）。
- DEC-6 登录前置不单列：首页/我的页本身登录后才可见，设备入口天然仅登录后存在（用户裁定）。
- DEC-7 入口 UI 归属（CHK-6 裁定）：首页设备管理卡归 `moecat-home` 的 `EntryCards`、我的页设备入口行归 `moecat-me` 的 Me 屏；这两份契约已冻结，落地需对其做增量登记。
- **DEC-8 绑定成功后自动设默认（用户 2026-11-07 裁定）**：服务端 `bind` 仅首台自动默认，为满足「绑定成功即默认」由移动端在 `bind` 成功后追加一次 `set-default`；不改服务端、不加新接口。失败（含重复 ID）时不追加该调用。
- **DEC-9 切换设备用临时选择器（用户 2026-11-07 裁定）**：详情页只显示默认设备信息、不显示常驻设备列表；「切换设备」入口弹出临时设备选择器（弹层）供选目标，选中后调 `set-default`、关闭弹层并更新信息卡。原「常驻列表 + 点击行切换」口径废止。
- **DEC-10 跨账号占用识别与抢绑通道（20261108_device-rebind，用户已拍板选候选 A，checklist DEC-1）**：既有 `bind` 接口扩展（失败响应补 `code='DEVICE_BOUND_BY_OTHER'` + 请求体可选 `force:true`），不用独立预检/rebind 端点——多一次往返、预检与绑定间竞态、新增生产路由有 S-3 式漏注册前科；服务端改造落 service 层（`bind_device` 占用归属判定 + force 分支）+ handler 层（`code` 透传），同事务保证原子。
- **DEC-11 抢绑安全口径（20261108_device-rebind，用户已拍板采纳「不做额外校验」，checklist DEC-2）**：不做验证码 / 设备端确认 / 原账号同意——device_id 需物理接触设备才能获得，移动端二次确认已足够；风险知情接受（知晓他人 device_id 可抢绑，原账号仅失设备绑定）。
- **DEC-12 切换设备页形态（20261117_device-switch-page，用户已拍板 Q1/Q2）**：切换设备改为「右上角小按钮 + 独立切换页」，页面平铺**全部**设备（含默认项）、逐台开关单选语义（默认项恒开禁用、拨其它即 `set-default`）；右上角按钮在本屏内容区自绘、**不扩 `ScreenShell` 头部右侧动作位**（moecat-app 外壳契约冻结，扩位属机制增量影响 21 屏，本需求不做——候选 B 已评估并否决）；原临时选择器弹层废止（推翻 DEC-9 的弹层口径，DEC-9 的「详情页不渲染常驻列表」内核保留——列表移至切换页）。
- **DEC-13 注册成功返回来源屏（20261117_device-switch-page，用户已拍板 Q3）**：注册成功流改为 `goBack()` 返回来源屏（从切换页进 → 回切换页，满足用户「注册成功后返回设备切换这页」）；**首次注册例外**——注册前台账为空 → `navigateTo('DeviceDetail')`（保持既有「注册后见详情」体验，避免 goBack 回到空入口屏）；原「注册成功跳详情 + 角色引导」口径废止，引导由表单内角色行取代（xiaozhi-service 同步取消）。
- **DEC-14 编辑设备页面化（20261117_device-switch-page，用户指令）**：编辑设备由详情屏 Modal 弹层改为独立 `DeviceEdit` 屏（注册表新增行），行为口径沿存量弹层实现（名称/称呼恒提交、角色草稿暂存、保存统一落库、角色绑定失败停留就地提示）；「弹层返回重开」编排随页面化移除（页面天然保持挂载、聚焦回填）。
- **DEC-15 注册页角色行复用角色选择屏（20261117_device-switch-page，用户已拍板 Q4）**：注册表单角色选择复用 `RoleSelect` 屏新增「注册暂存」模式（与编辑暂存同机制：选中仅写角色草稿分区、零绑定请求、返回回显），不在注册表单内联平铺角色卡（候选 B 已评估并否决——表单变长、与既有选择屏重复）；草稿按输入中的设备 id 暂存、ID 输入变更时随迁重键；bindRole 调用收敛在注册成功链与编辑保存链两处编排层。

## 5. 基线复检

- 遵循 `moecat-app` 机制层：导航经 `navigateTo`（api.md API-4）、状态经 `store`、文案经 `t()`/`useText()`、视觉经 `tokens`（零色值字面量）、图片经 `asset()`。
- 与 `moecat-app` 的 `device` 实时状态分区关系：**本模块读取**该分区的硬件规格字段（model/board/version/mac）用于详情屏展示（AC-11）；**不写**该分区、不管理 battery/online/mood 等实时状态（写入归机制层 WS 推送）。与绑定台账（本模块 `devices` 镜像分区）严格区分。
- 无设备直连（INV-10）、页面对通信零感知（INV-11）、界面零色值/零文案字面量（AC-12）。

## 6. 变更记录

- `D-CHA-01`｜状态 `synced`｜方向：用户答复闭环→设计（2026-11-07 CHK-5 / CHK-7 答复回写）｜变更项：§3 服务端接口映射硬件规格口径注记、§5 基线复检分区字段口径｜原因：CHK-5 用户答复「扩机制层 `device` 分区随连接上报携带 model/board/version/mac，本组件只读消费，不新增服务端接口」；CHK-7 四项均按 AI 推荐答复（home 入口与 F-2 衔接不冲突、me 行增量覆盖、`device.entry` 单点定义）｜契约影响：零（服务端契约与数据模型无变更）；对端同步：`spec.md`（F-CHA-01）、`data-model.md`、`xiaozhi-esp32-mobile-api.md`、`xiaozhi-esp32-server-api.md`、`integration-test.md`、`checklist.md` 闭环删节。
- `D-CHA-02`｜状态 `synced`｜方向：实现前设计质疑→设计（2026-11-07 用户拍板「服务端升级统一体」）｜变更项：§1 服务端事实源口径（响应体统一化）、§2.2 api 层返回语义（消费 `res.ok`/`res.data`，去 `{success}` 翻译）、§3 错误语义行｜原因：机制层 `normalizeResponse`（AC-41）只认 `{ok}` 统一体，legacy `{success}` 体经 `comm.request` 必判失败且丢载荷，原「api.ts 层翻译」口径不可实现；用户在四选项中拍板服务端升级统一体（对齐 login/sms CHK-19 先例）｜契约影响：服务端 S-1 响应体形状变更（handler 层映射、service 层/路径零变更），机制层零修改守住；对端同步：`spec.md`（F-CHA-02）、`xiaozhi-esp32-server-api.md`（S-1/S-3）、`xiaozhi-esp32-mobile-ui.md`（§4.3.1）、`integration-test.md`（IP-1 注记）。
- `D-CHA-03`｜状态 `done`｜方向：新需求输入→设计（20261108_device-rebind，用户 2026-11-08 提出）｜变更项：§1 新增「绑定占用归属区分与抢绑语义」、§2.4 注册屏（重绑确认弹层分支）、§3 映射表 bind 行 + 错误语义行、§4 新增 DEC-10/DEC-11｜原因：跨账号占用从「一律拒绝」改为「确认后可抢绑、原账号自动解绑」；CHK-1/CHK-2/DEC-1/DEC-2 于 2026-11-08 全部人工答复（均采纳 AI 推荐），结论回写 §1 / DEC-10 / DEC-11、契约冻结｜契约影响：服务端 S-1 bind 行扩展（code + force），数据模型零变更、无迁移、无新增路由｜对端同步：`spec.md`（F-CHA-03）、`data-model.md`（DM-CHA-01）、`xiaozhi-esp32-server-api.md`（API-CHA-01）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-01）、`integration-test.md`（TC-CHA-01）、`checklist.md` 新分节。
- `D-CHA-04`｜状态 `done`｜方向：新需求输入→设计（20261117_device-switch-page，用户 2026-11-17 三条需求 + 角色屏改版指令；Q1~Q5 已拍板）｜变更项：新增顶部增量节、§2 方案总览第 4/5 条改写 + 新增第 7/8 条（DeviceSwitch/DeviceEdit）、§3 映射表新增 roles/bind 与设备更新两行 + set-default 行用途更新、§4 新增 DEC-12~DEC-15｜原因：①切换设备右上角化 + 独立切换页（列表+开关）替代弹层；②注册页内嵌角色选择、成功流改返回来源屏、引导取消；③编辑设备弹层改页面；服务端零改动、机制层零修改｜契约影响：零 DDL、零新增路由、零新增第三方；跨组件增量 `xiaozhi-service`（角色屏改版 + 引导取消，见其 spec.md F-CHA-02 / mobile-ui MOB-CHA-02）｜对端同步：`spec.md`（F-CHA-01）、`data-model.md`（DM-CHA-02）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-02）、`integration-test.md`（TC-CHA-02）、`checklist.md` 本需求分节（CHK-1/DEC-1 待裁定）。
- **D-CHA-05 唤醒词选择（20261118_wakenet-switch，用户两轮指令）**：注册/编辑两屏「机器人称呼」输入框整体替换为「唤醒词」选择行——数据源＝服务端清单接口 `getWakeWords()`（`GET /xiaozhi/wake-words`，端上零硬编码词表），默认预选 `is_default` 项（你好小智）；选择弹层为屏内 Modal 平铺清单词文本；bind 提交 `wake_word`（模型名）替代 `bot_name`，`updateDevice` patch 同步换代；详情信息卡展示 `wakeWordText`。清单拉取失败 ⇒ 弹层空态提示、不阻断表单其余字段（bind 未选词时提交默认模型名）。批次 `20261118_wakenet-switch-01`。

## 20261121_ai-settings-relocate 设计增量（SPEC 步骤 4 · CHK 待裁定）

- D-CHA-05：注册屏表单由"名称/ID + 唤醒词行 + 角色行"简化为"名称/ID 两输入框"——删除唤醒词选择弹层状态、`roleDraft` 草稿随迁（`onChangeDeviceId` 空串键链）、角色选择屏导航与绑定追加调用；提交调用序列定长 bind → set-default。`device.register.wake_word`/`device.register.role`/`device.register.role_fail` 文案键与对应 i18n 条目从注册屏删除（device 域其余键保留）。角色/唤醒词的设置 UI 与链路设计归 `moecat-ai` F-11/F-12。关联 AC-2/AC-4/AC-20。
