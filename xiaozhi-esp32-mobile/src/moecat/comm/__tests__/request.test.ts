/**
 * comm 响应归一兼容 legacy 测试（AC-23 契约：旧时钟接口走统一封装不破坏）。
 * 服务端时钟接口为 legacy 形状 { success, code, ... }，经 normalizeResponse 归一后
 * ok = success、data = 原始响应（供移动端取 items / clock_id）。
 */
import { normalizeResponse } from '../channel/request';

describe('normalizeResponse legacy 兼容（AC-23）', () => {
  it('legacy {success} 映射为 ok，data 透传原始响应', () => {
    const r = normalizeResponse({ success: true, code: 'OK', items: [{ id: 'x' }] });
    expect(r.ok).toBe(true);
    expect(r.code).toBe('OK');
    expect((r.data as { items: unknown[] }).items).toEqual([{ id: 'x' }]);
  });

  it('legacy 失败态 success=false → ok=false', () => {
    const r = normalizeResponse({ success: false, code: 'NO_PACKAGE' });
    expect(r.ok).toBe(false);
    expect(r.code).toBe('NO_PACKAGE');
  });

  it('统一响应体 {ok} 原样返回', () => {
    const r = normalizeResponse({ ok: false, code: 'X', data: { a: 1 } });
    expect(r.ok).toBe(false);
    expect(r.code).toBe('X');
    expect((r.data as { a: number }).a).toBe(1);
  });
});
