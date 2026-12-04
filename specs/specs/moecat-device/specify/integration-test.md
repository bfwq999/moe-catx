# moecat-device · 跨单元集成测试设计（integration-test.md）

> 组件：moecat-device；需求 ID：20261107_device_manage（已交付）/ 20261108_device-rebind（增量）；状态：20261108 增量已裁定冻结（集成点矩阵缺口 0，IT-4 测试类回填留 IMPLEMENT）。
> 单元测试按 AC 号就地派生（测试名带 AC 号）；集成点矩阵缺口 = 0。
> 入口卡 / 入口行的 UI 归 `moecat-home` / `moecat-me`，本组件只验「分发 helper 被外部调用」的契约（IP-3）。

## 集成点矩阵（IP-n）

### IP-1 设备接口对接（移动端 ↔ sim 通道 ↔ 服务端 /xiaozhi/device/*）
- 边界：本组件 `device/api.ts` ↔ `moecat-app` 的 `comm.request` ↔ sim 通道回环（按 moecat-app 既有 IT 约定，sim 通道应答 `/xiaozhi/device/*` 样本）。
- 缺口状态：0（新增 4 个接口对接 + sim 应答样本登记；含 `bind → set-default` 调用序列样本）。
- 真实服务端契约（bind/list/set-default/unbind）由 xiaozhi-esp32-server 提供；〔2026-11-07 用户拍板〕服务端响应体本期统一化改造为 `{ok,data}` / `{ok,code,message}`（F-CHA-02/D-CHA-02），IT 在移动端侧以 sim 回环验证调用/解析/错误语义（sim 应答样本按统一体登记）。

### IP-2 设备台账镜像与状态中心契约
- 边界：本组件 `devices` 分区（镜像） ↔ `moecat-app` 的 `store`（读 / 写 / 订阅 / 镜像刷新 / `isDefault` 单点）。
- 缺口状态：0。

### IP-3 入口分发 helper ↔ 外部入口（home / me）
- 边界：`navigateToDeviceManagement()`（本组件导出） ↔ `moecat-home` 的首页设备管理卡 / `moecat-me` 的我的页设备入口行（按压处理器） ↔ `navigateTo`（API-4）。
- 缺口状态：0（helper 为本组件自有能力，本组件侧验「调用后按镜像分发」；入口卡/行的渲染与按压接线分别归 home / me 的 IT，不在此重复）。

### IP-4 硬件规格只读消费（本组件 ↔ 机制层 `device` 实时状态分区）
- 边界：`DeviceDetail` 硬件规格区块 ↔ `moecat-app` 的 `device` 分区（只读 `model`/`board`/`version`/`mac`）。
- 缺口状态：0（只读消费，写入归机制层 WS 推送）；字段齐备性已裁定（CHK-5：机制层分区扩展携带 model/board/version/mac，随连接上报写入，注入样本即该口径）。

### IP-5 跨账号重绑链路（20261108_device-rebind：注册屏 ↔ `device/api.ts` ↔ sim 通道 ↔ 服务端 bind 归属判定与 force 抢绑）
- 边界：`DeviceRegisterScreen`（code 分支弹层编排）↔ `device/api.ts`（`code` 透传 + `force` 参）↔ sim 通道回环（应答样本按 S-1 抢绑语义登记：跨账号占用带 `code:'DEVICE_BOUND_BY_OTHER'`、force 成功体含 `data.device`）↔ 服务端契约（`core/user/device.py` 归属判定 + 同事务删建、`device_handler.py` code 透传）。
- 缺口状态：0（新增占用归属双样本 + force 抢绑/取消 + 同账号不弹框四类用例；服务端侧同批 pytest 直验 service/handler，见 IT-4）。
- 真实服务端契约以 `xiaozhi-esp32-server-api.md` S-1 抢绑语义注记为准；sim 应答样本已与 S-1 抢绑语义注记对账（设计出口冻结）。

### IP-6 切换默认设备 ↔ 服务端快照重发 ↔ 台账镜像 ↔ 机制层 `device` 分区归属过滤（20261111_device-switch-online 增量）

- 边界：`DeviceDetailScreen` 切换选中 → `device/api.ts::setDefaultDevice` → 服务端 `handle_set_default`（真实 service + 独立临时库）→ `snapshot_state(new_device_id)` → app WS 推送通道 → `moecat-app` 机制层归属过滤 → `devices` 镜像 `currentId` 与 `device` 分区。
- 缺口状态：0（新增 IT-5 承接；双设备样本：旧设备 offline / 新设备 online）。
- 真实依赖：server pytest 真实 handler（不得桩掉 `snapshot_state`）、mobile 真装配 sim / 真实推送通道（帧不得测试直写分区）；端口动态分配、测毕释放。

### IT-5 `DeviceSwitchOnlineIT`（jest + pytest 双段）- 测试类回填（2026-11-12 IMPLEMENT 阶段 B 实落）：mobile jest 段 `__tests__/it/DeviceSwitchOnlineIT.test.tsx`（真装配 Store→Comm(sim)→Navigator→切换入口屏 + sim 回环应答按统一响应体建模 + 服务端补推帧经真实推送通道注入，三用例 3/3 实跑通过，覆盖 IT-5①~③ / AC-17 / AC-18 / AC-43）；服务端 pytest 段由 `tests/test_device_switch_snapshot_it.py` 承接。〔20261117_device-switch-page〕装配改装已实落（2026-11-18）：切换入口从详情弹层改为「详情右上角入口 → DeviceSwitchScreen 逐台开关」，帧链路与断言不变，三用例实跑通过（`__tests__/it/DeviceSwitchOnlineIT.test.tsx`）。
- 断言（3 组）：① 切换成功 → 镜像 `currentId` = 新设备、服务端恰 1 帧 `state`（`deviceId` = 新设备、`online=true`）、该帧被 `device` 分区接纳（AC-17）；② 切换失败应答 → `currentId` 不变、镜像不改、`device` 分区保持原设备状态、推送帧数 0（AC-18）；③ 连续切到不同设备 → 以最后一次成功响应为准（`moecat-home` AC-43 交错时序在该段复用）。
- 为什么单元测试抓不到：`setDefaultDevice` 单测可全绿，但「服务端是否补推一帧」「镜像刷新与帧到达的先后」「归属过滤是否把新设备帧误丢」只在真实 handler + 真装配链下暴露。
- 装配同构声明：真渲染 Store → Comm → Navigator → DeviceSwitchScreen（20261117 起）；服务端真实 service 落库（独立临时库），不桩掉推送旁路。
- 变更记录：`20261111_device-switch-online/TC-CHA-09`｜状态 `done`｜方向：用户纠偏→集成测试设计｜batchId `20261111_switch-b1`｜对端需求份：F-6 / AC-17, AC-18。

### IP-7 设备切换页开关链路（20261117_device-switch-page：DeviceSwitch ↔ `device/api.ts` ↔ sim 通道 ↔ 服务端 set-default ↔ 台账镜像）

- 边界：`DeviceSwitchScreen`（全量列表渲染 + 开关单选编排）↔ `device/api.ts::setDefaultDevice` ↔ sim 通道回环（应答按统一响应体建模）↔ `devices` 镜像 `isDefault` 重排 ↔ 聚焦刷新（与详情屏同口径）。
- 缺口状态：0（新增 IT-6 承接；三设备样本：1 台默认 + 2 台非默认，含 offline 样本）。
- 真实依赖：真装配 Store → Comm(sim) → Navigator → DeviceSwitchScreen（不经页面直喂 props）；切换成功后的服务端补推帧承接归 IP-6/IT-5（本点只验页面编排与镜像重排）。

### IP-8 注册/编辑角色草稿链路（20261117_device-switch-page：DeviceRegister/DeviceEdit ↔ RoleSelect 暂存模式 ↔ `bindRole` ↔ sim 通道 ↔ 服务端 roles/bind）

- 边界：注册屏角色行 / 编辑页角色行 ↔ `navigateToRoleSelect(id, 'register'|'edit')` ↔ `RoleSelectScreen` 暂存模式（写 `role` 分区草稿、零绑定请求）↔ 注册成功链 / 编辑保存链 `bindRole` 调用编排 ↔ sim 通道回环（roles 清单 + bind 应答样本按统一响应体登记）↔ 服务端契约（xiaozhi-service server 份 §1.11，零改动）。
- 缺口状态：0（新增 IT-7/IT-8 承接；跨组件耦合点与 xiaozhi-service IP-17/IT-17 对账——该点验屏交互与 api 封装，本组件验编排链与调用序列，两侧断言不重复）。
- 真实依赖：真渲染两屏导航往返（草稿经 `role` 分区真实读写，不桩掉 store）。

### IP-19 我的设备屏展示链路（20261202_device-info-align：DeviceDetail ↔ 台账镜像 + 机制层 `device` 分区 + sim 推送帧）

- 边界：`DeviceDetailScreen` 四块渲染（F-10）↔ `devices` 镜像（名称/ID，台账）↔ `moecat-app` 机制层 `device` 分区（online/battery/charging/model/version/mac，只读）↔ sim 通道推送的 `state`/`hello` 帧（真实经 Comm → 分区写入，不经页面直喂 props）。
- 缺口状态：0（新增 IT-19 承接；覆盖分区字段到达、未知态、边界钳制、既有交互零回退四组断言）。
- 真实依赖：真渲染 Store → Comm(sim) → Navigator → DeviceDetailScreen；帧经真实推送通道注入分区（不得测试直写分区）；不新增帧形状、不新增接口。
- 变更记录：`20261202_device-info-align/TC-CHA-05`｜状态 `done`｜batchId `20261202_device-info-align-01`｜对端需求份：F-10 / AC-42~AC-48。
- 裁定回写：`20261202_device-info-align/TC-CHA-06`｜状态 `done`｜7a 全按推荐：DEC-1 分区只读零新帧、CHK-3 两入口本期不做断言（AC-45/AC-46）确认，IT-19 六组断言口径维持。
- 用户纠偏回写：`20261202_device-info-align/TC-CHA-07`｜状态 `done`｜batchId `20261202_device-info-align-02`｜用户「CHK-5 不显示充电文本容量」——IT-19 断言①充电文本改为仅状态词、加无容量字样断言。

### IP-20 设备维护交互链路（20261202 第二轮：立即升级 / 恢复出厂 ↔ 本组件 server 份 S-4 三接口 ↔ 机制层 `ota` 推送帧 ↔ `device` 分区 `upgrade` 字段组）

- 链路：详情屏按钮编排 ↔ `triggerDeviceUpgrade`/`factoryResetDevice`/`getDeviceFirmware` 三封装 ↔ 服务端契约（本组件 server 份 S-4.1~S-4.3；固件帧契约 `ota` embedded2-api §5 / `device-reset` C-1 对账）↔ 机制层推送帧落分区（`moecat-app` 机制层增量）↔ 按钮态与文案呈现。
- 承接：IT-20（新增，20261202 第二轮，待实现）；跨组件对账——`ota` IP-20/IT-20 验固件执行与帧序列、`device-reset` IP-1/IT-1 验清空重启编排、`moecat-app` 验帧→分区登记、本组件验 App 侧调用序列与状态呈现，两侧断言不重复。
- 缺口状态：0（新增 IT-20 承接）。

## 集成测试（IT-n）

### IT-19 `DeviceInfoDisplayIT`（jest，移动端 sim 真装配）——测试类 `__tests__/it/DeviceInfoDisplayIT.test.tsx`（20261202 实现回填，6 用例全绿）

- 范围：AC-42（设备卡电量/在线/充电字段 + 边界 + 未知态）、AC-43（头像资源登记呈现）、AC-44（信息卡七行行序与字段映射 + 开发者模式跳转）、AC-45（OTA 卡版本呈现 + 无升级按钮）、AC-46（无恢复出厂按钮 + 解绑仍在）、AC-47（切换/名称编辑/解绑零回退）、AC-48（零字面量静态扫描）。
- 断言（6 组）：① sim 注入 `state{battery:66,online:true,charging:false}` 帧 → 设备卡呈现 `66%`、进度条 66%、在线徽标、充电文本仅「未充电」（**无容量字样**）；充电 true → 文本仅「充电中」（无容量字样）；② 注入 `battery:-5`/`NaN`/字符串 → 未知态、条 0、不崩溃；无字段 → 未知态；③ 台账样本 + 分区 `model/version` → 七行按序呈现对应值，蓝牙/Wi-Fi 两行未知态、无写死演示值；点开发者模式 → 当前屏 `DevMode`；④ OTA 卡版本文本取分区 `version`、渲染树无「立即升级」按钮与进度条节点；⑤ 底部无恢复出厂按钮、解绑按钮存在且二次确认可用；⑥ 切换按钮 / 名称行编辑图标仍存在、点击分别走 AC-10 / AC-33 调用序列。
- 为什么单元测试抓不到：单测可断言单个组件渲染，但「分区字段经真实推送通道写入 → 屏渲染即时刷新」「跨台账 + 分区双源拼接七行」「既有交互节点在新增四块后仍未被覆盖」只在真装配链下暴露。
- 装配同构声明：真渲染 Store → Comm(sim) → Navigator → DeviceDetailScreen（与生产同构）；帧经 Comm 真实通道注入，不桩掉 store 或直写分区。
- 执行策略：移动端 jest；sim 通道回环、端口动态分配（本 IT 不监听端口）、测毕清理。

### IT-1 `DeviceApiIT`（jest，移动端）
- 测试类回填（2026-11-08 实落）：`__tests__/it/DeviceApiIT.test.tsx`（sim 通道真实回环 + 服务端语义有状态应答；六用例全落地实跑通过）。
- 范围：AC-4（bind 成功 + 追加 set-default）、AC-5（bind 失败不追加）、AC-6（list 只取默认项）、AC-9（unbind）、AC-10（set-default 切换）、AC-12（错误语义 / 服务端唯一事实源）。
- 用例（sim 通道回环）：
  - `AC4_bind_then_set_default_makes_new_device_default`：注册界面输入设备名点"绑定" → sim 应答 bind 成功（已有 1 台默认设备的样本）→ 断言调用序列 `bind` 后紧跟 `set-default(newId)` → 镜像中新设备 `isDefault=true`、其余 `false`、currentId 命中。
  - `AC5_bind_duplicate_rejected_no_set_default`：注册界面输入已存在的设备名 → sim 应答 bind 重复 → 调用返回失败、界面提示服务端 message、`set-default` 调用数为 0、镜像不变。
  - `AC6_list_only_default_rendered`：进入详情屏前拉取清单 → sim 应答含 3 台设备（1 台 is_default）的 list → 详情屏信息卡只呈现该默认项、渲染树无常驻列表节点。
  - `AC9_unbind_refreshes`：详情屏点"解绑" → sim 应答 unbind 成功 → 镜像移除该项、按返回列表确定新 currentId。
  - `AC10_set_default_switches_current`：详情屏打开默认设备选择器 → 选中目标设备 → set-default 成功 → 镜像 `isDefault` 重排、currentId 变、信息卡更新、弹层关闭。
  - `AC12_network_fail_keeps_mirror`：动作执行时 sim 模拟 comm.request 抛网络异常 → 返回失败、界面提示错误、镜像不变、不白屏。
- 断言未经读源码关键词，仅断言镜像值 / 返回值 / 调用序列 / 错误语义。

### IT-4 `DeviceRebindIT`（20261108_device-rebind，jest 移动端 sim 回环 + pytest 服务端）
- 测试类回填（2026-11-08 IMPLEMENT 阶段 B 实落）：移动端 `__tests__/it/DeviceRebindIT.test.tsx`（sim 通道真实回环，四用例 4/4 通过）+ 服务端 `xiaozhi-esp32-server/tests/test_device_bind_rebind.py`（真实 service/handler + 临时 SQLite，`AC13_`/`AC14_` 两用例 2/2 通过）；移动端单测增量在 `src/moecat/device/__tests__/DeviceRegister.test.tsx`（`AC15_`/`AC16_` 四用例）。
- 范围：AC-13（占用归属双样本响应体）、AC-14（force 抢绑语义与默认顺延）、AC-15（弹框出现与否）、AC-16（确认/取消调用序列）。〔20261117_device-switch-page〕AC-16 成功流终点随 F-2 改版（返回来源屏）变化——移动端侧用例的「当前屏 DeviceDetail」断言在 ③ IMPLEMENT 阶段 B 随新成功流改装（服务端侧 AC13/AC14 断言不受影响）。
- 用例（sim 通道回环）：
  - `AC15_bind_occupied_by_other_shows_confirm`：注册界面提交 → sim 应答 bind 失败 `{ok:false,code:'DEVICE_BOUND_BY_OTHER',message:'该设备已被其它账号绑定'}` → 弹层呈现（标题/正文/两按钮文案键）、`set-default` 调用数 0、镜像不变。
  - `AC15_bind_other_codes_no_confirm`：sim 应答失败体无 code（同账号占用文案 / 网络异常兜底）→ 重绑弹层不出现、就地提示 message。
  - `AC16_confirm_rebind_resends_with_force`：弹层点「重新绑定」→ 断言第二次 bind 请求体携带 `force:true` → sim 应答成功 → 调用序列 `bind(force)` 后紧跟 `set-default` → 镜像 `isDefault` 重排、当前屏 `DeviceDetail`。
  - `AC16_cancel_stays_zero_request`：弹层点「取消」→ 弹层关闭、停留注册屏、此后网络调用数为 0、镜像不变。
- 服务端 pytest 用例（`test_device_bind_rebind.py`，测试名带 AC 号）：
  - `AC13_bind_occupied_by_other_returns_code`：两账号样本——用户 B 绑定已被用户 A 占用的 device_id → 响应 `{ok:false,code:'DEVICE_BOUND_BY_OTHER'}`；用户 A 自己重复绑定 → 响应失败、无该 code、文案「该设备已绑定在当前账号下」。
  - `AC14_force_rebind_unbinds_old_owner_and_defaults_next`：用户 B 携 `force:true` 绑定用户 A 的默认设备 → A 的 list 不再含该设备、A 剩余设备中最近绑定一台 `is_default=true`、B 绑定成功含 `data.device`；同账号携 force 仍失败不删建；空字段校验优先于占用判定。

### IT-2 `DeviceNavIT`（jest，移动端，复用 MoeCatNavIT 约定）
- 测试类回填（2026-11-08 实落）：`__tests__/it/DeviceNavIT.test.tsx`（真渲染 MoeCatApp 全链 + 真实 navigateTo；用例实跑通过；helper 层「恰一次拉取」精确计数由 `DeviceNav.test` mock api 断言，IT 全链含首页挂载拉取与详情屏挂载刷新的追加 list）。
- 范围：AC-1（每次分发先拉服务端真相再按台账判定——2026-11-08 用户裁定改写）。
- 用例（2026-11-08 随裁定同步改写）：
  - `AC1_dispatch_after_fetch_empty_list`：服务端应答空清单 → 目标 `DeviceRegister`（「空台账」由服务端应答表达——首页挂载拉取会以服务端真相覆盖本地镜像）。
  - `AC1_nonempty_mirror_dispatch_to_detail`：台账非空 → 目标 `DeviceDetail`。
  - `AC1_dispatch_fetches_list_first`：每次分发先触发 `listDevices()` 再判定（不做任何已拉取门控）。

### IT-3 `DeviceHardwareIT`（jest，移动端，sim 分区注入）
- 测试类回填（2026-11-08 实落）：`__tests__/it/DeviceHardwareIT.test.tsx`（真实下行帧链路注入：sim push 帧文本 → frame.ts 单点解码 → 登记校验 → comm 写分区 → 订阅重渲染；三用例实跑通过，含只读断言写入数恰 1=帧跳）。
- 范围：AC-11（硬件规格只读消费）。
- 用例：
  - `AC11_hardware_fields_rendered`：向机制层 `device` 分区注入 model/board/version/mac → 详情屏硬件规格卡四行呈现对应值。
  - `AC11_hardware_unknown_when_disconnected`：分区无硬件字段 → 整卡显示 `device.detail.hardware_unknown`，不白屏。
  - 只读断言：测试 spy 断言本组件对 `device` 分区写入次数为 0。

### IT-6 `DeviceSwitchPageIT`（jest，移动端 sim 回环，20261117_device-switch-page 新增）
- 测试类回填（2026-11-18 IMPLEMENT 阶段 B 实落）：`__tests__/it/DeviceSwitchPageIT.test.tsx`（真装配 Store → Comm(sim) → Navigator → 详情右上角入口 → DeviceSwitchScreen，四用例实跑通过，覆盖 AC-22/AC-23/AC-25/AC-24）。
- 范围：AC-22（全量平铺 + 开关单选态）、AC-23（拨动切换调用序列与镜像重排）、AC-24（注册入口跳转）、AC-10（详情右上角入口跳转）。
- 用例（真装配 Store → Comm(sim) → Navigator → DeviceSwitchScreen）：
  - `AC22_switch_page_renders_all_devices_with_radio_switch`：sim 应答含 3 台设备（1 台 is_default、1 台 offline）的 list → 渲染 3 行（含默认项）、默认行开关为开且禁用、非默认行开关为关可拨动、行内容含名称/ID/在线状态。
  - `AC23_toggle_other_device_calls_set_default_and_reranks`：拨动某非默认行开关 → 恰一次 `set-default` → sim 应答成功 → 该行开关变开、原默认行变关、镜像 `isDefault` 重排。
  - `AC25_toggle_failure_rolls_back_switch_state`：sim 应答 set-default 失败 → 开关回弹、镜像不变、就地提示。
  - `AC24_switch_page_register_button_navigates`：点「注册新设备」→ 当前屏 `DeviceRegister`。
- 为什么单元测试抓不到：行渲染与开关状态由「聚焦刷新 → 镜像 → 重渲染」链路决定，开关回弹涉及失败应答与镜像不变的真实接续，单测桩层验不出装配缝。
- 装配同构声明：真渲染 Store → Comm(sim) → Navigator → DeviceSwitchScreen，镜像经真实 store 读写，不直喂 props。

### IT-7 `DeviceRegisterRoleIT`（jest，移动端 sim 回环，20261117_device-switch-page 新增）

- 测试类回填（2026-11-18 IMPLEMENT 阶段 B 实落）：`__tests__/it/DeviceRegisterRoleIT.test.tsx`（真装配多屏真实导航往返 + sim 回环，五用例实跑通过，覆盖 AC-19/AC-20 三样本/AC-21）。
- 范围：AC-19（注册角色行往返暂存）、AC-20（注册成功返回来源屏三样本）、AC-21（角色绑定失败不阻断）。
- 用例（真装配 Store → Comm(sim) → Navigator，跨 `DeviceRegister`/`RoleSelect` 两屏真实导航）：
  - `AC19_register_role_row_roundtrip_draft`：注册屏点角色行 → RoleSelect（注册暂存）→ 点「选择」选中 → 返回注册屏角色行回显角色名；期间角色绑定调用数 0。
  - `AC20_register_success_returns_to_switch_page`：从切换页进入注册 → 提交 → sim 应答 bind + set-default 成功 → 调用序列 bind → set-default → 当前屏为 DeviceSwitch 且列表含新设备（开关为开）。
  - `AC20_first_register_navigates_detail`：台账为空进入注册 → 提交成功 → 当前屏为 DeviceDetail。
  - `AC21_role_bind_failure_does_not_block_success`：表单已选角色 → sim 应答 bind + set-default 成功、bind 失败（角色）→ 镜像 `isDefault` 重排、返回来源屏、就地呈现 `device.register.role_fail`；未选角色样本 → 角色绑定调用数 0。
- 为什么单元测试抓不到：来源屏判定依赖真实导航栈、角色草稿经 `role` 分区真实读写、三调用序列跨 sim 通道回环，桩层拼不出该缝。
- 装配同构声明：真渲染两屏 + 真实 store（草稿不桩）+ sim 回环应答按统一响应体建模。

### IT-8 `DeviceInlineEditIT`（jest，移动端 sim 回环，20261117_device-switch-page 新增为 `DeviceEditIT`；**20261119_inline-edit 改写**——编辑页废止、承接方改为详情屏行级编辑）

- 测试类（20261119_inline-edit 改写落点）：`__tests__/it/DeviceInlineEditIT.test.tsx`（真装配多屏真实导航 + sim 回环；原 `DeviceEditIT.test.tsx` 随 F-8 废止删除，八条旧用例职责由本条与 F-9 单测承接）。
- 范围：AC-33（名称行级编辑三路径）、AC-34（唤醒词选中即存 / 取消零请求）、AC-35（角色即选即绑往返）。
- 用例（真装配 Store → Comm(sim) → Navigator，跨 `DeviceDetail`/`RoleSelect` 真实导航）：
  - `AC33_name_edit_save_updates_device`：点名称行编辑图标 → 弹层回显当前名 → 改名确认 → 恰一次 updateDevice（请求体仅 `device_name`）→ 返回详情信息卡回显新名称；空值样本 → 零调用 + `device.detail.edit.name_empty`。
  - `AC33_name_edit_failure_keeps_modal_and_mirror`：sim 应答 updateDevice 失败 → 弹层保留、就地提示、镜像不变。
  - `AC34_wake_word_pick_saves_immediately`：点唤醒词行编辑图标 → 清单弹层（sim wake-words 应答）→ 选中某词 → 恰一次 updateDevice（请求体仅 `wake_word`）→ 弹层关闭、详情回显新词文本；关闭弹层样本 → 零调用。
  - `AC35_role_pick_binds_and_returns`：点角色行编辑图标 → 角色选择屏（detail 模式）→ 点「选择」→ 恰一次 bindRole → 返回详情、角色行回显新角色名；bindRole 失败样本 → 停留选择屏、就地提示 `role.select.bind_fail`；取消样本 → 零调用、角色展示不变。
- 为什么单元测试抓不到：「选中即保存」的单字段调用序列、角色屏内绑定与返回时序、跨屏镜像刷新回显跨真实导航接续，桩层验不出。
- 装配同构声明：真渲染两屏 + 真实 store + sim 回环应答按统一响应体建模。

### IT-20 `DeviceMaintenanceIT`（jest，移动端 sim 真装配）——测试类 `__tests__/it/DeviceMaintenanceIT.test.tsx`（20261202 第二轮新增，待实现）

- 链路：详情屏维护交互编排 ↔ 三封装 ↔ sim 通道回环（S-4.1~S-4.3 应答样本按统一响应体登记）↔ sim 注入 `ota` 推送帧序列（机制层登记→分区写入真实装配）↔ 按钮态/文案/确认弹层呈现。
- 真实依赖：真实机制层装配（推送帧登记校验→`device` 分区 `upgrade` 字段组写入）+ 真实页面编排；仅服务端与设备为 sim 样本。
- 断言：①升级受理→进行态→success 推送→成功提示+标题刷新；②failed 推送→失败提示+按钮回弹；③触发失败五样本（offline/no_response/in_progress/rejected/网络）→回弹+就地提示+零进行态；④无新版禁用态+零调用；⑤恢复出厂确认弹层→确认恰一次调用→受理提示；取消零请求；reset_failed 推送→就地提示；⑥Wi-Fi「更换」零请求+占位提示；⑦渲染树断言（蓝牙名称行/卡头/硬件卡节点数 0）——断言 ≥15 条。
- 为什么单元测试抓不到：跨「页面编排↔api 封装↔机制层分区推送↔呈现」四单元的真实装配链，单测桩掉机制层后推送帧落分区与按钮态联动不可见。
- 装配同构声明：sim 通道以生产同构装配（推送帧走真实登记校验与分区写入路径），仅网络与设备为样本。

## 单元测试（AC 派生，按 AC 号就地）

- 入口分发、注册校验、注册调用、切换、解绑、错误语义、硬件展示各 AC 在 `DeviceApi.test.ts` / `DeviceNav.test.tsx` / `DeviceDetail.test.tsx` 内以 `AC<n>_` 前缀命名，可在仓库内 `grep` 定位。
- 界面结构类 AC（AC-2 两输入框一按钮、AC-7 三入口齐备、AC-8 注册新设备跳转、AC-12 零字面量）在 `DeviceRegister.test.tsx` / `DeviceDetail.test.tsx` + 静态扫描中派生。
- 唤醒词选择类 AC（20261118_wakenet-switch，**已回填 2026-11-19 实落**）：AC-29（`DeviceRegister.test.tsx`：AC-2 渲染树换代两输入框 + `device-register-wake-word` 选择行 + 默认预选你好小智 + 弹层选项往返 + bind 恒携带 `wn9l_nihaoxiaozhi_tts3`，重绑路径同携）、AC-30（`DeviceEdit.test.tsx` 回显 wakeWordText + 保存携 `wakeWord`；`DeviceEditIT.test.tsx` 真装配选词弹层编排 8/8——改选小爱同学保存携 wake_word / 选回默认词回默认）、AC-31（详情屏 `device-detail-wake-word` 展示 wakeWordText，未设置回退默认词文本）——device 域 80/80 绿，tsc 与 master 同集零新增。
- 跨组件归属：首页卡渲染与按压接线归 `moecat-home` 的 IT；我的页入口行渲染与按压接线归 `moecat-me` 的 IT（各按自身需求 ID 增量登记）。
- 20261108_device-rebind 增量：AC-13/AC-14 服务端 pytest（IT-4 服务端侧）；AC-15/AC-16 移动端单测在 `DeviceRegister.test.tsx` 增补（`AC15_`/`AC16_` 前缀：弹框出现与否 / 取消零请求 / force 重发序列）。

## 变更记录

- `TC-CHA-08`｜状态 `done`｜batchId `20261202_device-info-align-03`｜需求 `20261202_device-info-align` 第二轮（2026-12-03）｜变更项：新增 IP-20（设备维护交互链路）与 IT-20 `DeviceMaintenanceIT`（≥15 条断言，待实现回填）｜原因：F-CHA-09 第二轮（F-11/F-12 新交互 + 推送帧驱动口径，切分后契约归本组件 server 份 S-4）｜对端同步：`spec.md`（F-CHA-09）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-08）、`xiaozhi-esp32-server-api.md`（API-CHA-09 / S-4）；跨组件 `ota`（IP-20/IT-20）、`device-reset`（IP-1/IT-1）、`moecat-app`（机制层帧→分区 IT）。

- `TC-CHA-04`｜状态 `done`｜batchId `20261119_inline-edit-01`｜需求 `20261119_inline-edit`（2026-11-19）｜变更项：IT-8 由 `DeviceEditIT` 改写为 `DeviceInlineEditIT`（承接方 F-8 编辑页 → F-9 详情屏行级编辑；原 AC-26/27/28 用例随 F-8 废止删除，新用例覆盖 AC-33/34/35；测试类文件 `DeviceEditIT.test.tsx` 删除、新建 `DeviceInlineEditIT.test.tsx`）；IP-8 标题口径注记（编辑页角色草稿链路废止，注册屏角色草稿链路保留）｜原因：F-CHA-05（「编辑设备」按钮与编辑页废止、行级编辑取代，单字段立即保存引入新调用序列耦合点）｜对端同步：`spec.md`（F-CHA-05）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-04）、`data-model.md`（DM-CHA-04）、`loop-state.json`。
- `TC-CHA-02`｜状态 `done`｜需求 `20261117_device-switch-page`（2026-11-17）｜变更项：新增 IP-7（切换页开关链路）/ IP-8（注册/编辑角色草稿链路）、IT-6 `DeviceSwitchPageIT` / IT-7 `DeviceRegisterRoleIT` / IT-8 `DeviceEditIT`（测试类落点待 IMPLEMENT 阶段 B 实落回填）、IT-5 装配入口屏改 `DeviceSwitchScreen` 注记｜原因：F-7/F-8 新页面 + 注册成功流改版引入新跨单元耦合点（切换页编排 ↔ set-default ↔ 镜像重排；两屏角色草稿 ↔ RoleSelect 暂存 ↔ bindRole 编排）；跨组件对账 `xiaozhi-service` IP-17（其验屏交互与 api 封装、本组件验编排链与调用序列）｜对端同步：`spec.md`（F-CHA-01）、`design.md`（D-CHA-04）、`data-model.md`（DM-CHA-02）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-02）、`checklist.md` 本需求分节。
- `TC-CHA-01`｜状态 `done`｜需求 `20261108_device-rebind`（2026-11-08）｜变更项：新增 IP-5（跨账号重绑链路集成点）、IT-4 `DeviceRebindIT`（移动端 sim 回环四用例 + 服务端 pytest 两用例，测试类回填待 IMPLEMENT）、单元测试增量注记（AC-15/AC-16 落 `DeviceRegister.test.tsx`）｜原因：F-5 / AC-13~AC-16 引入新跨单元耦合点（注册屏 code 分支编排 ↔ api 层 code/force 透传 ↔ 服务端归属判定与抢绑）；CHK-1/CHK-2/DEC-1/DEC-2 已裁定（均采纳 AI 推荐）、契约冻结｜对端同步：`spec.md`（F-CHA-03）、`design.md`（D-CHA-01）、`data-model.md`（DM-CHA-01）、`xiaozhi-esp32-server-api.md`（API-CHA-01）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-01）。
- `TC-CHA-03`｜状态 `done`｜需求 `20261118_wakenet-switch`（2026-11-19）｜变更项：IT-4（编辑页）回填用例措辞更新（称呼→唤醒词）；单元测试区新增唤醒词选择类 AC-29/30/31 派生落点行｜原因：F-CHA-04（bot_name 链废止、下拉选词）｜对端同步：`spec.md`（F-CHA-04）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-03）、`data-model.md`（DM-CHA-03）；跨组件 `xiaozhi-service`（其 TC-CHA-06，IP-18 改写）。

## 20261121_ai-settings-relocate 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- IP-12 注册简化链路：注册屏两输入框 → bind → set-default → 返回来源屏（调用序列恰 2 步、无 wake_word/角色绑定）。
- IT-12（待 TASKS 派生测试类）：覆盖 AC-2（两输入框/无选择行）、AC-4（调序列）、AC-20（三来源返回）、AC-3/5（空校验/失败）。
- TC-CHA-03（20261121_ai-settings-relocate · 状态 `pending-sync`）· batchId `20261121_ai-settings-relocate-01`。缺口 0（本组件无服务新增待定项）。
