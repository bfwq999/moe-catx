/**
 * Sleep 域文案键清单（owner 20261102_moecat-sleep，tasks.md T5 / data-model.md §7.3；DEC-3）。
 * 键集单源：schema.ts 从本联合推导 MoeCatTextKey，locales/zh.ts + locales/en.ts 全量必填（编译期兜底）。
 * 键名规范（DEC-12）：点分小写英文 `<域>.<语义>`；本文件零文案字面量（值只在 locales，S-2 机判）。
 */
export const SLEEP_TEXT_KEYS = [
  // 头图标题区（F-1）
  'sleep.title',
  'sleep.subtitle',
  // 睡眠定时卡（F-2）
  'sleep.timer.title',
  'sleep.timer.minutes',
  'sleep.timer.endless',
  // 白噪音卡（F-4；20261117_sleep-converge-real：两档 id 即真实场景 id，显示名「雨声/壁炉」；
  // 20261202_sleep-six-scenes：开放六档，新增四档显示名。
  // 20261202_sleep-ui-merge-scene：主题卡随 UI 合并删除，sleep.theme.* 键退役——白噪音档即场景档）
  'sleep.noise.title',
  'sleep.noise.rain',
  'sleep.noise.fireplace',
  'sleep.noise.cafe',
  'sleep.noise.forest',
  'sleep.noise.ocean',
  'sleep.noise.purr',
  // 当前播放条（F-5）
  'sleep.now.remainPrefix',
  'sleep.now.endless',
  // 设备离线提示（F-8 能力⑦ / AC-22，owner 20261108_sleep-offline-hint）
  'sleep.now.offlineHint',
  // 语义请求失败屏内提示（AC-27，owner 20261110_sleep-playback-controls）
  'sleep.error.requestFailed',
] as const;

export type SleepTextKey = (typeof SLEEP_TEXT_KEYS)[number];
