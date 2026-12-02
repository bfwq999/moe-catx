/**
 * Home screen text key registry (owner 20261102_moecat-home, tasks.md T2 / data-model.md section 8).
 * Key list single source for the home.* domain: schema.ts derives MoeCatTextKey from this union and
 * locales/zh.ts + locales/en.ts must provide every key (Record full-coverage, compile-time enforced).
 * Naming rule: dot-separated lowercase english `<domain>.<semantic>` (DEC-12).
 * This file contains ZERO user-visible copy literals (values live only in locales files, S-1/S-8).
 * 2026-11-07 用户纠偏按原型重做：追加品牌区 / 问候区 / 入口副标题 / 离线检查清单 / 重新连接键，
 * 文案取值对齐原型 Main.dc.html / Offline.dc.html（locales 为准）。
 */
export const HOME_TEXT_KEYS = [
  // status bar connection badge, five values (F-1; 取值对齐原型 onlineText)
  'home.status.online',
  'home.status.offline',
  'home.status.charging',
  'home.status.unbound',
  'home.status.disconnected',
  // battery unknown accessible copy (the visual renders the literal `--` characters)
  'home.status.battery.unknown',
  // brand block (原型 Moe-Cat X 字标：主词 + 渐变 X 分开渲染)
  'home.brand.title',
  'home.brand.x',
  // greeting block (原型「小泡泡 / 今天也在你身边」)
  'home.greeting.name',
  'home.greeting.sub',
  // unbound prompt and add-device entry (F-2; 大卡标题/副文案对齐原型 noDevice 分支)
  'home.bound.title',
  'home.bound.add',
  'home.bound.add.title',
  'home.bound.add.hint',
  // mood tier label / tip / unknown (F-3, data-model.md section 4; tip 对齐原型 moodHint)
  'home.mood.label.happy',
  'home.mood.label.good',
  'home.mood.label.calm',
  'home.mood.label.low',
  'home.mood.label.miss',
  'home.mood.tip.happy',
  'home.mood.tip.good',
  'home.mood.tip.calm',
  'home.mood.tip.low',
  'home.mood.tip.miss',
  'home.mood.unknown',
  // mood card slot title (原型「当前心情」)
  'home.mood.title',
  // interact hint: pure text guiding the user to tap the TERMINAL DEVICE, zero events (F-4)
  'home.hint.interact',
  // two entry cards (F-5; 标题 + 副标题对齐原型)
  'home.entry.expr',
  'home.entry.expr.sub',
  'home.entry.watch',
  'home.entry.watch.sub',
  // event bar items, mapped from imu/touch frames (data-model.md section 5)
  'home.event.touch',
  'home.event.imu.picked',
  'home.event.imu.shaken',
  'home.event.imu.default',
  // event bar empty state (F-6)
  'home.event.empty',
  // offline form: title / repair entry / reconnect demo button (F-8; 2026-11-07 拍板)
  'home.offline.title',
  'home.offline.repair',
  'home.offline.reconnect',
  'home.offline.reconnecting',
  // offline checklist panel (原型「可以先检查这几项」3 条)
  'home.offline.check.title',
  'home.offline.check.item1',
  'home.offline.check.item2',
  'home.offline.check.item3',
  // low battery warning card (原型「电量低」卡：标题 / 电量描述)
  'home.battery.low',
  'home.battery.low.desc',
] as const;

export type HomeTextKey = (typeof HOME_TEXT_KEYS)[number];
