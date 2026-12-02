/**
 * 多语言机制单测（AC-37 / AC-38 / AC-39 / AC-40；DEC-10/11/12 定稿口径）。
 * 语言分区经公开 registerLanguageSlice 注册、取值经 registerLocale 登记——与生产路径一致。
 */
import {
  t,
  getLanguage,
  setLanguage,
  registerLanguageSlice,
  DEFAULT_LANGUAGE,
  __resetI18nForTest,
} from '../../src/moecat/i18n/index';
import { registerLocale } from '../../src/moecat/i18n/locales/register';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetI18nForTest();
  __resetStoreForTest();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-37：键集与取值表分离 + 统一取用入口；零预置可用
describe('AC-37 多语言存取结构', () => {
  test('AC-37 登记语种与键后按统一入口取得文案', () => {
    registerLanguageSlice('test');
    registerLocale('zh', { 'test.hello': '你好' });
    registerLocale('en', { 'test.hello': 'hello' });
    // 测试键不在编译期键集内（键集零预置为 never）——按登记表运行时口径取值
    const anyT = t as unknown as (key: string, params?: Record<string, string | number>) => string;
    expect(anyT('test.hello')).toBe('你好');
    setLanguage('en');
    expect(anyT('test.hello')).toBe('hello');
  });

  test('AC-37 零语种零文案条目时取用入口仍可用（键名兜底）', () => {
    registerLanguageSlice('test');
    const anyT = t as unknown as (key: string) => string;
    expect(() => anyT('ghost.key')).not.toThrow();
    expect(anyT('ghost.key')).toBe('ghost.key');
  });
});

// AC-38：运行时切换即生效（原子生效、无需重启；渲染级断言归 IT-9）
describe('AC-38 运行时切换', () => {
  test('AC-38 切换后当前语言状态立即更新（同一真源读取）', () => {
    registerLanguageSlice('test');
    registerLocale('zh', { 'k': '中' });
    registerLocale('ja', { 'k': '日' });
    setLanguage('ja');
    expect(getLanguage()).toBe('ja');
    const anyT = t as unknown as (key: string) => string;
    expect(anyT('k')).toBe('日');
  });
});

// AC-39：三级回落可观察
describe('AC-39 回落链', () => {
  test('AC-39 当前语言缺键 → 回落默认语种；默认语种仍缺 → 键名兜底并留记录', () => {
    registerLanguageSlice('test');
    registerLocale(DEFAULT_LANGUAGE, { 'only.zh': '只有中文' });
    registerLocale('en', {});
    setLanguage('en');
    const anyT = t as unknown as (key: string) => string;
    expect(anyT('only.zh')).toBe('只有中文'); // 回落默认语种
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('回落默认语言'));
    expect(anyT('nowhere.key')).toBe('nowhere.key'); // 键名兜底
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('键名兜底'));
  });
});

// AC-40：语言状态单一真源 + 零预置 + 未登记语种拒绝
describe('AC-40 语言状态单一真源', () => {
  test('AC-40 切换只写状态中心语言分区（无第二份语言状态可观测）', () => {
    registerLanguageSlice('test');
    registerLocale('ko', {});
    setLanguage('ko');
    expect(store.read('language')).toEqual({ lang: 'ko' });
    expect(getLanguage()).toBe('ko');
  });

  test('AC-40 切换到未登记语种被拒绝并回落默认语种', () => {
    registerLanguageSlice('test');
    setLanguage('xx');
    expect(getLanguage()).toBe(DEFAULT_LANGUAGE);
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('未登记语种'));
  });

  test('AC-40 机制层零预置语种（未登记任何语种时初始语言即默认语种）', () => {
    registerLanguageSlice('test');
    expect(getLanguage()).toBe(DEFAULT_LANGUAGE);
  });
});
