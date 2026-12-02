/**
 * 推送通道（push.ts）单元测试：首帧认证 / 未登录不建连 / 登录后动态建连 / 生命周期 / 心跳保活 / 断线退避重连。
 * 对应 AC-32（WS 通道：首帧认证 + 心跳保活 + 退避重连）+ AC-23（网络只在通道内）+ AC-46（登录态单一真源：token 由 getAuthToken 动态读取）。
 * 真实网络零调用：注入假 global.WebSocket（push.ts 预留机制）。
 * 按 spec 规则，单测从 AC 派生、不进 integration-test.md 的 IT 矩阵（IT 矩阵只登记跨单元集成测试）。
 */
import { createPushChannel } from '../../src/moecat/comm/channel/push';
import { getAuthToken } from '../../src/moecat/comm/authToken';

jest.mock('../../src/moecat/comm/authToken', () => ({
  getAuthToken: jest.fn(),
}));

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
    // 模拟浏览器异步 onopen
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
const delay = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  (global as unknown as { WebSocket: unknown }).WebSocket = FakeWebSocket;
  FakeWebSocket.last = null;
  (getAuthToken as jest.Mock).mockReset();
});
afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('push.ts 单测（AC-32 / AC-23 / AC-46）', () => {
  test('已登录（getAuthToken 返回 token）时 onopen 首帧为 auth 且携带该 token', async () => {
    (getAuthToken as jest.Mock).mockReturnValue('tk-123');
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    ch.start(() => {});
    await flush();
    const ws = FakeWebSocket.last as FakeWebSocket;
    expect(ws).not.toBeNull();
    expect(ws.sent).toHaveLength(1);
    expect(JSON.parse(ws.sent[0])).toEqual({ t: 'auth', d: { token: 'tk-123' } });
    ch.stop();
  });

  test('未登录（getAuthToken 返回 null）时不建立推送通道：不 new WebSocket、状态 idle、无首帧、无重连', async () => {
    (getAuthToken as jest.Mock).mockReturnValue(null);
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    ch.start(() => {});
    await flush();
    // 未建连：底层 WebSocket 从未被实例化（源头消除「认证超时未认证」重连刷屏）
    expect(FakeWebSocket.last).toBeNull();
    expect(ch.state()).toBe('idle');
    // 等待若干心跳/重连周期，确认不会因 onclose 触发重连（无 ws 则无 onclose）
    await delay(60);
    expect(FakeWebSocket.last).toBeNull();
    expect(ch.state()).toBe('idle');
  });

  test('未登录先 start（不建连），登录后再次 start → 建立连接并首帧带 token（动态读取，方案B）', async () => {
    (getAuthToken as jest.Mock).mockReturnValue(null);
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    ch.start(() => {});
    await flush();
    expect(FakeWebSocket.last).toBeNull();
    // 登录态确立（session 写入 token）
    (getAuthToken as jest.Mock).mockReturnValue('tk-456');
    ch.start(() => {});
    await flush();
    const ws = FakeWebSocket.last as FakeWebSocket;
    expect(ws).not.toBeNull();
    expect(ws.sent).toHaveLength(1);
    expect(JSON.parse(ws.sent[0])).toEqual({ t: 'auth', d: { token: 'tk-456' } });
    ch.stop();
  });

  test('onopen 后状态 ready；stop 后 stopped 且关闭底层 socket', async () => {
    (getAuthToken as jest.Mock).mockReturnValue('tk');
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws' } });
    ch.start(() => {});
    await flush();
    expect(ch.state()).toBe('ready');
    ch.stop();
    expect(ch.state()).toBe('stopped');
    expect((FakeWebSocket.last as FakeWebSocket).closed).toBe(true);
  });

  test('心跳保活：onopen 后每 heartbeatMs 发一次 ping 控制帧（CHK-18 不回显）', async () => {
    (getAuthToken as jest.Mock).mockReturnValue('tk');
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws', heartbeatMs: 50 } });
    ch.start(() => {});
    await flush();
    const ws = FakeWebSocket.last as FakeWebSocket;
    expect(ws.sent).toHaveLength(1); // 首帧 auth
    await delay(60);
    expect(ws.sent.filter((s) => JSON.parse(s).t === 'ping').length).toBeGreaterThanOrEqual(1);
    ch.stop();
  });

  test('断线后按退避重连并恢复 ready 态（重入保护：不会重复建连）', async () => {
    (getAuthToken as jest.Mock).mockReturnValue('tk');
    const ch = createPushChannel({ ws: { url: 'ws://h/xiaozhi/app/ws', backoff: { initialMs: 50, maxMs: 2000 } } });
    ch.start(() => {});
    await flush();
    expect(ch.state()).toBe('ready');
    (FakeWebSocket.last as FakeWebSocket).onclose?.();
    expect(ch.state()).toBe('reconnecting');
    await delay(70);
    expect(ch.state()).toBe('ready');
    ch.stop();
  });
});
