/**
 * IP-12 集成测试：登录态（session.token）→ 通信通道（push.ts）带 token 建连 → 首帧携带 token。
 * 填补 IP-10（登录链路）与 IP-8 / IP-11（通信链路）之间的交界空白。
 * 对应 AC-46（登录态单一真源）+ AC-32（WS 通道装配：首帧认证）+ AC-23（网络只在通道内）。
 *
 * 真实依赖：真实 auth/（signIn 写 session）+ 真实 store/（session 分区单一真源）+
 * 真实 comm/channel/push.ts（首帧认证逻辑）；注入假 global.WebSocket（零真实网络）；
 * global.fetch / WebSocket 用 spy 监测零真实调用（AC-23）。
 * 按 integration-test.md：IT 命名带 IP-12、断言注明 AC 号；
 * 单元测试从 AC 派生、本份不维护清单（push.ts 纯单测另在 __tests__/moecat/push.test.ts）。
 */
import '../../src/moecat/auth'; // 装配 session 分区 + 登录守卫（生产同一路径）
import { signIn, registerAuth } from '../../src/moecat/auth/index';
import { store } from '../../src/moecat/store/store';
import { createPushChannel } from '../../src/moecat/comm/channel/push';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries } from '../helpers/it-utils';

class FakeWebSocket {
  static last: FakeWebSocket | null = null;
  url: string;
  sent: string[] = [];
  onopen: (() => void) | null = null;
  onmessage: ((e: { data: string }) => void) | null = null;
  onclose: (() => void) | null = null;
  onerror: ((e: unknown) => void) | null = null;
  closed = false;
  constructor(url: string) {
    this.url = url;
    FakeWebSocket.last = this;
    Promise.resolve().then(() => {
      if (this.onopen) this.onopen();
    });
  }
  send(data: string) {
    this.sent.push(data);
  }
  close() {
    this.closed = true;
    if (this.onclose) this.onclose();
  }
}

const flush = () => new Promise<void>((resolve) => setTimeout(resolve, 0));

const channels: Array<{ stop: () => void }> = [];

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries(); // 复位 store/comm/事件/守卫/资源 + sim 响应
  registerAuth(); // 注册 session 分区与登录守卫（生产同一路径）
  installSimChannel(); // comm 走 sim 桩
  registerSimResponder(() => ({ ok: true, data: { token: 'jwt-it', registered: true } }));
  (global as unknown as { WebSocket: unknown }).WebSocket = FakeWebSocket;
  FakeWebSocket.last = null;
});

afterEach(() => {
  channels.forEach((c) => c.stop());
  channels.length = 0;
  (console.warn as jest.Mock).mockRestore();
});

describe('IP-12 登录态 → 通道带 token 建连（AC-46 + AC-32 + AC-23）', () => {
  test('IT：登录成功后用会话 token 建连，首帧携带该 token（与 session 分区一致，前端注入正确）', async () => {
    const login = await signIn({ phone: '13800138000', code: '123456', agreed: true });
    expect(login.ok).toBe(true);

    // AC-46：登录态唯一真源在 session 分区，从分区读到的 token 即登录态
    const tokenFromSession = store.read<{ token: string }>('session').token;
    expect(tokenFromSession).toBe('jwt-it');

    // 通道装配从登录态（session 分区）动态取值（生产同一链路，不得硬编码绕过登录）；
    // push.ts 现经 getAuthToken() 读 session，options.ws.authToken 已被忽略
    const ch = createPushChannel({
      ws: { url: 'ws://h/xiaozhi/app/ws' },
    });
    channels.push(ch);
    ch.start(() => {});
    await flush();

    const ws = FakeWebSocket.last as FakeWebSocket;
    expect(ws).not.toBeNull();
    expect(ws.sent).toHaveLength(1);
    const frame = JSON.parse(ws.sent[0]);
    expect(frame.t).toBe('auth');
    expect(frame.d.token).toBe('jwt-it'); // 与 session 分区 token 一致（交界串联正确）
  });

  test('IT：未登录（session 无 token）不建立推送通道（fail-closed，源头消除「认证超时未认证」重连刷屏）', async () => {
    expect(store.read<{ token: string | null }>('session').token).toBeNull();
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    channels.push(ch);
    ch.start(() => {});
    await flush();
    // 未登录：connect 内部不 new WebSocket（从源头消除重连刷屏），状态保持 idle
    expect(FakeWebSocket.last).toBeNull();
    expect(ch.state()).toBe('idle');
    ch.stop();
  });

  test('IT：网络 spy 零真实调用（AC-23 通道内网络，本 IT 只注入假 socket）', async () => {
    const g = global as unknown as { fetch?: (...a: unknown[]) => unknown };
    const fetchSpy = g.fetch ? jest.spyOn(g, 'fetch' as never) : null;
    await signIn({ phone: '13800138000', code: '123456', agreed: true });
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    channels.push(ch);
    ch.start(() => {});
    await flush();
    if (fetchSpy) {
      expect(fetchSpy).not.toHaveBeenCalled();
      fetchSpy.mockRestore();
    }
  });
});
