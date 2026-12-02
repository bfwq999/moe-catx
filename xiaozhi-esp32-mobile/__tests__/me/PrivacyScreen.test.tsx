/**
 * PrivacyScreen 单测（归属 20261102_moecat-me；spec F-3 / AC-6）。
 * 真实装配（不 mock i18n 机制）：resetAllRegistries + registerLanguageSlice('20261102_moecat-me')（生产同一装配入口）
 * + setLanguage('zh') 默认中文装配；act 包裹 create(<PrivacyScreen/>)，hostTexts 收集宿主文本。
 * 断言口径（AC-6）：
 *  - 「App 权限」5 行标题与副文逐键渲染（zh 文案存在）；
 *  - 前 4 行状态恒「已开启」（取 ok）、相册·相机行初始「去开启」（取 accent），点击后就地翻转「已开启」（DEC-4 纯本地 UI 态）；
 *  - 「数据与隐私」4 行存在（撤回授权·注销账号行存在且取 err 红色 UI 文案）；
 *  - 全程 global.fetch spy 零调用（零上行请求，INV-1；零权限库调用由「不 import 权限库」+ 静态扫描保证）。
 */
import React from 'react';
import { Text } from 'react-native';
import { PrivacyScreen } from '../../src/moecat/me/PrivacyScreen';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { registerLanguageSlice, setLanguage } from '../../src/moecat/i18n';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';
import { tokens } from '../../src/moecat/theme/tokens';

function mountPrivacy(): any {
  let renderer: any;
  act(() => {
    renderer = create(
      // 标题由框架统一外壳提供（20261110_moecat-header，AC-50）
      <ScreenShell def={MOECAT_SCREENS.find((s) => s.id === 'Privacy')!}>
        <PrivacyScreen />
      </ScreenShell>,
    );
  });
  return renderer;
}

/** 展平 RN style（可能是数组）取全部色值 */
function colorsOf(style: any): string[] {
  const arr = Array.isArray(style) ? style : [style];
  return arr.filter(Boolean).map((s: any) => s?.color).filter(Boolean);
}

/** 按文案内容查 Text 节点（单字符串子节点精确匹配） */
function textNodeByText(root: any, text: string): any {
  const node = (root.root.findAllByType(Text) as any[]).find((n) => n.props.children === text);
  if (!node) throw new Error(`text node "${text}" not found`);
  return node;
}

describe('PrivacyScreen（AC-6 隐私与权限）', () => {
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

  it('AC-6: App 权限卡 5 行标题与副文逐键渲染（zh 文案存在）', () => {
    const renderer = mountPrivacy();
    const texts = hostTexts(renderer).join('|');
    // 顶部栏 + 分区标题
    expect(texts).toContain('隐私权限'); // 外壳标题 nav.title.Privacy（20261110_moecat-header；屏内旧标题随自绘头部移除）
    expect(texts).toContain('App 权限（只在用到时才申请）'); // privacy.sectionPerm
    expect(texts).toContain('App 不需要麦克风权限：和小泡泡说话用的是设备自己的麦克风。'); // privacy.micNote
    // 5 行标题（逐键）
    expect(texts).toContain('蓝牙'); // privacy.permBle
    expect(texts).toContain('位置信息'); // privacy.permLocation
    expect(texts).toContain('通知'); // privacy.permNotify
    expect(texts).toContain('本地网络'); // privacy.permLan
    expect(texts).toContain('相册·相机'); // privacy.permPhoto
    // 5 行副文（逐键）
    expect(texts).toContain('搜索、连接和配网小泡泡（必需）'); // privacy.permBleSub
    expect(texts).toContain('系统要求，用于扫描蓝牙、读取 Wi-Fi 名称'); // privacy.permLocationSub
    expect(texts).toContain('提醒、低电量、固件更新消息'); // privacy.permNotifySub
    expect(texts).toContain('iPhone 在同一 Wi-Fi 下连接设备'); // privacy.permLanSub
    expect(texts).toContain('修改头像、反馈时上传截图'); // privacy.permPhotoSub
    // 返回按钮可寻址
    expect(renderer.root.find((n: any) => n.props?.testID === 'nav-shell-back')).toBeTruthy(); // 返回钮由统一外壳提供（AC-52）
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-6: 前 4 行状态恒「已开启」(ok)、相册·相机行初始「去开启」(accent)', () => {
    const renderer = mountPrivacy();
    const texts = hostTexts(renderer);
    // 恒开 4 行：恰好 4 个「已开启」文本节点（permStatus 词汇表键不渲染、注记不含该词）
    const onTexts = texts.filter((s) => s === '已开启');
    expect(onTexts).toHaveLength(4);
    // 相册·相机行初始「去开启」
    const openText = texts.filter((s) => s === '去开启');
    expect(openText).toHaveLength(1);
    // 态色：前 4 行取 ok、相册行取 accent
    for (const node of renderer.root.findAllByType(Text) as any[]) {
      if (node.props.children === '已开启') {
        expect(colorsOf(node.props.style)).toContain(tokens.ok);
      }
    }
    expect(colorsOf(textNodeByText(renderer, '去开启').props.style)).toContain(tokens.accent);
    // 相册状态按钮可寻址、无障碍标签 = 行标题
    const statusBtn = renderer.root.find((n: any) => n.props?.testID === 'me-privacy-photo-status');
    expect(statusBtn).toBeTruthy();
    expect(statusBtn.props.accessibilityLabel).toBe('相册·相机');
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-6: 数据与隐私 4 行存在且撤回授权·注销账号行取 err 红色文案', () => {
    const renderer = mountPrivacy();
    const texts = hostTexts(renderer).join('|');
    expect(texts).toContain('数据与隐私'); // privacy.sectionData
    expect(texts).toContain('隐私政策'); // privacy.policy
    expect(texts).toContain('个人信息收集清单'); // privacy.collectList
    expect(texts).toContain('第三方信息共享清单'); // privacy.shareList
    expect(texts).toContain('撤回授权·注销账号'); // privacy.revoke
    // 4 行 testID 可寻址（可按压）
    for (let i = 0; i < 4; i += 1) {
      const row = renderer.root.find((n: any) => n.props?.testID === `me-privacy-data-row-${i}`);
      expect(row).toBeTruthy();
      expect(typeof row.props.onPress).toBe('function');
    }
    // 撤回授权行文字取 err，其余行取 text
    expect(colorsOf(textNodeByText(renderer, '撤回授权·注销账号').props.style)).toContain(tokens.err);
    expect(colorsOf(textNodeByText(renderer, '隐私政策').props.style)).toContain(tokens.text);
    expect(colorsOf(textNodeByText(renderer, '个人信息收集清单').props.style)).toContain(tokens.text);
    expect(colorsOf(textNodeByText(renderer, '第三方信息共享清单').props.style)).toContain(tokens.text);
    // 零上行请求
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('AC-6: 触发相册·相机行 onPress 后状态就地翻转「已开启」(ok)，全程零上行请求', async () => {
    const renderer = mountPrivacy();
    const statusBtn = renderer.root.find((n: any) => n.props?.testID === 'me-privacy-photo-status');
    expect(statusBtn).toBeTruthy();
    await act(async () => {
      statusBtn.props.onPress(); // DEC-4：仅本地 UI 态翻转（同原型 askPhoto），无请求无写入
    });
    const texts = hostTexts(renderer);
    // 就地翻转：去开启归零、已开启 4→5
    expect(texts.filter((s) => s === '去开启')).toHaveLength(0);
    expect(texts.filter((s) => s === '已开启')).toHaveLength(5);
    // 翻转后全部状态文案（含相册行）态色取 ok
    for (const node of renderer.root.findAllByType(Text) as any[]) {
      if (node.props.children === '已开启') {
        expect(colorsOf(node.props.style)).toContain(tokens.ok);
      }
    }
    // 零上行请求（INV-1：全程 fetch spy 零调用）
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(fetchSpy.mock.calls).toHaveLength(0);
  });
});
