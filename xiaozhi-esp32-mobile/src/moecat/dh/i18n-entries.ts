/**
 * 数字人主题包域文案键登记（20261106_dh-expr-pack-ui 登记处）。
 * 键名规范：`dh.<语义>` 点分小写英文（moecat-app DEC-12）；本文件零用户可见文案字面量
 *（中文值在 locales/zh.ts，S-1/S-8 扫描面）。
 */
export const DH_TEXT_KEYS = [
  'dh.packs.title',
  'dh.packs.empty',
  'dh.packs.load_failed',
  'dh.status.factory',
  'dh.status.free',
  'dh.status.coming_soon',
  'dh.member.badge',
  'dh.progress.downloading',
  'dh.expr.apply',
  'dh.expr.applying',
  'dh.expr.apply_done',
  'dh.expr.preview',
  'dh.expr.preview_failed',
] as const;

export type DhTextKey = (typeof DH_TEXT_KEYS)[number];
