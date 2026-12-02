/**
 * comm 归属复位触发点与竞态暂存回放单测（moecat-app T37 · 20261112_device-switch-reset）。
 * 冻结口径（moecat-app design.md 20261112 增量 / spec.md F-10 AC-104 AC-105）：
 * - 复位独立触发点：comm 订阅 devices 台账镜像，currentId 变化即写入复位 patch
 *   （事实字段全集显式 undefined，经 deviceSliceMerge 删键 = 未知态）——不等待任何帧（AC-104）。
 * - 竞态回放：归属判定丢弃的带 deviceId 的 state 帧按设备暂存最近 1 帧（模块级 Map），
 *   currentId 变化回调中暂存帧 deviceId 等于新 currentId 时按归属变更路径合入
 *   （先复位清空、再合入暂存帧载荷），随后清除该暂存项（AC-105）。
 * - 忽略计数口径不变：丢弃即 +1，回放不补偿计数；复位/回放不派发帧监听器。
 * 装配沿 `__tests__/moecat/comm-device-ownership.test.ts` 范式：sim 通道 + 帧经 push 句柄注入；
 * devices 镜像按 id 直注（机制单测不经业务域模块，形状与 moecat-device applyServerList 一致）。
 */
import { installChannel, comm, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerEvent, __resetEventsForTest } from '../../src/moecat/comm/registry';
import { createSimChannelWithHandle, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { store, registerSlice, __resetStoreForTest, __flushStoreForTest } from '../../src/moecat/store/store';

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

// AC-104：currentId 变化即复位（独立触发点，不等待任何帧）
describe('AC-104 归属复位独立触发点', () => {
  test('AC-104 镜像 currentId 由 A 变为 B 后、B 帧到达前：device 分区事实字段键不存在（未知态）', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    // A 的快照落分区（帧经真实通道入口）
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50, charging: true, mood: 30, bound: true });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(50);
    expect(listener).toHaveBeenCalledTimes(1);

    // 用户切换默认设备 A → B（镜像写入口，仅 currentId 变化；不注入任何 B 帧）。
    // 复位回调经 store 订阅通知（同 tick 批量 flush，AC-27）——等一拍再断言。
    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot).not.toHaveProperty('online'); // 事实字段键不存在 = 未知态（moecat-home AC-42 口径）
    expect(snapshot).not.toHaveProperty('battery');
    expect(snapshot).not.toHaveProperty('charging');
    expect(snapshot).not.toHaveProperty('mood');
    expect(snapshot).not.toHaveProperty('bound');
    expect(listener).toHaveBeenCalledTimes(1); // 复位不是帧，不派发帧监听器

    // B 的快照此后到达才回填（复位后新帧按正常归属合入）
    inject('state', 2, { deviceId: 'dev-B', online: true, battery: 90 });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(90);
    expect(listener).toHaveBeenCalledTimes(2);
    unsubscribe();
  });

  test('AC-104 镜像 currentId 未变化（同设备镜像刷新）不复位', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 });
    // 同设备镜像刷新（currentId 不变）
    setCurrentDevice('dev-A');
    await __flushStoreForTest();
    expect((store.read('device') as Record<string, unknown>).battery).toBe(50); // 分区保持
  });
});

// AC-105：竞态丢弃帧按设备暂存、镜像更新后匹配回放
describe('AC-105 快照竞态暂存回放', () => {
  test('AC-105 B 快照帧先于镜像更新到达被丢（忽略+1），镜像切 B 后暂存自动回放（全程 B 仅一帧）', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 }); // A 事实在分区

    // B 快照帧先到（currentId 仍为 A → 归属判定整帧丢弃 + 忽略计数 +1 + 暂存）
    inject('state', 2, { deviceId: 'dev-B', online: false, battery: 7, mood: 5 });
    expect(comm.getCounters().ignoredFrames).toBe(1);
    expect((store.read('device') as Record<string, unknown>).battery).toBe(50); // 仍是 A 的事实

    // 镜像更新 currentId = B（applyServerList 语义写入口）→ 暂存帧按归属变更路径回放合入
    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(false); // B 快照值（先复位清空、再合入暂存载荷）
    expect(snapshot.battery).toBe(7);
    expect(snapshot.mood).toBe(5);
    expect(comm.getCounters().ignoredFrames).toBe(1); // 回放不补偿忽略计数
    // 全程 B 仅一帧（无需 B 的第二次推送）
  });

  test('AC-105 镜像切第三设备 C 不回放 B 的暂存帧（无关设备不回放）', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    inject('state', 1, { deviceId: 'dev-A', online: true, battery: 50 });
    inject('state', 2, { deviceId: 'dev-B', online: true, battery: 7 }); // B 帧被丢 + 暂存

    setCurrentDevice('dev-C'); // 切到无关设备 C
    await __flushStoreForTest();
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot).not.toHaveProperty('online'); // 复位为未知态
    expect(snapshot).not.toHaveProperty('battery'); // B 的暂存帧未回放
    expect(comm.getCounters().ignoredFrames).toBe(1); // B 帧丢弃计数保持（C 切换不复位计数）

    // C 的快照到达才写 C
    inject('state', 3, { deviceId: 'dev-C', online: true, battery: 30 });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(30);
  });

  test('AC-105 缺 deviceId 帧不暂存；暂存项回放后清除（镜像离开再回来不重复合入）', async () => {
    registerDevicesMirror();
    setCurrentDevice('dev-A');
    // 缺 deviceId 的 state 帧被丢且无 deviceId 可作暂存键
    inject('state', 1, { online: false });
    expect(comm.getCounters().ignoredFrames).toBe(1);
    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    expect(store.read('device')).toEqual({}); // 无暂存可回放，保持未知态

    // B 帧到达（正常归属合入）→ 镜像切 C（复位）→ B 帧再次被丢暂存 → 镜像切 B（回放）。
    // 每次镜像切换后等 store 通知 flush——同 tick 多写只通知最终值（AC-27），跨 tick 才逐次触发回调。
    inject('state', 2, { deviceId: 'dev-B', online: true, battery: 66 });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(66);
    setCurrentDevice('dev-C');
    await __flushStoreForTest();
    // C 切换复位：事实字段清空（deviceId 为归属键、非事实字段，保留——与既有 AC-42 口径一致）
    const afterC = store.read('device') as Record<string, unknown>;
    expect(afterC).not.toHaveProperty('battery');
    expect(afterC).not.toHaveProperty('online');
    inject('state', 3, { deviceId: 'dev-B', online: true, battery: 66 }); // B 帧被丢 + 暂存
    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    expect((store.read('device') as Record<string, unknown>).battery).toBe(66); // 回放合入

    // 镜像切 C 再切回 B：暂存项已清除，不重复合入（等待 B 的下一次推送）
    setCurrentDevice('dev-C');
    await __flushStoreForTest();
    setCurrentDevice('dev-B');
    await __flushStoreForTest();
    const finalSnapshot = store.read('device') as Record<string, unknown>;
    expect(finalSnapshot).not.toHaveProperty('battery'); // 不重复合入（先复位清空，无暂存）
    expect(finalSnapshot).not.toHaveProperty('online');
    expect(finalSnapshot).not.toHaveProperty('mood');
  });
});
