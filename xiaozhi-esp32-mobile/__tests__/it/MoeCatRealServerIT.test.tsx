/**
 * IP-11 / IT-11 MoeCatRealServerIT：真实服务端通道联调
 * 上行真实端点（POST /xiaozhi/user/login 统一响应体）+ 下行真实 WS 推送（/xiaozhi/app/ws 首帧认证 + evt 帧）。
 *
 * 真实依赖：运行中的 xiaozhi-esp32-server（http_port，默认 8013）+ 已种子测试账号(13800000000)与绑定设备(dev-moecat-it)。
 * 由 @jest-environment node 提供真实 WebSocket / fetch（Node 24 全局），不走自绘桩（IP-11 执行策略：环境具备时必跑）。
 * 未设 MOECAT_REAL_SERVER_BASE_URL 时整组 it.skip（登记 SKIPPED(env)）。
 *
 * 运行（服务端已在 8013 监听）：
 *   MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:8013 \
 *   MOECAT_REAL_SERVER_AUTH_TIMEOUT_MS=2500 \
 *   npx jest --config jest.it.config.cjs
 */
/** @jest-environment node */
import { createChannel } from '../../src/moecat/comm/channel';
import { installChannel, getComm } from '../../src/moecat/comm/comm';
import { registerEvent } from '../../src/moecat/comm/registry';
import {
  store,
  registerSlice,
  __resetStoreForTest,
} from '../../src/moecat/store/store';

const BASE = process.env.MOECAT_REAL_SERVER_BASE_URL || '';
// dev 服务端认证窗口 2s；对接正式服务端可调大（默认 3500ms 兜底）
const AUTH_TIMEOUT_MS = Number(process.env.MOECAT_REAL_SERVER_AUTH_TIMEOUT_MS || '3500');
const WS_URL =
  process.env.MOECAT_REAL_SERVER_WS_URL ||
  (BASE ? BASE.replace(/^http/, 'ws') + '/xiaozhi/app/ws' : '');
const PHONE = '13800000000';
const CODE = '123456';

const RealWebSocket = (globalThis as any).WebSocket;
const realFetch = (globalThis as any).fetch;

const Suite = BASE ? describe : describe.skip;

// 等待 WS 进入 OPEN 态
function waitOpen(ws: any): Promise<void> {
  return new Promise((resolve) => {
    if (ws.readyState === 1) return resolve();
    const t = setInterval(() => {
      if (ws.readyState === 1) {
        clearInterval(t);
        resolve();
      }
    }, 50);
    setTimeout(() => {
      clearInterval(t);
      resolve();
    }, 3000);
  });
}

Suite('IP-11 MoeCatRealServerIT', () => {
  let token = '';

  beforeAll(async () => {
    if (!BASE) return;
    expect(typeof RealWebSocket).toBe('function');
    __resetStoreForTest();
    // state 事件由机制层自动注册（registry.ts 模块加载时），此处幂等补登以稳妥
    registerEvent({ name: 'state', owner: 'it' });
    registerSlice({ id: 'session', initial: { token: null as any }, owner: 'it' });
    // 上行真实端点：登录取统一响应体 + JWT
    const res = await realFetch(`${BASE}/xiaozhi/user/login`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phone: PHONE, code: CODE }),
    });
    const json = await res.json();
    expect(json.ok).toBe(true);
    token = json.data.token;
    expect(typeof token).toBe('string');
    store.write('session', { token });
  });

  it('IT-11① 上行真实端点：login 返回统一响应体且 ok/data.token 非空', async () => {
    const res = await realFetch(`${BASE}/xiaozhi/user/login`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phone: PHONE, code: CODE }),
    });
    const json = await res.json();
    expect(json.ok).toBe(true);
    expect(typeof json.data.token).toBe('string');
    expect((json.data.token as string).length).toBeGreaterThan(0);
  });

  it('IT-11② 失败响应统一封装（ok:false + code 字符串）且 comm 包装不 reject', async () => {
    // 缺 code → 服务端统一失败响应体
    const res = await realFetch(`${BASE}/xiaozhi/user/login`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phone: PHONE }),
    });
    const json = await res.json();
    expect(json.ok).toBe(false);
    expect(typeof json.code).toBe('string');

    // 经 comm 统一封装：统一响应体、不 reject（IP-8③ 归一）
    const ch = createChannel('net', { http: { baseUrl: BASE }, ws: { url: WS_URL } });
    installChannel(ch);
    let rejected = false;
    let resp: any = null;
    try {
      resp = await getComm().request({
        method: 'POST',
        path: '/xiaozhi/user/login',
        body: { phone: PHONE },
      });
    } catch {
      rejected = true;
    }
    expect(rejected).toBe(false);
    expect(resp).not.toBeNull();
    expect(resp.ok).toBe(false);
    expect(typeof resp.code).toBe('string');
  });

  it('IT-11③ 重复用户名注册响应 CONFLICT', async () => {
    const res = await realFetch(`${BASE}/xiaozhi/user/register`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        username: PHONE,
        password: 'validpass123',
        email: `it_${Date.now()}@example.com`,
        nickname: 'it',
      }),
    });
    const json = await res.json();
    expect(json.ok).toBe(false);
    expect(json.code).toBe('CONFLICT');
  });

  it('IT-11④ 认证超时：未认证即断开且认证前零业务帧', async () => {
    const ws: any = new RealWebSocket(WS_URL);
    const pre: string[] = [];
    let closed = false;
    ws.onmessage = (e: any) => pre.push(e.data);
    ws.onclose = () => {
      closed = true;
    };
    await waitOpen(ws);
    // 等待超过认证窗口
    await new Promise((r) => setTimeout(r, AUTH_TIMEOUT_MS + 800));
    expect(pre.length).toBe(0); // 认证前零业务帧
    expect(closed).toBe(true); // 超过窗口即断开
    ws.close();
  });

  it('IT-11⑤ 认证后首帧为 evt 且 d.deviceId 属该用户设备集合', async () => {
    const ws: any = new RealWebSocket(WS_URL);
    const frames: any[] = [];
    ws.onmessage = (e: any) => {
      try {
        frames.push(JSON.parse(e.data));
      } catch {
        /* ignore */
      }
    };
    await waitOpen(ws);
    ws.send(JSON.stringify({ t: 'auth', d: { token } }));
    await new Promise((r) => setTimeout(r, 1500));
    expect(frames.length).toBeGreaterThan(0);
    const first = frames[0];
    expect(first.t).toBe('evt');
    expect(typeof first.n).toBe('string');
    expect(typeof first.s).toBe('number');
    expect(first.d).toBeTruthy();
    expect(first.d.deviceId).toBe('dev-moecat-it'); // 种子设备落在该用户 t_devices
    for (let i = 1; i < frames.length; i++) {
      expect(frames[i].s).toBeGreaterThan(frames[i - 1].s); // s 单调递增
    }
    ws.close();
  });

  it('IT-11⑥ 心跳 t:"ping" 不回显', async () => {
    const ws: any = new RealWebSocket(WS_URL);
    const frames: any[] = [];
    ws.onmessage = (e: any) => {
      try {
        frames.push(JSON.parse(e.data));
      } catch {
        /* ignore */
      }
    };
    await waitOpen(ws);
    ws.send(JSON.stringify({ t: 'auth', d: { token } }));
    await new Promise((r) => setTimeout(r, 800));
    const before = frames.length;
    ws.send(JSON.stringify({ t: 'ping' }));
    await new Promise((r) => setTimeout(r, 800));
    expect(frames.length).toBe(before); // 不回显
    ws.close();
  });

  it('IT-11 链路：createChannel(net)+comm.request 走真实端点，下行 evt 帧入订阅', async () => {
    const ch = createChannel('net', {
      http: { baseUrl: BASE },
      ws: { url: WS_URL, authToken: token },
    });
    installChannel(ch);
    const received: any[] = [];
    const unsub = getComm().subscribe((f: any) => received.push(f));
    const resp = await getComm().request({
      method: 'POST',
      path: '/xiaozhi/user/login',
      body: { phone: PHONE, code: CODE },
    });
    expect(resp.ok).toBe(true);
    await new Promise((r) => setTimeout(r, 1500)); // 等待下行快照帧
    unsub();
    expect(received.length).toBeGreaterThan(0);
    expect(received[0].t).toBe('evt');
  });
});
