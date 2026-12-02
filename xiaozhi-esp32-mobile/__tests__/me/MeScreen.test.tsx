/**
 * Me 屏测试（owner 20261102_moecat-me，tasks.md T5/T6；承载 IP-1/IP-2/IP-3/IP-7 与 IT-1、IT-4）。
 * 装配同构：真实根组件 MoeCatApp 全链 + sim 通道；登录态经生产 UI 路径建立（sim 应答真实登录，不直喂 store）；
 * 设备事实仅经 sim push 帧注入（通信层为 device 分区唯一写入口，INV-3）；navigateToDeviceManagement 以
 * jest.spyOn 命名空间透传（默认保留真实分发 + 记录调用，AC-11/IT-4 双兑现）。
 */
import React from 'react';
import { Text } from 'react-native';
import * as deviceNav from '../../src/moecat/device/nav';
import '../../src/moecat/auth'; // 装配登记：session 分区 + 登录守卫（生产同一路径）
import { registerAuth } from '../../src/moecat/auth/index';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { registerLanguageSlice, getLanguage, setLanguage } from '../../src/moecat/i18n';
import { store } from '../../src/moecat/store/store';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { assembleHome } from '../../src/moecat/home/assemble'; // 重装 home 域推送事件登记（state/imu/touch；reset 后需重装配）
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import { goBack } from '../../src/moecat/nav/index';

// 透传 spy：记录调用次数、默认保留真实分发（渲染期属性查找必然命中 spy，规避 RN preset 下
// jest.mock 工厂实例不一致的坑）——AC-11 调用断言 + IT-4 路由断言双兑现
const navSpy = jest.spyOn(deviceNav, 'navigateToDeviceManagement');

/** 按子树文本找可点节点（真实用户视角寻址；MoeCatAuthSessionIT 同款） */
function findPressableByText(root: any, text: string): any {
  return root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) =>
      n.findAll((m: any) => typeof m.props?.children === 'string').some((m: any) => String(m.props.children).includes(text)),
    );
}

/** 按 testID 找可点节点（Me 分组行/按钮寻址） */
function findPressableByTestId(root: any, testID: string): any {
  return root.root.findAll((n: any) => typeof n.props?.onPress === 'function' && n.props?.testID === testID)[0];
}

/** 切到底部导航「我的」（自绘 TabBar 无障碍标签寻址；MoeCatNavIT 同款） */
async function gotoMeTab(root: any): Promise<void> {
  const tab = root.root.findAll((n: any) => n.props?.accessibilityLabel === '底部导航-我的')[0];
  await act(async () => {
    tab.props.onPress();
    await new Promise((r) => setTimeout(r, 40));
  });
}

/** 经生产登录 UI 建立已登录态（sim 应答；零真实网络） */
async function loginViaUi(root: any): Promise<void> {
  const phoneInput = root.root.findByProps({ placeholder: '请输入手机号' });
  const codeInput = root.root.findByProps({ placeholder: '6 位验证码' });
  await act(async () => {
    phoneInput.props.onChangeText('13800138000');
    codeInput.props.onChangeText('123456');
  });
  const agreeRow = root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => String(n.props?.accessibilityLabel ?? '').includes('我已阅读并同意'));
  await act(async () => {
    agreeRow.props.onPress();
  });
  const submit = findPressableByText(root, '登录');
  await act(async () => {
    submit.props.onPress();
    await new Promise((r) => setTimeout(r, 140));
  });
}

/** 已登录并进入 Me 屏 */
async function openMeScreen(): Promise<any> {
  const root = await mountApp();
  await loginViaUi(root);
  await gotoMeTab(root);
  return root;
}

let push: SimPushHandle | null = null;
let fetchSpy: jest.SpyInstance;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  fetchSpy = jest.spyOn(global, 'fetch');
  resetAllRegistries();
  assembleHome(); // reset 清空推送事件登记后按生产装配路径重装（MoeCatHomeDeviceStateIT 同款）
  registerAuth();
  registerDevicesSlice(); // 台账分区（用例内按需 applyServerList）
  applyServerList([]); // 空台账预置（分发按拉取后的台账判定——2026-11-08 用户裁定）
  registerLanguageSlice('20261102_moecat-me'); // 语种清单归 moecat-me（locales/index 登记口径）
  setLanguage('zh');
  registerSimResponder((spec: any) => {
    if (String(spec?.path ?? '').includes('/user/login')) {
      return { ok: true, data: { token: 'jwt-me-1', registered: true } };
    }
    return { ok: true, data: {} };
  });
  push = installSimChannel();
  navSpy.mockClear();
});

afterEach(() => {
  unmountAllTrees();
  fetchSpy.mockRestore();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('MeScreen（moecat-me 五屏交付）', () => {
  test('AC-1 未绑定态：头像卡呈现头像/标题/编辑入口，副标题为未绑定文案（真实根组件装配）', async () => {
    const root = await openMeScreen();
    const texts = hostTexts(root);
    expect(texts).toContain('我的 Moe-Cat'); // me.title（冻结值）
    expect(texts).toContain('设备绑定、网络设置、固件升级'); // me.subtitleUnbound（分区空=未绑定）
    expect(texts).toContain('退出登录'); // me.signout
    // 头像经 asset('me.avatar') 取用（T4 登记）；编辑入口存在（UI-only，DEC-3）
    expect(root.root.find((n: any) => n.props?.testID === 'me-avatar')).toBeTruthy();
    expect(findPressableByTestId(root, 'me-edit-btn')).toBeTruthy();
    expect(fetchSpy).not.toHaveBeenCalled(); // INV-1
  });

  test('AC-1 已绑定态：state 帧经通信层写设备分区后，副标题按型号与固件插值', async () => {
    const root = await openMeScreen();
    // 20261111 归属过滤（AC-55）：state 帧仅在 deviceId 与镜像 currentId 一致时被接纳，
    // 已绑定态用例装配非空台账（beforeEach 预置的是空台账）
    applyServerList([{ id: 'd1', name: '测试设备', isDefault: true, status: 'online' }]);
    await act(async () => {
      push?.inject(JSON.stringify({ t: 'evt', n: 'state', s: 1, d: { deviceId: 'd1', model: 'XD', fw: '1.0.0' } }));
      await new Promise((r) => setTimeout(r, 30)); // 等调度式通知（微任务 flush）+ 重渲染
    });
    // 设备事实分区由通信层写入（INV-3），非空 → 绑定态副标题插值
    expect(store.read<Record<string, unknown>>('device')).toEqual({ deviceId: 'd1', model: 'XD', fw: '1.0.0' });
    expect(hostTexts(root)).toContain('Moe-Cat XD · 固件 v1.0.0'); // me.subtitleBound 插值
  });

  test('AC-2 两分组卡 7 行齐备（⟵F-CHA-01 增时区行）；逐行点击到达目标屏、goBack 返回 Me（未交付屏走占位骨架）', async () => {
    const root = await openMeScreen();
    const texts = hostTexts(root).join();
    // 7 行标题（我的设备=device.entry；时区设置=F-CHA-01 增行；其余 5 行）
    expect(texts).toContain('设备管理');
    expect(texts).toContain('语言设置');
    expect(texts).toContain('时区设置'); // me.timezone（20261114_device-timezone F-7 / AC-13）
    expect(texts).toContain('提醒设置');
    expect(texts).toContain('隐私权限');
    expect(texts).toContain('帮助与反馈');
    expect(texts).toContain('关于我们');
    // 分组标题
    expect(texts).toContain('设备与个性化');
    expect(texts).toContain('账户与支持');
    // 逐行点击 → 目标屏呈现 → goBack 返回 Me（栈深 +1 的往返证明）
    const cases: Array<[string, string]> = [
      ['me-row-lang', '语言设置'],
      ['me-row-timezone', '时区设置'], // F-7 / AC-13：Timezone 屏（已交付）
      ['me-row-remind', '提醒设置'], // Remind 未交付 → 占位骨架（moecat-app AC-6）
      ['me-row-privacy', '隐私权限'], // 外壳标题取注册项 nav.title.Privacy（20261110_moecat-header；屏内旧标题随自绘头部移除）
      ['me-row-help', '帮助与反馈'],
      ['me-row-about', '关于我们'],
    ];
    for (const [testID, targetTitle] of cases) {
      await act(async () => {
        findPressableByTestId(root, testID).props.onPress();
        await new Promise((r) => setTimeout(r, 30));
      });
      expect(hostTexts(root)).toContain(targetTitle);
      await act(async () => {
        goBack();
        await new Promise((r) => setTimeout(r, 30));
      });
      expect(hostTexts(root)).toContain('我的 Moe-Cat');
    }
  });

  test('AC-3 退出登录：复用 moecat-auth signOut 清会话分区，守卫重求值回 LoginScreen，全程零上行', async () => {
    const root = await openMeScreen();
    await act(async () => {
      findPressableByTestId(root, 'me-signout').props.onPress();
      await new Promise((r) => setTimeout(r, 40));
    });
    // 会话分区已清（signOut 契约）
    const session = store.read<any>('session');
    expect(session.signedIn).toBe(false);
    expect(session.token).toBeNull();
    // 守卫重求值 → 登录界面（auth.title 欢迎回来）
    expect(hostTexts(root)).toContain('欢迎回来');
    // 全程（登录 sim + 浏览 + 退出）零真实网络（INV-1）
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(getLanguage()).toBe('zh');
  });

  test('AC-11/IT-4 设备入口行：空台账点击 → navigateToDeviceManagement 调用一次 → DeviceRegister', async () => {
    const root = await openMeScreen();
    await act(async () => {
      findPressableByTestId(root, 'me-device-entry').props.onPress();
      // 2026-11-08 用户裁定：分发先拉服务端清单（120ms 合并窗口）再按台账跳转
      await new Promise((r) => setTimeout(r, 300));
    });
    expect(navSpy).toHaveBeenCalledTimes(1); // AC-11 spy 断言（透传真实分发）
    expect(hostTexts(root)).toContain('设备注册'); // 空台账 → DeviceRegister（IT-4 路由断言）
    expect(fetchSpy).not.toHaveBeenCalled(); // AC-12：零真实网络（分发拉取经 sim 回环）
  });

  test('AC-11/AC-12/IT-4 设备入口行：有设备 → DeviceDetail；点击过程零真实网络、零业务分区写入', async () => {
    applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]); // 台账非空（moecat-device 分区，测试预置）
    const root = await openMeScreen();
    const writeSpy = jest.spyOn(store, 'write');
    try {
      await act(async () => {
        findPressableByTestId(root, 'me-device-entry').props.onPress();
        // 分发先拉（120ms 合并窗口）再按台账跳转（2026-11-08 用户裁定）
        await new Promise((r) => setTimeout(r, 300));
      });
      expect(navSpy).toHaveBeenCalledTimes(1);
      expect(hostTexts(root)).toContain('设备详情'); // 有设备 → DeviceDetail
      expect(writeSpy).not.toHaveBeenCalled(); // AC-12：零业务分区写入（INV-1 增量口径）
      expect(fetchSpy).not.toHaveBeenCalled(); // AC-12：零真实网络（分发拉取经 sim 回环）
    } finally {
      writeSpy.mockRestore();
    }
  });
});
