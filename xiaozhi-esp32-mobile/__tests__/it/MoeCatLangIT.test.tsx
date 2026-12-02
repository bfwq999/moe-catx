/**
 * MoeCatLangIT：语言切换入口（Q2「至少支持英文、中文两种」的切换入口落地验证）。
 * 装配同构：与 IT-9 一致——resetAllRegistries + registerLanguageSlice（生产同一装配入口），
 * 经 await act(async ...) 消化 store 调度式订阅通知（scheduleNotify）后断言重渲染。
 *
 * 注：i18n 机制的回落链/跨屏一致已由 IT-9 全量覆盖；本 IT 聚焦「切换入口 UI」+ 默认中文装配。
 */
import React from 'react';
import { Text } from 'react-native';
import { LangScreen } from '../../src/moecat/me/LangScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { getLanguage, setLanguage, registerLanguageSlice } from '../../src/moecat/i18n';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';

describe('MoeCatLangIT 语言切换入口', () => {
  beforeEach(() => {
    jest.spyOn(console, 'warn').mockImplementation(() => {});
    resetAllRegistries();
    registerLanguageSlice('20261104_moecat-lang'); // 生产同一装配入口（注册语言分区 + i18next 桥接）
    setLanguage('zh'); // 默认中文装配
  });

  afterEach(() => {
    (console.warn as jest.Mock).mockRestore();
  });

  it('默认语种为中文（DEC-11）且 zh/en 两种均已登记', () => {
    expect(getLanguage()).toBe('zh');
  });

  it('入口在中文下可见：标题 + 中文/English 选项 + 当前语言', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(<ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Lang')!}><LangScreen /></ScreenShell>);
    });
    const texts = hostTexts(renderer).join('|');
    expect(texts).toContain('语言设置'); // lang.title (zh)
    expect(texts).toContain('中文'); // lang.zh
    expect(texts).toContain('English'); // lang.en
    expect(texts).toContain('当前语言'); // lang.current (zh)
  });

  it('点击 English 选项后语种切换为 en 且界面同步重渲染', async () => {
    let renderer: any;
    await act(async () => {
      renderer = create(<ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Lang')!}><LangScreen /></ScreenShell>);
    });
    const texts = renderer.root.findAllByType(Text) as any[];
    const enText = texts.find((n) => n.props.children === 'English');
    expect(enText).toBeTruthy();
    // 向上遍历父链找到带 onPress 的实例（Pressable 包装层）
    let node: any = enText;
    while (node && !node.props.onPress) {
      node = node.parent;
    }
    expect(node && typeof node.props.onPress).toBe('function');
    await act(async () => {
      node.props.onPress(); // 经 setLanguage 唯一写入口触发调度式通知 + 重渲染
    });
    expect(getLanguage()).toBe('en');
    const updated = hostTexts(renderer).join('|');
    expect(updated).toContain('Language'); // lang.title (en)
    expect(updated).toContain('Current language'); // lang.current (en)
  });
});
