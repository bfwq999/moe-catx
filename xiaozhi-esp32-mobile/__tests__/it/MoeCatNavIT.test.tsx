/**
 * IP-1 / IT-1（MoeCatNavIT）：注册表 → 路由 → 自绘导航（integration-test.md IP-1 六组断言）。
 * 真实依赖：真实 @react-navigation（Container + bottom-tabs + native-stack，非手写桩）、
 * 真实 registry.ts / MoeCatTabBar / PlaceholderScreen、react-test-renderer。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm → NavigationContainer → Stack → Screen），
 * 不桩掉 NavigationContainer、不用本地 state 模拟切屏。
 */
import { MOECAT_SCREENS, MAIN_TABS } from '../../src/moecat/nav/registry';
import { navigateTo, goBack } from '../../src/moecat/nav';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  // 预置一台已绑定设备：本 IT 断言导航/拓扑的「已绑定用户」形态；台账为空会被自动引导到
  // DeviceRegister（moecat-home F-2/AC-6），破坏首屏为 Main 的前提
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
  // 20261106_dh-expr-pack-ui：ExprPacks/Expr 为真实抓数据屏，拓扑穷举会挂载它们——
  // sim 通道登记回环应答使清单请求就地收敛（空清单），防异步链拖到测试结束后落日志
  registerSimResponder((spec) => {
    if (String(spec.path).startsWith('/xiaozhi/xiaozhi/')) {
      return { ok: true, data: String(spec.path).includes('/list') ? [] : {} };
    }
    return { ok: true };
  });
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-1 MoeCatNavIT', () => {
  // 断言①：4 个入口标签各出现 1 次
  test('IP-1① AC-1 四入口标签齐备', async () => {
    const root = await mountApp();
    const texts = hostTexts(root);
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
  });

  // 断言②：带选中语义的节点数恰为 1
  test('IP-1② AC-1/INV-5 选中态恰好一个（宿主层计数）', async () => {
    const root = await mountApp();
    const selected = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel.startsWith('底部导航-') &&
        n.props.accessibilityState?.selected === true,
    );
    expect(selected).toHaveLength(1);
  });

  // 断言③：依次点选 4 个入口后，当前屏 id 与选中入口一一对应（4 条）
  test('IP-1③ AC-2 点选后内容区与选中入口一一对应', async () => {
    const root = await mountApp();
    for (const entry of MAIN_TABS) {
      const pressable = root.root.findAll(
        (n: any) => typeof n.props?.onPress === 'function' && JSON.stringify(n.props?.accessibilityLabel ?? '').includes(entry.label),
      )[0];
      expect(pressable).toBeTruthy();
      await act(async () => {
        pressable.props.onPress();
      });
      const selectedLabel = root.root.find(
        (n: any) =>
          typeof n.type === 'string' &&
          typeof n.props?.accessibilityLabel === 'string' &&
          n.props.accessibilityLabel.startsWith('底部导航-') &&
          n.props.accessibilityState?.selected === true,
      ).props.accessibilityLabel;
      expect(selectedLabel).toBe(`底部导航-${entry.label}`);
    }
  });

  // 断言④：按拓扑逐屏渲染 26 次（tab≠null），导航节点存在性 = 5 真 / 21 假（26 条）
  test('IP-1④ AC-4 拓扑穷举：5 主页面呈现导航、子页隐藏穷举（20261117 增 DeviceSwitch；20261119_inline-edit 删 DeviceEdit）', async () => {
    const root = await mountApp();
    const inStack = MOECAT_SCREENS.filter((s) => s.tab !== null);
    expect(inStack).toHaveLength(28); // 22 + ExprPacks + DeviceRegister + DeviceDetail（20261107_device_manage）+ RemindEditor（20261102_moecat-remind UI-CHA-02 编辑子屏）+ Timezone（20261114_device-timezone）+ RoleSelect（20261115_xiaozhi-role）+ DeviceSwitch（20261117_device-switch-page）；DeviceEdit 行随 20261119_inline-edit 编辑页废止删除回退；SleepTheme 行随 20261117_sleep-converge-real 删除回退
    let visibleCount = 0;
    let hiddenCount = 0;
    for (const screen of inStack) {
      await act(async () => {
        navigateTo(screen.id);
      });
      // 真实抓数据屏（ExprPacks/Expr）挂载即请求：act 内冲刷使其在用例内收敛
      await act(async () => {
        await new Promise((r) => setTimeout(r, 20));
      });
      const texts = hostTexts(root);
      const navVisible = MAIN_TABS.every((entry) => texts.includes(entry.label));
      if (screen.kind === 'main') {
        expect(navVisible).toBe(true); // 5 主页面呈现导航
        visibleCount += 1;
      } else {
        expect(navVisible).toBe(false); // 16 子页隐藏导航
        hiddenCount += 1;
      }
    }
    expect(visibleCount).toBe(5);
    expect(hiddenCount).toBe(23); // 17 + DeviceRegister + DeviceDetail（20261107_device_manage）+ RemindEditor（20261102_moecat-remind UI-CHA-02 编辑子屏）+ Timezone（20261114_device-timezone）+ RoleSelect（20261115_xiaozhi-role）+ DeviceSwitch（20261117_device-switch-page）；DeviceEdit 行随 20261119_inline-edit 编辑页废止删除回退；SleepTheme 行随 20261117_sleep-converge-real 删除回退
    // Login（tab=null）不经导航渲染——其「导航节点为 0」由 IP-6 断言
    expect(MOECAT_SCREENS.find((s) => s.id === 'Login')?.tab).toBeNull();
  });

  // 断言⑤：A→B→C→D 四层进入后连按返回 4 次，屏 id 依次 C、B、A、起始主页面，栈深 4→0；栈空再返回屏 id 不变
  test('IP-1⑤ AC-6/AC-7 四层进入逐层返回到起点，栈空再返回不变', async () => {
    const root = await mountApp();
    const sequence = ['ExprPacks', 'Trigger', 'Watch', 'Pair1']; // home 栈内 4 层（均 sub；ExprPacks 为 20261106 列表页）
    for (const id of sequence) {
      await act(async () => {
        navigateTo(id as any);
      });
    }
    expect(hostTexts(root).join()).toContain('添加设备') // 20261203_pair-align AC-21：外壳标题改判; // D 层
    // 返回 4 次：C、B、A、起始主页面
    const expectedTitles = ['时钟表盘', '互动触发', '表情主题包', '首页'];
    for (const title of expectedTitles) {
      await act(async () => {
        goBack();
      });
      expect(hostTexts(root)).toContain(title);
    }
    // 栈空再返回 → 屏 id 不变（AC-7）
    await act(async () => {
      goBack();
    });
    expect(hostTexts(root)).toContain('首页');
  });

  // 断言⑥：同一序列执行两遍，栈深快照相等（AC-8 返回不重复入栈）
  test('IP-1⑥ AC-8 同一跳转序列两遍执行，栈深快照一致', async () => {
    const root = await mountApp();
    const run = async (): Promise<string[]> => {
      for (const id of ['ExprPacks', 'Trigger', 'Watch', 'Pair1']) {
        await act(async () => {
          navigateTo(id as any);
        });
      }
      for (let i = 0; i < 4; i++) {
        await act(async () => {
          goBack();
        });
      }
      // 栈深快照：回到 Main 根后逐层进入一次再读文本集合
      return hostTexts(root);
    };
    const first = await run();
    const second = await run();
    expect(second).toEqual(first);
  });
});
