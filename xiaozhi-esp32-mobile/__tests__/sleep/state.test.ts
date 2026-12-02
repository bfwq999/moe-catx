/**
 * sleep 分区登记模块单测（owner 20261102_moecat-sleep，tasks.md T1/T4）。
 * 覆盖：分区注册与初始值（CHK-4/DEC-2）、五类语义写入（AC-4/AC-6/AC-11/AC-14 状态侧）、
 * sleep 事件增量回填（AC-17）、秒级 tick（AC-18 虚拟时钟 + 0 值/持续播放边界）、
 * 五类语义请求形状（AC-5/AC-8/AC-11/AC-14 请求侧，sim 回环应答）。
 * 真源：data-model.md §7.1/§7.§5/§6。
 */
import {
  SLEEP_INITIAL,
  SLEEP_NOISE_IDS,
  SLEEP_REAL_SCENE_IDS,
  SLEEP_SLICE_ID,
  SLEEP_THEME_IDS,
  applySleepEvent,
  dispatchSleepAction,
  registerSleepSlice,
  requestSleepNoise,
  requestSleepPlay,
  requestSleepStop,
  requestSleepTheme,
  requestSleepTimer,
  selectSleepNoise,
  setSleepNoise,
  setSleepTheme,
  setSleepTimer,
  snapshotSleep,
  startSleepFrameCollector,
  startSleepTicker,
  stopSleep,
  toggleSleepPlaying,
  type SleepSliceState,
} from '../../src/moecat/sleep/state';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetCommForTest, installChannel } from '../../src/moecat/comm/comm';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import { createSimChannel } from '../../src/moecat/comm/channel/sim';

function readSleep(): SleepSliceState {
  return store.read<SleepSliceState>(SLEEP_SLICE_ID);
}

/** 安装 sim 通道并记录全部上行请求形状（不真连网络） */
function installRecordingChannel(): { specs: Array<{ method: string; path: string; body?: unknown }> } {
  const specs: Array<{ method: string; path: string; body?: unknown }> = [];
  const channel: CommChannel = createSimChannel({});
  installChannel(channel);
  registerSimResponder((spec) => {
    specs.push(spec);
    return { ok: true };
  });
  return { specs };
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  registerSleepSlice();
});

afterEach(() => {
  jest.useRealTimers();
  (console.warn as jest.Mock).mockRestore();
});

describe('20261102_moecat-sleep state module', () => {
  test('DEC-2/CHK-4 partition registers with initial {60, rain, rain, false, 3600} and persist none', () => {
    expect(readSleep()).toEqual({ minutes: 60, noise: 'rain', theme: 'rain', playing: false, remain: 3600 });
    expect(SLEEP_INITIAL).toEqual(readSleep());
  });

  test('AC-4/AC-6 setSleepTimer switches the picked option and resets remain to the option total seconds', () => {
    setSleepTimer(30);
    expect(readSleep().minutes).toBe(30);
    expect(readSleep().remain).toBe(1800);
    setSleepTimer(0);
    expect(readSleep().minutes).toBe(0);
    expect(readSleep().remain).toBe(0);
  });

  test('AC-11 setSleepNoise switches noise and turns playing on (remain untouched)', () => {
    setSleepNoise('fireplace');
    expect(readSleep().noise).toBe('fireplace');
    expect(readSleep().playing).toBe(true);
    expect(readSleep().remain).toBe(3600);
  });

  test('AC-11 setSleepNoise writes noise and theme together (single scene dimension, 20261202_sleep-ui-merge-scene)', () => {
    // 主题卡随 UI 合并删除：白噪音档即场景档，点噪音 noise 与 theme 双字段同步同写
    setSleepNoise('fireplace');
    expect(readSleep().noise).toBe('fireplace');
    expect(readSleep().theme).toBe('fireplace');
    expect(readSleep().playing).toBe(true);
    // 离线降级路径同写 theme、不置播放态
    selectSleepNoise('cafe');
    expect(readSleep()).toEqual({ minutes: 60, noise: 'cafe', theme: 'cafe', playing: true, remain: 3600 });
    // setSleepTheme 保留（/theme 端点与回填兼容函数，UI 不再调用）
    setSleepTheme('rain');
    expect(readSleep().theme).toBe('rain');
    expect(readSleep().noise).toBe('cafe');
    expect(readSleep().minutes).toBe(60);
  });

  test('AC-14 toggle flips playing; stop resets playing=false and remain to current option total', () => {
    toggleSleepPlaying();
    expect(readSleep().playing).toBe(true);
    toggleSleepPlaying();
    expect(readSleep().playing).toBe(false);
    setSleepTimer(15);
    applySleepEvent({ remain: 100 });
    stopSleep();
    expect(readSleep().playing).toBe(false);
    expect(readSleep().remain).toBe(900);
  });

  test('AC-17 partial sleep event merges only carried fields (unknown fields ignored, no crash)', () => {
    applySleepEvent({ remain: 1200 });
    expect(readSleep()).toEqual({ minutes: 60, noise: 'rain', theme: 'rain', playing: false, remain: 1200 });
    applySleepEvent({ playing: false });
    expect(readSleep().playing).toBe(false);
    expect(readSleep().remain).toBe(1200);
    // 非法/未知字段整体忽略（不崩溃、不写入）；退役档位 id（star/wave）不再是合法回填值
    const before = readSleep();
    applySleepEvent({ noise: 'not-a-noise', theme: 'star', remain: 'x', bogus: 1 });
    expect(readSleep()).toEqual(before);
    applySleepEvent(undefined);
    expect(readSleep()).toEqual(before);
  });

  test('AC-17 frame collector carries only sleep frames into the partition (others ignored)', () => {
    const unlisten = startSleepFrameCollector({
      request: async () => ({ ok: true }),
      subscribe: (listener: (frame: { t: 'evt'; n: string; s: number; d?: Record<string, unknown> }) => void) => {
        listener({ t: 'evt', n: 'imu', s: 1, d: { remain: 1 } });
        listener({ t: 'evt', n: 'sleep', s: 2, d: { remain: 1200 } });
        return () => {};
      },
    } as never);
    expect(readSleep().remain).toBe(1200);
    unlisten();
  });

  test('AC-18 ticking with virtual clock: 3s -> exactly -3s while playing a concrete option; 0 -> stops; endless untouched', () => {
    jest.useFakeTimers();
    toggleSleepPlaying(); // playing=true, minutes=60, remain=3600
    const stopTicker = startSleepTicker();
    jest.advanceTimersByTime(3000);
    expect(readSleep().remain).toBe(3597);
    expect(readSleep().playing).toBe(true);

    // 减至 0 → 播放态转停止（AC-18 边界）
    applySleepEvent({ remain: 2 });
    jest.advanceTimersByTime(2000);
    expect(readSleep().remain).toBe(0);
    expect(readSleep().playing).toBe(false);

    // 持续播放档：推进 3 秒口径不变（AC-18 边界）
    setSleepTimer(0);
    toggleSleepPlaying(); // playing=true, minutes=0
    jest.advanceTimersByTime(3000);
    expect(readSleep().playing).toBe(true);
    expect(readSleep().remain).toBe(0);

    // 未播放不递减
    setSleepTimer(60);
    stopSleep();
    jest.advanceTimersByTime(3000);
    expect(readSleep().remain).toBe(3600);
    stopTicker();
  });

  test('AC-5/AC-8/AC-11/AC-14 semantic requests carry the exact registered shapes (single send per call after merge window)', async () => {
    const { specs } = installRecordingChannel();
    const p1 = requestSleepTimer(30);
    const p2 = requestSleepNoise('fireplace');
    const p3 = requestSleepTheme('fireplace');
    const p4 = requestSleepPlay(true);
    const p5 = requestSleepStop();
    await Promise.all([p1, p2, p3, p4, p5]);
    // 防抖合并窗口（机制 120ms）后逐一发出；五类 path/body 与 data-model §6 一一对应
    const byPath = new Map(specs.map((spec) => [spec.path, spec]));
    expect(byPath.get('/xiaozhi/app/sleep/timer')).toMatchObject({ method: 'POST', body: { minutes: 30 } });
    // F-8/AC-11（20261117_sleep-converge-real）：档位 id 即真实场景 id，请求体直发（无映射）
    expect(byPath.get('/xiaozhi/app/sleep/noise')).toMatchObject({ method: 'POST', body: { noise: 'fireplace' } });
    // F-8/AC-28（20261117_sleep-converge-real）：请求体直发档位 id（即真实场景 id，无 SLEEP_THEME_SCENE_MAP）
    expect(byPath.get('/xiaozhi/app/sleep/theme')).toMatchObject({ method: 'POST', body: { theme: 'fireplace' } });
    expect(byPath.get('/xiaozhi/app/sleep/play')).toMatchObject({ method: 'POST', body: { playing: true } });
    expect(byPath.get('/xiaozhi/app/sleep/stop')).toMatchObject({ method: 'POST', body: {} });
  }, 10000);
});

describe('20261202_sleep-six-scenes 档位为真实场景 id（AC-28 / AC-11）', () => {
  test('AC-28/AC-11 both legal id sets are the six real scene ids; requests carry the picked id verbatim', async () => {
    expect([...SLEEP_THEME_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
    expect([...SLEEP_NOISE_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
    expect([...SLEEP_REAL_SCENE_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
    const { specs } = installRecordingChannel();
    setSleepTheme('rain');
    await requestSleepTheme('rain');
    setSleepNoise('fireplace');
    await requestSleepNoise('fireplace');
    const themeSpecs = specs.filter((spec) => spec.path === '/xiaozhi/app/sleep/theme');
    const noiseSpecs = specs.filter((spec) => spec.path === '/xiaozhi/app/sleep/noise');
    expect(themeSpecs.map((spec) => (spec.body as { theme: string }).theme)).toEqual(['rain']);
    expect(noiseSpecs.map((spec) => (spec.body as { noise: string }).noise)).toEqual(['fireplace']);
  });
});

describe('20261110_sleep-playback-controls dispatch rollback (AC-27)', () => {
  test('AC-27 failed semantic response rolls the partition back to the click snapshot', async () => {
    // 点击前：30 分钟档 + 剩余 1000s + 播放中；乐观写入噪音后请求失败 → 整分区回滚快照
    setSleepTimer(30);
    applySleepEvent({ remain: 1000 });
    toggleSleepPlaying();
    const snapshot = snapshotSleep();
    setSleepNoise('fireplace');
    const failed = await dispatchSleepAction(snapshot, async () => ({
      ok: false,
      code: 'DEVICE_OFFLINE',
      message: '设备离线',
    }));
    expect(failed).toBe(true);
    expect(readSleep()).toEqual(snapshot);
  });

  test('AC-27 successful response keeps the optimistic write (server frame refines later)', async () => {
    setSleepTimer(30);
    toggleSleepPlaying();
    const snapshot = snapshotSleep();
    setSleepNoise('fireplace');
    const failed = await dispatchSleepAction(snapshot, async () => ({ ok: true, data: {} }));
    expect(failed).toBe(false);
    expect(readSleep().noise).toBe('fireplace');
    expect(readSleep().playing).toBe(true);
  });

  test('AC-27 dispatch never rejects and still rolls back when the action throws', async () => {
    const snapshot = snapshotSleep();
    setSleepTheme('fireplace');
    const failed = await dispatchSleepAction(snapshot, async () => {
      throw new Error('channel exploded');
    });
    expect(failed).toBe(true);
    expect(readSleep()).toEqual(snapshot);
  });
});

