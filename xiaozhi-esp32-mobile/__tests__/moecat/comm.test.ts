/**
 * 通信层单测（AC-17 / AC-18 / AC-22 / AC-23 / AC-32 / AC-35 / AC-41）。
 * sim 装配 + 内存假 socket + fetch 桩；真实网络零调用（AC-23）。
 */
import { installChannel, comm, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerEvent, __resetEventsForTest } from '../../src/moecat/comm/registry';
import { createSimChannelWithHandle, registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { decodeFrame } from '../../src/moecat/comm/frame';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { assembleDevicesMirror } from '../helpers/test-utils';

beforeEach(() => {
  jest.useFakeTimers();
  __resetCommForTest();
  __resetEventsForTest();
  __resetStoreForTest();
  registerSimResponder(null);
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  jest.runOnlyPendingTimers();
  jest.useRealTimers();
  (console.warn as jest.Mock).mockRestore();
});

// AC-41：统一响应体（成功/失败两态透传、永不 reject）
describe('AC-41 统一响应体', () => {
  test('AC-41 成功态响应体透传（ok/data）', async () => {
    registerSimResponder(() => ({ ok: true, data: { value: 42 } }));
    const { channel } = createSimChannelWithHandle({});
    installChannel(channel);
    const pending = comm.request({ method: 'GET', path: '/ping' });
    await jest.advanceTimersByTimeAsync(130); // 合并窗口到期发出
    const res = await pending;
    expect(res.ok).toBe(true);
    expect(res.data).toEqual({ value: 42 });
  });

  test('AC-41 失败态响应体透传且永不 reject（不重试不抛页面）', async () => {
    registerSimResponder(() => ({ ok: false, code: 'X', message: '失败' }));
    const { channel } = createSimChannelWithHandle({});
    installChannel(channel);
    const pending = comm.request({ method: 'POST', path: '/boom' });
    await jest.advanceTimersByTimeAsync(130);
    const res = await pending;
    expect(res.ok).toBe(false);
    expect(res.code).toBe('X');
    expect(res.message).toBe('失败');
    expect(comm.getCounters().requestFailed).toBe(1);
  });
});

// AC-17/AC-18：实际参数透传 + 合并窗口
describe('AC-17/AC-18 统一请求封装上行', () => {
  test('AC-18 合并窗口内 N 次调用只发 1 次且参数 = 最后一次', async () => {
    const seen: Array<{ method: string; path: string; body?: unknown }> = [];
    registerSimResponder((spec) => {
      seen.push({ method: spec.method, path: spec.path, body: spec.body });
      return { ok: true, data: spec.body };
    });
    const { channel } = createSimChannelWithHandle({});
    installChannel(channel);
    const p1 = comm.request({ method: 'POST', path: '/a', body: { v: 1 } });
    const p2 = comm.request({ method: 'POST', path: '/a', body: { v: 2 } });
    const p3 = comm.request({ method: 'POST', path: '/a', body: { v: 3 } });
    await jest.advanceTimersByTimeAsync(130);
    const [r1, r2, r3] = await Promise.all([p1, p2, p3]);
    expect(seen).toHaveLength(1);
    expect(seen[0].body).toEqual({ v: 3 }); // 发出参数 = 最后一次调用值
    expect(r1).toBe(r2);
    expect(r2).toBe(r3);
    expect(comm.getCounters().sent).toBe(1);
    // 跨过窗口后再调 → 新请求
    const p4 = comm.request({ method: 'POST', path: '/a', body: { v: 4 } });
    await jest.advanceTimersByTimeAsync(130);
    await p4;
    expect(comm.getCounters().sent).toBe(2);
  });

  test('AC-17 请求按实际参数透传（方法/路径/查询/体，不改名不套载荷）', async () => {
    let captured: { method: string; path: string; query?: Record<string, unknown>; body?: unknown } | null = null;
    registerSimResponder((spec) => {
      captured = spec;
      return { ok: true };
    });
    const { channel } = createSimChannelWithHandle({});
    installChannel(channel);
    const pending = comm.request({ method: 'PUT', path: '/dev/1', query: { a: 1 }, body: { x: 'y' } });
    await jest.advanceTimersByTimeAsync(130);
    await pending;
    expect(captured).toEqual({ method: 'PUT', path: '/dev/1', query: { a: 1 }, body: { x: 'y' } });
  });
});

// AC-22/AC-30/AC-35：推送帧登记校验 + 忽略计数 + 单点解码
describe('AC-22/AC-30/AC-35 下行推送', () => {
  test('AC-30 未登记事件整帧丢弃并计忽略；登记后生效', () => {
    const { channel, push } = createSimChannelWithHandle({});
    installChannel(channel);
    push.inject('not-json'); // 非 JSON → 丢弃计 1
    push.inject(JSON.stringify({ t: 'evt', n: 'ghost', s: 1, d: { k: 1 } })); // 未登记 → 计 2
    expect(comm.getCounters().ignoredFrames).toBe(2);
    expect(store.read('device')).toEqual({});
    registerEvent({ name: 'state', owner: 'test' });
    // 20261111 归属过滤涟漪修复：state 帧须带 deviceId 并装配 devices 镜像 currentId（AC-55）
    assembleDevicesMirror('d1');
    push.inject(JSON.stringify({ t: 'evt', n: 'state', s: 2, d: { deviceId: 'd1', battery: 80 } }));
    expect(store.read('device')).toEqual({ deviceId: 'd1', battery: 80 }); // 载荷逐字段合入（deviceId 随帧合入）
    expect(comm.getCounters().ignoredFrames).toBe(2); // 后续正常帧仍生效（AC-22）
  });

  test('AC-35 帧解码单点：decodeFrame 拒绝非 evt/缺键/坏载荷', () => {
    expect(decodeFrame('oops')).toBeNull();
    expect(decodeFrame(JSON.stringify({ t: 'req', n: 'x', s: 1 }))).toBeNull();
    expect(decodeFrame(JSON.stringify({ t: 'evt', s: 1 }))).toBeNull();
    expect(decodeFrame(JSON.stringify({ t: 'evt', n: 'x', s: 'bad' }))).toBeNull();
    expect(decodeFrame(JSON.stringify({ t: 'evt', n: 'x', s: 1, d: [1, 2] }))).toBeNull();
    const ok = decodeFrame(JSON.stringify({ t: 'evt', n: 'x', s: 1 }));
    expect(ok).toEqual({ t: 'evt', n: 'x', s: 1, d: {} });
  });

  test('AC-20/AC-35 连续两帧增量合并、缺带字段保留（写入 device 分区）', () => {
    const { channel, push } = createSimChannelWithHandle({});
    installChannel(channel);
    registerEvent({ name: 'state', owner: 'test' });
    // 20261111 归属过滤涟漪修复：装配 devices 镜像 + state 帧带 deviceId（AC-55）
    assembleDevicesMirror('d1');
    push.inject(JSON.stringify({ t: 'evt', n: 'state', s: 1, d: { deviceId: 'd1', a: 1 } }));
    push.inject(JSON.stringify({ t: 'evt', n: 'state', s: 2, d: { deviceId: 'd1', b: 2 } }));
    expect(store.read('device')).toEqual({ deviceId: 'd1', a: 1, b: 2 });
  });

  test('AC-23 sim 装配全程零真实网络（fetch/WebSocket 零调用）', async () => {
    const fetchSpy = jest.spyOn(globalThis, 'fetch');
    registerSimResponder(() => ({ ok: true }));
    const { channel } = createSimChannelWithHandle({});
    installChannel(channel);
    const pending = comm.request({ method: 'GET', path: '/local' });
    await jest.advanceTimersByTimeAsync(130);
    await pending;
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});
