/**
 * moecat-auth 登录会话模块单测（AC-2 / AC-4 / AC-5 / AC-6 / AC-11）。
 * 装配：真实 registerAuth（session 分区 + 登录守卫）+ 真实统一请求封装（sim 桩统一响应体）——不经测试直喂分区。
 */
import * as fs from 'fs';
import '../../src/moecat/auth'; // 模块装配：注册 session 分区与登录守卫（生产同一路径）
import { registerAuth, signIn, signOut, normalizePhone } from '../../src/moecat/auth/index';
import { store } from '../../src/moecat/store/store';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries } from '../helpers/it-utils';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries(); // 全量复位（store/comm/事件/守卫/资源）
  registerAuth(); // 生产同一路径：注册 session 分区与登录守卫
  installSimChannel();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-2：四类非法输入按固定顺序拒绝、零网络、会话不变
describe('AC-2 本地校验', () => {
  test('AC-2 四类输入分别拒绝且顺序固定（empty→agreed→phone→code）、鉴权请求数 0', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: 'jwt-x', registered: true } };
    });
    const sessionBefore = () => JSON.stringify(store.read('session'));
    const cases: Array<{ input: { phone: string; code: string; agreed: boolean }; reason: string }> = [
      { input: { phone: '', code: '', agreed: false }, reason: 'empty' },
      { input: { phone: '13800138000', code: '123456', agreed: false }, reason: 'agreed' },
      { input: { phone: '12345', code: '123456', agreed: true }, reason: 'phone' },
      { input: { phone: '13800138000', code: '12a456', agreed: true }, reason: 'code' },
    ];
    for (const c of cases) {
      const before = sessionBefore();
      const result = await signIn(c.input);
      expect(result).toEqual({ ok: false, reason: c.reason });
      expect(JSON.stringify(store.read('session'))).toBe(before); // 会话不变
    }
    expect(calls).toHaveLength(0); // 服务端鉴权请求数为 0
  });

  test('AC-2 手机号含空格/连字符按去分隔符后 11 位判合法（通过本地校验进入鉴权）', async () => {
    registerSimResponder(() => ({ ok: true, data: { token: 'jwt-ok', registered: true } }));
    const result = await signIn({ phone: '138 0013-8000', code: '123456', agreed: true });
    expect(result).toEqual({ ok: true });
  });

  test('normalizePhone 去空格/连字符', () => {
    expect(normalizePhone('138 0013-8000')).toBe('13800138000');
  });
});

// AC-4/AC-5：服务端鉴权（成功/失败/注册事实）
describe('AC-4/AC-5 服务端鉴权', () => {
  test('AC-4 合法输入 → 恰好一次鉴权请求、参数含 phone/code、成功写会话', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: 'jwt-1', registered: true } };
    });
    const result = await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(result).toEqual({ ok: true });
    expect(calls).toHaveLength(1);
    expect(calls[0].path).toBe('/xiaozhi/user/login');
    expect(calls[0].body).toEqual({ phone: '13800138000', code: '123456' });
    const session = store.read<any>('session');
    expect(session.signedIn).toBe(true);
    expect(session.token).toBe('jwt-1'); // 与服务端返回一致（AC-6）
    expect(session.phoneMasked).toBe('138****8000');
    expect(session.registered).toBe(true);
  });

  test('AC-4 服务端失败（ok=false）→ 不签发 token、会话分区不变、就地失败分支', async () => {
    registerSimResponder(() => ({ ok: false, code: 'UNAUTHORIZED', message: '登录失败' }));
    const before = JSON.stringify(store.read('session'));
    const result = await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(result).toEqual({ ok: false, reason: 'server' });
    expect(JSON.stringify(store.read('session'))).toBe(before); // 不写任何会话字段
    expect(store.read<any>('session').token).toBeNull();
  });

  test('AC-4 token 缺失/空值的成功响应不写入会话（边界穷尽：token 为空不得写入）', async () => {
    registerSimResponder(() => ({ ok: true, data: { registered: true } }));
    const before = JSON.stringify(store.read('session'));
    const result = await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(result).toEqual({ ok: false, reason: 'server' });
    expect(JSON.stringify(store.read('session'))).toBe(before);
  });

  test('AC-5 登录即注册：同一手机号两次登录注册事实来自服务端、无注册端点调用', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: `jwt-${calls.length}`, registered: true } };
    });
    await signIn({ phone: '13800138000', code: '123456', agreed: true });
    await signIn({ phone: '13800138000', code: '123456', agreed: true });
    // 前端不单独调用注册端点（AC-5：注册请求数 0）
    expect(calls.every((c) => !String(c.path).includes('/register'))).toBe(true);
    expect(store.read<any>('session').registered).toBe(true);
  });
});

// AC-6：写入点唯一（静态）+ 恰好一次
describe('AC-6 会话写入唯一', () => {
  test('AC-6 静态断言：src/moecat 内会话分区写入入口只存在 auth/index.ts 一处', () => {
    const hits: string[] = [];
    const walk = (dir: string): void => {
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = `${dir}/${entry.name}`;
        if (entry.isDirectory()) walk(full);
        else if (/\.(ts|tsx)$/.test(entry.name) && /write\(\s*['"]session/.test(fs.readFileSync(full, 'utf8'))) hits.push(full);
      }
    };
    walk('src/moecat');
    expect(hits).toEqual(['src/moecat/auth/index.ts']);
  });
});

// AC-11：退出登录
describe('AC-11 退出登录', () => {
  test('AC-11 signOut 清 token 与登录标志、守卫判据回到未通过', async () => {
    registerSimResponder(() => ({ ok: true, data: { token: 'jwt-9', registered: true } }));
    await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(store.read<any>('session').signedIn).toBe(true);
    signOut();
    const session = store.read<any>('session');
    expect(session.signedIn).toBe(false);
    expect(session.token).toBeNull(); // 其后 request 不再携带凭据（注入侧由 IT-3 断言）
  });
});
