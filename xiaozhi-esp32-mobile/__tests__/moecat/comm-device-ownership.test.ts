/**
 * 通信层 device 分区归属过滤单测（moecat-app T34 · 20261111_device-switch-online）。
 * 冻结口径（moecat-app design.md 20261111 增量 / mobile-api.md 模块契约附录）：
 * - `state` 帧在唯一写入点按 `d.deviceId` 与 `devices` 台账镜像 `currentId` 比对：
 *   相等才逐字段合入；不等 / 缺失 / 镜像未装配或读失败（null）整帧丢弃 + 忽略计数 +1
 *   + 不派发帧监听器（fail-closed）。
 * - `imu` / `touch` 事件帧不按设备归属过滤（事件条是流水）。
 * - 当前默认设备 id 变化时，清空 device 分区中旧设备的事实字段为未知态
 *   （键不存在 = 未知，moecat-home AC-42 口径）。
 * 装配沿 `__tests__/moecat/comm.test.ts` 范式：sim 通道 + 帧经 push 句柄注入；
 * devices 镜像按 id 直注（机制单测不经业务域模块，形状与 moecat-device 装配一致）。
 */
import { installChannel, comm, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerEvent, __resetEventsForTest } from '../../src/moecat/comm/registry';
import { createSimChannelWithHandle, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { store, registerSlice, __resetStoreForTest } from '../../src/moecat/store/store';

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
  // 事件登记（__resetEventsForTest 清空后重登；state/imu/touch 同 registry.ts 机制层登记行）
  registerEvent({ name: 'state', owner: 'test' });
  registerEvent({ name: 'imu', owner: 'test' });
  registerEvent({ name: 'touch', owner: 'test' });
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

// AC-55：非默认设备 state 帧整帧丢弃；当前默认设备帧生效
describe('AC-55 state 帧归属判定', () => {
  test('AC-55 非默认设备 state{online:false} 整帧丢弃（分区快照不变+忽略计数+1+不派发）；默认设备 state{online:true,battery:80} 两字段生效', () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A'); // 真源 currentId = dev-A
    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);
    const before = store.read('device');

    // 非默认设备帧（deviceId=dev-B ≠ currentId=dev-A）
    inject('state', 1, { deviceId: 'dev-B', online: false });
    expect(store.read('device')).toEqual(before); // device 分区快照不变
    expect(comm.getCounters().ignoredFrames).toBe(1); // 忽略计数 +1
    expect(listener).not.toHaveBeenCalled(); // 帧监听器不派发

    // 当前默认设备帧
    inject('state', 2, { deviceId: 'dev-A', online: true, battery: 80 });
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(true); // 两字段生效
    expect(snapshot.battery).toBe(80);
    expect(listener).toHaveBeenCalledTimes(1); // 仅合法帧派发
    expect(listener.mock.calls[0][0].n).toBe('state');
    unsubscribe();
  });

  test('AC-55 devices 镜像未装配（读失败视为 null）时全部 state 帧丢弃——fail-closed', () => {
    // 不注册 devices 分区：currentId 解析失败 → null → 全部 state 帧丢弃
    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);
    inject('state', 1, { deviceId: 'dev-A', online: true });
    expect(store.read('device')).toEqual({}); // 零写入
    expect(comm.getCounters().ignoredFrames).toBe(1);
    expect(listener).not.toHaveBeenCalled();
    unsubscribe();
  });
});

// AC-56：缺 deviceId 丢弃；imu/touch 不过滤
describe('AC-56 缺 deviceId 与事件帧不过滤', () => {
  test('AC-56 缺 deviceId 的 state 帧零写入+忽略计数+1；非默认设备 imu/touch 帧照旧派发且事件写入生效', () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    // 缺 deviceId 的 state 帧（按非当前设备处理）
    inject('state', 1, { online: false });
    expect(store.read('device')).toEqual({}); // 零写入
    expect(comm.getCounters().ignoredFrames).toBe(1); // 忽略计数 +1
    expect(listener).not.toHaveBeenCalled();

    // 非默认设备归属叙事的 imu / touch 帧：不按设备归属过滤，照旧派发
    inject('imu', 2, { action: 'picked' });
    inject('touch', 3);
    expect(listener).toHaveBeenCalledTimes(2); // 两帧均派发
    expect(listener.mock.calls[0][0].n).toBe('imu');
    expect(listener.mock.calls[1][0].n).toBe('touch');
    expect((store.read('device') as Record<string, unknown>).action).toBe('picked'); // 事件写入生效
    expect(comm.getCounters().ignoredFrames).toBe(1); // 事件帧不额外计忽略
    unsubscribe();
  });
});

// AC-42（moecat-home）：currentId 变化清空旧设备事实字段
describe('AC-42 归属变更清空旧设备事实字段', () => {
  test('AC-42 currentId 由 A 变为 B 后注入 B 帧：A 的旧事实字段已清空（键不存在，读值 undefined）', () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    // 旧设备 A 的事实字段落分区
    inject('state', 1, {
      deviceId: 'dev-A',
      online: true,
      battery: 50,
      charging: true,
      mood: 30,
      bound: true,
    });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(50);

    // 用户切换默认设备：镜像 currentId dev-A → dev-B
    store.write('devices', {
      list: [{ id: 'dev-B', name: '设备-B', isDefault: true, status: 'online' as const }],
      currentId: 'dev-B',
    });
    // B 设备快照到达（仅带部分字段）
    inject('state', 2, { deviceId: 'dev-B', online: true });
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(true); // 新设备字段生效
    expect(snapshot.battery).toBeUndefined(); // 旧设备事实字段清空（键不存在 = 未知态）
    expect(snapshot.charging).toBeUndefined();
    expect(snapshot.mood).toBeUndefined();
    expect(snapshot.bound).toBeUndefined();
    expect(listener).toHaveBeenCalledTimes(2); // 两帧均派发（A 帧与 B 帧各一）
    unsubscribe();
  });
});
