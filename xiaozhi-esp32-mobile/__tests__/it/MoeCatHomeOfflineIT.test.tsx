/**
 * T15 / IT-4 (MoeCatHomeOfflineIT): online flip -> in-page form branch -> bottom navigation
 * preserved -> re-pair navigation -> recovery -> low battery stages -> feed survives the
 * roundtrip (integration-test.md IP-4, five assertion groups; tasks.md T15).
 * Real dependencies: real mechanism assembly + sim channel injection, real HomeScreen/OfflineForm/
 * StatusBar, real navigation container and MoeCatTabBar. online flips are frame-driven only.
 */
import { goBack } from '../../src/moecat/nav';
import { assembleHome } from '../../src/moecat/home/assemble';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import { MAIN_TABS } from '../../src/moecat/nav/registry';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { HomeEventItem, HomeSliceState } from '../../src/moecat/home/slices';

let push: SimPushHandle;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

function feed(): HomeEventItem[] {
  return (store.read<HomeSliceState>('home') as HomeSliceState).events;
}

/** Count host-tree nodes carrying an exact testID (single node per host element). */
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

/** The three offline-form elements (illustration placeholder / title / re-pair entry). */
function assertOfflineElements(root: any): void {
  const texts = hostTexts(root);
  expect(texts).toContain('小泡泡离线了'); // offline title（2026-11-07 文案对齐原型）
  expect(texts).toContain('重新配网'); // repair entry copy
  expect(countTestId(root, 'home-offline-form')).toBe(1); // form subtree mounted (illustration inside)
  expect(countTestId(root, 'home-offline-repair')).toBe(1);
}

function assertNormalElements(root: any): void {
  const texts = hostTexts(root);
  expect(texts).toContain('轻触我，和我互动吧～'); // interact hint back
  expect(texts).toContain('表情主题包'); // entry cards back（2026-11-07 文案对齐原型）
  expect(countTestId(root, 'home-offline-form')).toBe(0); // offline subtree unmounted
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  // 预置已绑定设备：本 IT 断言离线/常规形态都停留在首页（无自动跳转；预置使顶部入口呈设备名称）
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-4 MoeCatHomeOfflineIT', () => {
  // 断言①：{online:false} → 离线三元素齐备 + 底部导航仍呈现 + 当前屏保持 Main 栈位（AC-25）
  test('IP-4① AC-25 online:false shows the offline form and keeps the bottom navigation on Main', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, bound: true }); // start normal
    assertNormalElements(root);
    await inject('state', 2, { deviceId: 'd1', online: false });
    assertOfflineElements(root);
    // bottom navigation preserved and still on the Main stack position (home tab selected)
    const texts = hostTexts(root);
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
    const selected = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        n.props?.accessibilityLabel === '底部导航-首页' &&
        n.props.accessibilityState?.selected === true,
    );
    expect(selected).toHaveLength(1); // Main stack position retained (in-page branch, no navigation)
  });

  // 断言②：点重新配网 → 当前屏 id = Pair2（AC-25）
  test('IP-4② AC-25 tapping re-pair navigates to Pair2', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    const repair = root.root.find((n: any) => n.props?.testID === 'home-offline-repair');
    await act(async () => {
      repair.props.onPress();
      await new Promise((r) => setTimeout(r, 40));
    });
    expect(hostTexts(root)).toContain('添加设备') // 20261203_pair-align AC-22：重新配网 → Pair1（外壳标题改判）; // Pair2 placeholder screen
    // sub page hides the bottom navigation (mechanism AC-4 base)
    expect(hostTexts(root)).not.toContain('睡眠');
  });

  // 断言③：{online:true} → 常规形态恢复、无重启（AC-26）
  test('IP-4③ AC-26 online:true restores the normal form without a restart', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    assertOfflineElements(root);
    await act(async () => {
      goBack(); // if the re-pair step pushed Pair2 in a prior scenario, return to Main first
    });
    await inject('state', 2, { deviceId: 'd1', online: true });
    assertNormalElements(root);
    expect(hostTexts(root)).toContain('首页'); // still on the home tab (no restart: same tree alive)
  });

  // 断言④：低电量三段（AC-27）：19 呈现 / 21 消失 / charging 豁免
  test('IP-4④ AC-27 low battery stages: bar at 19, gone at 21, exempt while charging', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: false, bound: true });
    await inject('state', 2, { deviceId: 'd1', battery: 19 });
    expect(hostTexts(root)).toContain('电量低'); // warning card（2026-11-07 按原型）
    expect(countTestId(root, 'home-low-battery-bar')).toBe(1);
    expect(countTestId(root, 'home-battery-icon-low')).toBe(1); // status bar battery warning form
    await inject('state', 3, { deviceId: 'd1', battery: 21 });
    expect(countTestId(root, 'home-low-battery-bar')).toBe(0); // both disappear
    expect(countTestId(root, 'home-battery-icon-low')).toBe(0);
    expect(countTestId(root, 'home-battery-icon-normal')).toBe(1);
    await inject('state', 4, { deviceId: 'd1', battery: 19, charging: true });
    expect(countTestId(root, 'home-low-battery-bar')).toBe(0); // charging exempts the alarm
    expect(countTestId(root, 'home-battery-icon-charging')).toBe(1); // charging form instead
  });

  // 断言⑤：离线往返前后事件条流水快照相等（AC-28）
  test('IP-4⑤ AC-28 event feed snapshot is identical across the offline roundtrip', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, bound: true });
    await inject('touch', 2);
    await inject('imu', 3, { action: 'shaken' });
    const snapshot = (): HomeEventItem[] =>
      feed().map((e) => ({ id: e.id, kind: e.kind, textKey: e.textKey, params: e.params, at: e.at }));
    const beforeOffline = snapshot();
    expect(beforeOffline).toHaveLength(2);
    // go offline: home zones (incl. the event bar) unmount but the partition feed must not change
    await inject('state', 4, { deviceId: 'd1', online: false });
    expect(snapshot()).toEqual(beforeOffline); // not cleared, not reordered
    // recover online: the feed renders again with the same items, first frame
    await inject('state', 5, { deviceId: 'd1', online: true });
    expect(snapshot()).toEqual(beforeOffline);
    const texts = hostTexts(root);
    expect(texts).toContain('被摇晃了一下'); // 单条事件条呈现最新一条（快照不受影响）
  });
});
