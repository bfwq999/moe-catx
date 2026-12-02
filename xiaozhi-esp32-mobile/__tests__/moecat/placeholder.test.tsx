/**
 * 占位骨架与 Android 返回键单测（AC-33 / AC-2 / AC-6）。
 * AC-33 口径（CHK-1 定稿）：非首页主入口按返回 → 回首页；首页按返回 → 退出应用（不消费）；子页内 → 交给栈逐层返回。
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { BackHandler, Platform } from 'react-native';
import { PlaceholderScreen } from '../../src/moecat/nav/PlaceholderScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { MoeCatApp } from '../../src/moecat/nav/MoeCatApp';
import { navigateTo } from '../../src/moecat/nav';
import { registerSlice, __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetGuardsForTest } from '../../src/moecat/launch/guards';
import { textOf } from '../helpers/test-utils';

const textsOf = (r: any): string[] => textOf(r.toJSON());

// 独立渲染占位屏（不经 CommProvider 装配）时自行注册 device 分区

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetGuardsForTest(); // 隔离 auth 守卫（20261102_moecat-me：MeScreen 引 signOut 契约使守卫入图；本套件测无守卫壳）
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-2/AC-6：占位骨架不空白、给出屏名与归属、设备摘要空值「未连接」
describe('AC-2/AC-6 占位骨架', () => {
  test('AC-2/AC-6 外壳承接屏名与返回，占位呈 owner + 未连接摘要；goBack 不抛异常', () => {
    registerSlice({ id: 'device', initial: {}, owner: 'test' });
    let root: any;
    act(() => {
      // 20261110_moecat-header：占位屏同样走统一外壳（MC-1）——屏名与返回由 ScreenShell 承接，
      // 骨架正文不再自绘标题栏或返回控件（AC-50/53）
      root = create(
        <ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Expr')!}>
          <PlaceholderScreen owner="20261102_moecat-expr-watch" />
        </ScreenShell>,
      );
    });
    const texts = textOf(root.toJSON());
    expect(texts).toContain('表情库'); // 外壳标题 nav.title.Expr
    // owner 行是 RN 复合文本（字符串 + 表达式拆成嵌套 Text），按 join 匹配
    expect(texts.join()).toContain('该页面由');
    expect(texts.join()).toContain('20261102_moecat-expr-watch');
    expect(texts.join()).toContain('未连接');
    const back = root.root.findAll((n: any) => n.props?.testID === 'nav-shell-back')[0];
    expect(back).toBeTruthy(); // 外壳返回按钮（title-back 屏）
    expect(() => (back.props.onPress as () => void)()).not.toThrow();
  });
});

// AC-33：Android 系统返回键口径
describe('AC-33 Android 返回键', () => {
  function mountAndroidApp(): { root: any; backHandler: () => boolean } {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    let captured: (() => boolean) | null = null;
    jest
      .spyOn(BackHandler, 'addEventListener')
      .mockImplementation(((_evt: unknown, cb: (event?: unknown) => boolean | null | undefined) => {
        captured = cb as () => boolean;
        return { remove: () => { captured = null; } };
      }) as any);
    let root: any;
    act(() => {
      root = create(<MoeCatApp />);
    });
    if (!captured) {
      throw new Error('Android 平台应注册 hardwareBackPress 监听');
    }
    return { root, backHandler: captured };
  }

  test('AC-33 首页主入口按返回 → 不消费（交给系统退出应用）', () => {
    const { root, backHandler } = mountAndroidApp();
    // 零守卫冷启动 → 首页（AC-24 已由 IP-6 深验；此处验返回键前置态）
    expect(textsOf(root)).toContain('首页');
    expect(backHandler()).toBe(false);
  });

  test('AC-33 非首页主入口按返回 → 回到首页主入口并消费事件', () => {
    const { root, backHandler } = mountAndroidApp();
    act(() => {
      navigateTo('AI'); // 切到 AI 主入口（栈根）
    });
    // AI 已挂真屏（20261102_moecat-ai；2026-11-07 验收纠偏后无可见标题，以常驻音量卡标题为屏呈现证据）
    expect(textsOf(root)).toContain('音量调节');
    expect(backHandler()).toBe(true); // 消费：回首页
    expect(textsOf(root)).toContain('首页');
  });

  test('AC-33 子页内按返回 → 不消费（交给 native-stack 逐层返回）', () => {
    const { backHandler } = mountAndroidApp();
    act(() => {
      navigateTo('Expr'); // 首页栈内子页（栈深 1）
    });
    expect(backHandler()).toBe(false);
  });
});
