/**
 * 角色域文案键（20261115_xiaozhi-role · mobile-ui §4.2）。
 * 键名规范（DEC-12）：点分小写英文 `<域>.<语义>`；零文案字面量（取值仅在 locales 文件）。
 * 键集清单单源 = mobile-ui §4.2（role.select.* / role.gender.* / role.age.*）；
 * `role.entry.label` / `role.entry.set` / `role.entry.unset` 为实现期补登记
 * （先例同 device.detail.cancel：设备详情「角色」入口行需要行标题与未设置态文案，
 * 不改变既有键集语义）。
 */
export const ROLE_TEXT_KEYS = [
  'role.select.title',
  'role.select.loading',
  'role.select.empty',
  'role.select.current',
  // 〔20261117_device-switch-page〕逐角色卡行尾「选择」按钮（用户指令：底部按钮都不要了，
  // 直接在每个角色后面加个选择按钮）；原 confirm/skip/fail 三键随底部按钮与屏内绑定
  // 交互废止退役删除（bind 模式移除，绑定调用收敛在 moecat-device 注册提交链/编辑保存链）
  'role.select.pick',
  // 〔20261119_inline-edit〕角色选择屏 detail 即选即绑模式：屏内 bindRole 失败就地提示
  // （moecat-device F-CHA-05 旁路登记，键集归本域）
  'role.select.bind_fail',
  'role.gender.male',
  'role.gender.female',
  'role.age.infant',
  'role.age.child',
  'role.age.teen',
  'role.age.youth',
  'role.age.middle',
  'role.age.senior',
  // 设备详情「角色」入口行（moecat-device 旁路登记 UI，实现期补登记）
  'role.entry.label',
  'role.entry.set',
  'role.entry.unset',
] as const;

export type RoleTextKey = (typeof ROLE_TEXT_KEYS)[number];
