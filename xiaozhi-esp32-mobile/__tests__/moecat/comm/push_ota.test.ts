/**
 * 机制层 ota 推送帧单测（20261202_device-info-align 第二轮 CHK-1/DEC-1）。
 * 经真实 comm 下行帧入口注入：登记校验、device_id 归属过滤、缺字段不出帧。
 */
import { registerDevicesSlice, applyServerList } from '../../../src/moecat/device/store';
import { registerEvent } from '../../../src/moecat/comm/registry';
import { store, __resetStoreForTest } from '../../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries } from '../../helpers/it-utils';

describe('ota 推送帧（归属过滤 + 分区写入）', () => {
  let push: ReturnType<typeof installSimChannel>;

  beforeEach(() => {
    jest.spyOn(console, 'warn').mockImplementation(() => {});
    resetAllRegistries();
    __resetStoreForTest();
    registerDevicesSlice();
    registerEvent({
      name: 'ota',
      params: { device_id: 'string', kind: 'string', status: 'string', stage: 'string?', progress: 'number?' },
      owner: 'test',
    });
    applyServerList([
      { id: 'd1', name: 'A', isDefault: true, status: 'online' },
      { id: 'd2', name: 'B', isDefault: false, status: 'offline' },
    ]);
    push = installSimChannel();
  });

  afterEach(() => {
    (console.warn as jest.Mock).mockRestore();
  });

  const inject = (frame: Record<string, unknown>): void => {
    push.inject(JSON.stringify({ t: 'evt', n: 'ota', s: 1, ...frame }));
  };

  it('登记的 ota 帧写入 device 分区 upgrade 字段组', () => {
    inject({ d: { device_id: 'd1', kind: 'upgrade', status: 'downloading', stage: 'downloading', progress: 40 } });
    const device = store.read('device') as Record<string, any>;
    expect(device.upgrade?.status).toBe('downloading');
    expect(device.upgrade?.progress).toBe(40);
    expect(typeof device.upgrade?.ts).toBe('number');
  });

  it('device_id 与当前设备不一致整帧丢弃（不掉旧状态）', () => {
    inject({ d: { device_id: 'd2', kind: 'upgrade', status: 'failed' } });
    const device = store.read('device') as Record<string, any>;
    expect(device.upgrade).toBeUndefined();
  });

  it('未登记帧名整帧丢弃', () => {
    push.inject(JSON.stringify({ t: 'evt', n: 'unknown_event', s: 1, d: { device_id: 'd1' } }));
    const device = store.read('device') as Record<string, any>;
    expect(device.upgrade).toBeUndefined();
  });

  it('缺 device_id 帧不写分区', () => {
    inject({ d: { kind: 'upgrade', status: 'success' } });
    const device = store.read('device') as Record<string, any>;
    expect(device.upgrade).toBeUndefined();
  });
});
