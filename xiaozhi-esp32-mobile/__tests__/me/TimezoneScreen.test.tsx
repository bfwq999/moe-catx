/**
 * Timezone 屏测试（owner 20261114_device-timezone，tasks.md T16；承载 IP-8 与 IT-5、AC-13、AC-14）。
 * 装配同构：单测段 = 真实 TimezoneScreen + sim 通道（registerSimResponder 网络桩，应答经真实通道
 * normalize 注入，不直喂 props）+ 真实状态中心；IT-5 段 = 真实根组件 MoeCatApp 全链
 * （Store → LaunchGate → Comm(sim) → Navigator → 统一外壳 + TimezoneScreen，不桩屏）
 * → me/timezone.ts 域单点 saveTimezone（comm.request，INV-1 破例 DEC-6）→ 分区回写。
 * 断言到值层：请求体 timezone_offset 值、分区回写值、反馈文案呈现（toast 职责承载，DM-CHA-02）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import { TimezoneScreen } from '../../src/moecat/me/TimezoneScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { navigateTo } from '../../src/moecat/nav/index';
import { registerMeTimezoneSlice, getTimezoneOffset, TIMEZONE_PRESETS } from '../../src/moecat/me/timezone';
import { registerLanguageSlice, setLanguage } from '../../src/moecat/i18n';
import { store } from '../../src/moecat/store/store';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries, hostTexts, act, create, mountApp, unmountAllTrees } from '../helpers/it-utils';

type Spec = { method: string; path: string; body?: unknown };
let specs: Spec[] = [];
let failMode: null | 'NO_DEVICE' = null;

function findPressableByTestId(root: any, testID: string): any {
  return root.root.findAll((n: any) => typeof n.props?.onPress === 'function' && n.props?.testID === testID)[0];
}

/** 宿主 JSON 树按 testID 计数（一节点一计；支持精确匹配或前缀谓词） */
function countByTestId(root: any, testId: string | ((id: string) => boolean)): number {
  let count = 0;
  const match = (id: unknown): boolean =>
    typeof id === 'string' && (typeof testId === 'string' ? id === testId : testId(id));
  const walk = (node: any): void => {
    if (!node) return;
    if (match(node.props?.testID)) count += 1;
    for (const child of node.children ?? []) walk(child);
  };
  walk(root.toJSON());
  return count;
}

/** sim 应答桩：记录 spec + 按模式应答（legacy 成功体 / legacy 失败体，均经真实通道 normalize） */
function installResponder(): void {
  registerSimResponder((spec: any) => {
    specs.push({ method: spec.method, path: spec.path, body: spec.body });
    if (spec.path === '/xiaozhi/timezone') {
      if (failMode === 'NO_DEVICE') {
        return { ok: false, code: 'NO_DEVICE', message: '您还没有绑定任何设备' };
      }
      const offset = (spec.body as { timezone_offset?: number })?.timezone_offset;
      return { ok: true, code: 'OK', data: { success: true, timezone_offset: offset } };
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
}

async function wait(ms: number): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, ms));
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerLanguageSlice('20261114_device-timezone'); // 生产同一装配入口（i18n 域）
  registerMeTimezoneSlice(); // 生产同一路径（App.tsx 装配 + ensureRegistered 兜底）
  setLanguage('zh');
  specs = [];
  failMode = null;
  installSimChannel();
  installResponder();
});

afterEach(() => {
  registerSimResponder(null);
  unmountAllTrees();
  jest.restoreAllMocks();
});

describe('TimezoneScreen（moecat-me 时区设置 · 20261114_device-timezone）', () => {
  // AC-13：屏内列出已登记时区预设、当前已选以环点/勾标记（初始默认 480 = utc8）
  test('AC-13 列出 12 项预设（tz.preset.*）且当前已选环点标记在 utc8（默认 480）', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(
        <ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Timezone')!}>
          <TimezoneScreen />
        </ScreenShell>,
      );
    });
    const texts = hostTexts(renderer).join('|');
    expect(texts).toContain('时区设置'); // tz.title（屏标题，外壳渲染）
    // 12 项预设齐备（键名 → tz.preset.<id>，文案 zh）
    expect(countByTestId(renderer, (id) => id.startsWith('me-tz-row-'))).toBe(TIMEZONE_PRESETS.length);
    expect(texts).toContain('UTC+8 北京/香港/新加坡');
    expect(texts).toContain('UTC-12');
    // 当前已选（初始 480 = utc8）环点标记：utc8 selected / utc_minus5 未选
    expect(findPressableByTestId(renderer, 'me-tz-row-utc8').props.accessibilityState.selected).toBe(true);
    expect(findPressableByTestId(renderer, 'me-tz-row-utc_minus5').props.accessibilityState.selected).toBe(false);
  });

  // AC-13：点击预设 → 本地选中态翻转（未保存前分区不变）
  test('AC-13 点击预设置本地选中态；未保存分区值不变、零上行', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(<TimezoneScreen />);
    });
    expect(getTimezoneOffset()).toBe(480); // 初始默认
    await act(async () => {
      findPressableByTestId(renderer, 'me-tz-row-utc_minus5').props.onPress();
      await wait(20);
    });
    expect(findPressableByTestId(renderer, 'me-tz-row-utc_minus5').props.accessibilityState.selected).toBe(true);
    expect(findPressableByTestId(renderer, 'me-tz-row-utc8').props.accessibilityState.selected).toBe(false);
    expect(getTimezoneOffset()).toBe(480); // 未保存分区不变
    expect(specs).toEqual([]); // 零上行（仅选中不触发请求）
  });

  // AC-14：保存 → 恰 1 次 comm.request POST /xiaozhi/timezone 携 timezone_offset → 分区回写 + 成功反馈
  test('AC-14 保存成功：恰 1 次上行携 timezone_offset（东为正分钟数）、分区回写所选值、成功反馈呈现', async () => {
    const writeSpy = jest.spyOn(store, 'write');
    let renderer: any;
    await act(async () => {
      renderer = create(<TimezoneScreen />);
    });
    await act(async () => {
      findPressableByTestId(renderer, 'me-tz-row-utc_minus5').props.onPress(); // 选 UTC-5（-300，非默认值证明回写来自本次保存）
      await wait(20);
    });
    await act(async () => {
      findPressableByTestId(renderer, 'me-tz-save').props.onPress();
      await wait(200); // comm.request 120ms 合并窗口 + sim 应答结算
    });
    // 恰 1 次上行，POST /xiaozhi/timezone，请求体含 timezone_offset = -300（值层断言）
    const tzSpecs = specs.filter((s) => s.path === '/xiaozhi/timezone');
    expect(tzSpecs).toHaveLength(1);
    expect(tzSpecs[0].method).toBe('POST');
    expect((tzSpecs[0].body as { timezone_offset?: number }).timezone_offset).toBe(-300);
    // 分区写入 spy 命中（唯一写入口）+ 值回写
    expect(writeSpy).toHaveBeenCalledWith('timezone', { timezoneOffset: -300 });
    expect(getTimezoneOffset()).toBe(-300);
    // 成功反馈呈现（toast 职责承载，DM-CHA-02）
    expect(hostTexts(renderer).join('|')).toContain('已保存，设备钟面将按新时区显示');
    writeSpy.mockRestore();
  });

  // AC-14：保存失败（NO_DEVICE）→ 错误反馈呈现、分区零写入
  test('AC-14 保存失败（NO_DEVICE）：错误反馈呈现且 timezone 分区零写入', async () => {
    failMode = 'NO_DEVICE';
    const writeSpy = jest.spyOn(store, 'write');
    let renderer: any;
    await act(async () => {
      renderer = create(<TimezoneScreen />);
    });
    await act(async () => {
      findPressableByTestId(renderer, 'me-tz-row-utc9').props.onPress(); // 选 UTC+9（540）
      await wait(20);
    });
    await act(async () => {
      findPressableByTestId(renderer, 'me-tz-save').props.onPress();
      await wait(200); // comm.request 120ms 合并窗口 + sim 应答结算
    });
    expect(specs).toHaveLength(1); // 上行确实发生
    expect(getTimezoneOffset()).toBe(480); // 分区保持默认（零写入）
    expect(writeSpy).not.toHaveBeenCalledWith('timezone', expect.anything());
    // 失败反馈呈现（错误前缀 + 服务端 message 透出）
    const feedback = hostTexts(renderer).join('|');
    expect(feedback).toContain('保存失败');
    expect(feedback).toContain('您还没有绑定任何设备');
    writeSpy.mockRestore();
  });

  // IT-5（IP-8）：真实根组件装配全链——统一外壳 + 预设列表 + 保存上行 + 分区回写（mobile 段）
  test('IT-5 真实根组件装配：navigateTo 进入、统一外壳承担返回、保存全链（上行→分区→反馈）', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateTo('Timezone');
      await wait(60); // 导航过渡
    });
    // 统一外壳承担标题与返回（屏内零自绘）；屏根渲染
    expect(countByTestId(root, 'me-timezone-screen')).toBe(1);
    expect(countByTestId(root, 'nav-shell-back')).toBe(1);
    expect(hostTexts(root).join('|')).toContain('时区设置');
    // 真实用户路径：点 UTC+0（0）→ 保存 → 上行 → 分区 → 反馈（一条链，不直喂 props）
    await act(async () => {
      findPressableByTestId(root, 'me-tz-row-utc0').props.onPress();
      await wait(20);
    });
    await act(async () => {
      findPressableByTestId(root, 'me-tz-save').props.onPress();
      await wait(200); // comm.request 120ms 合并窗口 + sim 应答结算
    });
    const tzSpecs = specs.filter((s) => s.path === '/xiaozhi/timezone');
    expect(tzSpecs).toHaveLength(1);
    expect((tzSpecs[0].body as { timezone_offset?: number }).timezone_offset).toBe(0);
    expect(getTimezoneOffset()).toBe(0);
    expect(hostTexts(root).join('|')).toContain('已保存，设备钟面将按新时区显示');
  }, 30000);
});
