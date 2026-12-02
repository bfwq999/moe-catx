/**
 * 入口分发 helper 单测（moecat-device，20261107_device_manage · T-3 / AC-1 分发）。
 * 2026-11-08 用户裁定：分发**每次**先 `listDevices()` 拉取服务端真相（不做 loaded 门控、
 * 无零请求路径），按拉取后的台账分发；拉取失败按当前镜像（含离线缓存水合值）口径判定。
 * mock navigateTo 与 api（分发判定纯逻辑，导航与网络由 IT-2 以真实链路覆盖）。
 */
const mockNavigateTo = jest.fn();
const mockListDevices = jest.fn();

jest.mock('../../nav/index', () => ({
  navigateTo: (...args: unknown[]) => mockNavigateTo(...args),
  goBack: jest.fn(),
}));

jest.mock('../api', () => ({
  listDevices: (...args: unknown[]) => mockListDevices(...args),
  bindDevice: jest.fn(),
  setDefaultDevice: jest.fn(),
  unbindDevice: jest.fn(),
}));

import { __resetStoreForTest } from '../../store/store';
import { registerDevicesSlice, applyServerList, getDevices } from '../store';
import { navigateToDeviceManagement } from '../nav';

beforeEach(() => {
  mockNavigateTo.mockReset();
  mockListDevices.mockReset();
  __resetStoreForTest();
  registerDevicesSlice();
});

describe('AC-1 分发（每次先拉服务端真相再判定）', () => {
  it('空镜像 + 拉取成功非空 → 恰一次 listDevices → DeviceDetail', async () => {
    mockListDevices.mockResolvedValue({
      ok: true,
      data: [{ id: 'd1', name: 'A', isDefault: true }],
    });
    navigateToDeviceManagement();
    expect(mockListDevices).toHaveBeenCalledTimes(1); // 恰一次拉取（AC-1）
    await Promise.resolve();
    await Promise.resolve();
    expect(mockNavigateTo).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceDetail');
    // 拉取结果已落镜像
    expect(getDevices().list).toHaveLength(1);
  });

  it('拉取成功空列表 → DeviceRegister', async () => {
    mockListDevices.mockResolvedValue({ ok: true, data: [] });
    navigateToDeviceManagement();
    await Promise.resolve();
    await Promise.resolve();
    expect(mockListDevices).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceRegister');
  });

  it('镜像已非空（既有台账/离线缓存）仍先拉取（不做 loaded 门控）→ 按服务端结果分发', async () => {
    applyServerList([{ id: 'd1', name: 'A', isDefault: true }]);
    mockListDevices.mockResolvedValue({
      ok: true,
      data: [{ id: 'd2', name: 'B', isDefault: true }],
    });
    navigateToDeviceManagement();
    expect(mockListDevices).toHaveBeenCalledTimes(1); // 非空镜像也主动拉取
    await Promise.resolve();
    await Promise.resolve();
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceDetail');
    expect(getDevices().currentId).toBe('d2'); // 服务端真相已落镜像
  });

  it('拉取失败 + 镜像空 → 按空台账口径回 DeviceRegister（AC-12 不白屏）', async () => {
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' });
    navigateToDeviceManagement();
    await Promise.resolve();
    await Promise.resolve();
    expect(mockNavigateTo).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceRegister');
    // 失败不篡改镜像：仍为空台账
    expect(getDevices().list).toEqual([]);
  });

  it('拉取失败 + 离线缓存镜像非空 → 按现有镜像口径进 DeviceDetail（失败不篡改镜像）', async () => {
    applyServerList([{ id: 'd1', name: 'A', isDefault: true }]);
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' });
    navigateToDeviceManagement();
    await Promise.resolve();
    await Promise.resolve();
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceDetail');
    expect(getDevices().list).toEqual([{ id: 'd1', name: 'A', isDefault: true }]);
  });
});
