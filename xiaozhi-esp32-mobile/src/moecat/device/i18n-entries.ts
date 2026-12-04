/**
 * 设备管理域文案键（moecat-device，20261107_device_manage · data-model §文案键集）。
 * 键名规范（DEC-12）：点分小写英文 `<域>.<语义>`；零文案字面量（取值仅在 locales 文件）。
 * 键清单单源 = data-model.md §文案键集；其中 `device.entry` / `device.add` 为共享键，
 * 供 moecat-home / moecat-me 的入口 UI 跨域引用（键定义在本组件，UI 落点在各自组件，CHK-7）。
 * `device.detail.cancel` / `device.detail.confirm` 为弹层按钮键（data-model 回补：解绑确认 /
 * 切换选择器弹层需要按钮文案，2026-11-07 实现期补登记）。
 */
export const DEVICE_TEXT_KEYS = [
  'device.entry', // 设备管理（我的入口行共用）
  'device.add', // 添加设备（首页顶部设备快捷入口，台账空态文案）
  'device.register.title',
  'device.register.name',
  'device.register.id',
  'device.register.name_placeholder',
  'device.register.id_placeholder',
  'device.register.submit',
  'device.register.empty',
  'device.register.fail',
  // 20261108_device-rebind：跨账号重绑确认弹层四键（data-model.md DM-CHA-01）
  'device.register.rebind_title',
  'device.register.rebind_message',
  'device.register.rebind_ok',
  'device.register.rebind_cancel',
  // 20261117_device-switch-page：注册表单「角色」选择行（可选，零选不发送角色绑定请求）
  // + 注册成功链角色绑定失败提示（CHK-1 已裁定：不阻断注册成功流）
  'device.register.role',
  'device.register.role_fail',
  // 20261116_role-prompt（MOB-CHA-01 旁路登记）：注册表单「机器人称呼」输入（可选，
  // 零填不发送）+ 详情屏回显标签——键定义旁路登记、零触碰 moecat-device 冻结语义
  // 20261118_wakenet-switch：唤醒词键集换代（原 bot_name 三键退役）
  'device.register.wake_word',
  'device.register.wake_word.select',
  'device.register.wake_word.default',
  'device.detail.wake_word',
  'device.detail.title',
  'device.detail.name',
  'device.detail.id',
  'device.detail.current',
  'device.detail.add',
  'device.detail.unbind',
  'device.detail.unbind_confirm',
  'device.detail.cancel',
  'device.detail.confirm',
  'device.detail.switch', // 详情屏右上角小按钮（20261117 起跳转 DeviceSwitch 切换页）
  // 〔20261117_device-switch-page〕switch_title / switch_empty 两键随临时选择器弹层废止退役删除
  'device.switch.title', // DeviceSwitch 切换页外壳标题（20261117 新增屏）
  'device.switch.fail', // 切换页开关切换失败就地提示（AC-25；实现期键集补登记，回写 data-model DM-CHA-02）
  // 〔20261119_inline-edit〕device.edit.title 随 F-8 编辑设备页废止退役删除（DeviceEdit 屏注销）
  'device.detail.empty',
  'device.detail.loading',
  'device.detail.refresh_fail',
  'device.detail.hardware',
  'device.detail.model',
  'device.detail.board',
  'device.detail.firmware',
  'device.detail.mac',
  'device.detail.hardware_unknown',
  'device.detail.status', // 当前设备在线态标签（接回老界面 DeviceItem.status）
  'device.status.online', // 在线
  'device.status.offline', // 离线
  // 〔20261119_inline-edit〕device.detail.edit（按钮）/ edit_title / edit.name / edit.wake_word /
  // edit.save / edit.saving 六键随 F-8 编辑设备页废止退役删除；name_empty / fail 两键保留，
  // 承接方改为 F-9 详情屏行级编辑（DM-CHA-04）
  'device.detail.edit.icon', // 行级编辑图标无障碍标签（AC-32）
  'device.detail.edit.name_title', // 名称行级编辑弹层标题（AC-33）
  'device.detail.edit.name_empty', // 名称弹层空值校验（F-9 承接）
  'device.detail.edit.fail', // 行级编辑保存失败就地提示（F-9 承接）
  // 〔20261202_device-info-align〕我的设备屏按原型补齐信息展示文案键
  'device.detail.battery.unknown', // 电量未知态
  'device.detail.charging', // 充电中（仅状态词，无容量）
  'device.detail.not_charging', // 未充电（仅状态词，无容量）
  'device.detail.ota.title', // OTA 卡版本标题
  'device.detail.ota.desc', // OTA 更新说明占位
  'device.detail.ota.notice', // OTA 升级提示
  'device.detail.info.wifi', // Wi-Fi 网络行标签
  'device.detail.devmode', // 开发者模式行
  'device.detail.unknown', // 信息行未知态
  // 〔20261202_device-info-align 第二轮〕升级 / 恢复出厂 / Wi-Fi 更换占位
  'device.detail.ota.upgrade', // 立即升级按钮
  'device.detail.ota.upgrading', // 升级中（进行态）
  'device.detail.ota.fail', // 升级失败就地提示
  'device.detail.ota.success', // 升级成功提示
  'device.detail.ota.new_version', // 发现新版本 v{{version}}
  'device.detail.ota.current_version', // 当前版本 v{{version}}
  'device.detail.factory_reset', // 恢复出厂设置按钮
  'device.detail.factory_reset_title', // 恢复出厂确认标题
  'device.detail.factory_reset_message', // 恢复出厂后果明示正文
  'device.detail.factory_reset_ok', // 恢复出厂确认按钮
  'device.detail.factory_reset_issued', // 已下发提示
  'device.detail.wifi.change_todo', // Wi-Fi 更换占位提示
] as const;

export type DeviceTextKey = (typeof DEVICE_TEXT_KEYS)[number];
