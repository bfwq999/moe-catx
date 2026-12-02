/**
 * T5 / home event collector unit tests (tasks.md T5; data-model.md section 5; AC-19/AC-20).
 * Frames are injected ONLY through the sim push handle (JSON.stringify({t:'evt',n,s,d})) —
 * tests never write the partitions directly. assembleHome() re-establishes partition +
 * event registrations after resetAllRegistries (test-assembly path).
 */
import { installSimChannel, resetAllRegistries, unmountAllTrees } from '../../helpers/it-utils';
import { assembleDevicesMirror } from '../../helpers/test-utils';
import { assembleHome } from '../../../src/moecat/home/assemble';
import { startHomeEventCollector } from '../../../src/moecat/home/events';
import { getComm } from '../../../src/moecat/comm/comm';
import { store } from '../../../src/moecat/store/store';
import type { HomeEventItem, HomeSliceState } from '../../../src/moecat/home/slices';

function feed(): HomeEventItem[] {
  return (store.read<HomeSliceState>('home') as HomeSliceState).events;
}

function inject(push: { inject: (text: string) => void }, n: string, s: number, d?: Record<string, unknown>): void {
  push.inject(JSON.stringify({ t: 'evt', n, s, d }));
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
});

describe('T5 home event collector', () => {
  test('AC-19 touch frame maps to home.event.touch with id=frame.s and at=Date.now()', async () => {
    const push = installSimChannel();
    const before = Date.now();
    inject(push, 'touch', 1);
    await Promise.resolve(); // flush store microtask notification
    const events = feed();
    expect(events).toHaveLength(1);
    expect(events[0].id).toBe('1');
    expect(events[0].kind).toBe('touch');
    expect(events[0].textKey).toBe('home.event.touch');
    expect(events[0].at).toBeGreaterThanOrEqual(before);
    expect(events[0].at).toBeLessThanOrEqual(Date.now());
  });

  test('AC-19/AC-21 imu action mapping: picked/shaken/other-or-absent -> three distinct copy keys', async () => {
    const push = installSimChannel();
    inject(push, 'imu', 2, { action: 'picked' });
    inject(push, 'imu', 3, { action: 'shaken' });
    inject(push, 'imu', 4, { action: 'something-else' });
    inject(push, 'imu', 5);
    await Promise.resolve();
    const events = feed();
    expect(events.map((e) => e.textKey)).toEqual([
      'home.event.imu.default',
      'home.event.imu.default',
      'home.event.imu.shaken',
      'home.event.imu.picked',
    ]);
    expect(events.every((e) => e.kind === 'imu')).toBe(true);
  });

  test('AC-19 state frames do not enter this module (device partition only, feed untouched)', async () => {
    const push = installSimChannel();
    // 20261111 归属过滤（AC-55）：state 帧须带 deviceId 且与镜像 currentId 一致才被接纳
    assembleDevicesMirror('d1');
    inject(push, 'state', 6, { deviceId: 'd1', battery: 50 });
    await Promise.resolve();
    expect(feed()).toHaveLength(0);
    expect(store.read<Record<string, unknown>>('device')).toEqual({ deviceId: 'd1', battery: 50 });
  });

  test('AC-19 newest first: two frames arrive in order, later frame sits on top', async () => {
    const push = installSimChannel();
    inject(push, 'touch', 7);
    inject(push, 'imu', 8, { action: 'picked' });
    await Promise.resolve();
    const events = feed();
    expect(events.map((e) => e.id)).toEqual(['8', '7']);
  });

  test('AC-20 capacity 5: injecting 7 events keeps 5, oldest trimmed, newest on top', async () => {
    const push = installSimChannel();
    for (let s = 10; s <= 16; s += 1) {
      inject(push, 'touch', s);
    }
    await Promise.resolve();
    const events = feed();
    expect(events).toHaveLength(5);
    expect(events[0].id).toBe('16');
    expect(events[4].id).toBe('12');
  });

  test('AC-19/AC-20 returned unsubscribe stops the subscription (re-hang semantics)', async () => {
    const push = installSimChannel();
    // assembleHome already hung collector A; hang a second one B, then stop B
    const stopB = startHomeEventCollector(getComm());
    inject(push, 'touch', 20);
    await Promise.resolve();
    expect(feed()).toHaveLength(2); // A and B both wrote (same frame, two collectors)
    stopB();
    inject(push, 'touch', 21);
    await Promise.resolve();
    expect(feed()).toHaveLength(3); // only A wrote the new frame (added one item)
  });
});
