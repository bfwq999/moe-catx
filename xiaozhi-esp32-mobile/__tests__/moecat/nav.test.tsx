/**
 * 导航注册表与根装配单测（AC-1~AC-8 / AC-24 / AC-26 冒烟面；深度断言归 IT-1/IP-6）。
 * 真渲染 MoeCatApp（真实 @react-navigation：Container + bottom-tabs 自绘 tabBar + native-stack）。
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { MoeCatApp } from '../../src/moecat/nav/MoeCatApp';
import { MOECAT_SCREENS, MAIN_TABS } from '../../src/moecat/nav/registry';
import { navigateTo, goBack } from '../../src/moecat/nav';
import { __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetGuardsForTest } from '../../src/moecat/launch/guards';
import { findPressable, textOf } from '../helpers/test-utils';

const textsOf = (r: any): string[] => textOf(r.toJSON());

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest(); // device 分区由 MoeCatApp 的通信装配注册（生产同一路径）
  __resetGuardsForTest(); // 隔离 auth 守卫（20261102_moecat-me：MeScreen 引 signOut 契约使守卫入图；本套件测无守卫壳）
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

function mountApp(): any {
  let root: any;
  act(() => {
    root = create(<MoeCatApp />);
  });
  return root;
}

// AC-1：四个主入口齐备、恰好一个选中
describe('AC-1 底部主导航', () => {
  test('AC-1 四入口文案齐备（首页/AI/睡眠/我的）且选中态恰好一个', () => {
    const root = mountApp();
    const texts = textsOf(root);
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
    const selectedCount = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' && // 仅宿主节点（Pressable 的无障碍属性会透传到内层组合节点，避免重复计数）
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel.startsWith('底部导航-') &&
        n.props.accessibilityState?.selected === true,
    ).length;
    expect(selectedCount).toBe(1); // INV-5：任一时刻恰好一个主入口选中
  });

  test('AC-24 根入口为 Moe-Cat 外壳：注册表行数穷举（−SleepTheme 20261117_sleep-converge-real；+DeviceSwitch 20261117；−DeviceEdit 20261119_inline-edit）且不含旧界面入口（AC-26 冒烟）', () => {
    expect(MOECAT_SCREENS).toHaveLength(29); // 22 + ExprPacks + DeviceRegister + DeviceDetail（20261107_device_manage）+ RemindEditor（20261102_moecat-remind UI-CHA-02 编辑子屏）+ Timezone（20261114_device-timezone F-7 时区设置子屏）+ RoleSelect（20261115_xiaozhi-role 角色选择子屏）+ DeviceSwitch（20261117_device-switch-page 切换页）；DeviceEdit 行随 20261119_inline-edit 编辑页废止删除回退；SleepTheme 行随 20261117_sleep-converge-real 删除回退
    const ids = MOECAT_SCREENS.map((s) => s.id);
    // 旧 7 Tab（设备/风格/时钟/闹钟/设置）与旧登录/注册不在注册表（AC-24/AC-26 冒烟面）
    for (const legacy of ['Device', 'Style', 'Clock', 'Alarm', 'Settings', 'Register']) {
      expect(ids).not.toContain(legacy);
    }
    const root = mountApp();
    const texts = textsOf(root).join();
    // 〔20261102_moecat-home T9〕首页已接线 HomeScreen：旧「设备」「时钟」页签词与新增的
    // 「添加设备/未绑定设备」「时钟表盘」合法文案重叠，冒烟词改用同属旧 7 Tab 且无重叠的
    // 「风格」「睡觉」「闹钟」（旧首页渲染其全部页签，命中其一即视为旧界面可达）
    for (const legacyLabel of ['风格', '睡觉', '闹钟']) {
      expect(texts).not.toContain(legacyLabel);
    }
  });
});

// AC-2/AC-3/AC-4/AC-6~AC-8：切换、独立栈、可见性、返回
describe('AC-2~AC-8 导航行为', () => {
  test('AC-2 依次点选主入口，内容区切换且选中态迁移、无空白', () => {
    const root = mountApp();
    for (const entry of MAIN_TABS) {
      const pressable = findPressable(root.root, entry.label);
      expect(pressable).toBeTruthy();
      act(() => {
        pressable.props.onPress();
      });
      expect(textsOf(root).join('')).not.toBe('');
    }
    expect(textsOf(root)).toContain('我的'); // 最后切到「我的」
  });

  test('AC-3 主入口各自独立栈：首页进子页 → 切 AI → 切回首页仍停留子页', () => {
    const root = mountApp();
    act(() => {
      navigateTo('Expr'); // 首页栈内压入子页
    });
    expect(textsOf(root)).toContain('表情主题包');
    act(() => {
      navigateTo('AI');
    });
    // 2026-11-07 AI 屏按原型去标题化：ai.title 由容器 accessibilityLabel 承载（AIScreen 头图开场）
    expect(root.root.find((n: any) => n.props?.accessibilityLabel === 'AI 设置')).toBeTruthy();
    const homeTab = findPressable(root.root, '首页');
    expect(homeTab).toBeTruthy();
    act(() => {
      homeTab.props.onPress(); // 切回首页主入口（Tab 切换）
    });
    expect(textsOf(root)).toContain('表情主题包'); // 栈保持（AC-3），不是首页首屏
  });

  test('AC-4 进入子页后底部主导航隐藏（渲染树中无导航标签）', () => {
    const root = mountApp();
    expect(textsOf(root)).toContain('首页');
    act(() => {
      navigateTo('Expr');
    });
    const texts = textsOf(root);
    expect(texts).not.toContain('睡眠'); // 主导航标签消失（子页无导航）
    expect(texts).toContain('表情主题包');
  });

  test('AC-6/AC-7 栈空再返回不弹空、不退出主界面（AC-8 同序列栈深一致）', () => {
    const root = mountApp();
    act(() => {
      navigateTo('Expr');
    });
    act(() => {
      goBack(); // 回到 Main
    });
    expect(textsOf(root)).toContain('首页');
    act(() => {
      goBack(); // 栈根再返回 → 保持不变
    });
    expect(textsOf(root)).toContain('首页');
    act(() => {
      goBack();
    });
    expect(textsOf(root)).toContain('首页'); // AC-8：不重复入栈、不空白
  });
});
