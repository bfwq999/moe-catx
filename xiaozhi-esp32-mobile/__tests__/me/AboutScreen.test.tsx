/**
 * AboutScreen 单测（归属 20261102_moecat-me；spec F-5 / AC-8）。
 * 真实装配（不 mock i18n 机制）：resetAllRegistries + registerLanguageSlice('20261102_moecat-me')（生产同一装配入口）
 * + setLanguage('zh') 默认中文装配；act 包裹 create(<AboutScreen/>)，hostTexts 收集宿主文本。
 * about.appIcon 在 beforeEach 按生产登记复刻（registry.entries.ts 同 id/来源/owner；reset 清空后重登记）。
 * 断言口径（AC-8）：
 *  - 品牌区：App 图标节点（testID me-about-icon，source 经 asset('about.appIcon') 取生产位图）
 *    + 品牌字「Moe-Cat X」+ tagline + 版本徽标「版本 V1.0」；
 *  - 信息与条款 4 行标题（检查更新/服务条款/隐私政策/公司名「深圳市爱进科技有限公司」）；
 *  - 底部备案号与版权文案存在；
 *  - 4 行可按压（onPress 存在）且点击全程 global.fetch spy 零调用（零上行，INV-1）。
 */
import React from 'react';
import { AboutScreen } from '../../src/moecat/me/AboutScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { registerLanguageSlice, setLanguage } from '../../src/moecat/i18n';
import { registerAsset } from '../../src/moecat/assets/registry';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';
// 生产登记同源位图（registry.entries.ts：about.appIcon 与 me.avatar 共用 design/assets avatar.png）
import aboutAppIconImage from '../../src/assets/images/me/avatar.png';

describe('AboutScreen（AC-8 关于我们）', () => {
  let fetchSpy: jest.SpyInstance;

  beforeEach(() => {
    jest.spyOn(console, 'warn').mockImplementation(() => {});
    resetAllRegistries();
    registerAsset({ id: 'about.appIcon', source: aboutAppIconImage, owner: '20261102_moecat-me' });
    registerLanguageSlice('20261102_moecat-me'); // 生产同一装配入口（注册语言分区 + i18next 桥接）
    setLanguage('zh'); // 默认中文装配
    // 零上行请求守卫：spy 保持原实现（屏内不应有任何调用点）
    fetchSpy = jest.spyOn(globalThis, 'fetch');
  });

  afterEach(() => {
    fetchSpy.mockRestore();
    (console.warn as jest.Mock).mockRestore();
  });

  function mountAbout(): any {
    let renderer: any;
    act(() => {
      renderer = create(
      // 标题由框架统一外壳提供（20261110_moecat-header，AC-50）
      <ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'About')!}>
        <AboutScreen />
      </ScreenShell>,
    );
    });
    return renderer;
  }

  /** 按 testID 查实例（复用 HelpScreen 单测同款口径） */
  function byTestId(root: any, testId: string): any {
    const node = root.root.find((n: any) => n.props?.testID === testId);
    if (!node) throw new Error(`testID "${testId}" not found`);
    return node;
  }

  it('AC-8: 品牌区（App 图标/品牌字/tagline/版本徽标）、信息与条款 4 行标题、底部备案与版权逐项渲染（zh 文案）', () => {
    const renderer = mountAbout();
    const texts = hostTexts(renderer);
    const joined = texts.join('|');
    // 顶部栏
    expect(joined).toContain('关于我们'); // about.title
    expect(byTestId(renderer, 'nav-shell-back')).toBeTruthy(); // 返回钮由统一外壳提供（20261110_moecat-header，AC-52）
    // 品牌区：图标节点存在且 source 经 asset('about.appIcon') 取生产位图
    const icon = byTestId(renderer, 'me-about-icon');
    expect(icon).toBeTruthy();
    expect(icon.props.source).toBe(aboutAppIconImage);
    // 品牌区文案（逐键 zh）
    expect(joined).toContain('Moe-Cat X'); // about.brand
    expect(joined).toContain('小泡泡 · 你的 AI 桌面伙伴'); // about.tagline
    expect(joined).toContain('版本 V1.0'); // about.version
    // 信息与条款 4 行标题（逐键 zh；公司名取全称）
    expect(joined).toContain('检查更新'); // about.checkUpdate
    expect(joined).toContain('服务条款'); // about.terms
    expect(joined).toContain('隐私政策'); // about.policy
    expect(joined).toContain('深圳市爱进科技有限公司'); // about.company
    // 底部备案号与版权
    expect(joined).toContain('备案号'); // about.icp
    expect(joined).toContain('版权'); // about.copyright
    // 4 行可寻址
    for (let i = 0; i < 4; i += 1) {
      expect(byTestId(renderer, `me-about-row-${i}`)).toBeTruthy();
    }
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-8: 信息 4 行可按压（onPress 存在）且逐行点击后全程零上行请求（INV-1）', () => {
    const renderer = mountAbout();
    // 4 行 onPress 均存在，逐行触发点击（UI-only：点击零请求、零跳转）
    for (let i = 0; i < 4; i += 1) {
      const row = byTestId(renderer, `me-about-row-${i}`);
      expect(typeof row.props.onPress).toBe('function');
      act(() => {
        row.props.onPress();
      });
    }
    // 点击后屏内容不变（静态呈现：品牌字与 4 行标题仍在，无新增态文案）
    const joined = hostTexts(renderer).join('|');
    expect(joined).toContain('Moe-Cat X'); // about.brand
    expect(joined).toContain('检查更新'); // about.checkUpdate
    expect(joined).toContain('深圳市爱进科技有限公司'); // about.company
    // 全程零上行请求（INV-1：检查更新不发请求、无定时器模拟延迟）
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(fetchSpy.mock.calls).toHaveLength(0);
  });
});
