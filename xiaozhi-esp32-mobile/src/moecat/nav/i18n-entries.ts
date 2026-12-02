/**
 * 导航域文案键清单（owner 20261110_moecat-header，data-model.md §7 titleKey 契约；DEC-20）。
 * 键集单源：schema.ts 从本联合推导 MoeCatTextKey，locales/zh.ts + locales/en.ts 全量必填（编译期兜底）。
 * 键名口径（DEC-20）：`nav.title.<screenId>` 与注册表 screenId 一一对应，仅套外壳的 21 屏登记；
 * `nav.back` 为外壳返回按钮的无障碍标签键。本文件零文案字面量（值只在 locales，S-2 同款机判）。
 */
export const NAV_TEXT_KEYS = [
  // 套外壳屏的头部标题键（与 registry.ts 的 titleKey 一一对应；5 屏 header:'none' 不登记；
  // SleepTheme 行随 20261117_sleep-converge-real 删除回退）
  'nav.title.Offline',
  'nav.title.ExprPacks',
  'nav.title.Expr',
  'nav.title.Trigger',
  'nav.title.Watch',
  'nav.title.Pair1',
  'nav.title.Pair2',
  'nav.title.Pair3',
  'nav.title.Pair4',
  'nav.title.DeviceInfo',
  'nav.title.DeviceRegister',
  'nav.title.DeviceDetail',
  'nav.title.DevMode',
  'nav.title.Remind',
  'nav.title.Lang',
  'nav.title.Privacy',
  'nav.title.Help',
  'nav.title.About',
  'nav.title.Consent',
  'nav.title.PermPrompt',
  // 外壳返回按钮无障碍标签（AC-51：用户可见文案零字面量；二级页返回区按原型仅圆形箭头图标、无可见文字，键仅作 a11y）
  'nav.back.a11y',
] as const;

export type NavTextKey = (typeof NAV_TEXT_KEYS)[number];
