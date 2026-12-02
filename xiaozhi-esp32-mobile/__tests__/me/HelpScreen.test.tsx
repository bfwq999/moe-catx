/**
 * HelpScreen 单测（归属 20261102_moecat-me；spec F-4 / AC-7）。
 * 真实装配（不 mock i18n 机制）：resetAllRegistries + registerLanguageSlice('20261102_moecat-me')（生产同一装配入口）
 * + setLanguage('zh') 默认中文装配；act 包裹 create(<HelpScreen/>)，hostTexts 收集宿主文本。
 * 断言口径（AC-7）：
 *  - 常见问题手风琴 5 条逐键渲染（zh 文案存在），初始 q1 展开（a1 可见、a2~a5 不可见，同原型默认）；
 *  - 点击 q2 展开 q2 且 q1 收起（单开互斥，同原型 s.open 单值；再点已开条收起）；
 *  - 意见反馈三控件存在（描述文本域 / 截图占位 / 联系方式）+ 提交按钮可寻址；
 *  - 提交 UI-only（DEC-4）：输入描述后点提交 → 按钮就地变「已提交，感谢反馈」并显示注记；
 *    空描述点提交按钮文案不变（同原型 if(s.text)）；全程 global.fetch spy 零调用（零上行、零上传）。
 */
import React from 'react';
import { Text, TextInput } from 'react-native';
import { HelpScreen } from '../../src/moecat/me/HelpScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { registerLanguageSlice, setLanguage } from '../../src/moecat/i18n';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';

describe('HelpScreen（AC-7 帮助与反馈）', () => {
  let fetchSpy: jest.SpyInstance;

  beforeEach(() => {
    jest.spyOn(console, 'warn').mockImplementation(() => {});
    resetAllRegistries();
    registerLanguageSlice('20261102_moecat-me'); // 生产同一装配入口（注册语言分区 + i18next 桥接）
    setLanguage('zh'); // 默认中文装配
    // 零上行请求守卫：spy 保持原实现（屏内不应有任何调用点）
    fetchSpy = jest.spyOn(globalThis, 'fetch');
  });

  afterEach(() => {
    fetchSpy.mockRestore();
    (console.warn as jest.Mock).mockRestore();
  });

  function mountHelp(): any {
    let renderer: any;
    act(() => {
      renderer = create(
        // 标题由框架统一外壳提供（20261110_moecat-header，AC-50）
        <ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Help')!}>
          <HelpScreen />
        </ScreenShell>,
      );
    });
    return renderer;
  }

  /** 按 testID 查实例（复用 PrivacyScreen 单测同款口径） */
  function byTestId(root: any, testId: string): any {
    const node = root.root.find((n: any) => n.props?.testID === testId);
    if (!node) throw new Error(`testID "${testId}" not found`);
    return node;
  }

  it('AC-7: 5 条常见问题逐键渲染（zh 文案）且初始 q1 展开、其余收起', () => {
    const renderer = mountHelp();
    const texts = hostTexts(renderer);
    const joined = texts.join('|');
    // 顶部栏 + 分区标题
    expect(joined).toContain('帮助与反馈'); // help.title
    expect(joined).toContain('常见问题'); // help.sectionFaq
    // 5 条问题（逐键 zh 文案）
    expect(joined).toContain('小泡泡连不上 Wi-Fi 怎么办？'); // help.q1
    expect(joined).toContain('叫它没反应、不说话？'); // help.q2
    expect(joined).toContain('怎么充电？充电时能用吗？'); // help.q3
    expect(joined).toContain('固件升级失败了？'); // help.q4
    expect(joined).toContain('如何恢复出厂设置？'); // help.q5
    // 初始 q1 展开（同原型默认）：a1 可见、a2~a5 不可见
    expect(joined).toContain('请确认路由器是 2.4GHz，密码正确，手机离设备 1 米内。仍不行可长按背后按键 3 秒重新进入配网。'); // help.a1
    expect(joined).not.toContain('先看首页设备是否在线'); // help.a2
    expect(joined).not.toContain('用附带的 Type-C 线连接'); // help.a3
    expect(joined).not.toContain('升级失败会自动回到旧版本'); // help.a4
    expect(joined).not.toContain('在「我的设备」点「恢复出厂设置」'); // help.a5
    // 展开标记：1 个「-」（q1）+ 4 个「+」（q2~q5）
    expect(texts.filter((s) => s === '-')).toHaveLength(1);
    expect(texts.filter((s) => s === '+')).toHaveLength(4);
    // 5 条问题行可寻址（Pressable 带 onPress）
    for (let i = 1; i <= 5; i += 1) {
      const row = byTestId(renderer, `me-help-q${i}`);
      expect(typeof row.props.onPress).toBe('function');
    }
    // 返回按钮可寻址
    expect(byTestId(renderer, 'nav-shell-back')).toBeTruthy(); // 返回钮由统一外壳提供（20261110_moecat-header，AC-52）
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-7: 点击 q2 展开 q2 且 q1 收起（手风琴单开互斥，同原型 s.open 单值）', () => {
    const renderer = mountHelp();
    const q2 = byTestId(renderer, 'me-help-q2');
    act(() => {
      q2.props.onPress(); // 点另一条：q2 展开、q1 收起
    });
    const texts = hostTexts(renderer);
    const joined = texts.join('|');
    expect(joined).toContain('先看首页设备是否在线'); // help.a2 展开
    expect(joined).not.toContain('请确认路由器是 2.4GHz'); // help.a1 收起
    // 展开标记：仍是 1 个「-」（q2）+ 4 个「+」——单开互斥
    expect(texts.filter((s) => s === '-')).toHaveLength(1);
    expect(texts.filter((s) => s === '+')).toHaveLength(4);
    // 再点已展开的 q2：收起（同原型 toggle——open 归空，全收起态）
    const q2Again = byTestId(renderer, 'me-help-q2');
    act(() => {
      q2Again.props.onPress();
    });
    const after = hostTexts(renderer).join('|');
    expect(after).not.toContain('先看首页设备是否在线'); // help.a2 收起
    expect(hostTexts(renderer).filter((s) => s === '-')).toHaveLength(0);
    expect(hostTexts(renderer).filter((s) => s === '+')).toHaveLength(5);
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-7: 意见反馈三控件存在（描述/截图/联系方式）且提交按钮可寻址', () => {
    const renderer = mountHelp();
    const joined = hostTexts(renderer).join('|');
    expect(joined).toContain('意见反馈'); // help.sectionFeedback
    // 描述文本域：占位 + 无障碍标签 + 多行
    const desc = byTestId(renderer, 'me-help-fb-desc');
    expect(desc.props.placeholder).toBe('说说遇到的问题或建议…'); // help.fbDescPlaceholder
    expect(desc.props.accessibilityLabel).toBe('问题描述'); // help.fbDesc
    expect(desc.props.multiline).toBe(true);
    // 截图占位按钮：点击无操作（UI-only），无障碍标签
    const upload = byTestId(renderer, 'me-help-fb-upload');
    expect(typeof upload.props.onPress).toBe('function');
    expect(upload.props.accessibilityLabel).toBe('上传截图'); // help.fbUpload
    // 联系方式（选填）：占位
    const contact = byTestId(renderer, 'me-help-fb-contact');
    expect(contact.props.placeholder).toBe('手机号或邮箱（选填）'); // help.fbContact
    // 提交按钮可寻址，初始文案「提交」，注记尚未显示
    const submit = byTestId(renderer, 'me-help-fb-submit');
    expect(typeof submit.props.onPress).toBe('function');
    expect(joined).toContain('提交'); // help.fbSubmit
    expect(joined).not.toContain('已提交，感谢反馈'); // help.fbSent 未出现
    expect(joined).not.toContain('提交后我们会尽快处理'); // help.fbNote 未显示
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-7: 提交 UI-only——输入描述后点提交就地变「已提交，感谢反馈」并显示注记；空描述点击不变化；全程零上行请求', () => {
    // 路径一：有描述 → 提交就地提示（不发上行）
    const renderer = mountHelp();
    const desc = byTestId(renderer, 'me-help-fb-desc');
    act(() => {
      desc.props.onChangeText('屏幕偶尔闪烁，重启后恢复'); // simulate TextInput 输入
    });
    const submit = byTestId(renderer, 'me-help-fb-submit');
    act(() => {
      submit.props.onPress();
    });
    const texts = hostTexts(renderer);
    const joined = texts.join('|');
    expect(joined).toContain('已提交，感谢反馈'); // help.fbSent（按钮就地变已提交态）
    expect(joined).toContain('提交后我们会尽快处理'); // help.fbNote（注记 sent 后显示）
    expect(joined).not.toContain('说说遇到的问题或建议'); // 描述已有值，占位不再呈现

    // 路径二：空描述 → 点击不做任何事（同原型 if(s.text)），按钮文案不变
    const empty = mountHelp();
    const emptySubmit = byTestId(empty, 'me-help-fb-submit');
    act(() => {
      emptySubmit.props.onPress();
    });
    const emptyTexts = hostTexts(empty);
    const emptyJoined = emptyTexts.join('|');
    expect(emptyJoined).not.toContain('已提交，感谢反馈'); // help.fbSent 未出现
    expect(emptyJoined).not.toContain('提交后我们会尽快处理'); // 注记未显示
    expect(emptyTexts.filter((s) => s === '提交')).toHaveLength(1); // 按钮仍为「提交」待发态

    // 全程零上行请求（INV-1：零网络请求、零文件上传）
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(fetchSpy.mock.calls).toHaveLength(0);
  });
});
