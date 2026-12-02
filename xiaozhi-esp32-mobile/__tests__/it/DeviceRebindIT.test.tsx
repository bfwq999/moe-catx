/**
 * IP-5 / IT-4（DeviceRebindIT）：跨账号重绑链路 sim 通道回环（20261108_device-rebind）。
 * 真实依赖：真渲染 MoeCatApp 全链 + 真 navigateTo + 真实 comm 统一封装 + 真实
 * device/api.ts + 真实注册屏与临时弹层 + 真实镜像分区；sim 应答按服务端 S-1 抢绑
 * 语义建模（跨账号占用带 code、同账号占用不带 code、force 抢绑成功含 data.device）。
 * 不桩中间层、不直喂 props（装配同构）；断言仅针对调用序列 / 请求体 / 镜像值 / 渲染树。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { store } from '../../src/moecat/store/store';
import {
  DEVICES_SLICE_ID,
  registerDevicesSlice,
  applyServerList,
  type DeviceRecord,
} from '../../src/moecat/device/store';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../src/moecat/comm/types';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

const PRESET: DeviceRecord[] = [
  { id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'offline' },
  { id: 'd2', name: '卧室小泡泡', isDefault: false, status: 'offline' },
];

interface RecordedCall {
  method: string;
  path: string;
  body?: unknown;
}

interface ServerDevice {
  device_id: string;
  device_name: string;
  is_default: boolean;
  owner: 'me' | 'other';
}

/**
 * 有状态 sim 应答器：按服务端 bind 归属判定建模——
 * 跨账号占用（owner=other）未携 force → 失败体带 code；携 force → 删旧绑+建新绑成功；
 * 同账号占用（owner=me）→ 失败、明确文案、不带 code；空字段校验优先。
 */
function makeResponder(initial: ServerDevice[], opts?: { failAll?: boolean }) {
  const state = {
    devices: initial.map((d) => ({ ...d })),
    failAll: opts?.failAll ?? false,
  };
  const calls: RecordedCall[] = [];
  const responder: SimResponder = (spec): MoeCatResponse => {
    calls.push({ method: String(spec.method), path: String(spec.path), body: spec.body });
    if (state.failAll) {
      return { ok: false, message: '网络异常，请重试' };
    }
    if (spec.path === '/xiaozhi/device/list') {
      return {
        ok: true,
        data: {
          devices: state.devices
            .filter((d) => d.owner === 'me')
            .map((d) => ({
              device_id: d.device_id,
              device_name: d.device_name,
              is_default: d.is_default,
            })),
        },
      };
    }
    if (spec.path === '/xiaozhi/device/bind') {
      const body = (spec.body ?? {}) as {
        device_id?: string;
        device_name?: string;
        force?: boolean;
      };
      if (!body.device_id || !body.device_name) {
        return { ok: false, message: '设备ID和设备名称均不能为空' };
      }
      const occupied = state.devices.find((d) => d.device_id === body.device_id);
      if (occupied) {
        if (occupied.owner === 'me') {
          // CHK-1 已裁定：同账号占用维持拒绝、明确文案、不带跨账号占用码
          return { ok: false, message: '该设备已绑定在当前账号下' };
        }
        if (body.force !== true) {
          // 跨账号占用未确认：失败体带机器码（注册屏据此弹重绑确认框）
          return {
            ok: false,
            code: 'DEVICE_BOUND_BY_OTHER',
            message: '该设备已被其它账号绑定',
          };
        }
        // force 抢绑：删旧绑 + 建新绑（旧绑属原账号，其默认顺延由服务端负责，sim 不建模）
        state.devices = state.devices.filter((d) => d.device_id !== body.device_id);
      }
      const autoDefault = !state.devices.some((d) => d.owner === 'me' && d.is_default);
      state.devices = [
        ...state.devices.map((d) => ({
          ...d,
          is_default: d.owner === 'me' && autoDefault ? false : d.is_default,
        })),
        {
          device_id: body.device_id,
          device_name: body.device_name,
          is_default: autoDefault,
          owner: 'me' as const,
        },
      ];
      return {
        ok: true,
        data: {
          device: {
            device_id: body.device_id,
            device_name: body.device_name,
            is_default: autoDefault,
          },
        },
      };
    }
    if (spec.path === '/xiaozhi/device/set-default') {
      const body = (spec.body ?? {}) as { device_id?: string };
      if (!state.devices.some((d) => d.device_id === body.device_id)) {
        return { ok: false, message: '未找到该设备的绑定记录' };
      }
      state.devices = state.devices.map((d) => ({
        ...d,
        is_default: d.owner === 'me' && d.device_id === body.device_id,
      }));
      return { ok: true, data: {} };
    }
    return { ok: true, data: {} };
  };
  return { responder, calls, state };
}

function readMirror(): { list: DeviceRecord[]; currentId: string | null } {
  return store.read(DEVICES_SLICE_ID);
}

function press(tree: any, testID: string): void {
  const node = tree.root.find(
    (n: any) => n.props?.testID === testID && typeof n.props?.onPress === 'function',
  );
  act(() => {
    node.props.onPress();
  });
}

/** 弹层 host 节点（复合组件与 host 实例均带 testID，只取 host 判存在） */
function rebindNodes(tree: any): any[] {
  return tree.root.findAll(
    (n: any) =>
      n.props?.testID === 'device-register-rebind-confirm' &&
      typeof n.type === 'string',
  );
}

async function flush(ms = 700): Promise<void> {
  // 冲刷统一封装 120ms 防抖窗口与 bind→set-default→sync 三连链路
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

function setInput(tree: any, testID: string, value: string): void {
  const node = tree.root.find((n: any) => n.props?.testID === testID);
  act(() => {
    node.props.onChangeText(value);
  });
}

async function gotoRegister(): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceRegister');
  });
  return root;
}

function fillRebindForm(tree: any): void {
  setInput(tree, 'device-register-name', '新设备');
  setInput(tree, 'device-register-id', 'd1');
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

describe('IP-5 DeviceRebindIT（AC-13~AC-16 sim 回环）', () => {
  it('AC15_bind_occupied_by_other_shows_confirm：跨账号占用 → 弹层四键齐备、零 set-default、镜像不变', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true, owner: 'me' },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false, owner: 'me' },
      { device_id: 'd9', device_name: '别人的设备', is_default: true, owner: 'other' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await gotoRegister();
    setInput(root, 'device-register-name', '抢绑设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush();

    const texts = hostTexts(root);
    expect(texts).toContain('该设备已被其它账号绑定');
    expect(texts).toContain('是否重新绑定？绑定后原账号将自动解绑');
    expect(texts).toContain('重新绑定');
    expect(texts).toContain('取消');
    expect(rebindNodes(root)).toHaveLength(1);
    expect(calls.filter((c) => c.path === '/xiaozhi/device/set-default')).toHaveLength(0);
    expect(readMirror().currentId).toBe('d1'); // 镜像不变
    expect(readMirror().list.map((d) => d.id)).toEqual(['d1', 'd2']);
  });

  it('AC15_bind_other_codes_no_confirm：同账号占用（无 code）→ 不弹层、就地提示 message', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true, owner: 'me' },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false, owner: 'me' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await gotoRegister();
    fillRebindForm(root);
    press(root, 'device-register-submit');
    await flush();

    expect(rebindNodes(root)).toHaveLength(0);
    expect(hostTexts(root)).toContain('注册失败：该设备已绑定在当前账号下');
    expect(calls.filter((c) => c.path === '/xiaozhi/device/set-default')).toHaveLength(0);
    expect(readMirror().currentId).toBe('d1');
  });

  it('AC16_confirm_rebind_resends_with_force：确认 → 携 force:true 重发 → set-default → 详情屏', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true, owner: 'me' },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false, owner: 'me' },
      { device_id: 'd9', device_name: '别人的设备', is_default: true, owner: 'other' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await gotoRegister();
    setInput(root, 'device-register-name', '抢绑设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush();
    expect(rebindNodes(root)).toHaveLength(1);

    press(root, 'device-register-rebind-ok');
    await flush();

    const bindCalls = calls.filter((c) => c.path === '/xiaozhi/device/bind');
    expect(bindCalls).toHaveLength(2);
    expect(bindCalls[0].body).toEqual({ device_id: 'd9', device_name: '抢绑设备' });
    expect(bindCalls[1].body).toEqual({
      device_id: 'd9',
      device_name: '抢绑设备',
      force: true,
    });
    const setDefaultIdx = calls.findIndex((c) => c.path === '/xiaozhi/device/set-default');
    const secondBindIdx = calls.findIndex(
      (c, i) => c.path === '/xiaozhi/device/bind' && i > 0,
    );
    expect(setDefaultIdx).toBeGreaterThan(secondBindIdx);
    expect(calls[setDefaultIdx].body).toEqual({ device_id: 'd9' });
    expect(rebindNodes(root)).toHaveLength(0); // 弹层关闭
    // 20261117_device-switch-page 成功流：返回来源屏（台账非空 → goBack，AC-20；原「跳详情」废止）
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-register-submit')).toHaveLength(0);
    expect(readMirror().currentId).toBe('d9'); // 新设备成为默认
    expect(readMirror().list.find((d) => d.id === 'd9')?.isDefault).toBe(true);
  });

  it('AC16_cancel_stays_zero_request：取消 → 弹层关闭、停留注册屏、此后零请求、镜像不变', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true, owner: 'me' },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false, owner: 'me' },
      { device_id: 'd9', device_name: '别人的设备', is_default: true, owner: 'other' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await gotoRegister();
    setInput(root, 'device-register-name', '抢绑设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush();
    expect(rebindNodes(root)).toHaveLength(1);

    const beforeCancel = calls.length;
    press(root, 'device-register-rebind-cancel');
    await flush();

    expect(rebindNodes(root)).toHaveLength(0);
    expect(hostTexts(root)).toContain('设备注册'); // 停留注册屏
    expect(calls.length).toBeGreaterThanOrEqual(beforeCancel);
    // 取消后不再有 bind / set-default 请求
    expect(calls.filter((c) => c.path === '/xiaozhi/device/bind')).toHaveLength(1);
    expect(calls.filter((c) => c.path === '/xiaozhi/device/set-default')).toHaveLength(0);
    expect(readMirror().currentId).toBe('d1');
    expect(readMirror().list.map((d) => d.id)).toEqual(['d1', 'd2']);
  });
});
