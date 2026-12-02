/**
 * AI 设置域文案键清单（owner 20261102_moecat-ai，tasks.md T5 / mobile-ui.md §3.3；DEC-3/DEC-12）。
 * 键集单源：schema.ts 从本联合推导 MoeCatTextKey，locales/zh.ts + locales/en.ts 全量必填（编译期兜底）。
 * 本文件零文案字面量（值只在 locales）。
 */
export const AI_TEXT_KEYS = [
  // 屏标题（UI-C1 §3.5；2026-11-07 验收纠偏：原型以头图开场无可见标题，键经容器 accessibilityLabel 承载）
  'ai.title',
  // 滑块卡标题：音量 / 亮度 / 氛围灯（原型卡头文案）
  'ai.volume',
  'ai.brightness',
  'ai.rgb',
  // 滑块卡副标题（2026-11-07 验收纠偏新增，原型卡头第二行）
  'ai.volume.sub',
  'ai.brightness.sub',
  'ai.rgb.sub',
  // 语言卡头标题 + 副标题（20261121_ai-settings-relocate：方言卡改语言卡，F-4）
  'ai.language',
  'ai.language.sub',
  // 角色卡 / 唤醒词卡头标题 + 副标题（20261121：设备注册屏两行迁入 AI 页，F-11/F-12）
  'ai.role',
  'ai.role.sub',
  'ai.wake',
  'ai.wake.sub',
  // 未知态占位（AC-21/AC-23）；UI-CHA-08 起离线/未绑定态改纯视觉只读，零状态文案键
  'ai.unknown',
] as const;

export type AiTextKey = (typeof AI_TEXT_KEYS)[number];
