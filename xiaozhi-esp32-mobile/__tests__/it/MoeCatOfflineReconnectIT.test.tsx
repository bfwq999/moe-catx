/**
 * IP-9 / IT-9（MoeCatOfflineReconnectIT）：离线形态点「重新连接」→ 真实重连 → 服务端快照收敛。
 * 五组断言：AC-45 真实动作 / AC-46 当前设备快照收敛 + 真离线如实保持 + 非当前帧不结束 /
 * AC-47 连点防重 + 8000ms 兜底。真渲染 Store → Comm → Navigator → HomeScreen，
 * state 帧经真实 sim 通道注入，不直写 device/home 分区。
 */
import { assembleHome } from '../../src/moecat/home/assemble';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { HomeEventItem, HomeSliceState } from '../../src/moecat/home/slices';

let push: SimPushHandle;
let syncSpy: jest.SpyInstance;
let stopSpy: jest.SpyInstance;
let startSpy: jest.SpyInstance;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

function feed(): HomeEventItem[] {
  return (store.read<HomeSliceState>('home') as HomeSliceState).events;
}

function countTestId(root: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    (node.children ?? []).forEach(walk);
  };
  walk(root.toJSON());
  return count;
}

function reconnectButton(root: any): any {
  const found = root.root.findAll((n: any) => n.props?.testID === 'home-offline-reconnect');
  return found.length > 0 ? found[0] : null;
}

function isBusy(root: any): boolean {
  const btn = reconnectButton(root);
  // 常规形态下离线按钮不存在——视为非 busy（形态恢复的判据之一）
  if (!btn) return false;
  return btn.props?.disabled === true || hostTexts(root).includes('连接中…');
}

async function pressReconnect(root: any): Promise<void> {
  const btn = reconnectButton(root);
  expect(btn).toBeTruthy();
  await act(async () => {
    btn.props.onPress();
    await Promise.resolve();
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true, status: 'online' }]);
  push = installSimChannel();
  syncSpy = jest.spyOn(require('../../src/moecat/device/store'), 'syncDevicesFromServer').mockResolvedValue(true);
  stopSpy = jest.spyOn(require('../../src/moecat/comm/comm'), 'stopPush');
  startSpy = jest.spyOn(require('../../src/moecat/comm/comm'), 'startPush');
});

afterEach(() => {
  unmountAllTrees();
  syncSpy.mockRestore();
  stopSpy.mockRestore();
  startSpy.mockRestore();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-9 MoeCatOfflineReconnectIT', () => {
  test('IP-9① AC-45 离线点击 → 台账刷新与通道 stop/start 各一次 + busy 文案与 disabled', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    expect(countTestId(root, 'home-offline-form')).toBe(1);
    // HomeScreen 挂载时 useFocusEffect 已拉过一次台账；清零后只断言本次点击触发的动作
    syncSpy.mockClear();
    stopSpy.mockClear();
    startSpy.mockClear();
    await pressReconnect(root);
    expect(syncSpy).toHaveBeenCalledTimes(1);
    expect(stopSpy).toHaveBeenCalledTimes(1);
    expect(startSpy).toHaveBeenCalledTimes(1);
    expect(hostTexts(root)).toContain('连接中…');
    expect(isBusy(root)).toBe(true);
  });

  test('IP-9② AC-46 当前设备 online:true 快照 → busy 解除 + 常规形态恢复 + 流水保持', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, bound: true });
    await inject('touch', 2);
    const before = feed().map((e) => e.id);
    await inject('state', 3, { deviceId: 'd1', online: false });
    expect(countTestId(root, 'home-offline-form')).toBe(1);
    await pressReconnect(root);
    expect(isBusy(root)).toBe(true);
    await inject('state', 4, { deviceId: 'd1', online: true });
    expect(isBusy(root)).toBe(false);
    expect(countTestId(root, 'home-offline-form')).toBe(0);
    expect(hostTexts(root)).toContain('轻触我，和我互动吧～');
    expect(feed().map((e) => e.id)).toEqual(before);
  });

  test('IP-9③ AC-46 当前设备 online:false 快照 → 如实保持离线 + 按钮可再点 + 零失败文案', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    await pressReconnect(root);
    expect(isBusy(root)).toBe(true);
    await inject('state', 2, { deviceId: 'd1', online: false });
    expect(isBusy(root)).toBe(false);
    expect(countTestId(root, 'home-offline-form')).toBe(1);
    expect(hostTexts(root)).toContain('小泡泡离线了');
    expect(hostTexts(root)).not.toContain('连接失败');
    expect(reconnectButton(root)?.props?.disabled).not.toBe(true);
  });

  test('IP-9④ AC-46 非当前设备 state 帧 → busy 不解除 + 形态不变', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    await pressReconnect(root);
    expect(isBusy(root)).toBe(true);
    await inject('state', 2, { deviceId: 'other', online: true });
    expect(isBusy(root)).toBe(true);
    expect(countTestId(root, 'home-offline-form')).toBe(1);
  });

  test('IP-9⑤ AC-47 busy 期间连点防重 + 8000ms 兜底解除', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    jest.useFakeTimers();
    try {
      // 计数清零：排除挂载时 useFocusEffect 的台账拉取
      syncSpy.mockClear(); stopSpy.mockClear(); startSpy.mockClear();
      await pressReconnect(root);
      await pressReconnect(root);
      expect(syncSpy).toHaveBeenCalledTimes(1);
      expect(stopSpy).toHaveBeenCalledTimes(1);
      expect(startSpy).toHaveBeenCalledTimes(1);
      act(() => { jest.advanceTimersByTime(7999); });
      expect(isBusy(root)).toBe(true);
      act(() => { jest.advanceTimersByTime(1); });
      expect(isBusy(root)).toBe(false);
      expect(countTestId(root, 'home-offline-form')).toBe(1);
    } finally {
      jest.useRealTimers();
    }
  });
});
