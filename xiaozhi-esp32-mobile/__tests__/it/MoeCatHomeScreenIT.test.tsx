/**
 * T12 / IT-1 (MoeCatHomeScreenIT): screen wiring -> first-screen assembly -> five zones ->
 * entry navigation (integration-test.md IP-1, five assertion groups; tasks.md T12).
 * Real dependencies: real MoeCatApp assembly chain (Store -> Gate(zero guards) -> Comm(sim) ->
 * Navigator), real nav/registry wiring, real HomeScreen + five zone components.
 * Frames (when any) go through the sim push handle; a network spy guards the zero-uplink rule.
 */
import { goBack } from '../../src/moecat/nav';
import { assembleHome } from '../../src/moecat/home/assemble';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import { MAIN_TABS } from '../../src/moecat/nav/registry';
import { registerDevicesSlice, applyServerList, DEVICES_SLICE_ID } from '../../src/moecat/device/store';
import { store, registerSlice } from '../../src/moecat/store/store';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';

let push: SimPushHandle;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  // mock 设备清单接口（GET /xiaozhi/device/list）：默认返回一台已绑定设备，避免真实网络
  jest.spyOn(globalThis, 'fetch').mockResolvedValue({
    ok: true,
    json: async () => ({
      success: true,
      devices: [
        { id: 1, user_id: 1, device_id: 'dev-1', device_name: '默认设备', is_default: true, status: 'online' },
      ],
    }),
  } as unknown as Response);
  resetAllRegistries();
  assembleHome(); // rebuild home partition + event registrations after the reset
  // seed 登录态：使首页进入时真正调用 listDevices 取设备清单（用户裁定：设备清单经接口获取）
  try {
    registerSlice({ id: 'session', initial: { signedIn: true, token: 't', registered: true }, owner: 'test' });
  } catch {
    try {
      store.write('session', { signedIn: true, token: 't', registered: true });
    } catch {
      // 分区已注册且不可覆盖：token 缺失时首页按「未登录停留」处理，不影响本套件主路径
    }
  }
  // 预置一台已注册设备：使顶部设备快捷入口呈设备名称（台账非空态；IP-1④ 专门测空台账态）
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
  (globalThis.fetch as jest.Mock).mockRestore?.();
});

describe('IP-1 MoeCatHomeScreenIT', () => {
  // 断言①：首屏渲染即 Main，五区节点齐备（AC-1/AC-13）
  test('IP-1① AC-1/AC-13 first screen is Main with all five zones rendered', async () => {
    const root = await mountApp();
    const texts = hostTexts(root);
    // status bar (badge + battery + icons), mood card, interact hint, entry cards, event bar
    expect(texts).toContain('未连接'); // connection badge
    expect(root.root.find((n: any) => n.props?.testID === 'home-status-bar')).toBeTruthy();
    expect(root.root.find((n: any) => n.props?.testID === 'home-battery-icon-normal')).toBeTruthy();
    expect(root.root.find((n: any) => n.props?.testID === 'home-wifi-icon-off')).toBeTruthy();
    // 20261107_home-device-entry：底部「设备管理」卡已移除；顶部设备快捷入口呈当前设备名称
    expect(root.root.findAll((n: any) => n.props?.testID === 'home-entry-device')).toHaveLength(0);
    expect(root.root.find((n: any) => n.props?.testID === 'home-device-entry')).toBeTruthy();
    expect(texts).toContain('测试设备'); // 台账非空 → 入口呈设备名称
    expect(texts).not.toContain('添加设备');
    expect(root.root.findAll((n: any) => n.props?.testID === 'home-add-device')).toHaveLength(0);
    const hint = root.root.find((n: any) => n.props?.testID === 'home-interact-hint');
    expect(hint).toBeTruthy();
    expect(hint.type).toBe(require('react-native').Text); // pure Text (AC-13)
    expect(texts).toContain('轻触我，和我互动吧～');
    expect(root.root.find((n: any) => n.props?.testID === 'home-entry-expr')).toBeTruthy();
    expect(root.root.find((n: any) => n.props?.testID === 'home-entry-watch')).toBeTruthy();
    expect(texts).toContain('暂无互动消息'); // event bar empty state
  });

  // 断言②：零推送冷启动未知态（AC-4）
  test('IP-1② AC-4 zero-push cold start renders unknown states and recovers on the first frame', async () => {
    const root = await mountApp();
    let texts = hostTexts(root);
    expect(texts).toContain('未连接');
    expect(texts).toContain('--');
    expect(texts.join()).not.toContain('0%'); // 0 must not fake a known value
    await inject('state', 1, { deviceId: 'd1', bound: true }); // bound 驱动徽标；心情卡已由台账非空呈现（2026-11-08 卡槽二分）
    texts = hostTexts(root);
    expect(texts).toContain('心情未知'); // mood unknown: the unknown-form card
    expect(texts).toContain('--');
    await inject('state', 2, { deviceId: 'd1', online: true, battery: 66, mood: 75 });
    texts = hostTexts(root);
    expect(texts).toContain('66%');
    expect(texts).toContain('75');
    expect(texts).toContain('设备在线');
    expect(texts.join()).not.toContain('--');
  });

  // 断言③：底部主导航呈现且「首页」选中（机制层 AC-4/AC-1 存在性）
  test('IP-1③ bottom main navigation is visible with the home tab selected', async () => {
    const root = await mountApp();
    const texts = hostTexts(root);
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
    const selected = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel.startsWith('底部导航-') &&
        n.props.accessibilityState?.selected === true,
    );
    expect(selected).toHaveLength(1);
    expect(selected[0].props.accessibilityLabel).toBe('底部导航-首页');
  });

  // 断言④：台账空（远端清单也空）进入首页停留 Main、顶部入口呈「添加设备」；点击 → 设备注册屏（20261107_home-device-entry）
  test('IP-1④ 未绑定（本地台账空）进入首页停留 Main，点击顶部入口进入设备注册屏', async () => {
    // 清空 beforeEach 预置的设备，使本地台账为空
    store.write(DEVICES_SLICE_ID, { list: [], currentId: null });
    const root = await mountApp();
    let texts = hostTexts(root);
    expect(texts).toContain('添加设备'); // 停留 Main，入口呈「添加设备」（无自动跳转）
    expect(texts).toContain('轻触我，和我互动吧～'); // 首页各区块正常呈现
    const entry = root.root.find((n: any) => n.props?.testID === 'home-device-entry');
    // 点击顶部入口 → 分发 helper 先拉服务端清单（2026-11-08 用户裁定，经 120ms 合并窗口发出）
    // → 空台账 → Pair1 配网向导（20261203_pair-align AC-22：入口改落首页栈）；等待须覆盖合并窗口 + 链路结算
    await act(async () => {
      entry.props.onPress();
      await new Promise((r) => setTimeout(r, 300));
    });
    texts = hostTexts(root);
    expect(root.root.findAll((n: any) => n.props?.testID === 'pair1-screen').length).toBeGreaterThan(0); // 20261203_pair-align AC-22：进入 Pair1 配网向导（屏节点呈现）
    // AC-106（20261112_cross-tab-back）：跨主入口子页为乙栈压栈层——按 AC-4 底部主导航在子页整体
    // 隐藏，聚焦栈改经「框架返回按钮弹回栈根」断言（弹回成功即证 Pair1 压在栈顶）。
    // 20261203_pair-align AC-22：空台账入口目标由 DeviceRegister（我的栈）改为 Pair1（首页栈），
    // 故弹回后聚焦应为「底部导航-首页」。
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await new Promise((r) => setTimeout(r, 120));
    });
    const selected = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel.startsWith('底部导航-') &&
        n.props.accessibilityState?.selected === true,
    );
    expect(selected).toHaveLength(1);
    expect(selected[0].props.accessibilityLabel).toBe('底部导航-首页'); // 弹回栈根（首页），聚焦「首页」
  });

  // 断言⑤：两入口卡导航往返 + 状态保持 + 全程零网络调用（AC-17/AC-18）
  test('IP-1⑤ AC-17/AC-18 entry cards navigate to Expr/Watch and back with state kept, zero network', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', online: true, bound: true, battery: 85, mood: 75 });
    await inject('touch', 2);
    // 导航容器延迟挂载首页，先等一个周期再记录网络基线（入口导航应零新增请求）
    await act(async () => {
      await new Promise((r) => setTimeout(r, 80));
    });
    const fetchMock = globalThis.fetch as jest.Mock;
    const baseline = fetchMock.mock.calls.length; // 基线：含进入首页的 listDevices 读取
    const assertHomeState = (): void => {
      const texts = hostTexts(root);
      expect(texts).toContain('85%'); // mood/battery preserved across navigation (partition singleton)
      expect(texts).toContain('75');
      expect(texts).toContain('被轻触了一下'); // feed preserved
    };

    // Expr entry
    const exprCard = root.root.find((n: any) => n.props?.testID === 'home-entry-expr');
    await act(async () => {
      exprCard.props.onPress();
      await new Promise((r) => setTimeout(r, 40));
    });
    expect(hostTexts(root)).toContain('表情主题包'); // 20261106_dh-expr-pack-ui：入口卡 → ExprPacks 列表页（F-16 双页形态）
    expect(hostTexts(root)).not.toContain('暂无互动消息'); // home zones unmounted on a sub page
    await act(async () => {
      goBack();
      await new Promise((r) => setTimeout(r, 40));
    });
    assertHomeState();

    // Watch entry
    const watchCard = root.root.find((n: any) => n.props?.testID === 'home-entry-watch');
    await act(async () => {
      watchCard.props.onPress();
      await new Promise((r) => setTimeout(r, 40));
    });
    expect(hostTexts(root)).toContain('时钟表盘'); // Watch placeholder screen
    await act(async () => {
      goBack();
      await new Promise((r) => setTimeout(r, 40));
    });
    assertHomeState();
    // 入口卡互动导航全程零新增网络请求（AC-18）：基线已含进入首页的 listDevices 读取，互动不新增
    expect(fetchMock.mock.calls.length).toBe(baseline);
  });
});
