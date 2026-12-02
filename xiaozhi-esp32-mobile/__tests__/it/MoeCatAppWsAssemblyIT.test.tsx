/**
 * AC-32 / AC-46 回归：会话写入（水合 / 登录）到下行 WS 通道装配，只建一条连接。
 *
 * 缺陷背景：auth/index.ts 在写 session 后同步建 socket A（CONNECTING），随后状态中心的
 * 微任务通知触发 App 的 session 订阅重装通道 → 关闭 A 再建 B，浏览器打印
 * "WebSocket is closed before the connection is established"。
 *
 * 装配同构：jest.resetModules() 后 require('../../App') 真实重放生产模块装配期副作用
 * （installNetChannel + assembleSessionPersistence + session 订阅），与生产同一条装配链；
 * 全局 WebSocket 用可控假实现记录实例数与关闭次数，零真实网络。
 * 测试名带 AC 号：AC-32（WS 通道首帧认证）/ AC-46（登录态单一真源）。
 */
class FakeWebSocket {
  static instances: FakeWebSocket[] = [];

  url: string;
  sent: string[] = [];
  closeCalls = 0;
  closed = false;
  onopen: (() => void) | null = null;
  onmessage: ((e: { data: string }) => void) | null = null;
  onclose: (() => void) | null = null;
  onerror: ((e: unknown) => void) | null = null;

  constructor(url: string) {
    this.url = url;
    FakeWebSocket.instances.push(this);
    // 模拟 CONNECTING：open 在微任务里才到达；已被关闭的连接不会再 open（与浏览器一致）
    Promise.resolve().then(() => {
      if (this.closed) return;
      this.onopen?.();
    });
  }

  send(data: string): void {
    this.sent.push(data);
  }

  close(): void {
    this.closeCalls += 1;
    if (this.closed) return;
    this.closed = true;
    this.onclose?.();
  }
}

const flush = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

// 重放整条 App 装配链需重新 transform RN/导航模块，首次加载较默认 5s 超时更久
jest.setTimeout(20000);

beforeEach(() => {
  jest.resetModules();
  FakeWebSocket.instances = [];
  (globalThis as unknown as { WebSocket: unknown }).WebSocket = FakeWebSocket;
  // Web 形态下 resolveAppWsUrl() 需同源 host 才能拼出非空 WS 地址
  (globalThis as unknown as { location: unknown }).location = {
    host: 'localhost:8081',
    protocol: 'http:',
  };
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  // 停掉心跳定时器，避免测试进程残留句柄
  try {
    require('../../src/moecat/comm/comm').stopPush();
  } catch {
    // 未装配通道时忽略
  }
  jest.restoreAllMocks();
});

describe('AC-32 / AC-46 会话写入 → 下行 WS 通道装配只建一条连接', () => {
  test('AC-32/AC-46 水合恢复登录态：只建 1 条 WS、零 close-before-open、首帧 auth 带存档 token', async () => {
    const AsyncStorage = require('@react-native-async-storage/async-storage').default;
    await AsyncStorage.setItem(
      'moecat.session',
      JSON.stringify({ signedIn: true, token: 'jwt-hydrate', registered: true }),
    );

    require('../../App'); // 重放生产装配：水合写 session + 订阅驱动的通道对齐
    await flush(50);

    expect(FakeWebSocket.instances).toHaveLength(1);
    expect(FakeWebSocket.instances[0].closeCalls).toBe(0);
    const frames = FakeWebSocket.instances[0].sent;
    expect(frames).toHaveLength(1);
    expect(JSON.parse(frames[0])).toEqual({ t: 'auth', d: { token: 'jwt-hydrate' } });
  });

  test('AC-32/AC-46 登录写入会话：只建 1 条 WS、零 close-before-open、首帧 auth 带服务端 token', async () => {
    jest.spyOn(globalThis, 'fetch').mockImplementation((async () => ({
      json: async () => ({ ok: true, data: { token: 'jwt-login', registered: true } }),
    })) as unknown as typeof fetch);

    require('../../App'); // 空存档：装配期水合不写会话
    await flush(50);
    const { signIn } = require('../../src/moecat/auth/index');
    const result = await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(result.ok).toBe(true);
    await flush(220); // 请求合并窗口（120ms）+ 订阅微任务结算

    expect(FakeWebSocket.instances).toHaveLength(1);
    expect(FakeWebSocket.instances[0].closeCalls).toBe(0);
    const frames = FakeWebSocket.instances[0].sent;
    expect(frames).toHaveLength(1);
    expect(JSON.parse(frames[0])).toEqual({ t: 'auth', d: { token: 'jwt-login' } });
  });
});
