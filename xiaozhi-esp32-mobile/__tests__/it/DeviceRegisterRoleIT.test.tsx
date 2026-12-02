/**
 * IP-8 / IT-7 `DeviceRegisterRoleIT`（moecat-device，20261117_device-switch-page · AC-20）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator），
 * 跨 DeviceSwitch / DeviceRegister / DeviceDetail 多屏**真实导航往返**（设备镜像经 devices
 * 分区真实读写，不桩 store）；sim 通道有状态应答建模 /xiaozhi/device/{list,bind,set-default}
 * （统一响应体）。
 * 断言：AC-20 注册成功返回来源屏三样本（切换页来源 → 回切换页且新设备开关开；详情页来源 →
 * 回详情页；首次注册 → 详情屏）。
 * 〔20261121_ai-settings-relocate 改写〕注册表单精简（F-CHA-05）：唤醒词/角色选择行删除
 * （入口迁 AI 页签），AC-19 角色行往返暂存与 AC-21 角色绑定失败用例随 AC 废止删除；
 * AC-20 三样本与角色无关、原样保留。
 * 与 xiaozhi-service IP-17 的分工：其验屏交互与 api 封装，本组件验编排链与调用序列。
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

/** 有状态 sim 应答器：台账域建模（bind 重复 ID 可注入失败态） */
function makeResponder(initial: ServerDevice[]) {
  const state = {
    devices: initial.map((d) => ({ ...d })),
  };
  const calls: Array<{ path: string; body?: unknown }> = [];
  const responder: SimResponder = (spec) => {
    calls.push({ path: String(spec.path), body: spec.body });
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: state.devices.map((d) => ({ ...d })) } };
    }
    if (spec.path === '/xiaozhi/device/bind') {
      const body = (spec.body ?? {}) as { device_id?: string; device_name?: string };
      if (state.devices.some((d) => d.device_id === body.device_id)) {
        return { ok: false, message: '该设备ID已被绑定，不能重复绑定' };
      }
      state.devices = [
        ...state.devices.map((d) => ({ ...d, is_default: false })),
        { device_id: body.device_id ?? '', device_name: body.device_name ?? '', is_default: true, status: 'offline' as const },
      ];
      return {
        ok: true,
        data: { device: { device_id: body.device_id, device_name: body.device_name, is_default: true, status: 'offline' } },
      };
    }
    if (spec.path === '/xiaozhi/device/set-default') {
      const body = (spec.body ?? {}) as { device_id?: string };
      state.devices = state.devices.map((d) => ({ ...d, is_default: d.device_id === body.device_id }));
      return { ok: true, data: {} };
    }
    return { ok: true, data: {} };
  };
  return { responder, calls, state };
}

async function flush(ms = 700): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

function findByTestID(root: any, id: string): any[] {
  return root.root.findAll((n: any) => n.props?.testID === id);
}

function press(root: any, testID: string): void {
  const node = findByTestID(root, testID).find((n: any) => typeof n.props?.onPress === 'function');
  act(() => {
    node.props.onPress();
  });
}

function setInput(root: any, testID: string, value: string): void {
  act(() => {
    findByTestID(root, testID)[0].props.onChangeText(value);
  });
}

function readMirror(): { currentId: string | null; list: Array<{ id: string; isDefault: boolean }> } {
  return store.read('devices');
}

/** 全链挂载（台账预置）→ 详情 → 切换页 → 注册屏（AC-20 来源样本一） */
async function openRegisterFromSwitchPage(initial: ServerDevice[]) {
  const { responder, calls } = makeResponder(initial);
  registerSimResponder(responder);
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceDetail');
  });
  await flush();
  press(root, 'device-detail-switch');
  await flush();
  press(root, 'device-switch-register');
  await flush(100);
  return { root, calls };
}

/** 全链挂载（台账预置）→ 详情 → 注册屏（AC-20 来源样本二；2026-11-18 详情态常驻注册按钮
 * 移除后，详情来源入口=导航直达——本样本保留验证「注册成功 goBack 回详情」的返回路径） */
async function openRegisterFromDetail(initial: ServerDevice[]) {
  const { responder, calls } = makeResponder(initial);
  registerSimResponder(responder);
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceDetail');
  });
  await flush();
  await act(async () => {
    navigateTo('DeviceRegister');
  });
  await flush(100);
  return { root, calls };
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

describe('IP-8 DeviceRegisterRoleIT（20261117_device-switch-page · 20261121 表单精简改写）', () => {
  it('AC20_register_success_returns_to_switch_page：切换页来源 → 注册成功 → 回切换页、新设备开关开', async () => {
    const { root } = await openRegisterFromSwitchPage([
      { device_id: 'd1', device_name: '旧设备', is_default: true, status: 'online' },
    ]);
    setInput(root, 'device-register-name', '新设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush(900); // bind + set-default + 刷新链（各占 comm 合并窗口）
    // 成功后 goBack 回设备切换页：列表含新设备且开关为开（新设备自动默认）
    expect(findByTestID(root, 'device-switch-screen').length).toBeGreaterThan(0);
    expect(findByTestID(root, 'device-register-submit').length).toBe(0);
    const mirror = readMirror();
    expect(mirror.currentId).toBe('d9');
    expect(mirror.list.find((d) => d.id === 'd9')?.isDefault).toBe(true);
    expect(
      findByTestID(root, 'device-switch-toggle-d9')[0].props.value,
    ).toBe(true);
  });

  it('AC20_register_from_detail_returns_to_detail：详情页来源 → 注册成功 → 回详情屏', async () => {
    const { root } = await openRegisterFromDetail([
      { device_id: 'd1', device_name: '旧设备', is_default: true, status: 'online' },
    ]);
    setInput(root, 'device-register-name', '新设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush(900);
    // 成功后 goBack 回详情屏（详情聚焦重拉 → 信息卡显示新默认设备）
    expect(findByTestID(root, 'device-detail-screen').length).toBeGreaterThan(0);
    expect(findByTestID(root, 'device-register-submit').length).toBe(0);
    expect(hostTexts(root).join('\n')).toContain('新设备');
    expect(readMirror().currentId).toBe('d9');
  });

  it('AC20_first_register_navigates_detail：首次注册（此前台账为空）→ 成功后跳详情屏', async () => {
    const { responder } = makeResponder([]);
    registerSimResponder(responder);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceRegister'); // 台账空：直接进注册屏（入口分发口径 F-1）
    });
    await flush();
    setInput(root, 'device-register-name', '第一台');
    setInput(root, 'device-register-id', 'd-first');
    press(root, 'device-register-submit');
    await flush(900);
    // 首次注册例外：注册成功 → 设备详情屏（保持既有「注册后见详情」体验，AC-20）
    expect(findByTestID(root, 'device-detail-screen').length).toBeGreaterThan(0);
    expect(hostTexts(root).join('\n')).toContain('第一台');
    expect(readMirror().currentId).toBe('d-first');
  });
});
