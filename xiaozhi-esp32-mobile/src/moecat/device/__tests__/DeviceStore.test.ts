/**
 * 设备镜像分区测试（moecat-device，20261107_device_manage · TBL-1 / AC-1/AC-6/AC-12 镜像语义）。
 * 服务端真相 + 本地镜像：currentId 由 isDefault 推导、失败不篡改镜像、
 * 重复注册 fail fast、容错读回落稳定空引用。
 * 2026-11-08 用户裁定：镜像不再携带 loaded 标识（真相同步为挂载/分发每次主动拉取）。
 * 断言仅针对分区值与返回值，不读源码关键词。
 */
import { __resetStoreForTest } from '../../store/store';

const mockListDevices = jest.fn();

jest.mock('../api', () => ({
  listDevices: (...args: unknown[]) => mockListDevices(...args),
}));

import {
  registerDevicesSlice,
  getDevices,
  getDefaultDevice,
  applyServerList,
  hydrateFromCache,
  syncDevicesFromServer,
  confirmDefaultDeviceLocally,
  type DeviceRecord,
} from '../store';

beforeEach(() => {
  __resetStoreForTest();
  mockListDevices.mockReset();
});

describe('分区注册', () => {
  it('AC6 重复注册报错（fail fast，机制层分区口径）', () => {
    registerDevicesSlice();
    expect(() => registerDevicesSlice()).toThrow();
  });
  it('初始态：空列表 + currentId null', () => {
    registerDevicesSlice();
    expect(getDevices()).toEqual({ list: [], currentId: null });
  });
});

describe('AC6 服务端列表落镜像（isDefault 单点推导）', () => {
  it('isDefault 项推导 currentId', () => {
    registerDevicesSlice();
    applyServerList([
      { id: 'd1', name: 'A', isDefault: false },
      { id: 'd2', name: 'B', isDefault: true },
    ]);
    const state = getDevices();
    expect(state.list).toHaveLength(2);
    expect(state.currentId).toBe('d2');
    expect(getDefaultDevice()?.id).toBe('d2');
    // 值类型与元素结构层断言：list 为真数组、元素键齐全
    expect(Array.isArray(state.list)).toBe(true);
    expect(state.list[1]).toEqual({ id: 'd2', name: 'B', isDefault: true });
  });
  it('AC12 失败不篡改镜像：sync 失败（载荷缺失/网络类）保留原镜像', async () => {
    registerDevicesSlice();
    applyServerList([{ id: 'd1', name: 'A', isDefault: true }]);
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' });
    await expect(syncDevicesFromServer()).resolves.toBe(false);
    expect(getDevices().list).toEqual([{ id: 'd1', name: 'A', isDefault: true }]);
  });
  it('sync 成功：listDevices 结果落镜像', async () => {
    registerDevicesSlice();
    const records: DeviceRecord[] = [{ id: 'd9', name: 'X', isDefault: true }];
    mockListDevices.mockResolvedValue({ ok: true, data: records });
    await expect(syncDevicesFromServer()).resolves.toBe(true);
    expect(getDevices().currentId).toBe('d9');
    expect(getDevices().list).toEqual(records);
  });
});

describe('confirmDefaultDeviceLocally（切换成功兜底，防刷新失败/合并窗口导致 currentId 卡旧设备）', () => {
  const two: DeviceRecord[] = [
    { id: 'd1', name: 'A', isDefault: true, status: 'online' },
    { id: 'd2', name: 'B', isDefault: false, status: 'online' },
  ];
  it('刷新失败后按成功切换结果把 currentId 切到目标设备（d1 → d2），只翻 isDefault 不臆造其它字段', () => {
    registerDevicesSlice();
    applyServerList(two);
    expect(getDevices().currentId).toBe('d1');
    // 模拟 GET list 失败：镜像仍是旧列表（currentId=d1），随后以 set-default 成功结果兜底
    confirmDefaultDeviceLocally('d2');
    const state = getDevices();
    expect(state.currentId).toBe('d2');
    expect(state.list.find((d) => d.id === 'd2')?.isDefault).toBe(true);
    expect(state.list.find((d) => d.id === 'd1')?.isDefault).toBe(false);
    // 其它字段原样保留（status 不被臆造）
    expect(state.list.find((d) => d.id === 'd2')).toEqual({ id: 'd2', name: 'B', isDefault: true, status: 'online' });
  });
  it('幂等：currentId 已是目标时为空操作（引用不变，无多余通知）', () => {
    registerDevicesSlice();
    applyServerList(two.map((d) => ({ ...d, isDefault: d.id === 'd2' })));
    const before = getDevices();
    confirmDefaultDeviceLocally('d2');
    expect(getDevices()).toBe(before);
  });
  it('防御：目标不在镜像中为空操作（不产生无默认设备脏态）', () => {
    registerDevicesSlice();
    applyServerList(two);
    const before = getDevices();
    confirmDefaultDeviceLocally('not-in-list');
    expect(getDevices()).toBe(before);
    expect(getDevices().currentId).toBe('d1');
  });
});

describe('离线缓存水合', () => {
  it('hydrateFromCache：缓存列表落镜像（离线展示 fallback；真相同步为每次挂载主动拉取）', () => {
    registerDevicesSlice();
    hydrateFromCache([{ id: 'dc', name: '缓存', isDefault: true }]);
    expect(getDevices()).toEqual({
      list: [{ id: 'dc', name: '缓存', isDefault: true }],
      currentId: 'dc',
    });
  });
});

describe('容错读', () => {
  it('未注册读回落稳定空引用（不抛错；引用稳定防 useSyncExternalStore 无限重渲染）', () => {
    const first = getDevices();
    const second = getDevices();
    expect(first).toEqual({ list: [], currentId: null });
    expect(first).toBe(second);
  });
  it('AC12 分区被静默拒绝写（未注册写不生效）', () => {
    // 未注册（reset 后未 register）：applyServerList 的 write 被机制层拒绝，读仍为空态
    applyServerList([{ id: 'dx', name: 'X', isDefault: true }]);
    expect(getDevices().list).toEqual([]);
  });
});

describe('分发判据素材', () => {
  it('空镜像 → list 为空；非空 → currentId 命中', () => {
    registerDevicesSlice();
    // 空台账
    applyServerList([]);
    expect(getDevices().list).toHaveLength(0);
    // 非空
    applyServerList([{ id: 'd1', name: 'A', isDefault: true }]);
    expect(getDevices().list).toHaveLength(1);
    expect(getDevices().currentId).toBe('d1');
  });
});
