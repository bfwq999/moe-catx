/**
 * sleep 域登记单测（owner 20261102_moecat-sleep，tasks.md T1）。
 * 覆盖：资源登记行（AC-1/AC-10 资源侧，CHK-6 真实 ESM 登记）、sleep 推送事件登记（AC-17 登记表侧、
 * S-4 owner 断言）、装配幂等。真源：data-model.md §7.2/§7.§5。
 */
import * as fs from 'fs';
import { asset } from '../../src/moecat/assets/registry';
import { isEventRegistered } from '../../src/moecat/comm/registry';
import { assembleSleep, SLEEP_OWNER, SLEEP_SLICE_ID } from '../../src/moecat/sleep/index';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('20261102_moecat-sleep registrations', () => {
  test('AC-1 sleep hero asset is registered as a real (non-placeholder) source owned by this requirement', () => {
    assembleSleep();
    const hero = asset('sleep.hero');
    // 真实 ESM 登记口径（CHK-6 A）：占位来源是 { uri: '' }，真实来源必然不是该空占位
    expect(hero).toBeDefined();
    expect(hero).not.toEqual({ uri: '' });
  });

  test('AC-10 two noise cover assets are registered as real sources (missing id falls back to placeholder)', () => {
    assembleSleep();
    for (const id of ['rain', 'fireplace']) {
      const cover = asset(`sleep.noise.${id}`);
      expect(cover).toBeDefined();
      expect(cover).not.toEqual({ uri: '' });
    }
    // 退役档位与未登记标识走机制占位口径（不抛异常）
    expect(asset('sleep.noise.wave')).toEqual({ uri: '' });
    expect(asset('sleep.noise.unknown')).toEqual({ uri: '' });
  });

  test('AC-17 push event registry contains the sleep event owned by this requirement', () => {
    assembleSleep();
    expect(isEventRegistered('sleep')).toBe(true);
  });

  test('S-4 registration rows carry owner 20261102_moecat-sleep and slice id sleep (source single-point check)', () => {
    expect(SLEEP_OWNER).toBe('20261102_moecat-sleep');
    expect(SLEEP_SLICE_ID).toBe('sleep');
    const source = fs.readFileSync('src/moecat/sleep/index.ts', 'utf8');
    expect(source).toContain("owner: SLEEP_OWNER");
    // 3 项资源登记行（头图 1 + 噪音封面 2，20261117_sleep-converge-real 收敛）
    expect(source).toContain("'sleep.hero'");
    for (const id of ['rain', 'fireplace']) {
      expect(source).toContain(`'sleep.noise.${id}'`);
    }
    // 退役封面不再登记
    expect(source).not.toContain("'sleep.noise.wave'");
  });

  test('assembleSleep is idempotent (duplicate registration tolerated, state intact)', () => {
    expect(() => {
      assembleSleep();
      assembleSleep();
    }).not.toThrow();
    expect(isEventRegistered('sleep')).toBe(true);
  });
});
