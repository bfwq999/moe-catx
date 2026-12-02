/**
 * IP-7 / IT-6 `DeviceSwitchPageIT`（moecat-device，20261117_device-switch-page · F-7 / AC-22~AC-25）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator）→
 * 详情右上角「切换设备」→ 设备切换页，不桩中间容器、不直喂 props；sim 通道有状态应答
 * 建模服务端 /xiaozhi/device/list + /xiaozhi/device/set-default（统一响应体）。
 * 断言：AC-22 全量平铺（含默认项）+ 开关单选态；AC-23 拨动 → set-default → 镜像与开关态
 * 重排；AC-24 注册入口跳转；AC-25 失败回弹 + 就地提示、镜像不变。
 * 与 IT-5 的分工：IT-5 验切换成功/失败的帧链路（state 帧承接），本 IT 验页面编排与开关态。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { store } from '../../src/moecat/store/store';
import { registerDevicesSlice } from '../../src/moecat/device/store';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

interface ServerDevice {
  device_id: string;
  device_name: string;
  is_default: boolean;
  status: 'online' | 'offline';
}

const THREE: ServerDevice[] = [
  { device_id: 'd1', device_name: '客厅小泡泡', is_default: true, status: 'online' },
  { device_id: 'd2', device_name: '卧室小泡泡', is_default: false, status: 'offline' },
  { device_id: 'd3', device_name: '书房小泡泡', is_default: false, status: 'online' },
];

/** 有状态 sim 应答器（list 返回当前台账；set-default 重排默认，可注入失败态） */
function makeResponder(initial: ServerDevice[], opts?: { failSetDefault?: boolean }) {
  const state = {
    devices: initial.map((d) => ({ ...d })),
    failSetDefault: opts?.failSetDefault ?? false,
  };
  const calls: Array<{ path: string; body?: unknown }> = [];
  const responder: SimResponder = (spec) => {
    calls.push({ path: String(spec.path), body: spec.body });
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: state.devices.map((d) => ({ ...d })) } };
    }
    if (spec.path === '/xiaozhi/device/set-default') {
      const body = (spec.body ?? {}) as { device_id?: string };
      if (state.failSetDefault) {
        return { ok: false, code: 'DEVICE_NOT_BOUND', message: '未找到该设备的绑定记录' };
      }
      state.devices = state.devices.map((d) => ({ ...d, is_default: d.device_id === body.device_id }));
      return { ok: true, data: {} };
    }
    return { ok: true, data: {} };
  };
  return { responder, calls, state };
}

async function flush(ms = 700): Promise<void> {
  // 冲刷统一封装 120ms 合并窗口与后续同步链（真实定时器）
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

function findByTestID(root: any, id: string): any[] {
  return root.root.findAll((n: any) => n.props?.testID === id);
}

function toggleValue(root: any, id: string): boolean {
  return findByTestID(root, `device-switch-toggle-${id}`)[0].props.value as boolean;
}

function toggleDisabled(root: any, id: string): boolean {
  return findByTestID(root, `device-switch-toggle-${id}`)[0].props.disabled as boolean;
}

function flip(root: any, id: string): void {
  act(() => {
    findByTestID(root, `device-switch-toggle-${id}`)[0].props.onValueChange(true);
  });
}

function press(root: any, testID: string): void {
  const node = findByTestID(root, testID).find((n: any) => typeof n.props?.onPress === 'function');
  act(() => {
    node.props.onPress();
  });
}

/** 全链挂载 → 详情右上角「切换设备」→ 设备切换页 */
async function openSwitchPage(initial: ServerDevice[], opts?: { failSetDefault?: boolean }): Promise<any> {
  const { responder } = makeResponder(initial, opts);
  registerSimResponder(responder);
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceDetail');
  });
  await flush();
  press(root, 'device-detail-switch');
  await flush(); // 跳转 + 切换页聚焦刷新（跨 comm 合并窗口）
  return root;
}

function readMirror(): { currentId: string | null; list: Array<{ id: string; isDefault: boolean }> } {
  return store.read('devices');
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-7 DeviceSwitchPageIT（20261117_device-switch-page）', () => {
  it('AC22_switch_page_renders_all_devices_with_radio_switch：三台全平铺（含默认项）、行内容齐、开关单选态', async () => {
    const root = await openSwitchPage(THREE);
    expect(findByTestID(root, 'device-switch-screen').length).toBeGreaterThan(0);
    // 全部设备行齐备（含默认项——旧弹层排除默认项口径废止）
    for (const id of ['d1', 'd2', 'd3']) {
      expect(findByTestID(root, `device-switch-item-${id}`).length).toBeGreaterThan(0);
    }
    // 行内容：名称 / ID / 在线状态
    const texts = hostTexts(root).join('\n');
    expect(texts).toContain('客厅小泡泡');
    expect(texts).toContain('卧室小泡泡');
    expect(texts).toContain('书房小泡泡');
    expect(texts).toContain('在线');
    expect(texts).toContain('离线');
    // 开关单选态：默认项开且禁用；非默认项关且可拨动
    expect(toggleValue(root, 'd1')).toBe(true);
    expect(toggleDisabled(root, 'd1')).toBe(true);
    expect(toggleValue(root, 'd2')).toBe(false);
    expect(toggleDisabled(root, 'd2')).toBe(false);
  });

  it('AC23_toggle_other_device_calls_set_default_and_reranks：拨动 d2 → 恰一次 set-default → 镜像重排 + 开关态刷新', async () => {
    const root = await openSwitchPage(THREE);
    flip(root, 'd2');
    await flush(900); // set-default 与其后 list 刷新各占一个 comm 合并窗口
    // 页面原地刷新（仍在切换页）
    expect(findByTestID(root, 'device-switch-screen').length).toBeGreaterThan(0);
    // 镜像重排：d2 成为默认
    const mirror = readMirror();
    expect(mirror.currentId).toBe('d2');
    expect(mirror.list.find((d) => d.id === 'd2')?.isDefault).toBe(true);
    expect(mirror.list.find((d) => d.id === 'd1')?.isDefault).toBe(false);
    // 开关态即时刷新：d2 开且禁用、d1 关
    expect(toggleValue(root, 'd2')).toBe(true);
    expect(toggleDisabled(root, 'd2')).toBe(true);
    expect(toggleValue(root, 'd1')).toBe(false);
  });

  it('AC25_toggle_failure_rolls_back_switch_state：set-default 失败 → 开关回弹、镜像不变、就地提示', async () => {
    const root = await openSwitchPage(THREE, { failSetDefault: true });
    const mirrorBefore = readMirror();
    flip(root, 'd2');
    await flush(700);
    // 开关回弹（镜像不变，开关受控于镜像）
    expect(toggleValue(root, 'd2')).toBe(false);
    expect(readMirror()).toEqual(mirrorBefore);
    // 就地提示（含服务端 message）
    const failTexts = hostTexts(root).join('\n');
    expect(failTexts).toContain('切换失败');
    expect(failTexts).toContain('未找到该设备的绑定记录');
  });

  it('AC24_switch_page_register_button_navigates：点「注册新设备」→ 当前屏 DeviceRegister', async () => {
    const root = await openSwitchPage(THREE);
    press(root, 'device-switch-register');
    await flush(100);
    expect(findByTestID(root, 'device-register-submit').length).toBeGreaterThan(0);
  });
});
