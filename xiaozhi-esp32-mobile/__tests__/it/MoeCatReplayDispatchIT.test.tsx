/**
 * T46 / IT-18 (MoeCatReplayDispatchIT)：竞态回放帧对帧监听器可见
 * （owner 20261115_ai-switch-recover，integration-test.md IP-18；spec.md F-10 / AC-107）。
 * 装配同构（IP-18 装配链档声明）：真渲染 MoeCatApp 装配链（Store → Comm(sim) → Navigator）；
 * devices 镜像经 assembleDevicesMirror 装配、切换一律经业务真实写入口 applyServerList
 * （moecat-device/store.ts——不得测试直写分区喂镜像）；帧一律经真实推送通道注入
 * （sim push handle，机制层解码/登记校验/归属过滤/竞态暂存/回放派发/device 分区写入全真实）。
 * 消费方 = comm.subscribe 真实登记的计数桩（只计数不写分区，避免与本 IP 断言互相污染；
 * moecat-ai 收集器的消费行为归 IP-11 / IT-11 承接）。
 * 断言 4 组：① 回放派发恰 1 次、帧 n 与 d（含 deviceId）与暂存帧一致（AC-107）；
 * ② 镜像切无关设备 C 不派发任何帧；③ 正常到达帧派发次数不变（AC-55 口径不回归）；
 * ④ 复位写入（currentId 变化、无暂存匹配）不派发任何帧（AC-104 口径不回归）。
 */
import { assembleHome } from '../../src/moecat/home/assemble';
import { comm } from '../../src/moecat/comm/comm';
import { applyServerList } from '../../src/moecat/device/store';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { PushFrame } from '../../src/moecat/comm/types';
import { store } from '../../src/moecat/store/store';
import { assembleDevicesMirror } from '../helpers/test-utils';
import { act, installSimChannel, mountApp, resetAllRegistries, unmountAllTrees } from '../helpers/it-utils';

type Spec = { method: string; path: string; body?: unknown };

const DEVICE_A = 'dev1';
const DEVICE_B = 'dev2';
const DEVICE_C = 'dev3';

let push: SimPushHandle;

/** 经真实推送通道注入一帧（解码/登记校验/归属过滤/竞态暂存/回放派发/分区写入/派发全真实） */
async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** 镜像切换经 applyServerList 真实写入口（语义同服务端 set-default 后的真相同步落镜像） */
async function switchDevice(id: string): Promise<void> {
  await act(async () => {
    applyServerList([{ id, name: id, isDefault: true, status: 'online' }]);
    await Promise.resolve();
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome(); // state/imu/touch 事件登记恢复（生产同一装配入口）
  registerSimResponder((spec: Spec) => ({ ok: true, data: [] })); // 挂载期台账 GET 回空列表
  push = installSimChannel(); // sim 装配 + 真实推送注入句柄
  assembleDevicesMirror(DEVICE_A); // devices 镜像装配 currentId=dev-A（归属过滤真源）
});

afterEach(() => {
  jest.useRealTimers();
  unmountAllTrees();
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-18 MoeCatReplayDispatchIT · 竞态回放帧对帧监听器可见', () => {
  // 断言①（AC-107）：竞态编排下回放后帧监听器恰派发 1 次、帧事件名与 d 载荷（含 deviceId）与暂存帧一致
  test('IP-18① AC-107 the replayed snapshot is dispatched exactly once with matching event name and payload after the mirror update', async () => {
    await mountApp(); // 真装配链（Store → Comm(sim) → Navigator）
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 }); // A 事实落分区
    await inject('state', 2, { deviceId: DEVICE_B, online: false, battery: 7, mood: 5 }); // B 快照被丢 + 暂存
    expect((store.read('device') as Record<string, unknown>).battery).toBe(50); // 仍是 A 事实

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);
    expect(listener).toHaveBeenCalledTimes(0); // 订阅本身不派发历史帧

    // 镜像切换 A → B（applyServerList 真实写入口）→ 复位 + 回放合入 + 补派发
    await switchDevice(DEVICE_B);

    expect(listener).toHaveBeenCalledTimes(1); // 恰 1 次：不双发、不漏发
    const dispatched = listener.mock.calls[0][0] as PushFrame;
    expect(dispatched.n).toBe('state');
    expect(dispatched.d).toEqual({ deviceId: DEVICE_B, online: false, battery: 7, mood: 5 });
    expect(dispatched.t).toBe('evt'); // 与正常到达路径同构的帧形状
    // AC-105 既有口径不回归：分区呈 B 快照值
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(false);
    expect(snapshot.battery).toBe(7);
    unsubscribe();
  });

  // 断言②（AC-107）：镜像切无关设备 C（暂存帧属 B）不派发任何帧
  test('IP-18② AC-107 switching to an unrelated device dispatches no frame', async () => {
    await mountApp();
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 });
    await inject('state', 2, { deviceId: DEVICE_B, online: true, battery: 7 }); // B 快照被丢 + 暂存

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    await switchDevice(DEVICE_C); // 切到无关设备 C（复位写入，非帧）
    expect(listener).toHaveBeenCalledTimes(0); // 无关设备不派发（AC-104 复位口径不变）
    expect((store.read('device') as Record<string, unknown>).battery).toBeUndefined(); // 复位为未知态
    unsubscribe();
  });

  // 断言③（AC-107 / AC-55 不回归）：回放派发后正常帧各恰 1 次（正常路径不因回放产生双发）
  test('IP-18③ normally arriving frames keep dispatching exactly once each after a replay dispatch', async () => {
    await mountApp();
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 });
    await inject('state', 2, { deviceId: DEVICE_B, online: false, battery: 7 }); // B 快照暂存

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);

    await switchDevice(DEVICE_B);
    expect(listener).toHaveBeenCalledTimes(1); // 回放派发恰 1 次

    await inject('state', 3, { deviceId: DEVICE_B, online: true, battery: 90 });
    expect(listener).toHaveBeenCalledTimes(2);
    await inject('imu', 4, { deviceId: DEVICE_B, action: 'picked' }); // 非归属过滤事件帧照常派发
    expect(listener).toHaveBeenCalledTimes(3);
    unsubscribe();
  });

  // 断言④（AC-104 口径不回归）：复位写入（currentId 变化、无暂存匹配）不派发任何帧
  test('IP-18④ the reset write on a mirror switch with no matching stash dispatches no frame', async () => {
    await mountApp();
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 });

    const listener = jest.fn();
    const unsubscribe = comm.subscribe(listener);
    expect(listener).toHaveBeenCalledTimes(0);

    await switchDevice(DEVICE_B); // 无 B 暂存 → 纯复位写入
    expect(listener).toHaveBeenCalledTimes(0); // 复位不是帧，不派发
    expect((store.read('device') as Record<string, unknown>)).not.toHaveProperty('battery');
    unsubscribe();
  });
});
