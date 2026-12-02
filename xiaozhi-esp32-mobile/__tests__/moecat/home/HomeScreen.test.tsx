/**
 * T8 / Home screen unit tests, written BEFORE the screen implementation (tasks.md T8).
 * Covers: AC-4 (zero-push unknown states), AC-12 (presentation-layer clamp + one-time record,
 * missing-field frames keep values), AC-13/AC-14 (interact hint pure Text / zero events / zero
 * requests), AC-23 (five state fields each reach their consumer element), AC-6 first half
 * (bound missing treated as unbound).
 * Frames are injected ONLY via installSimChannel().inject — tests never write partitions directly.
 */
import React from 'react';
import { Text } from 'react-native';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { installSimChannel, resetAllRegistries, hostTexts, act, create, unmountAllTrees } from '../../helpers/it-utils';
import { MoeCatStoreProvider } from '../../../src/moecat/store/MoeCatStoreProvider';
import { store } from '../../../src/moecat/store/store';
import { HomeScreen } from '../../../src/moecat/home/HomeScreen';
import type { SimPushHandle } from '../../../src/moecat/comm/channel/sim';

// 2026-11-08 用户裁定（首页每次聚焦主动拉取设备台账）：拉取以 store 层替身承接——
// 本文件只断言「每次挂载（聚焦）恰调一次 syncDevicesFromServer」；拉取→落镜像→分区订阅的真实链路
// 由 DeviceStore/DeviceNav 单测与 MoeCatHomeScreenIT 装配同构覆盖
jest.mock('../../../src/moecat/device/store', () => {
  const actual = jest.requireActual('../../../src/moecat/device/store');
  return { ...actual, syncDevicesFromServer: jest.fn(() => Promise.resolve(false)) };
});

const mounted: any[] = [];

let push: SimPushHandle;

const Stack = createNativeStackNavigator();

async function renderHome(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <MoeCatStoreProvider>
        {/* 首页 2026-11-14 起改 useFocusEffect 每次聚焦重拉（修残留旧设备缺陷），
            useFocusEffect 需要 navigation 对象——同 RemindScreen.test.tsx 先例包真实导航容器 */}
        <NavigationContainer>
          <Stack.Navigator>
            <Stack.Screen name="Main" component={HomeScreen} />
          </Stack.Navigator>
        </NavigationContainer>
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

/** 预置非空台账（404 卡槽二分判据 = 台账，2026-11-08 ui.md §3.6；空台账用例不调用）。 */
function presetLedger(): void {
  const { registerDevicesSlice, applyServerList } = require('../../../src/moecat/device/store');
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  // mock 设备清单接口（GET /xiaozhi/device/list）：默认返回空清单，避免真实网络；具体用例可覆盖
  jest.spyOn(globalThis, 'fetch').mockResolvedValue({
    ok: true,
    json: async () => ({ success: true, devices: [] }),
  } as unknown as Response);
  resetAllRegistries();
  require('../../../src/moecat/home/assemble').assembleHome();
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
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
  (globalThis.fetch as jest.Mock).mockRestore?.();
});

describe('T8 HomeScreen', () => {
  test('AC-4 zero-push cold start: badge Not connected, battery unknown --, empty feed, no crash', async () => {
    const tree = await renderHome();
    const texts = hostTexts(tree);
    expect(texts).toContain('未连接'); // connection badge unknown value
    expect(texts).toContain('--'); // battery unknown value (0 must not fake known)
    expect(texts).toContain('暂无互动消息'); // event bar empty state
    // 404 卡槽台账二分（2026-11-08 ui.md §3.6）：台账空 → 虚线添加卡（原型 noDevice 卡），
    // 心情卡不渲染（未知态卡归台账非空后，AC-23 回归用例覆盖）
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-mood-card')).toHaveLength(0);
    // Pressable 在测试渲染器下 testID 会复制到多个 host 节点：断言「已呈现」即可（消失态 AC-23 用例仍用 0）
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-add-device').length).toBeGreaterThan(0);
    expect(texts).toContain('添加你的第一台小泡泡'); // 虚线卡标题对齐原型
  });

  test('AC-4 any normal frame recovers known states after zero-push start', async () => {
    presetLedger(); // 2026-11-08 卡槽二分：台账非空 → 心情卡在槽位呈现
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', online: true, battery: 50, mood: 80, bound: true });
    const tree = mounted[mounted.length - 1];
    const texts = hostTexts(tree);
    expect(texts).toContain('设备在线');
    expect(texts).toContain('50%');
    expect(texts).toContain('80');
    expect(texts).not.toContain('未连接');
  });

  test('AC-12 out-of-range mood clamps to 0/100 with a one-time record; same value warns once', async () => {
    presetLedger(); // 2026-11-08 卡槽二分：台账非空 → 心情卡在槽位呈现
    await renderHome();
    await inject('state', 2, { deviceId: 'd1', mood: -5 });
    let tree = mounted[mounted.length - 1];
    expect(hostTexts(tree)).toContain('0'); // clamped presentation value
    const moodWarns = () =>
      (console.warn as jest.Mock).mock.calls.filter((args: any[]) => String(args[0]).includes('out-of-range mood')).length;
    expect(moodWarns()).toBe(1);
    await inject('state', 3, { deviceId: 'd1', mood: -5 }); // same out-of-range value again
    expect(moodWarns()).toBe(1); // deduped: no repeated warning
    await inject('state', 4, { deviceId: 'd1', mood: 150 });
    tree = mounted[mounted.length - 1];
    expect(hostTexts(tree)).toContain('100');
    expect(moodWarns()).toBe(2); // a different out-of-range value records once more
    // partition raw value is NOT rewritten by the presentation clamp (write stays comm-layer only)
    expect(store.read<Record<string, unknown>>('device')).toMatchObject({ mood: 150 });
  });

  test('AC-12 frames without the mood field keep the presented value unchanged', async () => {
    presetLedger(); // 2026-11-08 卡槽二分：台账非空 → 心情卡在槽位呈现
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', mood: 42 });
    await inject('state', 2, { deviceId: 'd1', battery: 66 }); // no mood field
    const texts = hostTexts(mounted[mounted.length - 1]);
    expect(texts).toContain('42'); // mood untouched
    expect(texts).toContain('66%'); // battery updated
  });

  test('AC-12 out-of-range battery clamps too (one-time record per field+value)', async () => {
    // 20261111 归属过滤（AC-55）：state 帧到达须装配镜像 currentId（帧 deviceId 与之一致）
    presetLedger();
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', battery: -1 });
    const tree = mounted[mounted.length - 1];
    expect(hostTexts(tree)).toContain('0%');
    const batteryWarns = (console.warn as jest.Mock).mock.calls.filter((args: any[]) =>
      String(args[0]).includes('out-of-range battery'),
    ).length;
    expect(batteryWarns).toBe(1);
  });

  test('AC-13 interact hint is a pure Text node: no event props on it or any ancestor, no pressable ancestor', async () => {
    const tree = await renderHome();
    const hint = tree.root.find((n: any) => n.props?.testID === 'home-interact-hint');
    expect(hint).toBeTruthy();
    expect(hint.type).toBe(Text); // pure Text node
    // walk the node and its whole ancestor chain
    let node: any = hint;
    while (node) {
      for (const key of ['onPress', 'onPressIn', 'onPressOut', 'onLongPress']) {
        expect(node.props?.[key]).toBeUndefined();
      }
      const typeName = typeof node.type === 'string' ? node.type : String(node.type?.displayName ?? node.type?.name ?? '');
      expect(typeName).not.toMatch(/Pressable|Touchable|Button/);
      node = node.parent;
    }
  });

  test('AC-13 the hint copy literal never appears in src/moecat/home (resolved via the copy key)', async () => {
    const fs = require('fs') as typeof import('fs');
    const walk = (dir: string): string[] => {
      const hits: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = `${dir}/${entry.name}`;
        if (entry.isDirectory()) hits.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name) && fs.readFileSync(full, 'utf8').includes('轻触我')) hits.push(full);
      }
      return hits;
    };
    expect(walk('src/moecat/home')).toEqual([]);
  });

  test('AC-14 press attempt on the hint: zero network calls, zero partition writes, content unchanged', async () => {
    const tree = await renderHome();
    const before = hostTexts(tree).join('|');
    const fetchSpy = jest.spyOn(globalThis, 'fetch');
    const writeSpy = jest.spyOn(store, 'write');
    const hint = tree.root.find((n: any) => n.props?.testID === 'home-interact-hint');
    await act(async () => {
      // press attempt: invoke any handler a pressable would carry (none exist on a pure Text)
      hint.props.onPress?.();
      hint.props.onPressIn?.();
      hint.props.onLongPress?.();
    });
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(writeSpy).not.toHaveBeenCalled();
    expect(hostTexts(tree).join('|')).toBe(before);
    writeSpy.mockRestore();
    fetchSpy.mockRestore();
  });

  test('AC-23 battery field alone updates battery only; connection badge and mood keep their values', async () => {
    presetLedger(); // 2026-11-08 卡槽二分：台账非空 → 心情卡在槽位呈现
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', battery: 85 });
    const texts = hostTexts(mounted[mounted.length - 1]);
    expect(texts).toContain('85%');
    expect(texts).toContain('未连接'); // badge unchanged
    expect(texts).toContain('心情未知'); // mood still unknown
  });

  test('AC-23 online field alone flips the badge (bound missing shown as unbound) while battery stays', async () => {
    // 20261111 归属过滤（AC-55）：state 帧到达须装配镜像 currentId（帧 deviceId 与之一致）
    presetLedger();
    await renderHome();
    await inject('state', 1, { deviceId: 'd1', battery: 85 });
    await inject('state', 2, { deviceId: 'd1', online: true });
    const texts = hostTexts(mounted[mounted.length - 1]);
    expect(texts).toContain('未绑定设备'); // bound missing treated as unbound (F-2)
    expect(texts).not.toContain('未连接'); // badge changed from the unknown value
    expect(texts).toContain('85%'); // battery coexists (AC-2)
  });

  test('AC-23 charging field alone switches badge to Charging with the charging battery form', async () => {
    // 20261111 归属过滤（AC-55）：state 帧到达须装配镜像 currentId（帧 deviceId 与之一致）
    presetLedger();
    await renderHome();
    await inject('state', 3, { deviceId: 'd1', online: true, bound: true });
    await inject('state', 4, { deviceId: 'd1', charging: true });
    const tree = mounted[mounted.length - 1];
    const texts = hostTexts(tree);
    expect(texts).toContain('充电中'); // charging beats online (F-1)
    expect(tree.root.find((n: any) => n.props?.testID === 'home-battery-icon-charging')).toBeTruthy();
  });

  test('AC-23 mood field alone updates the mood card value and tier elements', async () => {
    presetLedger(); // 2026-11-08 卡槽二分：台账非空 → 心情卡在槽位呈现
    await renderHome();
    await inject('state', 5, { deviceId: 'd1', mood: 66 });
    const tree = mounted[mounted.length - 1];
    const texts = hostTexts(tree);
    expect(texts).toContain('66'); // mood value
    expect(texts).toContain('平静'); // tier label for 40..69
  });

  test('AC-23 bound field drives the badge only; the slot stays ledger-driven', async () => {
    // 20261111 归属过滤（AC-55）前提更新：state 帧只在镜像 currentId 匹配时被接纳，
    // 「空台账 + state 帧到达」在新契约下不可达（fail-closed 全丢）；空台账 UI 态
    // 由 AC-4 zero-push 用例覆盖（添加卡呈现）。本用例保留回归意图（FB-20261108）：
    // bound 上报只驱动徽标、卡槽判据仍只读台账（bound 帧不切出/不塌陷卡槽）。
    presetLedger();
    await renderHome();
    await inject('state', 6, { deviceId: 'd1', bound: true });
    const tree = mounted[mounted.length - 1];
    const texts = hostTexts(tree);
    expect(texts).not.toContain('未绑定设备'); // badge consumer unchanged (StatusBar)
    // 回归（FB-20261108-home-slot-bound-vs-ledger）：bound 上报后台账判据不变——
    // 台账非空 → 心情卡仍在槽位（未被 bound 切塌）、添加卡不因 bound 出现
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-mood-card').length).toBeGreaterThan(0);
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-add-device')).toHaveLength(0);
    expect(texts).toContain('表情主题包'); // the other zones are unaffected
  });

  test('AC-23 ledger non-empty with zero device facts renders the unknown mood card (no slot collapse)', async () => {
    // 回归（2026-11-08 用户验收「心情值块没做」）：台账非空、bound 未上报象限原双判据两不命中
    // → 槽位塌陷、入口卡上移遮 hero；现台账单点二分 → 心情卡未知态呈现（AC-4/INV-5）
    presetLedger();
    await renderHome();
    const tree = mounted[mounted.length - 1];
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-mood-card').length).toBeGreaterThan(0);
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-add-device')).toHaveLength(0);
    expect(hostTexts(tree)).toContain('心情未知'); // mood never pushed → unknown-form card
    // 2026-11-08 第 7 轮纠偏：未知态保持原型整行结构（标题组/表情缩略占位/「--」/分隔齐全）
    expect(hostTexts(tree)).toContain('当前心情');
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-mood-face-unknown').length).toBeGreaterThan(0);
  });

  test('AC-6 台账空进入首页不自动跳转；右上入口与虚线添加卡同呈「添加设备」，点击进入设备注册屏', async () => {
    // 20261107_home-device-entry：撤销自动跳转——停留首页；第 2 轮纠偏（SPEC-CHA-02）：
    // 入口定稿品牌区同行右上角，404 卡槽恢复虚线添加卡（同文案键/同分发目标）
    const nav = require('../../../src/moecat/nav/index');
    const { registerDevicesSlice, applyServerList } = require('../../../src/moecat/device/store');
    registerDevicesSlice(); // 已装配但台账为空（生产首次启动形态）
    applyServerList([]); // 空台账（分发按拉取后的台账判定——2026-11-08 用户裁定每次先拉再分发）
    const spy = jest.spyOn(nav, 'navigateTo');
    const tree = await renderHome();
    expect(spy).not.toHaveBeenCalled(); // 无自动导航，停留 Main
    const entry = tree.root.find((n: any) => n.props?.testID === 'home-device-entry');
    expect(entry).toBeTruthy(); // 右上设备快捷入口呈现
    const addCard = tree.root.find((n: any) => n.props?.testID === 'home-add-device');
    expect(addCard).toBeTruthy(); // 404 卡槽虚线添加卡呈现（AC-6 扩展）
    expect(hostTexts(tree)).toContain('添加设备'); // 台账空 → device.add 文案
    await act(async () => {
      addCard.props.onPress(); // 虚线卡点击 → 分发 helper 先拉（本文件替身）再分发 → 空台账 → DeviceRegister
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(spy).toHaveBeenCalledWith('DeviceRegister');
    spy.mockRestore();
  });

  test('AC-7 台账非空进入首页不发生自动导航、顶部入口呈设备名称、五区正常渲染', async () => {
    const nav = require('../../../src/moecat/nav/index');
    const { registerDevicesSlice, applyServerList } = require('../../../src/moecat/device/store');
    registerDevicesSlice();
    applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
    const spy = jest.spyOn(nav, 'navigateTo');
    const tree = await renderHome();
    expect(spy).not.toHaveBeenCalled();
    const texts = hostTexts(tree);
    expect(texts).toContain('测试设备'); // 顶部入口呈当前设备名称（非「添加设备」）
    expect(texts).toContain('未连接'); // 状态条
    expect(texts).toContain('轻触我，和我互动吧～'); // 互动提示
    expect(texts).toContain('表情主题包'); // 入口卡
    expect(texts).toContain('暂无互动消息'); // 事件条
    // 2026-11-08 卡槽二分回归：台账非空 + 设备事实零推送 → 心情卡未知态在槽位呈现（不塌陷）
    expect(tree.root.findAll((n: any) => n.props?.testID === 'home-mood-card').length).toBeGreaterThan(0);
    expect(texts).toContain('心情未知');
    spy.mockRestore();
  });

  test('AC-8 台账由空 → 非空 → 顶部入口即时由「添加设备」切换为设备名称，全程无自动导航', async () => {
    const nav = require('../../../src/moecat/nav/index');
    const { registerDevicesSlice, applyServerList } = require('../../../src/moecat/device/store');
    registerDevicesSlice(); // 空台账
    const spy = jest.spyOn(nav, 'navigateTo');
    let tree = await renderHome();
    expect(hostTexts(tree)).toContain('添加设备'); // 空台账态文案
    expect(spy).not.toHaveBeenCalled(); // 无自动跳转
    act(() => {
      applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]); // 台账写入 → 分区变更通知重渲染
    });
    await act(async () => {
      await Promise.resolve(); // 冲刷分区通知微任务
    });
    tree = mounted[mounted.length - 1];
    expect(hostTexts(tree)).toContain('测试设备'); // 切换为当前设备名称
    expect(spy).not.toHaveBeenCalled(); // 全程无自动导航
    spy.mockRestore();
  });

  test('2026-11-08 用户裁定：首页挂载每次主动拉取设备台账（每次挂载恰一次 sync，无 loaded 门控）', async () => {
    const { syncDevicesFromServer } = require('../../../src/moecat/device/store');
    const sync = syncDevicesFromServer as unknown as jest.Mock;
    presetLedger(); // 台账非空态挂载也照常拉取（真相在服务端，不做门控）
    await renderHome();
    expect(sync).toHaveBeenCalledTimes(1);
    await renderHome(); // 再次挂载 → 再拉一次（每次挂载都主动拉）
    expect(sync).toHaveBeenCalledTimes(2);
  });
});
