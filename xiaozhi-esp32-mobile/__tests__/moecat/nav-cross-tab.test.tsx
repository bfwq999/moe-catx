/**
 * navigateTo 跨主入口两步定向 dispatch 契约单测（moecat-app T34 · 20261112_cross-tab-back）。
 * 冻结口径（design.md D-CHA-13）：跨主入口分支改**两步定向**——先 `navigate(tab)` 聚焦并
 * 初始化乙主入口栈（至其根屏），随后定向 `navigate(screen, params)` 压栈；**禁止**
 * `{screen:…}` 一步嵌套形态——bottom-tabs lazy 下乙栈从未访问时该语法把目标屏设为栈根
 * （index=0 无历史），返回恒无效（AC-106 缺陷根源）。
 * 「压栈层 vs 栈根」的真实行为归 IT-17（MoeCatCrossTabPushIT）真装配验证；本套件只锁
 * 机制侧 dispatch 契约（调用序列 / params 透传 / 未登记 id 零 dispatch / 同栈分支不回归），
 * 对分帧实现不敏感：fake timers 推进后断言最终序列。
 */
import { navigateTo, __setNavRef, type NavRefLike } from '../../src/moecat/nav';

interface RecordedCall {
  fn: string;
  args: unknown[];
}

/** 记录型 fake 导航引用（只记录、不改状态；getState 固定为冷启动 home 聚焦形态） */
function makeRecordingNav(overrides?: Partial<NavRefLike>): { ref: NavRefLike; calls: RecordedCall[] } {
  const calls: RecordedCall[] = [];
  const ref: NavRefLike = {
    navigate: (...args: unknown[]) => {
      calls.push({ fn: 'navigate', args });
    },
    replace: (...args: unknown[]) => {
      calls.push({ fn: 'replace', args });
    },
    goBack: () => {
      calls.push({ fn: 'goBack', args: [] });
    },
    canGoBack: () => false,
    getCurrentRoute: () => ({ name: 'Main' }),
    getState: () => ({
      index: 0,
      routes: [{ name: 'home', state: { index: 0 } }],
    }),
    ...overrides,
  };
  return { ref, calls };
}

/** 已访问过乙栈的形态（bottom-tabs 状态树含 me 路由且嵌套 state 已初始化） */
const VISITED_ME_STATE = {
  index: 0,
  routes: [
    { name: 'home', state: { index: 0 } },
    { name: 'me', state: { index: 0 } },
  ],
} as NavRefLike['getState'] extends () => infer S ? S : never;

/** 推进未决导航定时器（分帧退避实现时第二 dispatch 在此触发；同 tick 实现下为无操作） */
function flushNavTimers(): void {
  jest.runAllTimers();
}

beforeEach(() => {
  jest.useFakeTimers();
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  __setNavRef(null);
  jest.runOnlyPendingTimers();
  jest.useRealTimers();
  (console.warn as jest.Mock).mockRestore();
});

// AC-106（机制侧）：跨主入口 = 两步定向（先聚焦乙 tab、再定向压子页），禁一步嵌套形态
describe('AC-106 跨主入口两步定向 dispatch 契约', () => {
  test('AC-106 冷启动跨主入口 navigateTo(DeviceDetail)：先 navigate(me) 聚焦、后定向 navigate(DeviceDetail) 压栈，无 {screen} 一步嵌套', () => {
    const { ref, calls } = makeRecordingNav();
    __setNavRef(ref);

    navigateTo('DeviceDetail', { deviceId: 'dev-1' });
    flushNavTimers();

    // 第一步：聚焦并初始化乙主入口栈（单参数，不带 screen 载荷）
    expect(calls[0]).toEqual({ fn: 'navigate', args: ['me'] });
    // 第二步：对已初始化的乙栈定向压子页（params 原样透传）
    expect(calls[1]).toEqual({ fn: 'navigate', args: ['DeviceDetail', { deviceId: 'dev-1' }] });
    // 全程恰两步；不存在一步嵌套形态（{screen:…} 会把目标屏设为 lazy 乙栈的栈根）
    expect(calls).toHaveLength(2);
    for (const call of calls) {
      const payload = call.args[1] as { screen?: unknown } | undefined;
      expect(payload?.screen).toBeUndefined();
    }
  });

  test('AC-106 未登记 id 不产生任何 dispatch（不渲染空页）', () => {
    const { ref, calls } = makeRecordingNav();
    __setNavRef(ref);

    navigateTo('NoSuchScreen' as never);
    flushNavTimers();

    expect(calls).toHaveLength(0);
    expect(console.warn).toHaveBeenCalled(); // 可观察开发日志（api.md API-4）
  });

  test('AC-106 已访问乙栈前提：保持既有一步嵌套语法（同 tick 生效，前提无关性）', () => {
    const { ref, calls } = makeRecordingNav({
      getState: () => VISITED_ME_STATE,
      getCurrentRoute: () => ({ name: 'Main' }),
    });
    __setNavRef(ref);

    navigateTo('DeviceDetail', { deviceId: 'dev-1' });
    flushNavTimers();

    // 乙栈嵌套 state 已初始化 → 一步嵌套语法同 tick 压栈（历史口径：已访问过目标主入口则一切正常）
    expect(calls).toEqual([{ fn: 'navigate', args: ['me', { screen: 'DeviceDetail', params: { deviceId: 'dev-1' } }] }]);
  });

  test('AC-106 装配同步窗口（容器状态树未就绪）：初始主入口栈保持一步嵌套同 tick 生效（AC-4 同步调用不回归）', () => {
    const { ref, calls } = makeRecordingNav({ getState: () => undefined });
    __setNavRef(ref);

    // 目标屏注册在初始主入口栈（home）：同步窗口内该栈已初始化，保持同 tick 压栈
    navigateTo('Expr');
    flushNavTimers();

    expect(calls).toEqual([{ fn: 'navigate', args: ['home', { screen: 'Expr', params: undefined }] }]);
  });
});

// 回归：同栈分支行为不变（子页 push / 主屏 replace，AC-4/AC-6 既有口径）
describe('同栈分支不回归', () => {
  test('同 tab 子页 navigateTo(Watch)：单次 navigate 压栈、无聚焦步骤', () => {
    const { ref, calls } = makeRecordingNav();
    __setNavRef(ref);

    navigateTo('Watch');
    flushNavTimers();

    expect(calls).toEqual([{ fn: 'navigate', args: ['Watch'] }]);
  });

  test('同 tab 主页面 navigateTo(Offline)：replace 状态交换（保持栈根，AC-4）', () => {
    const { ref, calls } = makeRecordingNav();
    __setNavRef(ref);

    navigateTo('Offline');
    flushNavTimers();

    expect(calls).toEqual([{ fn: 'replace', args: ['Offline'] }]);
  });
});
