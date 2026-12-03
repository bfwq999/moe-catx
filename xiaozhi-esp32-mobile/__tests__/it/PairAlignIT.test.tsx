/**
 * 配网对齐集成测试（20261203_pair-align · AC-22，TC-CHA-03 断言组⑦）。
 * 真实装配 MoeCatApp（helpers/it-utils 同构链）：空台账首页「添加设备」入口 → Pair1
 * （禁止直跳注册屏/Pair2 绕过）；Pair1 发现设备 → 连接 → Pair2 链路可达（BLE 可用装配）；
 * OfflineForm「重新配网」去向静态断言（不得 navigateTo('Pair2') 反向偏差）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import fs from 'fs';
import path from 'path';
import {registerDevicesSlice} from '../../src/moecat/device/store';
import {
  __resetPairingForTest,
  __setScanResultForTest,
  __setWifiListForTest,
  setBleAvailableForTest,
} from '../../src/moecat/pairing/api';
import {installSimChannel, mountApp, resetAllRegistries, act, unmountAllTrees} from '../helpers/it-utils';
import type {SimPushHandle} from '../../src/moecat/comm/channel/sim';

let push: SimPushHandle;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice(); // 空台账（不预置设备）→ 首页「添加设备」态
  push = installSimChannel();
  __resetPairingForTest();
  __setWifiListForTest([]);
  void push;
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

async function flush(ms = 300): Promise<void> {
  await act(async () => {
    await new Promise((r) => setTimeout(r, ms));
  });
}

function press(tree: any, testID: string): void {
  const node = tree.root.findAll((n: any) => n.props?.testID === testID)[0];
  expect(node).toBeTruthy();
  act(() => {
    node.props.onPress();
  });
}

function hostTexts(root: any): string[] {
  const texts: string[] = [];
  const walk = (n: any): void => {
    if (!n) return;
    if (Array.isArray(n)) return n.forEach(walk);
    const kids = (n.children || []).filter((c: any) => typeof c === 'string').join('');
    if (kids) texts.push(kids);
    (n.children || []).forEach(walk);
  };
  walk(root.toJSON());
  return texts;
}

describe('PairAlignIT（AC-22）', () => {
  it('AC-22 空台账首页「添加设备」入口 → 当前屏 Pair1（配网向导）', async () => {
    const root = await mountApp();
    await flush();
    expect(root.root.findAll((n: any) => n.props?.testID === 'home-device-entry').length).toBeGreaterThan(0);
    press(root, 'home-device-entry');
    await flush(200);
    expect(root.root.findAll((n: any) => n.props?.testID === 'pair1-screen').length).toBeGreaterThan(0);
    const texts = hostTexts(root);
    expect(texts).toContain('添加设备'); // 外壳标题（AC-21 联动）
    expect(texts).not.toContain('配网第 1 步');
  });

  it('AC-22 Pair1 发现设备 → 连接 → Pair2（BLE 可用装配）', async () => {
    setBleAvailableForTest(true);
    // api.scan 会把友好名映射回标准广播名再交 scanDevices 过滤（CHK-4），故注入友好名
    __setScanResultForTest([{id: 'd1', name: 'Moe-Cat X', rssi: -40, bound: false}]);
    const root = await mountApp();
    await flush();
    press(root, 'home-device-entry'); // 空台账 → Pair1
    await flush(200);
    expect(root.root.findAll((n: any) => n.props?.testID === 'pair1-connect').length).toBeGreaterThan(0);
    press(root, 'pair1-connect');
    await flush(200);
    expect(root.root.findAll((n: any) => n.props?.testID === 'pair2-screen').length).toBeGreaterThan(0);
  });

  it('AC-22 OfflineForm「重新配网」去向为 Pair1（静态断言防反向偏差回归）', () => {
    const src = fs.readFileSync(path.join(__dirname, '../../src/moecat/home/OfflineForm.tsx'), 'utf8');
    expect(src).toContain("navigateTo('Pair1')");
    expect(src).not.toContain("navigateTo('Pair2')");
  });
});
