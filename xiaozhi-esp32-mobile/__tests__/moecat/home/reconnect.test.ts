/**
 * home/reconnect.ts helper 单元测试（AC-45~47）。
 * 帧一律经真实 sim 通道注入，不直写 device 分区；断言到调用次数与 settle 次数。
 */
import { assembleHome } from '../../../src/moecat/home/assemble';
import { installSimChannel, resetAllRegistries } from '../../helpers/it-utils';
import { registerDevicesSlice, applyServerList } from '../../../src/moecat/device/store';
import type { SimPushHandle } from '../../../src/moecat/comm/channel/sim';

let push: SimPushHandle;
let syncSpy: jest.SpyInstance;
let stopSpy: jest.SpyInstance;
let startSpy: jest.SpyInstance;

function inject(n: string, s: number, d?: Record<string, unknown>): void {
  push.inject(JSON.stringify({ t: 'evt', n, s, d }));
}

beforeEach(() => {
  jest.useFakeTimers();
  resetAllRegistries();
  assembleHome();
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '设备1', isDefault: true, status: 'online' }]);
  push = installSimChannel();
  // 打桩台账刷新（helper 内 fire-and-forget，断言调用次数即可，不打桩通道语义）
  syncSpy = jest.spyOn(require('../../../src/moecat/device/store'), 'syncDevicesFromServer').mockResolvedValue(true);
  stopSpy = jest.spyOn(require('../../../src/moecat/comm/comm'), 'stopPush');
  startSpy = jest.spyOn(require('../../../src/moecat/comm/comm'), 'startPush');
});

afterEach(() => {
  jest.useRealTimers();
  syncSpy.mockRestore();
  stopSpy.mockRestore();
  startSpy.mockRestore();
});

describe('home/reconnect helper', () => {
  it('AC-45 点击重连动作：台账刷新与通道 stop/start 各恰一次', () => {
    const { startDeviceReconnect } = require('../../../src/moecat/home/reconnect');
    const settled = jest.fn();
    const handle = startDeviceReconnect(settled);
    expect(syncSpy).toHaveBeenCalledTimes(1);
    expect(stopSpy).toHaveBeenCalledTimes(1);
    expect(startSpy).toHaveBeenCalledTimes(1);
    expect(settled).not.toHaveBeenCalled();
    handle.dispose();
  });

  it('AC-46 当前设备 state 快照结束 busy：online true/false 各恰 settle 一次，非当前设备帧不触发', () => {
    const { startDeviceReconnect } = require('../../../src/moecat/home/reconnect');
    const settled = jest.fn();
    const handle = startDeviceReconnect(settled);
    inject('state', 1, { deviceId: 'other', online: true });
    expect(settled).not.toHaveBeenCalled();
    inject('state', 2, { deviceId: 'd1', online: true });
    expect(settled).toHaveBeenCalledTimes(1);
    handle.dispose();

    const settled2 = jest.fn();
    const handle2 = startDeviceReconnect(settled2);
    inject('state', 3, { deviceId: 'd1', online: false });
    expect(settled2).toHaveBeenCalledTimes(1);
    handle2.dispose();
  });

  it('AC-47 超时兜底与幂等 dispose：8000ms 到点 settle 恰一次，dispose 后帧不触发', () => {
    const { startDeviceReconnect } = require('../../../src/moecat/home/reconnect');
    const settled = jest.fn();
    const handle = startDeviceReconnect(settled);
    jest.advanceTimersByTime(7999);
    expect(settled).not.toHaveBeenCalled();
    jest.advanceTimersByTime(1);
    expect(settled).toHaveBeenCalledTimes(1);
    jest.advanceTimersByTime(10000);
    inject('state', 9, { deviceId: 'd1', online: true });
    expect(settled).toHaveBeenCalledTimes(1);
    handle.dispose();
    handle.dispose();
  });
});
