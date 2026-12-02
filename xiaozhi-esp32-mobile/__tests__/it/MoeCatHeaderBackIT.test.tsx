/**
 * IP-14 / IT-14（MoeCatHeaderBackIT）：框架返回按钮 ↔ goBack() ↔ 系统返回监听 ↔ 导航栈
 *（owner 20261110_moecat-header，integration-test.md IP-14 五组断言；补 AC-33 既有 IT 缺口）。
 * 真实依赖：真实导航装配与 react-test-renderer、平台取值按生产口径注入（Platform.OS='android'
 * 使 registerAndroidBackHandler 真实注册）、网络桩记录调用数。
 * 装配同构：真渲染根装配并注册真实的 registerAndroidBackHandler()，不用自造 navRef 桩替代
 * 导航状态机；子页系统返回的原生弹栈在 react-test-renderer 中不可驱动（无 native 层），
 * 断言②以「监听委托契约（返回 false 不消费）+ 同栈 goBack 驱动」口径落地，真实按键归 ⑤ UAT。
 */
import { Platform } from 'react-native';
import { BackHandler } from 'react-native';
import { navigateTo, goBack } from '../../src/moecat/nav';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';

let warnSpy: jest.SpyInstance;
let sentCount = 0;

beforeEach(() => {
  warnSpy = jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true, status: 'online' }]);
  registerSimResponder(() => {
    sentCount += 1;
    return { ok: true };
  });
});

afterEach(() => {
  unmountAllTrees();
  warnSpy.mockRestore();
  (console.error as jest.Mock).mockRestore();
});

/** 注入 android 平台取值并捕获真实 BackHandler 回调（生产同一注入口径） */
async function mountAndroidApp(): Promise<{ root: any; systemBack: () => boolean }> {
  Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
  let captured: (() => boolean) | null = null;
  jest
    .spyOn(BackHandler, 'addEventListener')
    .mockImplementation(((_evt: unknown, cb: (event?: unknown) => boolean | null | undefined) => {
      captured = cb as () => boolean;
      return { remove: () => { captured = null; } };
    }) as any);
  const root = await mountApp();
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 300)); // 首页设备台账请求结算
  });
  if (!captured) throw new Error('Android 返回监听未注册');
  return { root, systemBack: captured };
}

function currentRouteName(root: any): string | undefined {
  // 宿主层取当前路由（toJSON 真树计数，见 HeaderIT countByTestId 注记）
  let n = 0;
  const walk = (node: any): void => {
    if (node.props?.testID === 'nav-shell') n += 1;
    for (const c of node.children ?? []) walk(c);
  };
  walk(root.toJSON() as any);
  return n > 0 ? 'sub' : undefined;
}

describe('IP-14 MoeCatHeaderBackIT', () => {
  // 断言①：子页点框架返回按钮 → 回到上一屏、栈深减一
  test('IT-14① AC-52 shell back button pops one level back with state kept', async () => {
    const { root } = await mountAndroidApp();
    await act(async () => {
      navigateTo('Me');
      await flush60();
    });
    await act(async () => {
      navigateTo('Lang');
      await flush60();
    });
    expect(currentRouteName(root)).toBe('sub'); // 在子页（外壳在渲染树中）
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await flush60();
    });
    // 回到 Me 页签根屏：外壳消失（Me 不套外壳）
    expect(currentRouteName(root)).toBeUndefined();
    expect(hostTexts(root).join()).toContain('我的');
  }, 30000);

  // 断言②：子页系统返回 → 监听委托契约（不消费）+ 同栈 goBack 驱动后屏 id 与①一致
  test('IT-14② AC-54 system back in a sub page delegates to the same stack as the shell button', async () => {
    const { root, systemBack } = await mountAndroidApp();
    await act(async () => {
      navigateTo('Me');
      await flush60();
    });
    await act(async () => {
      navigateTo('Privacy');
      await flush60();
    });
    expect(currentRouteName(root)).toBe('sub');
    // 生产口径：子页内系统返回不消费（交给 native-stack 默认逐层返回）
    expect(systemBack()).toBe(false);
    // 测试驱动等价的栈弹层（原生层行为），与①共用同一导航状态机
    await act(async () => {
      goBack();
      await flush60();
    });
    expect(currentRouteName(root)).toBeUndefined();
    expect(hostTexts(root).join()).toContain('我的');
  }, 30000);

  // 断言③：栈根触发统一返回入口不弹空、不出现空白页
  test('IT-14③ AC-52 goBack at a stack root is a no-op without blank screen', async () => {
    const { root } = await mountAndroidApp();
    await act(async () => {
      navigateTo('Me');
      await flush60();
    });
    const textsBefore = hostTexts(root);
    expect(() => goBack()).not.toThrow();
    await act(async () => {
      await flush60();
    });
    expect(hostTexts(root)).toEqual(textsBefore); // 页面标识与内容不变
    expect(hostTexts(root).length).toBeGreaterThan(0); // 不空白
  }, 30000);

  // 断言④：非首页主入口系统返回回首页；首页系统返回触发退出回调（AC-33 不退化）
  test('IT-14④ AC-33 system back on a non-home tab goes home; on home it exits the app', async () => {
    const { root, systemBack } = await mountAndroidApp();
    await act(async () => {
      navigateTo('AI');
      await flush60();
    });
    expect(systemBack()).toBe(true); // 消费：切回首页主入口
    await act(async () => {
      await flush60();
    });
    const homeSelected = root.root.find(
      (n: any) =>
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel === '底部导航-首页' &&
        n.props.accessibilityState?.selected === true,
    );
    expect(homeSelected).toBeTruthy();
    // 首页主入口系统返回 → 不消费（交给系统退出应用）
    expect(systemBack()).toBe(false);
  }, 30000);

  // 断言⑤：两类返回触发的网络桩调用记录均为 0
  test('IT-14⑤ AC-54 neither back trigger issues any network call', async () => {
    const { root, systemBack } = await mountAndroidApp();
    const baseline = sentCount;
    await act(async () => {
      navigateTo('Me');
      await flush60();
    });
    await act(async () => {
      navigateTo('Lang');
      await flush60();
    });
    const beforeBack = sentCount;
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await flush60();
    });
    systemBack(); // 主入口层系统返回（回首页，消费）
    await act(async () => {
      await flush60();
    });
    expect(sentCount).toBe(beforeBack);
    expect(sentCount).toBe(baseline); // 全程零新增网络调用（导航动作零后端调用，AC-9/AC-54）
  }, 30000);
});

async function flush60(): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, 60));
}
