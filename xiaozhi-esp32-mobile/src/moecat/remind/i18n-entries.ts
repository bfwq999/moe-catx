/**
 * remind domain text key registry (owner 20261102_moecat-remind, tasks.md T10).
 * Single source for the remind.* keys (mobile-ui.md copy ledger R-1~R-31 + the seven
 * weekday chip labels required by the UI-C2/UI-C3 custom repeat picker, see the
 * implementation report note). Zero copy literals here - values live only in locales.
 * schema.ts derives the MoeCatTextKey union from this list; locales/zh.ts + locales/en.ts
 * carry the full Record<MoeCatTextKey, string> tables (missing keys break tsc).
 */
export const REMIND_TEXT_KEYS = [
  // screen / navigation (R-1~R-6)
  'remind.back.a11y',
  'remind.title',
  'remind.tab.a11y',
  'remind.tab.alarm',
  'remind.tab.pomo',
  'remind.tab.custom',
  // alarm rows (R-7~R-10, R-31)
  'remind.alarm.sub',
  'remind.alarm.switch.a11y',
  'remind.alarm.add',
  'remind.alarm.hint',
  'remind.alarm.limit',
  // pomodoro (R-11~R-19)
  'remind.pomo.phase.focus',
  'remind.pomo.phase.rest',
  'remind.pomo.round',
  'remind.pomo.focus',
  'remind.pomo.rest',
  'remind.pomo.minutes',
  'remind.pomo.reset',
  'remind.pomo.start',
  'remind.pomo.pause',
  'remind.pomo.hint',
  // custom reminder rows (R-20~R-24)
  'remind.reminder.sub',
  'remind.reminder.subDays',
  'remind.reminder.switch.a11y',
  'remind.reminder.add',
  'remind.reminder.hint',
  // repeat enum (R-25; alarm repeat=0 one-shot vs reminder days=0 daily split in state.ts)
  'remind.repeat.single',
  'remind.repeat.weekday',
  'remind.repeat.weekend',
  'remind.repeat.daily',
  'remind.repeat.custom',
  // weekday chip labels (UI-C2/UI-C3 custom repeat picker; supplementary to the ledger)
  'remind.weekday.mon',
  'remind.weekday.tue',
  'remind.weekday.wed',
  'remind.weekday.thu',
  'remind.weekday.fri',
  'remind.weekday.sat',
  'remind.weekday.sun',
  // sound enum (R-26)
  'remind.sound.meow',
  'remind.sound.bird',
  // editor screen titles (UI-C2/UI-C3 页名「闹钟编辑」/「自定义提醒编辑」；UI-CHA-02 导航子屏
  // 批次补充登记——标题按 params kind 动态，外壳静态 titleKey 无法表达，UI-CHA-03）
  'remind.editor.title.alarm',
  'remind.editor.title.reminder',
  // form labels (R-27: time/repeat/sound/label/title/content/interval/start/end/days/enabled)
  'remind.form.time',
  'remind.form.repeat',
  'remind.form.sound',
  'remind.form.label',
  'remind.form.title',
  'remind.form.content',
  'remind.form.interval',
  'remind.form.start',
  'remind.form.end',
  'remind.form.days',
  'remind.form.enabled',
  // form buttons / validation hint (R-28)
  'remind.form.save',
  'remind.form.cancel',
  'remind.form.delete',
  'remind.form.confirm',
  'remind.form.invalid',
  // empty states (R-29)
  'remind.empty.alarm',
  'remind.empty.reminder',
  // error / unauthorized / retry / offline (R-30)
  'remind.error.generic',
  'remind.error.unauthorized',
  'remind.retry',
  'remind.offline',
] as const;

export type RemindTextKey = (typeof REMIND_TEXT_KEYS)[number];
