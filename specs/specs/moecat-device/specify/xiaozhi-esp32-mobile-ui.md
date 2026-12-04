# 移动端 UI 视觉规格：moecat-device

> 组件：`moecat-device`。子工程：`xiaozhi-esp32-mobile`。事实源：原型 `moe-catx-20261019/moecat-app/design/project/`（本期以 Web 冒烟为主验收路径）。
> 基线符合性：**通过**（同 `design.md` §5）。状态：**20261117_device-switch-page 增量落盘（CHK/DEC 待裁定 7a）**；既有批次已冻结交付。
> 本份只写本组件自有的注册屏 / 详情屏 / **切换设备页（20261117 新增）** / **编辑设备页（20261117 新增）**视觉与布局；首页设备管理卡、我的页设备入口行归 `moecat-home` / `moecat-me` 各自 UI 设计（本组件仅导出 `navigateToDeviceManagement()` 供其调用，CHK-6）。界面要素与 AC 在 `spec.md` F-1~F-8（AC 分散在各 F 下）；文案键与译文归 `device.*`（zh/en）；颜色一律取令牌键（零色值字面量）；与机制层 `device` 实时状态分区（battery/mood/online）严格分离。
> 本组件 mobile 侧**模块契约**（登记处 / `device/api.ts` / 导航 helper / 编排 / 错误语义）承载于本份 **§4 模块契约附录**——前端子工程不另出独立 `-api.md` 设计份（2026-11-07 用户裁定：mobile 属前端，只出 UI 设计份）。

## 1. 设备屏视觉规格

### 1.0 我的设备屏信息展示对齐原型（第二版 · 20261202_device-info-align 第二轮，UI-CHA-08 待裁定）

> 布局对账原型 `DeviceInfo.dc.html`：四块自上而下；本表为对 §1.2 详情屏的**第二版整体覆盖**（冲突处以本表为准：蓝牙名称行 / 「当前设备」卡头 / 硬件规格卡废止，OTA 卡渲染「立即升级」按钮，底部并列恢复出厂 + 解绑）。文案键落 `device.detail.*`（新增键见下），零色值 / 零文案字面量（AC-48）；颜色一律取令牌键。三接口与命令下发契约归本组件 server 份 S-4（S-4.1~S-4.3），固件帧契约归 `ota`（embedded2-api §5）与 `device-reset`（C-1），App 推送帧归 `moecat-app` 机制层旁路登记。

| 区块 | 视觉口径（原型对账） | 数据源 / 行为 | 回链 |
|---|---|---|---|
| ① 设备卡 | 圆形头像（`device.info.avatar` 登记资源）+ 名称（18px 粗）+ 在线徽标（在线绿 / 离线灰）+ 进度条（渐变填充，按百分比）+ 百分比文本 + 充电文本「充电中 / 未充电」（**不显示电池容量**，第二轮维持） | 名称取台账；在线/电量/充电取机制层 `device` 分区只读；电量非数值→未知态、条 0；无容量字样（CHK-5） | AC-42/AC-43 |
| ② OTA 卡 | 卡片（渐变描边）：下载图标 + 标题（有新版 →「发现新版本 v{latest}」；无新版 →「当前版本 v{version}」；查询失败/缺省未知态）+ 更新说明占位文本 + 「升级约 2 分钟，期间请保持设备通电」提示 + **「立即升级」渐变主按钮**（无新版禁用，AC-54） | 版本比对取本组件 server 份 S-4.1 查询（`getDeviceFirmware`）；升级触发走 F-11 / S-4.2；进行态与终态经机制层 `ota` 推送帧（`device` 分区 `upgrade` 字段组）驱动，见 F-11（AC-52/AC-53） | AC-45 / AC-52~AC-54 |
| ③ 信息卡 ×6 行（无卡头、无蓝牙名称行） | 行序固定：设备名称（行尾箭头图标，点击 → 名称编辑弹层复用 F-9）/ Wi-Fi 网络（值 + 行尾「更换」占位样式，点击零请求就地提示）/ 设备型号 / 固件版本 / 设备 ID / 开发者模式（值固定文案「自定义 AI 大模型」+ 行尾 ›，点击 → DevMode）；标签取 `subText`、值取 `text`、无值取 `hint` | 名称/ID 取台账；型号/固件取分区 `model`/`version`；Wi-Fi 无数据源→未知态不写死（CHK-2 维持）；**蓝牙名称行删除**（第二轮裁定「蓝牙名称这个不要」，键 `device.detail.info.btname` 随行退役） | AC-44 / AC-49 / AC-50 |
| ③′ 次要分组 | 唤醒词 / 角色 / 状态三行只读，视觉与信息卡分组区分（原型无此组，为既有功能保留位） | 展示口径 AC-31 / AC-32 不变；无编辑图标（20261121 口径维持） | AC-51 |
| ④ 底部按钮 | **并列两按钮**：「恢复出厂设置」（描边样式，点击 → 二次确认弹层，F-12）+「解绑设备」（描边 `err`、文字 `err`，既有 AC-9） | 恢复出厂走本组件 server 份 S-4.3（`factoryResetDevice`）；解绑沿用既有 | AC-46 / AC-55 |
| 顶部 | 外壳标题 + 返回 + 右上角「切换设备」按钮**保持现状**（第二轮裁定维持 CHK-4，不新增「+」图标） | 切换 → `navigateTo('DeviceSwitch')`（AC-10） | AC-47 |
| 废止块 | 原「硬件规格」卡（§1.2 F-4）渲染树节点数 0；「当前设备」卡头文本 0 | 型号 / 固件版本并入信息卡对应行，MCU / MAC 行随卡删除 | AC-49 |

- **第二轮新增文案键**（`device.detail.*` 域，zh/en 两译文）：`device.detail.ota.upgrade`（立即升级）、`device.detail.ota.upgrading`（升级中…）、`device.detail.ota.fail`（升级失败兜底提示）、`device.detail.ota.success`（升级成功提示）、`device.detail.factory_reset`（恢复出厂设置）、`device.detail.factory_reset_title`、`device.detail.factory_reset_message`（正文含「将清空设备上的所有配置（含 Wi-Fi 与账号绑定），设备将重启并进入配网模式」后果明示，7a 全按推荐裁定）、`device.detail.factory_reset_ok`（确认按钮）、`device.detail.factory_reset_issued`（已下发提示）、`device.detail.wifi.change_todo`（Wi-Fi 更换占位提示，7a 全按推荐裁定）；第一轮键集维持，其中 `device.detail.info.btname` 随蓝牙名称行删除退役。
- **新增资源登记**：无（头像 `device.info.avatar` 第一轮已登记）。
- **变更记录**：`20261202_device-info-align/UI-CHA-05`｜状态 `done`｜第一轮初稿（对端需求份 F-10 / AC-42~AC-48）。
- **裁定回写**：`20261202_device-info-align/UI-CHA-06`｜状态 `done`｜7a 全按推荐（CHK-2/4/5、DEC-2）。
- **用户纠偏回写**：`20261202_device-info-align/UI-CHA-07`｜状态 `done`｜batchId `-02`｜充电文本去容量。
- **第二轮改写**：`20261202_device-info-align/UI-CHA-08`｜状态 `pending-sync`｜batchId `20261202_device-info-align-03`｜方向：用户纠偏→界面设计（2026-12-03 四项裁定：顶部维持、真做升级/恢复出厂方案 A、信息卡全按原型收敛且删蓝牙名称行、充电文本维持无容量）｜变更项：本节整节改写为第二版（OTA 卡按钮化、信息卡六行 + 次要分组、底部并列两按钮、废止块、第二轮新增键集）｜对端：需求份 F-CHA-09（F-10 v2 / F-11 / F-12 / AC-44~46 改写 / AC-49~55）、跨组件 `ota`（F-CHA-01）、`device-reset`（F-CHA-01）、`moecat-app`（推送帧旁路登记）。

### 1.1 设备注册屏（DeviceRegister）

| 项 | 取值 / 口径 |
| --- | --- |
| 容器 | 根视图取 `bg`；内容区 `390×844`、安全区由 `react-native-safe-area-context` 处理 |
| 顶部栏 | **由框架统一外壳提供**（`moecat-app` 的 `ScreenShell`，见其 ui 份 §1.3.1 / §8 MC-2）：标题按注册项 `titleKey` 取用（键 `device.register.title`）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| 表单卡 | 卡片（底色 `card`、描边 `line`、圆角 `radius.lg`）：两行 `TextInput`——`device.register.name`（占位 `device.register.name_placeholder`）/ `device.register.id`（占位 `device.register.id_placeholder`）+ 一行唤醒词选择行（`device.register.wake_word` 标签 + 所选词文本，点击弹选择弹层；默认预选 `is_default` 项；20261118_wakenet-switch UI-CHA-03，原称呼输入框废止）；输入框底色 `panel`、边框 `line`、文字 `text`、占位 `hint`（AC-2） |
| 角色选择行 | 行按钮（〔20261117_device-switch-page〕新增）：标签 `device.register.role`（取 `subText`）+ 值（未设置取 `hint`、已选角色名取 `accent`）；点击 → `navigateToRoleSelect(id, 'register')` 进角色选择屏**注册暂存**模式（零绑定请求，xiaozhi-service mobile-ui §4.3.3），选中「选择」返回回显（AC-19）；草稿按输入中的设备 id 暂存、ID 变更随迁重键（design.md §2.4） |
| 错误提示 | 校验失败文本 `device.register.empty` / `device.register.fail`（内联于表单卡下方，取 `err`）；角色绑定失败 `device.register.role_fail`（〔20261117〕新增，AC-21 不阻断成功流，取 `err`） |
| 注册按钮 | 满宽、圆角 `radius.pill`、底色 `gradientPrimary`、文字取 `text`；`device.register.submit`；点击触发 `bindDevice`（成功后追加 `setDefaultDevice` 设为默认 →〔已选角色〕追加 `bindRole` → **返回来源屏**；首次注册跳详情）（AC-3/AC-4/AC-5/AC-20） |
| 重绑确认弹层 | 临时 Alert/Dialog（20261108_device-rebind，F-5）：标题 `device.register.rebind_title`（取 `text`）、正文 `device.register.rebind_message`（取 `subText`，明示「绑定后原账号将自动解绑」）；按钮「重新绑定」`device.register.rebind_ok`（主操作，携 force 重发 bind → 既有成功流）/「取消」`device.register.rebind_cancel`（关弹层停留注册屏、零请求）；仅 `bind` 失败且 `code==='DEVICE_BOUND_BY_OTHER'` 时弹出，其余失败照旧走错误提示行（AC-15/AC-16） |
| 底部导航 | 自绘 `MoeCatTabBar`（当前为「我的」选中，注册屏为 sub 栈内） |

### 1.2 设备详情屏（DeviceDetail）

| 项 | 取值 / 口径 |
| --- | --- |
| 容器 | 根视图取 `bg`；内容区 `390×844`、安全区处理 |
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（键 `device.detail.title`）、返回按钮统一走 `goBack()`；本屏内容区不自绘标题栏或返回控件〔`20261110_moecat-header` 变更记录〕 |
| 加载态 | 挂载后首次 `list` 拉取未完成（屏内本地加载门）：居中 `device.detail.loading`（取 `subText`）；〔2026-11-08 裁定〕镜像分区无 `loaded` 字段，加载/空态判定由屏内本地 UI 态承担 |
| 空态 | 列表空：居中 `device.detail.empty`（取 `subText`），按 F-1 回注册屏 |
| **默认设备信息卡** | 卡片（底色 `card`、描边 `line`、圆角 `radius.lg`）：标题 `device.detail.current` 取 `subText`；行序〔20261119_inline-edit〕＝名称 `device.detail.name` → ID `device.detail.id` → 唤醒词 `device.detail.wake_word`（展示所选词文本，未设置展示默认词文本，AC-31）→ **角色 `role.entry.label`（紧随唤醒词行，原独立卡口径废止）** → 状态 `device.detail.status`（取 `ok`/`hint`）；标签取 `subText`、值取 `text`（AC-6 / AC-32） |
| **不显示设备列表** | 页面内容区**无常驻设备列表节点**（多设备时也不逐台平铺，AC-6 / DEC-9 内核保留——设备列表移至 F-7 切换页） |
| **切换设备（右上角）** | 〔20261117_device-switch-page〕页面内容区右上角**小按钮**（描边 `line`、文字 `accent`、圆角 `radius.md`、内边距取 `space.sm`、文案 `device.detail.switch`；在本屏内容区自绘、不扩 `ScreenShell` 头部——DEC-12）→ `navigateTo('DeviceSwitch')` 跳转 F-7 切换页（AC-10）；原底部「切换设备」按钮与临时选择器弹层移除 |
| 行级编辑图标 ×3（20261119_inline-edit 新增） | 名称 / 唤醒词 / 角色三行行尾各一枚 SVG 编辑图标按钮（`react-native-svg` Path 绘制、取色 `accent`、命中区 ≥ 32×32、无障碍标签 `device.detail.edit.icon`）；ID / 状态行行尾无图标。点击路径见 §1.2.1 行级编辑弹层 |
| ~~「编辑设备」按钮~~ | 〔**20261119_inline-edit 废止**〕原信息卡下方「编辑设备」按钮（跳 F-8）移除——渲染树断言该按钮节点数 0（AC-7）；F-8 编辑页整体废止（§1.4） |
| 操作入口 | 信息卡下方纵向按钮组：①「注册新设备」`device.detail.add`（满宽、圆角 `radius.pill`、底色 `gradientPrimary`；详情态常驻入口 2026-11-18 裁定移除、空态兜底保留）→ `navigateTo('DeviceRegister')`（AC-8）；②「解绑设备」`device.detail.unbind`（描边 `err`、文字 `err`、底色半透明 `panel`、圆角 `radius.md`）→ 二次确认 `device.detail.unbind_confirm`（Alert/Dialog）→ `unbindDevice`（AC-9） |
| ~~硬件规格卡~~ | 〔**20261202 第二轮废止（UI-CHA-08 / F-4 废止）**〕原型无此卡；型号 / 固件版本并入 §1.0 第二版信息卡对应行（数据源口径不变），MCU / MAC 行随卡删除；渲染树断言该卡节点数 0（AC-49） |
| 刷新失败 | `device.detail.refresh_fail`（取 `err` / `subText`），不白屏（AC-12） |

#### 1.2.1 行级编辑弹层（20261119_inline-edit 新增，AC-33~AC-35）

| 项 | 取值 / 口径 |
| --- | --- |
| 名称编辑弹层 | Modal（遮罩取 `panel`、卡片取 `card`、描边 `line`、圆角 `radius.lg`）：标题 `device.detail.edit.name_title`（新增键，取 `text`）+ `TextInput` 回显当前名称（底色 `panel`、边框 `line`、文字 `text`）+ 取消 / 确认两按钮（复用 `device.detail.cancel` / `device.detail.confirm`；确认取 `accent` 底）；确认 → 名称 trim 非空校验（空值就地提示 `device.detail.edit.name_empty`，取 `err`）→ `updateDevice(id, {name})`（仅携 name）→ 成功关闭弹层 + 刷新镜像回显（AC-33）；失败弹层保留、就地提示 `device.detail.edit.fail` |
| 唤醒词选择弹层 | Modal 同注册屏选择弹层形态（标题复用 `device.register.wake_word.select`）：平铺服务端清单（`GET /xiaozhi/wake-words`）词文本，当前所选词取 `accent`；选中即 `updateDevice(id, {wakeWord})`（仅携 wakeWord）→ 成功关闭弹层 + 刷新镜像回显（AC-34）；失败就地提示；点遮罩 / 取消关闭 → 零请求 |
| 角色编辑入口 | 角色行编辑图标 → `navigateToRoleSelect(id, 'detail')` 进角色选择屏**即选即绑模式**（旁路登记 xiaozhi-service role 域）：屏内点某角色「选择」→ 恰一次 `bindRole` → 成功返回详情屏 + 刷新镜像回显新角色名（AC-35）；失败停留选择屏就地提示 `role.select.bind_fail`（role 域新增键）；外壳返回取消 → 零请求 |
| 行级失败提示 | 保存 / 绑定失败时就地呈现在对应弹层 / 行下方（取 `err`，AC-12 口径）；请求期间确认 / 选择控件禁用（防重复提交） |

### 1.3 设备切换页（DeviceSwitch，20261117_device-switch-page 新增）

| 项 | 取值 / 口径 |
| --- | --- |
| 容器 | 根视图取 `bg`；内容区 `390×844`、安全区处理 |
| 顶部栏 | **由框架统一外壳提供**（同上）：标题按注册项 `titleKey` 取用（键 `device.switch.title`〔新增〕）、返回按钮统一走 `goBack()`；本屏不自绘标题栏 |
| 加载态 | 聚焦刷新未完成：居中 `device.detail.loading`（复用，取 `subText`） |
| **注册新设备按钮** | 列表上方满宽按钮：文案 `device.detail.add`（复用）、圆角 `radius.pill`、底色 `gradientPrimary` → `navigateTo('DeviceRegister')`（AC-24） |
| **设备行 × N** | 平铺**全部**绑定设备（含当前默认项，不排除任何一台，AC-22）：卡片行（底色 `card`、描边 `line`、圆角 `radius.md`）——名称取 `text`、ID 取 `subText`、在线状态取 `ok`（在线）/ `hint`（离线）+ **开关**（RN `Switch` 视觉按令牌取色）：默认项开关为开且禁用、非默认项开关为关可拨动（AC-22） |
| 开关切换 | 拨动非默认项开关 → `setDefaultDevice` → 成功刷新镜像（该行开关变开、原默认行变关，AC-23）；失败开关回弹 + 就地提示（取 `err`，AC-25）；切换后新默认设备的 `state` 帧承接归 F-6（AC-17/AC-18） |
| 刷新失败 | `device.detail.refresh_fail`（复用，取 `err` / `subText`），不白屏（AC-12） |

### 1.4 编辑设备页（DeviceEdit）——〔20261119_inline-edit 废止〕

> **本节整节废止（2026-11-19 用户拍板「确认」）**：「编辑设备」按钮移除后编辑页失去唯一入口，`DeviceEdit` 屏 / 路由注册行 / 专属文案键（`device.edit.title`、`device.detail.edit.name`、`device.detail.edit.wake_word`、`device.detail.edit.save`、`device.detail.edit.saving`、`device.detail.edit_title`）/ `DeviceEdit.test.tsx` 整体删除；编辑职责由 §1.2.1 行级编辑弹层承接。以下表格保留作历史口径留痕。

〔历史口径留痕〕20261117_device-switch-page 新增；行为口径沿存量编辑弹层实现：

| 项 | 取值 / 口径 |
| --- | --- |
| 容器 | 根视图取 `bg`；内容区 `390×844`、安全区处理 |
| 顶部栏 | **由框架统一外壳提供**（同上）：标题键 `device.edit.title`〔新增〕、返回按钮统一走 `goBack()`；本屏不自绘标题栏 |
| 表单卡 | 卡片（底色 `card`、描边 `line`、圆角 `radius.lg`）：一行 `TextInput`（`device.detail.edit.name`，回填当前名称）+ 一行唤醒词选择行（`device.detail.edit.wake_word` 标签 + 所选词文本，回显当前所选词文本、点击弹选择弹层；20261118_wakenet-switch UI-CHA-03）；输入框底色 `panel`、边框 `line`、文字 `text`（AC-26） |
| 角色选择行 | 行按钮：标签 `role.entry.label`（键归 xiaozhi-service role 域）+ 值（草稿角色名取 `accent` / 未设置取 `hint`）；点击 → `navigateToRoleSelect(id, 'edit')` 进角色选择屏**编辑暂存**模式（零请求），选中返回回显（AC-28）；打开时草稿优先回填 |
| 错误提示 | `device.detail.edit.name_empty` / `device.detail.edit.fail`（取 `err`，就地呈现；角色绑定失败沿用 `device.detail.edit.fail` 通道，AC-27） |
| 操作按钮 | 「保存」`device.detail.edit.save`（底色 `accent`、圆角 `radius.md`；进行态 `device.detail.edit.saving`）→ 校验非空 → `updateDevice` →〔存在角色草稿〕追加 `bindRole` → 成功清草稿 + 刷新镜像 + `goBack()` 返回详情（AC-27）；「取消」`device.detail.cancel`（复用，描边 `line`）→ 零请求返回、丢草稿 |

## 2. 控件 → 字段 / AC 追溯

| 控件 | 文案键 | 回链 AC |
| --- | --- | --- |
| 注册屏标题 | `device.register.title` | AC-2 |
| 注册屏名称输入 | `device.register.name` / `device.register.name_placeholder` | AC-2/3 |
| 注册屏 ID 输入 | `device.register.id` / `device.register.id_placeholder` | AC-2/3 |
| 注册屏提交 | `device.register.submit` | AC-3/4/5 |
| 注册屏错误 | `device.register.empty` / `device.register.fail` | AC-3/5 |
| 注册屏重绑确认弹层 | `device.register.rebind_title` / `device.register.rebind_message` / `device.register.rebind_ok` / `device.register.rebind_cancel` | AC-15/AC-16 |
| 详情屏默认设备信息卡 | `device.detail.name` / `device.detail.id`（~~`device.detail.current`~~ 卡头键随 20261202 第二轮删卡头退役） | AC-6 / AC-49 |
| 详情屏唤醒词 / 状态行 | `device.detail.wake_word` / `device.detail.status` / `device.status.online` / `device.status.offline` | AC-6 / AC-31 |
| 详情屏右上角切换小按钮 | `device.detail.switch` | AC-7 / AC-10 |
| 详情屏编辑入口 | `device.detail.edit` | AC-7 |
| 详情屏注册 / 解绑入口 | `device.detail.add` / `device.detail.unbind` / `device.detail.unbind_confirm` | AC-7 / AC-8 / AC-9 |
| 注册屏角色选择行 | `device.register.role` | AC-19 |
| 注册屏角色绑定失败提示 | `device.register.role_fail` | AC-21 |
| 切换页外壳标题 / 注册入口 / 设备行 | `device.switch.title` / `device.detail.add` / `device.status.online`·`offline` | AC-22 / AC-24 |
| 编辑页外壳标题 / 表单 / 操作 | `device.edit.title` / `device.detail.edit.name`·`wake_word`·`save`·`saving`·`name_empty`·`fail` / `device.detail.cancel` | AC-26 / AC-27 / AC-28 |
| ~~切换按钮选择器弹层~~ | ~~`device.detail.switch_title` / `device.detail.switch_empty`~~ | 20261117 退役（弹层废止，键随实现移除） |
| ~~详情屏硬件规格~~ | ~~`device.detail.hardware` / `device.detail.model` / `device.detail.board` / `device.detail.firmware` / `device.detail.mac` / `device.detail.hardware_unknown`~~ | 20261202 第二轮随 F-4 废止（型号/固件版本行并入 §1.0 v2，键 `model`/`firmware` 保留复用；`hardware`/`board`/`mac`/`hardware_unknown` 随卡退役） |
| 详情屏立即升级（20261202 第二轮） | `device.detail.ota.upgrade` / `device.detail.ota.upgrading` / `device.detail.ota.fail` / `device.detail.ota.success` | AC-45 / AC-52 / AC-53 / AC-54 |
| 详情屏恢复出厂（20261202 第二轮） | `device.detail.factory_reset` / `device.detail.factory_reset_title` / `device.detail.factory_reset_message` / `device.detail.factory_reset_ok` / `device.detail.factory_reset_issued` | AC-46 / AC-55 |
| 详情屏 Wi-Fi 更换占位（20261202 第二轮） | `device.detail.wifi.change_todo` | AC-50 |
| 详情屏空/加载/失败 | `device.detail.empty` / `device.detail.loading` / `device.detail.refresh_fail` | AC-12 |

> 两屏均受主题令牌（零色值字面量）、资源注册、状态中心、文案单源约束（AC-12）；零上行请求字面量（统一经 `device/api.ts`，签名见 §4.3.1）；与机制层 `device` 实时状态分区严格分离（只读消费）；首页卡 / 我的入口行视觉归 `moecat-home` / `moecat-me`。

## 3. 页面变更记录

- 2026-11-07 新建本份，登记注册屏 / 详情屏视觉规格（首页卡 / 我的页入口行归 home/me，不在本份），回链 `spec.md` F-1~F-4 / AC-1~AC-12；颜色取令牌、文案取 `device.*`（zh/en）。
- 2026-11-07 用户裁定改版：详情屏**删除常驻设备列表与逐行「切换」按钮**，改为「只显示默认设备信息卡 + 三个操作入口（注册新设备 / 解绑 / 切换设备）+ 临时设备选择器弹层」；注册屏提交成功后追加 `setDefaultDevice` 设为默认；AC 编号按 F 内分散格式重编为 AC-1~AC-12（DEC-8 / DEC-9 / CHK-8~CHK-10）。
- 2026-11-07 用户裁定（前端不出独立 api 设计份）：mobile 侧模块契约（登记处 / `device/api.ts` 封装 / `navigateToDeviceManagement` / 编排 / 错误语义）自独立 `xiaozhi-esp32-mobile-api.md` **等价迁移**并入本份 §4 附录（契约内容与口径不变、仅落盘归位），独立份删除；对端引用同步改指 §4（`xiaozhi-esp32-server-api.md`）。
- 2026-11-07 实现前设计质疑拍板（服务端升级统一体）：§4.3.1 返回语义改为消费服务端统一响应体（`{ok,data}` / `{ok,code,message}`，服务端本期 handler 层改造）——api 层不再做 `{success}` 翻译；§4.5 重复绑定行同步；对端 `xiaozhi-esp32-server-api.md` S-1 改写（F-CHA-02 / D-CHA-02）。
- `UI-CHA-01`｜状态 `done`｜需求 `20261108_device-rebind`（2026-11-08）｜变更项：§1.1 注册屏新增「重绑确认弹层」行、§2 新增弹层文案键追溯行、§4.3.1 `DeviceApiResult` 增 `code?` + `bindDevice` 增可选 `force` 参、§4.4 注册编排补弹层分支、§4.5 新增跨账号占用 / 取消两行｜原因：新需求——bind 遇跨账号占用弹确认框、确认后携 force 重发；弹层文案四键落 `device.register.*` 域（`data-model.md` 键集）｜对端同步：`spec.md`（F-CHA-03）、`design.md`（D-CHA-01）、`data-model.md`（DM-CHA-01）、`xiaozhi-esp32-server-api.md`（API-CHA-01）、`integration-test.md`（TC-CHA-01）。
- `UI-CHA-02`｜状态 `done`｜需求 `20261117_device-switch-page`（2026-11-17）｜变更项：§1.1 注册屏表单卡三输入框 + 新增「角色选择行」/「角色绑定失败提示」行、注册按钮成功流改返回来源屏；§1.2 详情屏改「右上角切换小按钮 + 编辑/注册/解绑三入口」、角色展示行与称呼/状态行补记、删除选择器弹层行；新增 §1.3 设备切换页 / §1.4 编辑设备页两节；§2 追溯表重排（弹层键标注退役）；§4.2.3 屏接线 +2 行；§4.3.1 增 `updateDevice`；§4.4 编排第 3/5 条改写 + 新增第 8/9 条；§4.5 错误语义更新｜原因：用户三条需求 + 角色屏改版指令；右上角自绘不扩外壳（DEC-12）、注册成功返回来源屏（DEC-13）、编辑页面化（DEC-14）、注册角色行复用暂存模式（DEC-15）｜对端同步：`spec.md`（F-CHA-01）、`design.md`（D-CHA-01）、`data-model.md`（DM-CHA-01）、`integration-test.md`（TC-CHA-01）、`checklist.md` 本需求分节；跨组件 `xiaozhi-service`（其 F-CHA-01 / MOB-CHA-02）。
- `UI-CHA-03`｜状态 `done`｜需求 `20261118_wakenet-switch`（2026-11-19）｜变更项：§1.1 注册屏表单卡改「两输入框 + 唤醒词选择行」、§1.2 详情信息卡称呼行改唤醒词行、§1.4 编辑页改「名称输入框 + 唤醒词选择行」；§2 追溯表两行键更新；§4.3.1 `bindDevice` 第 4 参 `botName` → `wakeWord`、`updateDevice` patch `botName` → `wakeWord`、新增 `getWakeWords()`；§4.5 编辑失败语义措辞更新｜原因：bot_name 称呼链废止、改服务端固化 WakeNet 词集下拉选择（数据源＝`GET /xiaozhi/wake-words`，端上零硬编码词表；默认预选你好小智）｜对端同步：`spec.md`（F-CHA-04）、`design.md`（D-CHA-05）、`data-model.md`（DM-CHA-03）、`integration-test.md`（TC-CHA-03）；跨组件 `xiaozhi-service`（其 F-CHA-03）。
- `UI-CHA-04`｜状态 `done`｜batchId `20261119_inline-edit-01`｜需求 `20261119_inline-edit`（2026-11-19）｜变更项：§1.2 详情屏改写（信息卡行序加角色行紧随唤醒词、三行行级编辑图标、原「编辑设备」按钮标注废止）、新增 §1.2.1 行级编辑弹层（名称输入弹层 / 唤醒词选择弹层 / 角色即选即绑入口）、§1.4 编辑设备页整节废止、§4.2.3 路由注册表移除 `DeviceEdit` 行｜原因：用户 2026-11-19「不要编辑设备按钮、角色放唤醒词后、三行加编辑图标单项修改立即保存」；单页行级编辑取代独立编辑页｜对端同步：`spec.md`（F-CHA-05）、`data-model.md`（DM-CHA-04）、`integration-test.md`（TC-CHA-04）、`loop-state.json`；跨组件旁路登记 `xiaozhi-service` role 域（`detail` 模式 + `role.select.bind_fail` 键）。
- `UI-CHA-08`｜状态 `done`｜batchId `20261202_device-info-align-03`｜需求 `20261202_device-info-align` 第二轮（2026-12-03）｜变更项：§1.0 整节改写第二版（OTA 卡渲染「立即升级」按钮、信息卡六行删蓝牙名称行删卡头、次要分组、底部并列恢复出厂 + 解绑、废止硬件规格卡）、§1.2 硬件卡行标注废止、§2 追溯表退役/新增键行、§4.3.1 新增三封装签名、§4.4 编排 +2 条、§4.5 错误语义 +5 行｜原因：用户四项裁定（顶部维持 / 真做升级与恢复出厂方案 A / 信息卡全按原型收敛删蓝牙名称行 / 充电文本维持无容量）+ 切分确认（CHK-1 推送帧裁定：终态经机制层 `ota` 推送帧驱动）｜对端同步：`spec.md`（F-CHA-09）、`data-model.md`（DM-CHA-01）、`xiaozhi-esp32-server-api.md`（API-CHA-09 / S-4）、跨组件 `ota`（F-CHA-01）、`device-reset`（F-CHA-01）、`moecat-app`（推送帧旁路登记）。

## 4. 模块契约附录（mobile 侧登记处与模块签名）

> 本附录只管 **mobile 侧**模块契约：不新增任何机制契约——通信 / 状态 / 导航 / 令牌 / 资源 / 文案的对外契约**单点**在 `specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-api.md`（API-1/2/4/5/8/11，已冻结），本附录只引用不复制。
> 本组件对接的服务端契约在 `xiaozhi-esp32-server-api.md`（按子工程分份）；服务端接口（`/xiaozhi/device/{bind,list,set-default,unbind}`）已由 xiaozhi-esp32-server 提供，本期不新增服务端接口，只移动端对接。
> 本附录定义本组件**登记处契约**（镜像分区 / 文案 / 屏接线）+ 本组件对页面暴露的模块签名（`device/api.ts` 封装、`navigateToDeviceManagement`）。
> 契约状态：**已冻结**（20261108_device-rebind 增量已裁定；20261107 批次已冻结交付）。

### 4.1 契约边界

| 边界 | 口径 |
| --- | --- |
| 复用机制层（只引用） | `request`/`getComm`（API-1）、`registerSlice`/`useStore`（API-2）、`MOECAT_SCREENS`/`navigateTo`（API-4）、`tokens`/`asset()`（API-5）、`t()`/`useText()`（API-11）——落点全在 `specs/specs/moecat-app` 交付的 `src/moecat/{comm,store,nav,theme,assets,i18n}` |
| 本组件登记处（本附录定义） | `devices` 镜像分区注册 def（§4.2.1）、文案键集 `device.*` 域（§4.2.2）、`nav/registry.ts` 的 `DeviceRegister`/`DeviceDetail` 两行（§4.2.3） |
| 本组件对页面暴露（本附录定义） | `device/api.ts` 的 `bindDevice`/`listDevices`/`setDefaultDevice`/`unbindDevice`（§4.3.1）——供本组件注册屏 / 详情屏消费；`device/nav.ts` 的 `navigateToDeviceManagement`（§4.3.2）——**导出供 `moecat-home` / `moecat-me` 的外部入口调用** |
| 不属本契约（入口 UI 归各自组件） | 首页设备管理卡（归 `moecat-home` 的 `EntryCards`）、我的页设备入口行（归 `moecat-me` 的 Me 屏）的视觉与按压接线——本组件只提供分发 helper，不重复定义（CHK-6 / DEC-7） |
| 页面禁止 | 页面不直写 `comm.request`（统一经 `device/api.ts`）、不触碰通道对象、**不写**机制层 `device` 实时状态分区（battery/mood/online 归 moecat-app 通信；本组件仅只读硬件字段）、零 `fetch` 字面量（AC-12 落地为本组件 INV-1） |
| 不属本契约 | `moecat-pairing` 的 `DeviceInfo` 屏不复用（DEC-2：硬件规格展示由本组件详情屏自建）；设备实时状态写入（归 `moecat-app` 的 `device` 分区，WS 推送） |
| 详情屏呈现（本附录约束） | `DeviceDetail` **只渲染 `isDefault` 项**、不渲染常驻设备列表；切换走临时选择器弹层（DEC-9），不是页面列表点击 |

### 4.2 登记处契约

#### 4.2.1 分区注册（机制层 API-2 增量）

```ts
// src/moecat/device/store.ts
export function registerDevicesSlice(): void;
// 内部：registerSlice({ id: 'devices', initial: { list: [], currentId: null },
//                      merge: 浅合并, persist: 'custom', owner: '20261107_device_manage' })
// 〔2026-11-08 用户裁定〕无 loaded 字段：真相同步为首页挂载 / 入口分发每次主动拉取
```

- `devices` 为**服务端列表的本地镜像**（非真相）；`currentId` 由 `list` 中 `isDefault===true` 项推导；真相以服务端 `list` 响应为准（进入详情实时刷新）。
- `persist:'custom'` 仅作离线镜像缓存（key `moecat.devices.cache.v1`）；AsyncStorage 不可用降级内存态（不抛错、不白屏）。
- `list` 中恒有且仅有一项 `isDefault===true`（服务端 `set-default` / `bind` 语义保证）；重复调用 `registerDevicesSlice` 报错（机制层分区口径）。

#### 4.2.2 文案登记（机制层 API-11 增量）

`device.*` 域键集清单见 `data-model.md` §文案键集（含 `device.detail.switch_title` / `switch_empty` 选择器键）；`i18n/schema.ts` 追加键集声明（零文案字面量）、`locales/zh.ts` 与 `locales/en.ts` 追加译文（语种范围 zh + en）。其中 `device.entry` 为**共享键**，供 `moecat-home` / `moecat-me` 的入口 UI 引用（键定义在本组件，UI 落点在各自组件）。

#### 4.2.3 屏组件接线（机制层 API-4 增量）

| 屏 | 登记变更 | 口径 |
| --- | --- | --- |
| `DeviceRegister` | 新增行 | `kind:'sub'` / `tab:'me'` / owner `20261107_device_manage` / `component: DeviceRegisterScreen` |
| `DeviceDetail` | 新增行 | `kind:'sub'` / `tab:'me'` / owner `20261107_device_manage` / `component: DeviceDetailScreen` |
| `DeviceSwitch` | 新增行（20261117_device-switch-page） | `kind:'sub'` / `tab:'me'` / owner `moecat-device` / `titleKey: 'device.switch.title'` / `component: DeviceSwitchScreen` |
| ~~`DeviceEdit`~~ | 〔**20261119_inline-edit 移除**〕原 20261117_device-switch-page 新增行随编辑页废止整体删除（屏组件 / import / 屏 ID 类型成员 / 注册行一并移除，路由注册表无 `DeviceEdit` 节点——AC-7 断言） |

> `Me` 主屏的 `component` 接线归 `moecat-me`（其已冻结契约），本组件不改 `Me` 行。

### 4.3 本组件模块契约

#### 4.3.1 设备接口封装（`device/api.ts`，API-1 出口）

```ts
// 统一返回语义（服务端统一响应体 {ok,data}/{ok,code,message} 直消费——F-CHA-02；
// 20261108_device-rebind：失败透传服务端 code，供页面按 code 分支——F-5 弹框判据）
export interface DeviceApiResult<T = unknown> { ok: boolean; code?: string; data?: T; message?: string }
export function bindDevice(deviceId: string, deviceName: string, force?: boolean, wakeWord?: string): Promise<DeviceApiResult<DeviceRecord>>;
export function listDevices(): Promise<DeviceApiResult<DeviceRecord[]>>;
export function setDefaultDevice(deviceId: string): Promise<DeviceApiResult>;
export function unbindDevice(deviceId: string): Promise<DeviceApiResult>;
export function updateDevice(deviceId: string, patch: { name: string; wakeWord: string }): Promise<DeviceApiResult>;
export function getWakeWords(): Promise<DeviceApiResult<{ wakeWords: Array<{ model: string; text: string; isDefault: boolean }> }>>;
// 〔20261202 第二轮（UI-CHA-08 / F-11/F-12）新增三封装——契约归本组件 server 份 S-4.1~S-4.3〕
export function getDeviceFirmware(deviceId: string): Promise<DeviceApiResult<{
  current_version: string | null; latest_version: string | null; has_update: boolean;
  upgrade_status: 'idle' | 'triggered' | 'downloading' | 'verifying' | 'writing' | 'rebooting' | 'success' | 'failed';
}>>;
export function triggerDeviceUpgrade(deviceId: string): Promise<DeviceApiResult<{ status: 'triggered' }>>;
export function factoryResetDevice(deviceId: string): Promise<DeviceApiResult<{ status: 'issued' }>>;
// 〔20261117_device-switch-page 补记〕updateDevice 为存量既有封装（2026-11-17 as-built 反查，
// 编辑保存链使用；契约形状以实现为准；bindDevice 第 4 参 wakeWord 为（20261118_wakenet-switch：botName → wakeWord）
// 20261116_role-prompt MOB-CHA-01 增量（零填不发送该键）。
```

| 项 | 约定 |
| --- | --- |
| 出口 | 经 `comm.request`（API-1）调用 `/xiaozhi/device/{bind,list,set-default,unbind}`；Bearer token 由机制层自动注入 |
| 返回语义 | 服务端统一响应体（本期改造）`{ok:false,message}` → `{ok:false,message}` 就地透传；失败响应携带 `code` 时透传至 `DeviceApiResult.code`（20261108_device-rebind：`DEVICE_BOUND_BY_OTHER` 为 F-5 弹框判据，页面编排层消费）；网络/解析异常 → `{ok:false,message:'网络异常，请重试'}`（无 code）；**永不 reject**（机制层 AC-41 同口径） |
| `bindDevice` 的 `force` 参 | 缺省 `undefined`（请求体不携带 force 字段）；页面重绑确认后传 `true`（请求体携带 `force:true`）；api 层不感知弹层场景 |
| 真相 | 接口只读写服务端；移动端不缓存为真相，`listDevices` 结果写 `devices` 镜像分区 |
| `setDefaultDevice` 双用途 | ① `bind` 成功后追加调用使新设备成为默认（DEC-8）；② 切换设备选择器选中后调用（DEC-9）。两处均由本组件页面编排，api 层不感知场景 |
| 覆盖 AC | AC-4、AC-5、AC-6、AC-9、AC-10、AC-12、AC-15、AC-16 |

#### 4.3.2 入口分发 helper（`device/nav.ts`，对外导出）

```ts
export function navigateToDeviceManagement(): void;
// 每次先 listDevices() 拉取服务端真相（2026-11-08 用户裁定，无 loaded 门控）；
// 拉取后 list 空 → navigateTo('DeviceRegister')；否则 → navigateTo('DeviceDetail')
```

| 项 | 约定 |
| --- | --- |
| 边界 | 只经 `navigateTo`（API-4），不新建屏（DEC-3）；**导出供 `moecat-home` / `moecat-me` 的入口按压处理器调用**（CHK-6 / DEC-7），本组件不渲染入口 UI |
| 覆盖 AC | AC-1 |

### 4.4 编排（跨模块顺序）

1. **装配**：应用装配处 → `registerDevicesSlice()`（§4.2.1）→ 屏接线（§4.2.3）→ 预热镜像（读 AsyncStorage 缓存，仅离线展示）。
2. **入口按压**：`moecat-home` 首页卡 / `moecat-me` 我的页入口行的按压处理器 → 调用 `navigateToDeviceManagement()`（§4.3.2）→ 按镜像分发（IP-3）。
3. **注册**：`DeviceRegister` → 非空校验 → `bindDevice`（§4.3.1）→ **成功追加 `setDefaultDevice(newId)`（DEC-8）** →〔表单已选角色〕**追加 `bindRole(newId, draftRoleId)`**（20261117，xiaozhi-service 封装；失败不阻断成功流，AC-21）→ 写镜像（`isDefault` 重排）+ **`goBack()` 返回来源屏；注册前台账为空 → `navigateTo('DeviceDetail')`**（DEC-13，AC-20）；失败就地提示 `message`、**不追加** set-default。〔20261108_device-rebind〕失败且 `code==='DEVICE_BOUND_BY_OTHER'` → 弹重绑确认弹层 →「重新绑定」→ `bindDevice(id, name, true)` 重发 → 成功走既有成功流；「取消」→ 关弹层停留、零请求（F-5 / AC-15、AC-16）。〔20261117〕原「跳详情 + 角色引导」废止。
4. **详情**：`DeviceDetail` 聚焦（useFocusEffect）→ `listDevices()` 刷新镜像 → **只取 `isDefault` 项**渲染信息卡 / 角色展示行 / 硬件规格（只读 `device` 分区）；不渲染常驻列表。
5. **切换**（20261117 改写）：点右上角「切换设备」→ `navigateTo('DeviceSwitch')` → 切换页聚焦刷新镜像 → 平铺全部设备（默认项开关开且禁用）→ 拨动非默认项开关 → `setDefaultDevice` → 成功刷新镜像（`isDefault` 重排、开关状态刷新，AC-23）/ 失败开关回弹 + 就地提示（AC-25）；新默认设备 `state` 帧承接归 F-6。
6. **解绑**：点「解绑设备」→ 二次确认 → `unbindDevice` → 刷新镜像（解绑默认设备按服务端顺延结果重定默认）。
7. **导航**：注册/详情/切换页/编辑页经 `navigateTo` 进出（分区单例状态保持）。
8. **编辑**（20261117 新增）：点「编辑设备」→ `navigateTo('DeviceEdit')` → 以当前默认设备现状值回填（角色草稿优先）→（可选）角色行 → `navigateToRoleSelect(id, 'edit')` 暂存返回回显 → 点「保存」：名称校验 → `updateDevice` →〔存在草稿〕追加 `bindRole` → 成功清草稿 + 刷新镜像 + `goBack()` 返回详情（AC-27）；角色绑定失败停留本页就地提示；取消/返回零请求、`clearRoleDraft`（AC-28）。
9. **注册页角色行**（20261117 新增）：点角色行 → `navigateToRoleSelect(id, 'register')`（id = 当前输入中的设备 id）→ 角色选择屏「注册暂存」模式选中仅写草稿 → 返回注册屏回显；ID 输入变更时草稿随迁重键（AC-19）。
10. **立即升级**（20261202 第二轮新增，F-11）：详情屏聚焦刷新时并行 `getDeviceFirmware(id)`（S-4.1）驱动 OTA 卡标题与按钮可用态；点「立即升级」→ `triggerDeviceUpgrade(id)`（S-4.2）→ 受理后按钮进行态 + 订阅机制层 `device` 分区 `upgrade` 字段组（`ota` 推送帧写入）至终态 → success：成功提示 + 重查刷新标题；failed：失败提示 + 按钮回弹；推送超时兜底 10 分钟（7a 采纳）；失败码就地提示、零镜像副作用（AC-52/AC-53/AC-54）。
11. **恢复出厂**（20261202 第二轮新增，F-12）：点「恢复出厂设置」→ 二次确认弹层（后果明示）→ `factoryResetDevice(id)`（S-4.3）→ 受理就地提示已下发；设备随后离线属预期、不做失败提示；取消零请求（AC-55）。

### 4.5 错误语义与依赖缺口

| 情形 | 行为 | 可观测证据 |
| --- | --- | --- |
| 名称/ID 为空（含全空白） | 不调用接口，就地提示 `device.register.empty` | AC-3 |
| `bind` 成功 | 追加 `set-default`、新设备恒为默认、跳详情 | AC-4 |
| device_id 重复绑定 | 服务端统一体 `{ok:false,message:'该设备ID已被绑定…'}` → `{ok:false,message}` 就地提示，镜像不变、**不追加** set-default | AC-5 |
| device_id 被其它账号占用（20261108_device-rebind） | 失败体 `code='DEVICE_BOUND_BY_OTHER'` → 弹重绑确认弹层（标题/正文/两按钮）；确认 → 携 `force:true` 重发 bind → 成功走既有成功流；取消 → 停留注册屏、零请求、镜像不变 | AC-15/AC-16 |
| device_id 被当前用户自己占用 | 失败体无 `DEVICE_BOUND_BY_OTHER` code（服务端文案「该设备已绑定在当前账号下」，CHK-1 已裁定维持拒绝）→ 不弹重绑框、就地提示 message | AC-15 |
| 网络/解析异常 | `{ok:false,message:'网络异常，请重试'}`，镜像不变、不白屏 | AC-12 |
| `registerDevicesSlice` 重复调用 | 报错（fail fast，机制层分区口径） | 测试断言 |
| 解绑默认设备 | 服务端自动顺延下一个为默认；移动端按 `list` 返回刷新镜像（新 currentId） | AC-9 |
| ~~切换目标无其他设备~~ | ~~选择器显示 `device.detail.switch_empty`，不调接口~~ | 20261117 退役（弹层废止；切换页平铺全部设备、不存在该空态） |
| 机制层 `device` 分区无硬件字段 | 详情屏硬件规格卡显示 `device.detail.hardware_unknown`，不白屏；字段齐备性属 CHK-5 已裁定（分区扩展四字段） | AC-11 |
| 切换页开关切换失败（20261117） | 开关状态不变（回弹）、镜像不变、就地提示失败文案、不白屏 | AC-25 |
| 注册成功但角色绑定失败（20261117） | 注册成功流不阻断（镜像重排、返回来源屏），就地提示 `device.register.role_fail`；未选角色零角色绑定调用 | AC-21 |
| 编辑保存角色绑定失败（20261117） | 名称/唤醒词已在服务端生效、停留编辑页就地提示 `device.detail.edit.fail`、不回滚名称 | AC-27 |
| 编辑名称为空 | 不调用接口，就地提示 `device.detail.edit.name_empty` | AC-27 |
| 立即升级失败（20261202 第二轮） | `DEVICE_OFFLINE` / `DEVICE_NO_RESPONSE` / `UPGRADE_IN_PROGRESS` / `DEVICE_REJECTED` / 网络异常 → 按钮回弹、就地提示对应文案（服务端 message 或兜底键 `device.detail.ota.fail`）、镜像不变、不进入进行态 | AC-53 |
| 升级终态 failed（20261202 第二轮） | `ota` 推送帧 `status=failed` → 就地提示、按钮恢复可点、版本标题不变 | AC-52 |
| 升级推送超时（20261202 第二轮，7a 采纳 10 分钟兜底） | 受理后 10 分钟无终态推送 → 解除进行态、就地提示「升级状态未知」 | AC-52 |
| 恢复出厂失败（20261202 第二轮） | `DEVICE_OFFLINE` / `DEVICE_NO_RESPONSE` / `DEVICE_RESET_FAILED` / 网络异常 → 就地提示、弹层关闭、镜像不变 | AC-55 |
| Wi-Fi「更换」点击（20261202 第二轮） | 零网络请求、就地占位提示 `device.detail.wifi.change_todo`、不跳屏 | AC-50 |

## 20261121_ai-settings-relocate UI 增量（SPEC 步骤 4 · CHK 待裁定）

- UI-CHA-03：注册屏 UI 删除"唤醒词选择行"与"角色选择行"两行及其选择弹层，仅留名称/ID 输入框与注册按钮；相关文案键从 `device.register.*` 与 locales 删除。角色/唤醒词的展示与编辑入口若需在详情屏同步移除，由 CHK-9 裁定。关联 AC-2。
