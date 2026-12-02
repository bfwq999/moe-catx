/**
 * T-79 / IP-12 移动端侧（AC-1 / AC-5 / AC-11）：生产 net 装配注入真实 app WS 地址与
 * 登录态、五语义端点路径不变、白噪音只映射到两个真实场景、sleep 帧增量回填。
 * 本文件只做机制层单测；三端真实 E2E 由 xiaozhi-esp32-server/tests/it（IT-12）承载。
 */
import { registerSlice, store } from '../../../src/moecat/store/store';
import { createChannel } from '../../../src/moecat/comm/channel';
import { assembleSleep } from '../../../src/moecat/sleep/index';
import { resetAllRegistries, installSimChannel } from '../../../__tests__/helpers/it-utils';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import {
  SLEEP_NOISE_IDS,
  SLEEP_REAL_SCENE_IDS,
  SLEEP_THEME_IDS,
  applySleepEvent,
  requestSleepNoise,
  requestSleepTimer,
  requestSleepTheme,
  requestSleepPlay,
  requestSleepStop,
} from '../../../src/moecat/sleep/state';

/** 只桩 WebSocket 构造，不替换任何生产组件：装配函数与 options 均取自真实 App 入口。 */
class FakeWebSocket {
  static urls: string[] = [];
  url: string;
  onopen: (() => void) | null = null;
  onmessage: ((event: { data: unknown }) => void) | null = null;
  onclose: (() => void) | null = null;
  onerror: (() => void) | null = null;

  constructor(url: string) {
    this.url = url;
    FakeWebSocket.urls.push(url);
  }

  send(_data: string): void {}
  close(): void {}
}

// 会话水合依赖 AsyncStorage，单测里置为 no-op；其余导出与装配副作用保持真实。
jest.mock('../../../src/moecat/auth/index', () => ({
  ...jest.requireActual('../../../src/moecat/auth/index'),
  assembleSessionPersistence: jest.fn(),
}));

type NetOptions = {
  http?: { baseUrl?: string };
  ws?: { url?: string; authToken?: string };
};

let buildNetChannelOptions: () => NetOptions;

beforeAll(() => {
  (globalThis as { WebSocket?: unknown }).WebSocket = FakeWebSocket;
  // 桩就位后再加载生产装配入口，令真实 installChannel(net) 执行一次
  const app = require('../../../App');
  buildNetChannelOptions = app.buildNetChannelOptions;
});

beforeEach(() => {
  resetAllRegistries();
  assembleSleep();
});

/** 跨过统一请求封装的 120ms 合并窗口 */
function flush(): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, 160));
}

describe('IP-12 MoeCatSleepRealChannelIT', () => {
  test('AC-1 生产 net 装配注入真实 app WS 端点（非 sim、非空 url）', () => {
    const opts = buildNetChannelOptions();
    expect(opts.http?.baseUrl).toBeTruthy();
    expect(opts.ws?.url).toMatch(/\/xiaozhi\/app\/ws$/);
    expect(/^wss?:\/\//.test(opts.ws?.url ?? '')).toBe(true);
    // 未登录不建连（用户决策：未登录不需要推送通道）；登录态下 net 通道才建立下行连接——
    // 此处验证登录态装配同构：通道确实向注入的 WS 端点发起连接，而非只在配置对象里写了字符串
    registerSlice({
      id: 'session',
      initial: { signedIn: true, token: 'real-user-jwt', registered: false },
      persist: 'none',
      owner: 'test',
    });
    const ch = createChannel('net', opts);
    ch.push.start(() => {});
    expect(FakeWebSocket.urls.some((url) => url.endsWith('/xiaozhi/app/ws'))).toBe(true);
    ch.push.stop();
  });

  test('AC-1 登录态注入 WS 首帧认证凭据', () => {
    registerSlice({
      id: 'session',
      initial: { signedIn: true, token: 'real-user-jwt', registered: false },
      persist: 'none',
      owner: '20261108_sleep-real-e2e',
    });
    expect(buildNetChannelOptions().ws?.authToken).toBe('real-user-jwt');
  });

  test('AC-11 档位合法集为六个真实场景 id（UI id = 请求体 = 回填值）', () => {
    // 20261202_sleep-six-scenes：PAOPAO SleepOS 音源入库后开放六档，合法集即真实清单场景集
    expect([...SLEEP_REAL_SCENE_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
    // 20261117_sleep-converge-real：无映射层，档位合法集即真实清单场景集
    expect([...SLEEP_NOISE_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
    expect([...SLEEP_THEME_IDS]).toEqual(['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']);
  });

  test('AC-1/AC-11 五语义路径不变，请求体直发档位 id（无映射）', async () => {
    installSimChannel();
    const specs: Array<{ method: string; path: string; body?: unknown }> = [];
    registerSimResponder((spec) => {
      specs.push({ method: spec.method, path: spec.path, body: spec.body });
      return { ok: true };
    });

    await Promise.all([
      requestSleepTimer(30),
      requestSleepNoise('fireplace'),
      requestSleepTheme('rain'),
      requestSleepPlay(true),
      requestSleepStop(),
    ]);
    await flush();

    const byPath = new Map(specs.map((spec) => [spec.path, spec]));
    expect([...byPath.keys()].sort()).toEqual([
      '/xiaozhi/app/sleep/noise',
      '/xiaozhi/app/sleep/play',
      '/xiaozhi/app/sleep/stop',
      '/xiaozhi/app/sleep/theme',
      '/xiaozhi/app/sleep/timer',
    ]);
    expect(byPath.get('/xiaozhi/app/sleep/noise')?.body).toEqual({ noise: 'fireplace' });
    expect(byPath.get('/xiaozhi/app/sleep/timer')?.body).toEqual({ minutes: 30 });
    // F-8/AC-28（20261117_sleep-converge-real）：请求体直发档位 id（即真实场景 id，无映射）
    expect(byPath.get('/xiaozhi/app/sleep/theme')?.body).toEqual({ theme: 'rain' });
    expect(byPath.get('/xiaozhi/app/sleep/play')?.body).toEqual({ playing: true });
    expect(byPath.get('/xiaozhi/app/sleep/stop')?.body).toEqual({});
  });

  test('AC-5 服务端带真实场景 id 的 sleep 帧可增量回填睡眠分区', () => {
    applySleepEvent({ noise: 'fireplace', playing: true, remain: 600 });
    const state = store.read<{ noise: string; playing: boolean; remain: number }>('sleep');
    // 20261117 收敛：fireplace 即合法 UI 档位，同名直写不归一（不再 fireplace→fire）
    expect(state.noise).toBe('fireplace');
    expect(state.playing).toBe(true);
    expect(state.remain).toBe(600);
  });
});
