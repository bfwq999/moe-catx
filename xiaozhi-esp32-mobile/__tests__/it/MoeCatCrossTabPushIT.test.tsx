/**
 * IP-17 / IT-17（MoeCatCrossTabPushIT · 20261112_cross-tab-back）：
 * 真实入口路径跨主入口压栈与返回（4 组断言照 integration-test.md IP-17）。
 * 链路：冷启动真装配（home tab 聚焦、me tab 从未访问）→ 首页设备快捷入口（home-device-entry，
 * 真实 onPress 委托 `navigateToDeviceManagement`：异步清单拉取后 then 分发）→ `navigateTo`
 * 跨主入口两步定向 → 乙 tab 子栈初始化 + 压栈 DeviceDetail → 外壳返回按钮 `goBack()` → 弹回乙根屏 Me。
 * 装配同构（编排路径同构）：真渲染完整装配（Store → LaunchGate → Comm(sim) → NavigationContainer
 * → BottomTabs → native-stack），不桩导航；真实 `registry.ts`；① 组禁止先切乙 tab 根做铺垫——
 * 恰好复现用户报告路径（lazy 乙栈上一步嵌套语法把目标屏设为栈根，返回恒无效）；
 * 镜像预置经真实写入口（首页挂载拉取 → `applyServerList`），测试不直写 devices 分区。
 */
import { navigateTo, goBack } from '../../src/moecat/nav';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { registerDevicesSlice } from '../../src/moecat/device/store';

let sentCount = 0;

beforeEach(() => {
  sentCount = 0;
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  // sim 回环应答：设备清单（首页挂载拉取与入口分发 helper 的 GET /xiaozhi/device/list）+ 其余请求通用应答
  registerSimResponder((spec) => {
    sentCount += 1;
    if (spec.path.includes('/device/list')) {
      return {
        ok: true,
        data: {
          devices: [{ device_id: 'dev-1', device_name: '泡泡一号', is_default: true, status: 'online' }],
        },
      };
    }
    return { ok: true };
  });
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

function hasTestId(root: any, testID: string): boolean {
  let found = false;
  const walk = (node: any): void => {
    if (!node || found) return;
    if (node.props?.testID === testID) {
      found = true;
      return;
    }
    for (const child of node.children ?? []) walk(child);
  };
  walk(root.toJSON());
  return found;
}

/** 点击真实树中指定 testID 节点的 onPress（宿主真树探测，不经测试自造回调） */
async function press(root: any, testID: string): Promise<void> {
  const node = root.root.find((n: any) => n.props?.testID === testID);
  await act(async () => {
    node.props.onPress();
    // 统一请求封装合并窗口（120ms）+ 分发 then + 导航分帧结算
    await new Promise((resolve) => setTimeout(resolve, 400));
  });
}

async function flush(ms: number): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

describe('IP-17 MoeCatCrossTabPushIT', () => {
  // 断言①（AC-106，编排路径同构）：冷启动（me tab 从未访问）点首页设备快捷入口跨主入口进 DeviceDetail
  // → 子页为乙栈压栈层（点返回按钮弹回乙根屏 Me）；lazy 乙栈上一步嵌套语法栈根化时本组必红
  test('IP-17① AC-106 冷启动跨主入口进子页为压栈层：返回按钮弹回乙主入口根屏', async () => {
    const root = await mountApp();
    await flush(300); // 首页挂载设备清单拉取结算（镜像就绪：dev-1 默认）
    expect(hasTestId(root, 'me-screen')).toBe(false); // 编排同构前置：me tab 从未访问（乙根屏未呈现）

    // 真实入口：首页设备快捷入口 onPress（委托 navigateToDeviceManagement：先拉清单后分发）
    await press(root, 'home-device-entry');
    expect(hasTestId(root, 'device-detail-screen')).toBe(true); // 子页呈现（压栈层）

    // 框架返回按钮 → 弹回乙主入口根屏 Me（栈根化时返回恒无效 → 本断言红）
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'device-detail-screen')).toBe(false); // 子页离开返回路径
    expect(hasTestId(root, 'me-screen')).toBe(true); // 呈现乙主入口根屏
  }, 30000);

  // 断言②（AC-106 前提无关性）：已访问乙 tab 前提变体——先切乙根屏再回首页，跨入口进子页行为与①一致
  test('IP-17② AC-106 已访问乙 tab 前提变体行为一致', async () => {
    const root = await mountApp();
    await flush(300);
    // 先访问乙 tab 根屏（me 栈初始化），再回首页主入口
    await act(async () => {
      navigateTo('Me');
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'me-screen')).toBe(true);
    await act(async () => {
      navigateTo('Main');
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    // 已回首页（native-stack 已挂载屏常驻真树，呈现判定用选中态而非节点缺席）
    const homeSelectedPremise = root.root.find(
      (n: any) =>
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel === '底部导航-首页' &&
        n.props.accessibilityState?.selected === true,
    );
    expect(homeSelectedPremise).toBeTruthy(); // 已回首页主入口

    // 跨主入口进子页（乙栈已有状态前提）
    await press(root, 'home-device-entry');
    expect(hasTestId(root, 'device-detail-screen')).toBe(true);
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'device-detail-screen')).toBe(false);
    expect(hasTestId(root, 'me-screen')).toBe(true);
  }, 30000);

  // 断言③（AC-4/AC-6 不回归）：同 tab 压栈与主屏 replace 状态交换
  test('IP-17③ AC-4/AC-6 同 tab 子页压栈返回与主屏 replace 不回归', async () => {
    const root = await mountApp();
    await flush(300);
    // 同 tab 压栈：home 栈内 Main → Watch（title-back 子页，栈深 +1）
    await act(async () => {
      navigateTo('Watch');
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'nav-shell')).toBe(true); // 子页外壳呈现（栈深 +1）
    await act(async () => {
      goBack();
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'nav-shell')).toBe(false); // 弹回 Main（主页面不套外壳）

    // 主屏 replace：Main ↔ Offline 状态交换，保持栈根（AC-4：Offline 属首页离线态主页面，
    // 底部主导航仍在且首页选中；Offline 按注册项 header='title-back' 套外壳）
    await act(async () => {
      navigateTo('Offline');
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    const homeSelected = root.root.find(
      (n: any) =>
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel === '底部导航-首页' &&
        n.props.accessibilityState?.selected === true,
    );
    expect(homeSelected).toBeTruthy(); // 主入口导航呈现且首页选中（replace 未换栈，AC-4）
    expect(hasTestId(root, 'nav-shell')).toBe(true); // Offline 按注册声明套统一外壳
    expect(hostTexts(root).join()).toContain('首页离线态'); // Offline 占位内容已呈现（replace 生效）
  }, 30000);

  // 断言④（AC-9 不退化）：导航与返回动作全程零后端调用增量
  // 口径：屏挂载自身的业务拉取（入口分发清单、详情挂载刷新）不计入——只断导航机制
  // （返回弹层 / 同栈 push / pop）零新增请求；序列目标屏均为无挂载拉取的屏（Me / DevMode 占位）
  test('IP-17④ AC-9 导航与返回动作零后端调用增量', async () => {
    const root = await mountApp();
    await flush(300);
    // 入口分发 helper 的清单拉取（业务请求，允许）；进入子页后其挂载刷新结算
    await press(root, 'home-device-entry');
    expect(hasTestId(root, 'device-detail-screen')).toBe(true);
    await flush(200);
    const baseline = sentCount; // 基线：导航动作开始前（屏业务拉取已结算）

    // 返回动作（框架返回按钮弹回 Me——Me 无挂载拉取）+ 同栈 push/pop（DevMode 占位屏）
    const back = root.root.find((n: any) => n.props?.testID === 'nav-shell-back');
    await act(async () => {
      back.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(hasTestId(root, 'me-screen')).toBe(true);
    await act(async () => {
      navigateTo('DevMode');
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    await act(async () => {
      goBack();
      await new Promise((resolve) => setTimeout(resolve, 120));
    });
    expect(sentCount).toBe(baseline); // 导航动作不产生任何后端网络调用（AC-9）
  }, 30000);
});
