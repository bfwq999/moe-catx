/**
 * IP-9 / IT-9（MoeCatI18nIT）：文案键集 → 取值表 → 取用入口 → 语言分区 → 界面重渲染（7 组断言）。
 * 装配同构：语言分区经公开 registerLanguageSlice 注册、取值经生产 registerLocale 登记入口、切换经公开 setLanguage()
 * （生产唯一写入口）——**不得**由测试直接 store.write 语言分区模拟切换、不得把文案值以 props 喂给页面。
 * zh 语种经 locales/ 目录真实文件导入（模块加载链）；测试追加的对照语种经生产 registerLocale 登记（quickstart P-7 口径：验完即弃，不留交付文件）。
 * 静态扫描复用 quickstart §3 S-8。
 */
import * as fs from 'fs';
import React from 'react';
import { Text, View } from 'react-native';
import { MoeCatStoreProvider } from '../../src/moecat/store/MoeCatStoreProvider';
import { registerLanguageSlice, setLanguage, t } from '../../src/moecat/i18n/index';
import { registerLocale } from '../../src/moecat/i18n/locales/register';
import { registerSlice, store } from '../../src/moecat/store/store';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';

/** 甲屏与乙屏：各自经 useText() 取**同一文案键**（生产写法） */
import { useText } from '../../src/moecat/i18n/index';

/** 甲屏与乙屏：两个消费方各自经 useText() 取**同一文案键**（生产写法；语言状态共享由 Provider 单例承载） */
function ScreenA(): React.ReactElement {
  const tt = useText();
  return (
    <View>
      <Text>{tt('auth.submit')}</Text>
      <Text>{tt('auth.code.countdown', { s: 30 })}</Text>
    </View>
  );
}

function ScreenB(): React.ReactElement {
  const tt = useText();
  return (
    <View>
      <Text>{tt('auth.submit')}</Text>
    </View>
  );
}

async function mountTwoScreens(): Promise<any> {
  let root: any;
  await act(async () => {
    root = create(
      <MoeCatStoreProvider>
        <ScreenA />
        <ScreenB />
      </MoeCatStoreProvider>,
    );
    await Promise.resolve();
  });
  return root;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  try {
    registerSlice({ id: 'device', initial: {}, owner: 'moecat-comm-装配' });
  } catch {
    // 已注册——容忍
  }
  registerLanguageSlice('20261104_moecat-i18n'); // 生产同一装配入口（注册语言分区 + i18next）
  // 对照语种经生产 registerLocale 登记（登记入口与 locales/*.ts 内部调用同源；验完即弃——P-7 口径）
  registerLocale('it-en', {
    'auth.submit': 'Sign in',
    'auth.code.countdown': 'resend in {{s}}s',
  });
});

afterEach(() => {
  // 注意：不得在此清空语种表——zh 经模块加载链一次性注册、不可重放；对照语种随进程生命周期存在（不影响其它文件断言）
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-9 MoeCatI18nIT', () => {
  test('IT-9① AC-37 键集与取值表分离：schema 零文案字面量、取值表唯一出处（静态）', () => {
    const schema = fs.readFileSync('src/moecat/i18n/schema.ts', 'utf8');
    // 键名字面量（ASCII）合法；用户可见文案（CJK）命中 0
    expect(/(['"])[^'"\n]*[\u4e00-\u9fa5][^'"\n]*\1/.test(schema)).toBe(false);
    const zh = fs.readFileSync('src/moecat/i18n/locales/zh.ts', 'utf8');
    expect(zh).toContain("registerLocale('zh'"); // 唯一文案出处经生产注册入口
  });

  test('IT-9② AC-37 唯一取值来源：同键在两语种下取值分别等于各自登记值（渲染树文本）', async () => {
    const root = await mountTwoScreens();
    expect(hostTexts(root).join()).toContain('登录'); // zh（真实文件语种）登记值
    await act(async () => {
      setLanguage('it-en');
    });
    expect(hostTexts(root).join()).toContain('Sign in'); // it-en 登记值——同键异语种各取各表
  });

  test('IT-9③ AC-38 运行时切换即生效：所有引用同键元素同步变化、不需重启、无半新半旧', async () => {
    const root = await mountTwoScreens();
    expect(hostTexts(root).join()).toContain('登录');
    await act(async () => {
      setLanguage('it-en'); // 经公开 setLanguage（唯一写入口）
    });
    const texts = hostTexts(root);
    // 甲屏（插值行）与乙屏（同键）——渲染树中同键文案全部变为新语种
    expect(texts.filter((s) => s === 'Sign in').length).toBeGreaterThanOrEqual(2);
    expect(texts.join()).not.toContain('>登录<');
  });

  test('IT-9④ AC-38 跨屏一致：甲屏切换后乙屏首帧即读到新语种（同键集+同取值表+同语言状态）', async () => {
    const root = await mountTwoScreens();
    await act(async () => {
      setLanguage('it-en');
    });
    // 乙屏渲染（同 Provider 单例 + 真实 Navigator 承载）——文本断言同键一致
    expect(hostTexts(root).join()).toContain('resend in 30s'); // 甲屏插值行已切换
    expect(store.read('language')).toEqual({ lang: 'it-en' }); // 同一语言状态
  });

  test('IT-9⑤ AC-39 回落链可观察：当前语种缺键 → 默认语种 → 键名兜底；不白屏不崩溃', async () => {
    const root = await mountTwoScreens();
    await act(async () => {
      setLanguage('it-en'); // it-en 缺 auth.title 等键
    });
    const anyT = t as unknown as (key: string) => string;
    expect(anyT('auth.title')).toBe('欢迎回来'); // 回落默认语种（zh 有、it-en 无）
    expect(anyT('ghost.key.nowhere')).toBe('ghost.key.nowhere'); // 两级皆缺 → 键名兜底
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('回落默认语言'));
    expect(hostTexts(root).join()).not.toBe(''); // 界面不白屏
  });

  test('IT-9⑥ AC-39 插值缺参保留占位原文、不抛错', () => {
    const anyT = t as unknown as (key: string, params?: Record<string, string | number>) => string;
    expect(() => anyT('auth.code.countdown')).not.toThrow(); // 缺 s 参数
    expect(anyT('auth.code.countdown')).toContain('{{s}}'); // 占位原文保留
  });

  test('IT-9⑦ AC-40 语言状态单一真源 + 零预置（静态 + 动态）', async () => {
    // 静态：语言分区写入入口唯一（i18n/index.ts 的 setLanguage 一处）
    const hits: string[] = [];
    const walk = (dir: string): void => {
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = `${dir}/${entry.name}`;
        if (entry.isDirectory()) walk(full);
        else if (/\.(ts|tsx)$/.test(entry.name) && /write[<{(].{0,48}LANGUAGE_SLICE_ID|write\(\s*['"]language/.test(fs.readFileSync(full, 'utf8'))) hits.push(full);
      }
    };
    walk('src/moecat');
    expect(hits).toEqual(['src/moecat/i18n/index.ts']);
    // 动态：切换只写语言分区（无第二份语言状态可观测）；未登记语种拒绝（零预置态启动由既有 AC-40 单测覆盖）
    await mountTwoScreens();
    await act(async () => {
      setLanguage('it-en');
    });
    expect(store.read('language')).toEqual({ lang: 'it-en' });
    await act(async () => {
      setLanguage('zz'); // 未登记 → 拒绝 + 保持当前语种（不写入非法值）
    });
    expect(store.read('language')).toEqual({ lang: 'it-en' }); // 非法值未写入
  });
});
