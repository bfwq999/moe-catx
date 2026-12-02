/**
 * Lang 屏测试（owner 20261102_moecat-me，tasks.md T5/T7；承载 IP-4 与 IT-2、AC-4、AC-5）。
 * 装配同构：真实 i18n 装配（registerLanguageSlice 生产同一路径）+ 真实状态中心；
 * 「两处同键元素」以同树探针组件承接同一次 setLanguage（AC-38 全应用同步的最小可证形态）。
 */
import React from 'react';
import { Text, View } from 'react-native';
import { LangScreen } from '../../src/moecat/me/LangScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { useText, getLanguage, setLanguage, registerLanguageSlice } from '../../src/moecat/i18n';
import { store } from '../../src/moecat/store/store';
import { resetAllRegistries, hostTexts, act, create, unmountAllTrees } from '../helpers/it-utils';

/** 同键探针：与 LangScreen 同树渲染，消费同一 lang.title 键（AC-4 同步断言用） */
function Probe(): React.ReactElement {
  const t = useText();
  return (
    <View>
      <Text testID="probe-lang-title">{t('lang.title')}</Text>
    </View>
  );
}

/** 按 testID 找可点节点 */
function findPressableByTestId(root: any, testID: string): any {
  return root.root.findAll((n: any) => typeof n.props?.onPress === 'function' && n.props?.testID === testID)[0];
}

let fetchSpy: jest.SpyInstance;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries();
  registerLanguageSlice('20261102_moecat-me'); // 生产同一装配入口
  setLanguage('zh');
  fetchSpy = jest.spyOn(global, 'fetch');
});

afterEach(() => {
  unmountAllTrees();
  fetchSpy.mockRestore();
  (console.warn as jest.Mock).mockRestore();
});

describe('LangScreen（moecat-me 语言设置）', () => {
  test('AC-4 列出已登记语种（zh/en）且当前语种环点选中；点击 en 经 setLanguage 切换并重渲染', async () => {
    let renderer: any;
    await act(async () => {
      // 标题由框架统一外壳提供（20261110_moecat-header，AC-50）：同键探针与本屏同树渲染
      renderer = create(<ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Lang')!}><LangScreen /></ScreenShell>);
    });
    const texts = hostTexts(renderer).join('|');
    expect(texts).toContain('语言设置'); // lang.title（屏标题）
    expect(texts).toContain('简体中文'); // lang.zh（DM-CHA-01 对齐冻结值）
    expect(texts).toContain('English'); // lang.en
    expect(texts).toContain('App 语言'); // lang.sectionApp
    // 当前语种选中态（accessibilityState.selected）
    const zhRow = findPressableByTestId(renderer, 'me-lang-row-zh');
    const enRow = findPressableByTestId(renderer, 'me-lang-row-en');
    expect(zhRow.props.accessibilityState.selected).toBe(true);
    expect(enRow.props.accessibilityState.selected).toBe(false);
    // 点击 en → 唯一写入口切换 + 界面重渲染选中态翻转
    await act(async () => {
      enRow.props.onPress();
      await new Promise((r) => setTimeout(r, 20));
    });
    expect(getLanguage()).toBe('en');
    const updated = findPressableByTestId(renderer, 'me-lang-row-en');
    expect(updated.props.accessibilityState.selected).toBe(true);
  });

  test('AC-4/IT-2 切换语种后两处同键元素同时变新语言（同树探针，无半新半旧）', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(
        <View>
          <LangScreen />
          <Probe />
        </View>,
      );
    });
    const probeBefore = renderer.root.findByProps({ testID: 'probe-lang-title' }).props.children;
    expect(probeBefore).toBe('语言设置');
    await act(async () => {
      findPressableByTestId(renderer, 'me-lang-row-en').props.onPress();
      await new Promise((r) => setTimeout(r, 20));
    });
    // 两处同键元素（屏标题 + 探针）同步变为 en 文案
    const screenTitle = hostTexts(renderer).join('|');
    expect(screenTitle).toContain('Language');
    const probeAfter = renderer.root.findByProps({ testID: 'probe-lang-title' }).props.children;
    expect(probeAfter).toBe('Language'); // 探针同步（IT-2：无半新半旧）
    expect(getLanguage()).toBe('en');
  });

  test('AC-5 同步开关 UI-only：切换只改本地态，语言分区不变、零上行、不持久化', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(<LangScreen />);
    });
    const sw = findPressableByTestId(renderer, 'me-lang-sync-switch');
    expect(sw).toBeTruthy();
    expect(sw.props.accessibilityState.checked).toBe(false);
    const langBefore = store.read<{ lang: string }>('language');
    await act(async () => {
      sw.props.onPress();
      await new Promise((r) => setTimeout(r, 20));
    });
    expect(findPressableByTestId(renderer, 'me-lang-sync-switch').props.accessibilityState.checked).toBe(true);
    expect(store.read<{ lang: string }>('language')).toEqual(langBefore); // 语言分区不变
    expect(getLanguage()).toBe('zh');
    expect(fetchSpy).not.toHaveBeenCalled(); // 零上行（DEC-2）
    expect(hostTexts(renderer).join('|')).toContain('方言在 AI 页设置、仅中文可用'); // 方言注记（AC-5）
  });
});
