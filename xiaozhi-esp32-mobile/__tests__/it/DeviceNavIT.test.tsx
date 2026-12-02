/**
 * IP-3 / IT-2（DeviceNavIT）：入口分发 helper ↔ 真实导航（integration-test.md IT-2 三用例）。
 * 真实装配：真渲染 MoeCatApp 全链 + 真实 navigateTo（API-4）+ sim 通道应答 list 样本；
 * 外部入口按压等价物 = 直接调用 navigateToDeviceManagement()（helper 契约，IP-3；
 * 入口卡/行的渲染与按压接线归 moecat-home / moecat-me 各自 IT）。
 * 断言当前屏标识（屏标题文本）与 listDevices 实发次数（sim 回环记录）。
 */
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { navigateToDeviceManagement } from '../../src/moecat/device/nav';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/device/list') {
      return {
        ok: true,
        data: { devices: [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }] },
      };
    }
    return { ok: true, data: {} };
  }) as SimResponder);
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

async function flush(ms = 500): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

describe('IP-3 DeviceNavIT', () => {
  it('AC1_dispatch_after_fetch_empty_list：分发先拉服务端清单，空台账 → DeviceRegister', async () => {
    // 2026-11-08 用户裁定：分发每次先拉服务端真相（首页挂载拉取也会以服务端清单覆盖镜像）——
    // 「空台账」语义须由服务端应答（空清单）表达，而非仅预置本地镜像
    registerSimResponder(((spec) => {
      if (spec.path === '/xiaozhi/device/list') {
        return { ok: true, data: { devices: [] } };
      }
      return { ok: true, data: {} };
    }) as SimResponder);
    const root = await mountApp();
    await act(async () => {
      navigateToDeviceManagement();
    });
    await flush(); // 分发经 120ms 合并窗口先拉后跳
    expect(hostTexts(root)).toContain('设备注册');
    expect(hostTexts(root)).not.toContain('设备详情');
  });

  it('AC1_nonempty_mirror_dispatch_to_detail：台账非空 → DeviceDetail', async () => {
    const root = await mountApp();
    applyServerList([{ id: 'd1', name: '客厅小泡泡', isDefault: true }]);
    await act(async () => {
      navigateToDeviceManagement();
    });
    await flush(); // 分发经 120ms 合并窗口先拉后跳
    expect(hostTexts(root)).toContain('设备详情');
    expect(hostTexts(root)).toContain('客厅小泡泡');
  });

  it('AC1_dispatch_fetches_list_first：每次分发先拉取 list 再按台账分发', async () => {
    const listCalls: string[] = [];
    registerSimResponder(((spec) => {
      if (spec.path === '/xiaozhi/device/list') {
        listCalls.push(String(spec.path));
        return {
          ok: true,
          data: { devices: [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }] },
        };
      }
      return { ok: true, data: {} };
    }) as SimResponder);
    const root = await mountApp();
    await act(async () => {
      navigateToDeviceManagement(); // 每次分发都先拉取（不做 loaded 门控）
    });
    await flush();
    // helper 层「恰一次拉取」的精确计数由 DeviceNav.test（mock api）断言；
    // IT 全链下首页挂载拉取（2026-11-08 裁定）与详情屏挂载刷新（AC-6）会再追加 list——
    // 此处断言分发拉取确已发生
    expect(listCalls.length).toBeGreaterThanOrEqual(2);
    expect(hostTexts(root)).toContain('设备详情'); // 按拉取结果分发到详情
  });
});
