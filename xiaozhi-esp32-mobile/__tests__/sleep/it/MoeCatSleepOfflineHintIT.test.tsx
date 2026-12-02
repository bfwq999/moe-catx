/**
 * AC-22（F-8 能力⑦ 设备离线提示与起播封锁，owner 20261108_sleep-offline-hint / 20261109_sleep-offline-play-guard）派生用例：
 * `device` 分区 `online === false` 时，睡眠页当前播放条下方渲染离线提示（文案经 `sleep.now.offlineHint` 键），
 * 且起播入口封锁——播放/暂停钮与停止钮禁用（点击零语义请求）、播放态自动转停止、
 * 白噪音可点但不触发播放（仅切选中噪音、不发请求）；未知态（`online` 未上报 / 分区缺失）与明确在线态
 * 提示不渲染、交互照旧（不禁用、不拦截）。
 * 装配同构：真渲染 MoeCatApp 全链，`state` 帧经机制层 sim 推送通道注入写 `device` 分区（不 store.write 直喂中间态）。
 */
import { assembleSleep } from '../../../src/moecat/sleep/index';
import { assembleHome } from '../../../src/moecat/home/assemble';
import {
  installSimChannel,
  resetAllRegistries,
  hostTexts,
  act,
  mountApp,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';
import { assembleDevicesMirror } from '../../../__tests__/helpers/test-utils';
import { registerSimResponder, type SimPushHandle } from '../../../src/moecat/comm/channel/sim';

let push: SimPushHandle;
let sentSpecs: Array<{ method: string; path: string; body?: unknown }>;

/** 注入一条下行推送帧（经机制层 sim 推送通道入口，帧解码/登记校验全走真实链路） */
async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** 冷启动并切至睡眠 Tab（真点击底部导航条目） */
async function mountOnSleepTab(): Promise<any> {
  const root = await mountApp();
  const sleepTab = root.root.find(
    (n: any) => n.props?.accessibilityLabel === '底部导航-睡眠' && typeof n.props?.onPress === 'function',
  );
  await act(async () => {
    sleepTab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
  return root;
}

function byTestId(root: any, testId: string): any {
  return root.root.find((n: any) => n.props?.testID === testId);
}

/** 是否存在某 testID 节点（findAll 不抛错，供「不渲染」断言用） */
function hasTestId(root: any, testId: string): boolean {
  return root.root.findAll((n: any) => n.props?.testID === testId).length > 0;
}

/** 等待机制层防抖合并窗口（120ms）流出发出请求并回落应答 */
async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleSleep(); // 复位后重装 sleep 域（分区/事件/资源/回填搬运）
  push = installSimChannel();
  assembleHome();
  // 复位后重注册 state/imu/touch（comm/registry.ts 顶层行不随 reset 重跑），否则 state 帧被整帧丢弃
  // 20261111 归属过滤（AC-55）：装配 devices 镜像 currentId，state 帧样例补同值 deviceId 才被接纳
  assembleDevicesMirror('d1');
  sentSpecs = [];
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return { ok: true };
  });
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('F-8/AC-22 offline hint and play guard', () => {
  // 已知离线态：播放条下方渲染离线提示 + 播放/停止钮禁用（点击零请求）
  test('AC-22 known offline state renders the hint and disables play/stop controls with zero requests', async () => {
    const root = await mountOnSleepTab();
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(false); // 注入前（未知态）不渲染
    await inject('state', 1, { deviceId: 'd1', online: false });
    const hint = byTestId(root, 'sleep-offline-hint');
    expect(hint).toBeTruthy();
    expect(hostTexts(root)).toContain('设备不在线，无法播放，请检查设备是否联网');
    // ② 播放/暂停与停止钮禁用（disabled 属性）
    expect(byTestId(root, 'sleep-toggle-play').props.disabled).toBe(true);
    expect(byTestId(root, 'sleep-stop').props.disabled).toBe(true);
    // 首页挂载的设备台账拉取（GET /xiaozhi/device/list，同 IT-11② 已知现象）先结算，再按增量断言
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    const before = sentSpecs.length;
    // 点击零请求（no-op 双保险；disabled 由渲染树承接）
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await flushRequests();
      byTestId(root, 'sleep-stop').props.onPress();
      await flushRequests();
    });
    expect(sentSpecs.length).toBe(before);
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(false);
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(true); // 提示保持
  });

  // 未知态（未上报 online / 分区缺失）与明确在线态：不渲染提示、交互照旧（不禁用、可发请求）
  test('AC-22 unknown and known online states render no hint and keep interactions enabled', async () => {
    const root = await mountOnSleepTab();
    // 分区写入但未带 online 字段 → 未知态不显示
    await inject('state', 1, { deviceId: 'd1', battery: 88 });
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(false);
    // 明确在线 → 不显示、按钮不禁用
    await inject('state', 2, { deviceId: 'd1', online: true });
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(false);
    expect(byTestId(root, 'sleep-toggle-play').props.disabled).toBe(false);
    expect(byTestId(root, 'sleep-stop').props.disabled).toBe(false);
    // 离线 → 显示（对照）
    await inject('state', 3, { deviceId: 'd1', online: false });
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(true);
    expect(byTestId(root, 'sleep-toggle-play').props.disabled).toBe(true);
    expect(byTestId(root, 'sleep-stop').props.disabled).toBe(true);
  });

  // ③④ 离线自动停止 + 白噪音可点但不触发播放（仅切选中噪音、不发请求）
  test('AC-22 going offline auto-stops playing and noise taps switch selection without triggering playback', async () => {
    const root = await mountOnSleepTab();
    await inject('state', 1, { deviceId: 'd1', online: true });
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300)); // 先等设备台账请求结算
    });
    // 在线起播：恰一次 play 请求 + 播放态翻转（按增量断言，前置含首页设备台账 GET）
    const baseline = sentSpecs.length;
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await flushRequests();
    });
    expect(sentSpecs.length).toBe(baseline + 1);
    expect(sentSpecs[sentSpecs.length - 1]).toMatchObject({
      method: 'POST',
      path: '/xiaozhi/app/sleep/play',
      body: { playing: true },
    });
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(true);
    // 转入离线：播放态自动转停止（不额外发出 stop 请求——本地封锁口径，与手动停止同写入入口）
    await inject('state', 2, { deviceId: 'd1', online: false });
    await flushRequests();
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(false);
    expect(sentSpecs).toHaveLength(baseline + 1); // 自动停止零新请求
    expect(byTestId(root, 'sleep-toggle-play').props.disabled).toBe(true);
    // 离线点白噪音：仅切选中噪音，不置播放态、不发请求（20261117 收敛后档位 id = 真实场景 id）
    await act(async () => {
      byTestId(root, 'sleep-noise-opt-fireplace').props.onPress();
      await flushRequests();
    });
    expect(byTestId(root, 'sleep-noise-opt-fireplace').props.accessibilityState?.selected).toBe(true);
    expect(byTestId(root, 'sleep-noise-opt-rain').props.accessibilityState?.selected).toBe(false);
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(false); // 不触发播放
    expect(sentSpecs).toHaveLength(baseline + 1); // 零新请求
    expect(sentSpecs[sentSpecs.length - 1].path).toBe('/xiaozhi/app/sleep/play'); // 末条仍为 play，无噪音语义请求
  });
});
