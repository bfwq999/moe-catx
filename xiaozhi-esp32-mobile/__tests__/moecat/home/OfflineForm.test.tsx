/**
 * T10 / Offline form unit tests, written BEFORE the offline implementation (tasks.md T10).
 * Covers AC-27 three stages over real frame injection: battery 19 shows the low-battery bar plus
 * the warning battery form; battery 21 removes both; charging=true exempts the bar (charging is
 * not a low-battery alarm). The bar lives in the offline form (F-8); the battery warning icon
 * form lives in the status bar and follows the same threshold.
 * Frames are injected ONLY via installSimChannel().inject — no direct partition writes.
 */
import React from 'react';
import { installSimChannel, resetAllRegistries, hostTexts, act, create, unmountAllTrees } from '../../helpers/it-utils';
import { assembleDevicesMirror } from '../../helpers/test-utils';
import { MoeCatStoreProvider } from '../../../src/moecat/store/MoeCatStoreProvider';
import { HomeScreen } from '../../../src/moecat/home/HomeScreen';
import type { SimPushHandle } from '../../../src/moecat/comm/channel/sim';

const mounted: any[] = [];
let push: SimPushHandle;

async function renderHome(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <MoeCatStoreProvider>
        <HomeScreen />
      </MoeCatStoreProvider>,
    );
  });
  mounted.push(tree);
  return tree;
}

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  require('../../../src/moecat/home/assemble').assembleHome();
  // 20261111 归属过滤（AC-55）：state 帧仅在 devices 镜像 currentId 匹配时才被接纳，
  // 装配镜像使离线态帧样例可达 device 分区（帧样例 deviceId 与 currentId 一致）
  assembleDevicesMirror('d1');
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  for (const tree of mounted.splice(0)) {
    try {
      act(() => tree.unmount());
    } catch {
      // already unmounted
    }
  }
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('T10 OfflineForm', () => {
  test('AC-27 stage 1: battery 19 (<= threshold) shows the warning bar and the low battery form', async () => {
    const tree = await renderHome();
    await inject('state', 1, { deviceId: 'd1', online: false, battery: 19 });
    const texts = hostTexts(tree);
    expect(texts).toContain('小泡泡离线了'); // offline form present (precondition for the bar)
    expect(texts).toContain('电量低'); // low battery card (2026-11-07 按原型)
    expect(tree.root.find((n: any) => n.props?.testID === 'home-low-battery-bar')).toBeTruthy();
    expect(tree.root.find((n: any) => n.props?.testID === 'home-battery-icon-low')).toBeTruthy(); // status bar warning form
  });

  test('AC-27 stage 2: battery 21 removes both the bar and the battery warning form', async () => {
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', online: false, battery: 19 });
    await inject('state', 2, { deviceId: 'd1', battery: 21 });
    const tree = mounted[mounted.length - 1];
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-low-battery-bar')).toHaveLength(0);
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-battery-icon-low')).toHaveLength(0);
    expect(tree.root.find((n: any) => n.props?.testID === 'home-battery-icon-normal')).toBeTruthy();
    expect(hostTexts(tree)).toContain('21%');
  });

  test('AC-27 stage 3: charging=true exempts the low battery bar (charging is not an alarm)', async () => {
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', online: false, battery: 19, charging: true });
    const tree = mounted[mounted.length - 1];
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-low-battery-bar')).toHaveLength(0);
    // battery graphic shows the charging form while charging
    expect(tree.root.find((n: any) => n.props?.testID === 'home-battery-icon-charging')).toBeTruthy();
  });
});
