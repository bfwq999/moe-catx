/**
 * comm 竞态回放帧对帧监听器可见单测（moecat-app T44 · 20261115_ai-switch-recover）。
 * 冻结口径（moecat-app spec.md F-10 AC-107 / design.md 20261115 增量）：
 * - 回放合入暂存帧后向帧监听器补派发恰 1 次，帧 n='state' 且 d 与暂存帧载荷一致（含 deviceId）；
 * - 镜像切到无关设备（非暂存帧所属设备）不派发任何帧；
 * - 正常到达帧派发次数与既有口径不变（AC-55 不回归）；
 * - 复位写入（currentId 变化、无暂存匹配）仍不派发（AC-104 口径不变）。
 * 装配沿 `__tests__/moecat/comm-switch-reset.test.ts` 范式：sim 通道 + 帧经 push 句柄注入；
 * devices 镜像按 id 直注（机制单测不经业务域模块，形状与 moecat-device applyServerList 一致）。
 */
import { installChannel, comm, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerEvent, __resetEventsForTest } from '../../src/moecat/comm/registry';
import { createSimChannelWithHandle, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { store, registerSlice, __resetStoreForTest, __flushStoreForTest } from '../../src/moecat/store/store';
import type { PushFrame } from '../../src/moecat/comm/types';

let push: SimPushHandle;

/** 注入一帧（帧文本经真实通道入口进 handleFrameText 单点） */
function inject(n: string, s: number, d?: Record<string, unknown>): void {
  push.inject(JSON.stringify({ t: 'evt', n, s, d }));
}

/** 注册 devices 台账镜像分区（形状同 moecat-device registerDevicesSlice：list + currentId） */
function registerDevicesMirror(): void {
  registerSlice({
    id: 'devices',
    initial: { list: [], currentId: null },
    owner: 'moecat-device',
  });
}

/** 落镜像（语义同 applyServerList：list/currentId 一体化，currentId = isDefault 项） */
function setCurrentDevice(id: string): void {
  store.write('devices', {
    list: [{ id, name: `设备-${id}`, isDefault: true, status: 'online' as const }],
    currentId: id,
  });
}

beforeEach(() => {
  jest.useFakeTimers();
  __resetCommForTest();
  __resetEventsForTest();
  __resetStoreForTest();
  // 事件登记（__resetEventsForTest 清空后重登；state/imu 同 registry.ts 机制层登记行）
  registerEvent({ name: 'state', owner: 'test' });
  registerEvent({ name: 'imu', owner: 'test' });
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  const handle = createSimChannelWithHandle({});
  installChannel(handle.channel);
  push = handle.push;
});

afterEach(() => {
  jest.runOnlyPendingTimers();
  jest.useRealTimers();
  (console.warn as jest.Mock).mockRestore();
});

describe('AC-107 回放合入后补派发帧监听器', () => {
  test('AC-107 B 快照先到被暂存，镜像切 B 后回放合入且派发恰 1 次、帧 n 与 d 与暂存帧一致', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 }); // A 事实落分区

    // B 快照帧先到（currentId 仍 A → 归属判定丢弃 + 暂存）
    inject('state', 2, { deviceId: 'dev-B', online: false, battery: 7, mood: 5 });
    expect(comm.getCounters().ignoredFrames).toBe(1);

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);
    expect(listener).toHaveBeenCalledTimes(0); // 订阅本身不派发历史帧

    // 镜像更新 currentId = B → 暂存帧按归属变更路径回放合入（AC-105）+ 补派发恰 1 次（AC-107）
    setCurrentDevice('dev-B');
    await __flushStoreForTest();

    expect(listener).toHaveBeenCalledTimes(1); // 恰 1 次：不双发、不漏发
    const dispatched = listener.mock.calls[0][0] as PushFrame;
    expect(dispatched.n).toBe('state'); // 事件名与暂存帧一致
    expect(dispatched.d).toEqual({ deviceId: 'dev-B', online: false, battery: 7, mood: 5 }); // 载荷一致（含 deviceId）
    // AC-105 既有口径不回归：分区呈 B 快照值、忽略计数不补偿
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(false);
    expect(snapshot.battery).toBe(7);
    expect(comm.getCounters().ignoredFrames).toBe(1);
    unsubscribe();
  });

  test('AC-107 镜像切无关设备 C（暂存帧属 B）不派发任何帧', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 });
    inject('state', 2, { deviceId: 'dev-B', online: true, battery: 7 }); // B 帧被丢 + 暂存

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    setCurrentDevice('dev-C'); // 切到无关设备 C（复位写入，非帧）
    await __flushStoreForTest();
    expect(listener).toHaveBeenCalledTimes(0); // 无关设备不派发（AC-104 复位口径不变）
    expect((store.read('device') as Record<string, unknown>).battery).toBeUndefined();
    unsubscribe();
  });

  test('AC-107 正常到达帧派发次数不变；回放派发后后续正常帧各恰 1 次', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 }); // B 快照先暂存
    inject('state', 2, { deviceId: 'dev-B', online: false, battery: 7 });

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    expect(listener).toHaveBeenCalledTimes(1); // 回放派发恰 1 次

    // 回放后的正常帧：仍各恰 1 次（正常路径不因回放路径产生双发）
    inject('state', 3, { deviceId: 'dev-B', online: true, battery: 90 });
    expect(listener).toHaveBeenCalledTimes(2);
    inject('imu', 4, { deviceId: 'dev-B', action: 'picked' });
    expect(listener).toHaveBeenCalledTimes(3);
    unsubscribe();
  });
});
