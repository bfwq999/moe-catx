# moecat-device · 数据模型（data-model.md）

> 组件：moecat-device；需求 ID：20261107_device_manage；状态：设计中。

## TBL-1 `devices` 状态分区（本地镜像，非真相）

| 字段 | 类型 | 说明 | 初始值 |
| --- | --- | --- | --- |
| `list` | `DeviceRecord[]` | 服务端设备列表的本地镜像 | `[]` |
| `currentId` | `string \| null` | 当前设备 ID（镜像中 `isDefault===true` 的项）；推导值 | `null` |

> 〔2026-11-08 用户裁定〕原 `loaded`（是否已从服务端拉取过列表）字段**移除**：真相同步不做门控——首页挂载与入口分发**每次**主动 `GET /xiaozhi/device/list` 拉取并覆盖镜像；离线缓存仅作离线展示 fallback，不再承担「冷启动零请求分发判据」职责。

`DeviceRecord`（绑定台账镜像，来自 `list` 响应）：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `id` | `string` | 服务端 `device_id`（全局唯一，主键） |
| `name` | `string` | 服务端 `device_name` |
| `isDefault` | `boolean` | 服务端 `is_default` |
| `status` | `'online' \| 'offline'` | 服务端实时推导在线态（2026-11-14 用户报告增量补记：详情/切换行状态字着色依此） |
| `wakeWord?` | `string` | 服务端 `wake_word`（所选唤醒词模型名；20261118_wakenet-switch，未设置缺省＝默认词） |
| `wakeWordText?` | `string` | 服务端 `wake_word_text`（词展示文本，随 `list` 回显） |
| `roleId?` | `number` | 服务端 `role_id`（20261117 修复补记：详情角色行数据源；真相随 `list` 返回） |

> 〔20261117_device-switch-page 补记〕上三行为存量实现已携带字段（as-built 反查），原表仅记 id/name/isDefault 属滞后，本增量对齐；服务端契约零变更。

- 分区 id：`devices`；`owner: 'moecat-device'`；`persist: 'custom'`（仅作**离线镜像缓存**，key `moecat.devices.cache.v1`；真相以服务端 `list` 为准，进入详情实时刷新）。
- 读 / 写 / 订阅经 `moecat-app` 的 `store`（API-2）。
- **默认设备单点**：`list` 中恒有且仅有一项 `isDefault===true`（服务端 `set-default` 语义保证）；详情屏信息卡**只取该项**渲染（AC-6），不逐台平铺。
- **临时设备选择器（弹层）**：切换设备入口弹出的选择器读本分区 `list`、排除 `isDefault` 项后供选；它是**临时弹层**而非常驻页面列表（DEC-9），不新增分区、不持久化选中态。
- **硬件规格不在本分区**：型号/MCU/固件/MAC 来自设备实时连接，归机制层 `device` 实时状态分区（详见下文）。

## 硬件规格字段（来自机制层 `device` 实时状态分区，本组件只读）

| 字段 | 说明 | 来源 |
| --- | --- | --- |
| `model` | 设备型号 | 设备连接上报，WS 推送至机制层 `device` 分区 |
| `board` | MCU / 开发板 | 同上 |
| `version` | 固件版本 | 同上 |
| `mac` | MAC 地址 | 同上 |

- 本组件在 `DeviceDetail` 展示上述字段（AC-11），**只读消费**机制层分区，不获取/不存储。
- **硬件规格字段（CHK-5，已裁定）**：机制层 `device` 实时状态分区扩展携带 model/board/version/mac 四字段（随设备连接上报、WS 推送写入）；本组件只读消费，`t_devices` 台账与服务端契约零变更、无迁移。

## 服务端字段映射（事实源：xiaozhi-esp32-server/core/user/models.Device）

| 服务端字段 | 移动端 DeviceRecord 字段 | 说明 |
| --- | --- | --- |
| `device_id` | `id` | 全局唯一 |
| `device_name` | `name` |  |
| `is_default` | `isDefault` | 当前设备标记 |
| `created_at` | （本期不展示，可缓存） | 绑定时间 |
| `wake_word` | `wakeWord` | 所选唤醒词模型名（枚举＝服务端固化清单；20261118_wakenet-switch） |
| `wake_word_text` | `wakeWordText` | 词展示文本（回显用） |

> 服务端 `bind` 仅在用户尚无默认设备时自动设默认；移动端按 DEC-8 在 `bind` 成功后追加 `set-default`，使新设备恒为默认。

## 屏幕注册（导航注册表 MOECAT_SCREENS，单点真源）

| 屏 id | title | kind | tab | owner | component |
| --- | --- | --- | --- | --- | --- |
| `DeviceRegister` | 设备注册 | sub | me | moecat-device | `DeviceRegisterScreen` |
| `DeviceDetail` | 设备详情 | sub | me | moecat-device | `DeviceDetailScreen` |
| `DeviceSwitch` | 切换设备 | sub | me | moecat-device | `DeviceSwitchScreen`（20261117 新增行） |
| `DeviceEdit` | 编辑设备 | sub | me | moecat-device | `DeviceEditScreen`（20261117 新增行） |

- 既有 `DeviceInfo`（moecat-pairing 硬件信息屏）不复用（DEC-2：本组件自建硬件规格展示）。
- 新增两屏 `titleKey` 落 `device.*` 域（`device.switch.title` / `device.edit.title`，见文案键集），不经 `nav.title.*`（避免触碰机制层键集）。
- 首页设备管理卡（归 `moecat-home` 的 `EntryCards`）与我的页设备入口行（归 `moecat-me` 的 Me 屏）的视觉与布局不在本组件；本组件只导出 `navigateToDeviceManagement()` 供其调用（CHK-6）。

## 文案键集（i18n，零字面量）

新增 `device.*` 域（`device/i18n-entries.ts` 声明，`zh.ts` / `en.ts` 全量必填，`schema.ts` 引入 `DEVICE_TEXT_KEYS`）：

| 键 | 含义 |
| --- | --- |
| `device.entry` | 设备管理（首页卡 / 我的入口行共用键；入口 UI 归 moecat-home / moecat-me，本组件提供键集供其引用） |
| `device.add` | 添加设备（首页顶部设备快捷入口空态文案；spec §依赖缺口登记 CHK-7 口径——键由本组件单点定义、home 跨域引用；实现期补登记 2026-11-08） |
| `device.register.title` | 设备注册 |
| `device.register.name` | 设备名称 |
| `device.register.id` | 设备 ID |
| `device.register.name_placeholder` | 请输入设备名称 |
| `device.register.id_placeholder` | 请输入设备 ID |
| `device.register.submit` | 注册 |
| `device.register.empty` | 请填写设备名称和 ID |
| `device.register.fail` | 注册失败：{msg}（服务端 message 内联） |
| `device.register.rebind_title` | 该设备已被其它账号绑定（F-5 重绑确认弹层标题；20261108_device-rebind） |
| `device.register.rebind_message` | 是否重新绑定？绑定后原账号将自动解绑（F-5 重绑确认弹层正文；20261108_device-rebind） |
| `device.register.rebind_ok` | 重新绑定（F-5 确认按钮；携 force 重发 bind） |
| `device.register.rebind_cancel` | 取消（F-5 取消按钮；关弹层停留注册屏） |
| `device.detail.title` | 设备详情 |
| `device.detail.name` | 名称 |
| `device.detail.id` | ID |
| `device.detail.current` | 当前设备 |
| `device.detail.add` | 注册新设备 |
| `device.detail.unbind` | 解绑设备 |
| `device.detail.unbind_confirm` | 确定解绑该设备？ |
| `device.detail.cancel` | 取消（解绑确认 / 切换选择器弹层按钮键；实现期回补 2026-11-08） |
| `device.detail.confirm` | 确认（解绑确认弹层按钮键；实现期回补 2026-11-08） |
| `device.detail.switch` | 切换设备（20261117 起为详情屏右上角小按钮文案，跳转切换页） |
| `device.detail.switch_title` | 选择要切换的设备（**20261117 退役**：选择器弹层废止，键随实现移除） |
| `device.detail.switch_empty` | 暂无其他可切换的设备（**20261117 退役**：同上） |
| `device.detail.empty` | 暂无设备，请先注册 |
| `device.detail.loading` | 加载中… |
| `device.detail.refresh_fail` | 加载失败，请下拉重试 |
| `device.detail.hardware` | 硬件规格 |
| `device.detail.model` | 型号 |
| `device.detail.board` | MCU / 开发板 |
| `device.detail.firmware` | 固件版本 |
| `device.detail.mac` | MAC 地址 |
| `device.detail.hardware_unknown` | 设备未连接，暂无硬件信息 |
| `device.detail.status` | 状态（详情信息卡行标签；2026-11-14 as-built 补记） |
| `device.status.online` | 在线（2026-11-14 as-built 补记） |
| `device.status.offline` | 离线（2026-11-14 as-built 补记） |
| `device.detail.wake_word` | 唤醒词（详情信息卡行标签；20261118_wakenet-switch，原 `device.detail.bot_name` 退役） |
| ~~`device.detail.edit`~~ | 〔**20261119_inline-edit 退役**〕编辑设备按钮文案（按钮废止） |
| ~~`device.detail.edit_title`~~ | 〔**20261119_inline-edit 退役**〕编辑设备信息（随编辑页废止） |
| ~~`device.detail.edit.name`~~ | 〔**20261119_inline-edit 退役**〕设备名称标签（随编辑页废止；名称弹层标题改新键 `name_title`） |
| ~~`device.detail.edit.wake_word`~~ | 〔**20261119_inline-edit 退役**〕唤醒词标签（随编辑页废止；选择弹层标题复用 `device.register.wake_word.select`） |
| `device.detail.edit.name_empty` | 请输入设备名称（**保留复用**：名称行级编辑弹层空值校验，20261119_inline-edit 起承接方改为 F-9） |
| `device.detail.edit.fail` | 保存失败：{msg}（**保留复用**：行级编辑保存失败就地提示，20261119_inline-edit 起承接方改为 F-9） |
| ~~`device.detail.edit.save`~~ | 〔**20261119_inline-edit 退役**〕保存按钮（行级编辑无统一保存步骤） |
| ~~`device.detail.edit.saving`~~ | 〔**20261119_inline-edit 退役**〕保存中进行态（行级编辑为弹层内请求禁用态，无独立文案） |
| `device.switch.title` | 切换设备（**新增**：DeviceSwitch 屏外壳标题键，20261117_device-switch-page） |
| `device.switch.fail` | 切换失败：{msg}（**新增**：切换页开关失败就地提示，AC-25；实现期键集补登记） |
| ~~`device.edit.title`~~ | 〔**20261119_inline-edit 退役**〕编辑设备屏外壳标题键（`DeviceEdit` 屏注销） |
| `device.detail.edit.icon` | 编辑（**新增**：行级编辑图标无障碍标签，20261119_inline-edit，AC-32） |
| `device.detail.edit.name_title` | 修改名称（**新增**：名称行级编辑弹层标题，20261119_inline-edit，AC-33） |
| `device.register.role` | 角色（**新增**：注册表单角色选择行标签，20261117_device-switch-page） |
| `device.register.role_fail` | 角色绑定失败：{msg}（**新增**：注册成功链角色绑定失败提示，20261117_device-switch-page；CHK-1 已裁定不阻断成功流） |
| `device.register.wake_word` | 唤醒词（**新增**：注册表单唤醒词选择行标签，20261118_wakenet-switch） |
| `device.register.wake_word.select` | 选择唤醒词（**新增**：选择弹层标题，20261118_wakenet-switch） |

## 资源登记

- 本期无需新增图片资源（注册 / 详情界面纯文本 + 令牌样式）；临时设备选择器复用卡片样式与令牌，不新增资源。如需图标按 `assets/registry.entries.ts` 登记占位口径增补（升级条件）。

## 20261202_device-info-align 第二轮增量（DM-CHA-01，7a 全按推荐裁定通过）

### DM-1 `t_devices` 扩展（版本查询数据源，扩展既有表、零新建表）

| 字段 | 编号 | 类型 | 可空 | 说明 |
| --- | --- | --- | --- | --- |
| model | DM-1.F-1 | TEXT | 是 | 设备型号，设备 OTA POST 时按 device_id 覆盖更新（回退 body `board.type`，解析复用 ota_handler 既有逻辑） |
| firmware_version | DM-1.F-2 | TEXT | 是 | 设备上报固件版本，OTA POST 时覆盖更新 |

- 迁移文件：`sql/migrations/V<创建时间戳>__add_devices_model_firmware_version.sql`（SQLite 方言 `ALTER TABLE t_devices ADD COLUMN ...` ×2，前向-only）；`sql/schema.sql` 快照同步；运行时事实源 `core/user/models.py` `Device` 增两列。禁止 Python 内手工 DDL / `create_all`。
- 升级过程状态**不落库**（瞬态内存态 + 推送帧旁路，CHK-1 用户裁定推送）。

### 文案键集增量（第一轮键补登记 + 第二轮新键）

- 第一轮补登记（`device.detail.*`，zh/en）：`device.detail.battery.unknown`、`device.detail.charging`、`device.detail.not_charging`、`device.detail.ota.title`、`device.detail.ota.desc`、`device.detail.ota.notice`、`device.detail.info.name`、`device.detail.info.wifi`、`device.detail.info.model`、`device.detail.info.firmware`、`device.detail.info.id`、`device.detail.devmode`、`device.detail.unknown`（`device.detail.info.btname` 随第二轮删蓝牙名称行退役）。
- 第二轮新增：`device.detail.ota.upgrade`、`device.detail.ota.upgrading`、`device.detail.ota.fail`、`device.detail.ota.success`、`device.detail.factory_reset`、`device.detail.factory_reset_title`、`device.detail.factory_reset_message`、`device.detail.factory_reset_ok`、`device.detail.factory_reset_issued`、`device.detail.wifi.change_todo`。
- 实现期以本节为键集唯一登记处补录 zh/en 两译文，零文案字面量（AC-48 口径）。
- **变更记录**：`20261202_device-info-align/DM-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜t_devices 两列迁移 + 文案键集增量登记。

## 变更记录

- `DM-CHA-01`｜状态 `done`｜需求 `20261108_device-rebind`（2026-11-08）｜变更项：CHK-1/CHK-2/DEC-1/DEC-2 已裁定（均采纳推荐）｜§文案键集新增 `device.register.rebind_title` / `rebind_message` / `rebind_ok` / `rebind_cancel` 四键｜**数据模型零变更**：`t_devices` 表/字段/索引零改动、无迁移；`force` 为 `bind` 请求体可选参数（契约参数，非存储字段）；重绑弹层为临时 Alert（不新增分区、不持久化选中态）｜对端同步：`spec.md`（F-CHA-03）、`design.md`（D-CHA-01）、`xiaozhi-esp32-server-api.md`（API-CHA-01）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-01）、`integration-test.md`（TC-CHA-01）。
- `DM-CHA-02`｜状态 `done`｜需求 `20261117_device-switch-page`（2026-11-17）｜变更项：①`DeviceRecord` 补记 `status`/`botName`/`roleId` 三字段（as-built 反查、服务端契约零变更）；②屏幕注册表新增 `DeviceSwitch`/`DeviceEdit` 两行（titleKey 落 `device.*` 域）；③文案键集新增 `device.switch.title` / `device.edit.title` / `device.register.role` / `device.register.role_fail` 四键 + as-built 滞后键补记九键（`device.detail.status`、`device.status.online/offline`、`device.detail.bot_name`、`device.detail.edit` 系列）+ `device.detail.switch_title`/`switch_empty` 标注退役｜原因：切换页/编辑页两新屏 + 注册角色行引入新键；存量实现（状态字/称呼/编辑弹层）先于 spec 落地，键集与字段表滞后，本增量对齐｜**数据模型零变更**：`t_devices` 零改动、无迁移、无新增分区（角色草稿分区归 xiaozhi-service `role` 分区既有 `draftByDevice`）｜对端同步：`spec.md`（F-CHA-01）、`design.md`（D-CHA-04）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-02）、`integration-test.md`（TC-CHA-02）。
- `DM-CHA-03`｜状态 `done`｜需求 `20261118_wakenet-switch`（2026-11-19）｜变更项：①`DeviceRecord` `botName` → `wakeWord`/`wakeWordText` 两字段；②服务端字段映射表加 `wake_word`/`wake_word_text` 两行；③文案键集 `device.detail.bot_name` → `device.detail.wake_word`、`device.detail.edit.bot_name` → `device.detail.edit.wake_word`（旧键标注退役），新增 `device.register.wake_word`/`device.register.wake_word.select`｜原因：bot_name 称呼链废止（xiaozhi-service F-CHA-03），移动端字段与键随服务端契约换代｜**数据模型**：本地镜像分区形状变更、无本地迁移（镜像真相以服务端 `list` 为准）；服务端 `t_devices` DDL 归 xiaozhi-service data-model §7.2｜对端同步：`spec.md`（F-CHA-04）、`design.md`（D-CHA-05）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-03）、`integration-test.md`（TC-CHA-03）。
- `DM-CHA-04`｜状态 `done`｜batchId `20261119_inline-edit-01`｜需求 `20261119_inline-edit`（2026-11-19）｜变更项：①路由注册表移除 `DeviceEdit` 屏行；②文案键集——退役 7 键（`device.detail.edit` / `device.detail.edit_title` / `device.detail.edit.name` / `device.detail.edit.wake_word` / `device.detail.edit.save` / `device.detail.edit.saving` / `device.edit.title`）、保留复用 2 键（`device.detail.edit.name_empty` / `device.detail.edit.fail` 承接方改 F-9 行级编辑）、新增 2 键（`device.detail.edit.icon` 图标无障碍标签、`device.detail.edit.name_title` 名称弹层标题）；③跨组件旁路登记 xiaozhi-service role 域新增 `role.select.bind_fail`（键集归其域）｜原因：编辑设备页废止、详情屏行级编辑取代（修改立即保存，单字段提交）｜**数据模型零变更**：`t_devices` / 镜像分区形状零改动、无迁移、无新增分区（行级编辑弹层为临时 UI 态）｜对端同步：`spec.md`（F-CHA-05）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-04）、`integration-test.md`（TC-CHA-04）、`loop-state.json`。
