/**
 * 资源注册表单测（AC-14 / AC-15）。
 */
import { registerAsset, asset, __resetAssetsForTest } from '../../src/moecat/assets/registry';

beforeEach(() => {
  __resetAssetsForTest();
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-14：登记可取、缺项占位、零登记不崩
describe('AC-14 资源存取机制', () => {
  test('AC-14 登记后经统一取用入口取得资源', () => {
    const source = { uri: 'https://example.invalid/test.png' };
    registerAsset({ id: 'test.icon', source, owner: 'test' });
    expect(asset('test.icon')).toBe(source);
  });

  test('AC-14 未登记标识返回占位资源且不抛异常', () => {
    expect(() => asset('missing.icon')).not.toThrow();
    const placeholder = asset('missing.icon');
    expect(placeholder).toBeTruthy();
  });

  test('AC-14 重复登记后值生效并留 warn，不抛异常', () => {
    registerAsset({ id: 'dup', source: { uri: 'a' }, owner: 'test' });
    registerAsset({ id: 'dup', source: { uri: 'b' }, owner: 'test' });
    expect(asset('dup')).toEqual({ uri: 'b' });
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('重复登记'));
  });
});
