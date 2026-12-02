/**
 * T13 / IT-2 (MoeCatHomeFrameIT): push frames -> dual partitions -> five-zone consumption
 * (integration-test.md IP-2, seven assertion groups; tasks.md T13) plus the AC-7 no-auto-
 * navigation observation (bound=false period with virtual clock advance and more frames).
 * Real dependencies: real mechanism comm (sim channel + frame.ts single-point decode), real
 * events.ts/slices.ts/assemble.ts, real StoreProvider, real HomeScreen five zones.
 * Frames are injected ONLY via the sim push handle — tests never write partitions to feed values.
 * Note: host-tree assertions go through root.toJSON() (testIDs appear once per host node there,
 * while the instance tree duplicates them on composite+host nodes and a failing matcher over
 * instance arrays trips react-navigation context getters inside jest's printer).
 */
import { assembleHome } from '../../src/moecat/home/assemble';
import { getComm } from '../../src/moecat/comm/comm';
import { themeValues } from '../../src/moecat/theme/values';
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

/** Count host-tree nodes carrying a testID with the given prefix (one per rendered node). */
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

/** Flatten an RN style list into one object. */
function flatStyle(style: unknown): Record<string, unknown> {
  if (Array.isArray(style)) {
    return Object.assign({}, ...style.filter(Boolean).map((s) => flatStyle(s))) as Record<string, unknown>;
  }
  return (style ?? {}) as Record<string, unknown>;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  // 预置已绑定设备：本 IT 断言五区帧消费都停留在首页（无自动跳转；预置使顶部入口呈设备名称）
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-2 MoeCatHomeFrameIT', () => {
  // 断言①：{battery:85} 仅电量变、其余保持；再注 {online:true} 两值共存（AC-2）
  test('IP-2① AC-2 partial-field frames merge field by field at the screen level', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', battery: 85, bound: true }); // bound 驱动徽标；心情卡由台账非空呈现（2026-11-08 卡槽二分）
    let texts = hostTexts(root);
    expect(texts).toContain('85%');
    expect(texts).toContain('未连接'); // badge kept its zero-push value
    expect(texts).toContain('心情未知'); // mood untouched
    await inject('state', 2, { deviceId: 'd1', online: true });
    texts = hostTexts(root);
    expect(texts).toContain('85%'); // battery coexists
    expect(texts.join()).not.toContain('未连接'); // badge changed
    expect(texts).toContain('心情未知'); // mood still untouched
  });

  // 断言②：{online:true,charging:true} → 徽标「充电中」+ 电池充电形态；恢复 → 在线（AC-3）
  test('IP-2② AC-3 charging frame switches the badge and the battery form, and back', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, bound: true, charging: true });
    let texts = hostTexts(root);
    expect(texts).toContain('充电中'); // charging beats online (F-1)
    expect(countTestId(root, 'home-battery-icon-charging')).toBe(1);
    await inject('state', 2, { deviceId: 'd1', charging: false });
    texts = hostTexts(root);
    expect(texts).toContain('设备在线'); // back to the online badge
    expect(countTestId(root, 'home-battery-icon-normal')).toBe(1);
    expect(countTestId(root, 'home-battery-icon-charging')).toBe(0);
  });

  // 断言③：{mood:85→95} 档位四要素同帧切换且取值 = moodTier(95)（AC-10）
  test('IP-2③ AC-10 cross-tier mood frame switches label/tip/face/color together per moodTier(95)', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', mood: 85, bound: true }); // good tier（心情卡由台账非空呈现，2026-11-08 卡槽二分）
    expect(hostTexts(root)).toContain('开心');
    expect(countTestId(root, 'home-mood-face-good')).toBe(1);
    await inject('state', 2, { deviceId: 'd1', mood: 95 }); // cross tier -> happy
    const texts = hostTexts(root);
    expect(texts).toContain('超开心'); // label switched
    expect(texts).toContain('星星眼'); // tip switched（2026-11-07 文案对齐原型）
    expect(countTestId(root, 'home-mood-face-good')).toBe(0); // old face gone
    expect(countTestId(root, 'home-mood-face-happy')).toBe(1); // face switched
    // AC-11 path（2026-11-07 改由 home 令牌组承载；渐变文字以档位首色实色近似，spec 留痕）
    const numberNode = root.root.find((n: any) => n.props?.testID === 'home-mood-value');
    expect(flatStyle(numberNode.props.style).color).toBe(themeValues.home.moodHappy[0]);
  });

  // 断言④：touch + imu(picked) → 事件条两条对应文案、时间倒序、HH:MM（AC-19）
  test('IP-2④ AC-19 touch and imu frames become two feed items, newest first, HH:MM times', async () => {
    const root = await mountApp();
    await inject('touch', 3);
    await inject('imu', 4, { action: 'picked' });
    const texts = hostTexts(root);
    // 2026-11-07 拍板：事件条为单条状态条，只呈现最新一条（流水本身仍是两条，见下方 feed 断言）
    expect(texts).toContain('被拿了起来'); // newest (imu) rendered
    expect(texts).not.toContain('被轻触了一下'); // older item stays in the feed only
    expect(countTestId(root, 'home-event-item-4')).toBe(1); // newest item node
    expect(texts.filter((t) => /^\d{2}:\d{2}$/.test(t))).toHaveLength(1); // newest carries HH:MM
    const events = feed();
    expect(events.map((e) => e.kind)).toEqual(['imu', 'touch']); // newest first
    expect(events[0].at).toBeGreaterThanOrEqual(events[1].at);
  });

  // 断言⑤：底部设备管理卡已移除、顶部设备快捷入口按台账态呈现（20261107_home-device-entry，F-2/F-11/AC-36）；
  // bound 帧只驱动状态条徽标，不改变台账驱动的入口文案判据、不影响首页其余五区
  test('IP-2⑤ device entry card removed; bound frame leaves entry criterion and other zones unaffected', async () => {
    const root = await mountApp();
    expect(hostTexts(root)).not.toContain('添加你的第一台小泡泡'); // 添加卡文案不再呈现
    expect(countTestId(root, 'home-add-device')).toBe(0); // 添加设备卡已移除
    expect(countTestId(root, 'home-entry-device')).toBe(0); // 底部「设备管理」卡已移除
    expect(countTestId(root, 'home-device-entry')).toBe(1); // 顶部设备快捷入口呈现
    expect(hostTexts(root)).toContain('测试设备'); // 台账非空 → 入口呈设备名称
    await inject('state', 5, { deviceId: 'd1', bound: true });
    const texts = hostTexts(root);
    expect(texts.join()).not.toContain('未绑定设备');
    expect(texts).toContain('测试设备'); // bound 帧不改台账驱动的入口文案
    expect(countTestId(root, 'home-device-entry')).toBe(1);
    expect(texts).toContain('轻触我，和我互动吧～'); // other zones unaffected
    expect(texts).toContain('暂无互动消息');
  });

  // 断言⑥：连注 7 条事件（上限 5 + 2）→ 流水恒 5 条、最旧被裁（AC-20）
  test('IP-2⑥ AC-20 seven events keep the feed at 5 with the oldest trimmed', async () => {
    const root = await mountApp();
    for (let s = 10; s <= 16; s += 1) {
      await inject('touch', s);
    }
    const events = feed();
    expect(events).toHaveLength(5);
    expect(events[0].id).toBe('16'); // newest on top
    expect(events[4].id).toBe('12'); // oldest kept
    // UI = 单条事件条只呈现最新一条；容量 5 仍由写入侧裁剪（上方 feed 断言）
    const texts = hostTexts(root);
    expect(texts.filter((t) => t === '被轻触了一下')).toHaveLength(1);
  });

  // 断言⑦：未登记事件名帧 → 流水与各区不变，随后正常 touch 帧仍生效（AC-24）
  test('IP-2⑦ AC-24 unregistered event frame is dropped without pollution; next touch still lands', async () => {
    const root = await mountApp();
    const ignoredBefore = getComm().getCounters().ignoredFrames;
    await inject('ghost', 20, { whatever: 1 });
    expect(getComm().getCounters().ignoredFrames).toBe(ignoredBefore + 1); // mechanism dropped it
    expect(feed()).toHaveLength(0); // feed untouched
    expect(hostTexts(root)).toContain('未连接'); // zones untouched
    await inject('touch', 21);
    expect(feed()).toHaveLength(1); // next normal frame still works
    expect(hostTexts(root)).toContain('被轻触了一下');
  });

  // AC-7（任务指派落点）：bound=false 期间推进虚拟时钟 + 多帧注入，不发生任何自动导航
  test('AC-7 during bound=false, virtual clock advance plus more frames never auto-navigates off Main', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, battery: 50 }); // bound stays missing -> unbound period
    expect(hostTexts(root)).toContain('未绑定设备');
    jest.useFakeTimers();
    try {
      await act(async () => {
        jest.advanceTimersByTime(6000); // observation window >= 5s virtual clock
      });
      await inject('state', 2, { deviceId: 'd1', battery: 60 }); // frames keep arriving while unbound
      await act(async () => {
        jest.advanceTimersByTime(5000);
      });
      await inject('state', 3, { deviceId: 'd1', battery: 70 });
    } finally {
      jest.useRealTimers();
    }
    const texts = hostTexts(root);
    // still on Main: main navigation visible, home zones present, no Pair1 content, no auto push
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
    expect(texts).toContain('未绑定设备'); // unbound prompt persists (no auto navigation happened)
    expect(texts).toContain('70%'); // the frames were consumed while staying put
    expect(texts.join()).not.toContain('配网第 1 步'); // Pair1 never auto-opened
  });
});
