/**
 * IT-13（IP-13）移动端侧（断言⑤ + §6.3 界面口径，owner 20261110_sleep-playback-controls）：
 * 语义请求失败态响应体 → 分区快照回滚（经登记模块唯一写入口）+ 播放条下方一行
 * sleep.error.requestFailed 提示（非弹窗；离线提示优先、二者不同时出现）；下一次成功
 * 请求清除提示。播放/暂停为同一钮 toggle、终止独立钮（AC-22 离线禁用口径不变）。
 * 装配同构：真渲染 MoeCatApp 全链 + 真 comm/request，sim 通道只固定服务端响应；
 * 服务端侧断言①②③④⑥由 xiaozhi-esp32-server/tests/test_sleep_playback_controls_it.py 承载。
 */
import { assembleSleep } from '../../src/moecat/sleep/index';
import { assembleHome } from '../../src/moecat/home/assemble';
import {
  installSimChannel,
  resetAllRegistries,
  hostTexts,
  act,
  mountApp,
  unmountAllTrees,
} from '../../__tests__/helpers/it-utils';
import { assembleDevicesMirror } from '../../__tests__/helpers/test-utils';
import { registerSimResponder, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { store } from '../../src/moecat/store/store';

/** 与 locales/zh.ts 的 sleep.error.requestFailed 取值一致（i18n 单源，编译期兜底） */
const ERROR_TEXT = '操作未生效，请检查设备后重试';

let push: SimPushHandle;
let sentSpecs: Array<{ method: string; path: string; body?: unknown }>;
/** 可变响应器：用例内按序切换失败/成功（默认失败，供回滚断言） */
let responderResult: { ok: boolean; code?: string; message?: string } = {
  ok: false,
  code: 'DEVICE_OFFLINE',
  message: '设备离线',
};

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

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

function hasTestId(root: any, testId: string): boolean {
  return root.root.findAll((n: any) => n.props?.testID === testId).length > 0;
}

async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleSleep();
  push = installSimChannel();
  assembleHome();
  // 20261111 归属过滤（AC-55）：装配 devices 镜像 currentId，state 帧样例补同值 deviceId 才被接纳
  assembleDevicesMirror('d1');
  sentSpecs = [];
  responderResult = { ok: false, code: 'DEVICE_OFFLINE', message: '设备离线' };
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return responderResult;
  });
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-13 断言⑤ 请求失败回滚与屏内提示（AC-27）', () => {
  test('AC-27 failed play request rolls the partition back and renders the inline error hint', async () => {
    const root = await mountOnSleepTab();
    // 首页挂载的设备台账拉取先结算，再按增量断言
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    expect(hasTestId(root, 'sleep-error-hint')).toBe(false);
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(false);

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
    // 分区快照回滚：playing 复原为 false（经登记模块唯一写入口，非页面直写）
    expect(store.read<any>('sleep').playing).toBe(false);
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(false);
    // 屏内一行提示（非弹窗），文案走 sleep.error.requestFailed；离线提示未出现
    expect(hasTestId(root, 'sleep-error-hint')).toBe(true);
    expect(hostTexts(root)).toContain(ERROR_TEXT);
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(false);
  });

  test('AC-27 next successful request clears the inline hint and keeps the optimistic state', async () => {
    const root = await mountOnSleepTab();
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await flushRequests();
    });
    expect(hasTestId(root, 'sleep-error-hint')).toBe(true);

    // 下一次请求成功：提示清除，乐观播放态保留（以服务端推帧回填为准）
    responderResult = { ok: true };
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await flushRequests();
    });
    expect(hasTestId(root, 'sleep-error-hint')).toBe(false);
    expect(store.read<any>('sleep').playing).toBe(true);
    expect(byTestId(root, 'sleep-toggle-play').props.accessibilityState?.selected).toBe(true);
  });

  test('AC-27 offline hint takes priority; offline clicks send no requests and never show the error hint', async () => {
    const root = await mountOnSleepTab();
    // 先等首页挂载的设备台账请求结算，再注入离线并取请求基线（同 offline IT 增量口径）
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    await inject('state', 1, { deviceId: 'd1', online: false });
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(true);
    expect(hasTestId(root, 'sleep-error-hint')).toBe(false);
    expect(byTestId(root, 'sleep-toggle-play').props.disabled).toBe(true);

    const before = sentSpecs.length;
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await flushRequests();
    });
    expect(sentSpecs.length).toBe(before);
    expect(hasTestId(root, 'sleep-error-hint')).toBe(false);
    expect(hasTestId(root, 'sleep-offline-hint')).toBe(true);
  });
});
