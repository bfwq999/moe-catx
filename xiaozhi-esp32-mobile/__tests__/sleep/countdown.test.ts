/**
 * 倒计时判定纯函数逐点单测（owner 20261102_moecat-sleep，tasks.md T1/T3；DEC-4 / INV-4）。
 * AC-15 全判定点：进度公式 (1 - remain/total) × 100%、持续播放恒 100%、钳制、文案格式 mm:ss。
 * 真源：data-model.md §7.1 钳制口径 + spec.md AC-15。
 */
import {
  SLEEP_TIMER_OPTIONS,
  computeCountdown,
  nextTickRemain,
} from '../../src/moecat/sleep/countdown';

describe('20261102_moecat-sleep countdown pure function', () => {
  test('AC-15 timer option set is exactly {15,30,45,60,90,0} (0 = endless)', () => {
    expect([...SLEEP_TIMER_OPTIONS]).toEqual([15, 30, 45, 60, 90, 0]);
  });

  test('AC-15 60min with remain 3599s -> progress ~= (1-3599/3600)*100 and clock text 59:59', () => {
    const view = computeCountdown(60, 3599);
    expect(view.isEndless).toBe(false);
    expect(view.clockText).toBe('59:59');
    // (1 - 3599/3600) * 100 = 0.027777...%（AC-15 示例 ≈0.03%）
    expect(view.progressPercent).toBeCloseTo(100 / 3600, 5);
  });

  test('AC-15 30min with remain 45s -> clock 0:45 (mm unpadded, ss padded) and elapsed progress', () => {
    const view = computeCountdown(30, 45);
    expect(view.clockText).toBe('0:45');
    expect(view.progressPercent).toBeCloseTo((1 - 45 / 1800) * 100, 5);
  });

  test('AC-15 cold start (remain = total) -> progress 0% (AC-15 formula, not full bar)', () => {
    const view = computeCountdown(60, 3600);
    expect(view.progressPercent).toBe(0);
    expect(view.clockText).toBe('60:00');
  });

  test('AC-15/AC-6 endless option (minutes=0) -> isEndless, empty clock text, progress pinned at 100', () => {
    for (const remain of [0, 3599, -5]) {
      const view = computeCountdown(0, remain);
      expect(view.isEndless).toBe(true);
      expect(view.clockText).toBe('');
      expect(view.progressPercent).toBe(100);
    }
  });

  test('AC-15 clamp: remain below 0 presents as 0 (progress 100), above total presents as total (progress 0)', () => {
    const below = computeCountdown(60, -5);
    expect(below.clockText).toBe('0:00');
    expect(below.progressPercent).toBe(100);
    const above = computeCountdown(60, 99999);
    expect(above.clockText).toBe('60:00');
    expect(above.progressPercent).toBe(0);
  });

  test('AC-15 non-finite remain degrades to 0 presentation (no crash, no NaN progress)', () => {
    for (const bad of [Number.NaN, Number.POSITIVE_INFINITY]) {
      const view = computeCountdown(60, bad);
      expect(view.clockText).toBe('0:00');
      expect(view.progressPercent).toBe(100);
      expect(Number.isFinite(view.progressPercent)).toBe(true);
    }
  });

  test('AC-18 tick increment helper decrements by exactly one second and never below 0', () => {
    expect(nextTickRemain(3600)).toBe(3599);
    expect(nextTickRemain(1)).toBe(0);
    expect(nextTickRemain(0)).toBe(0);
  });
});
