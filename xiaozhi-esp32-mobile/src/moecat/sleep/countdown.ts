/**
 * 倒计时判定纯函数（owner 20261102_moecat-sleep，tasks.md T3；INV-4 / DEC-4 单点真源）。
 * 剩余秒数 → 呈现值（是否持续播放 / 时钟文案 / 进度百分比）的判定全组件只有这一处实现，
 * 播放条等消费方一律经此取值，不得各自复制算式（spec.md INV-4 / AC-15）。
 * 口径（data-model.md §7.1 + AC-15）：
 *  - 具体分钟档：进度 = (1 - remain/total) × 100%（已播占比），冷启动 remain=total → 0%；
 *  - 持续播放档（minutes=0）：进度恒 100%、无时钟文案（「持续播放中」由页面按文案键拼接）；
 *  - 呈现层钳制：remain < 0 按 0 呈现、remain > total 按满值呈现、非有限值按 0 呈现（AC-15）；
 *  - 时钟文案格式 mm:ss：mm 不补零、ss < 10 补零（AC-15「剩余 59:59」示例口径）。
 * 本文件零 i18n 依赖（文案前缀拼接归页面）、零定时器、零状态写入。
 */

/** 睡眠定时档位合法集（分钟；0 = 持续播放，REQ-1） */
export const SLEEP_TIMER_OPTIONS = [15, 30, 45, 60, 90, 0] as const;

export type SleepTimerOption = (typeof SLEEP_TIMER_OPTIONS)[number];

/** 倒计时呈现视图（INV-4 单点输出形状） */
export interface SleepCountdownView {
  /** true = 持续播放档（无倒计时语义） */
  isEndless: boolean;
  /** 时钟文案 mm:ss（mm 不补零、ss 补零）；持续播放档为空串 */
  clockText: string;
  /** 进度百分比 0..100（已播占比；持续播放档恒 100） */
  progressPercent: number;
}

/** 呈现层钳制：非法/越界剩余秒数收敛到 [0, total]（AC-15，回填越界兜底） */
function clampRemain(remain: number, totalSeconds: number): number {
  if (typeof remain !== 'number' || !Number.isFinite(remain)) {
    return 0;
  }
  if (remain < 0) {
    return 0;
  }
  return remain > totalSeconds ? totalSeconds : remain;
}

/** mm:ss 文案（mm 不补零、ss < 10 补零） */
function formatClock(totalSeconds: number): string {
  const mm = Math.floor(totalSeconds / 60);
  const ss = totalSeconds % 60;
  return `${mm}:${ss < 10 ? '0' : ''}${ss}`;
}

/**
 * 倒计时判定单点：`(minutes, remain)` → 呈现值（AC-15 逐点机判的判定实现）。
 */
export function computeCountdown(minutes: number, remain: number): SleepCountdownView {
  if (!minutes || minutes <= 0) {
    // 持续播放档：无倒计时语义，进度恒满格（AC-6 / AC-15 / 术语「持续播放」）
    return { isEndless: true, clockText: '', progressPercent: 100 };
  }
  const totalSeconds = minutes * 60;
  const clamped = clampRemain(remain, totalSeconds);
  // 已播占比 × 100（AC-15 公式：(1 - remain/total) × 100%）
  const progressPercent = totalSeconds > 0 ? (1 - clamped / totalSeconds) * 100 : 100;
  return { isEndless: false, clockText: formatClock(clamped), progressPercent };
}

/**
 * tick 纯增量函数：当前剩余秒数推进一秒（DEC-4：tick 逻辑抽纯增量便于虚拟时钟单测）。
 * 只做数值推进、不触碰下限（0 已是终止值）；「减至 0 转停止」的播放态决策归登记模块 tick。
 */
export function nextTickRemain(remain: number): number {
  if (typeof remain !== 'number' || !Number.isFinite(remain) || remain <= 0) {
    return 0;
  }
  return remain - 1;
}
