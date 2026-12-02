/**
 * IP-1 / IT-1（DeviceApiIT）：设备四接口 sim 通道回环（integration-test.md IT-1 六用例）。
 * 真实依赖：真实 comm 统一封装（120ms 防抖）+ sim 通道按服务端语义建模的 /xiaozhi/device/*
 * 有状态应答（bind 追加台账 / set-default 重排 is_default / unbind 顺延默认）+ 真实
 * device/api.ts + 真实注册/详情屏 + 真实镜像分区；不桩中间层、不直喂 props（装配同构）。
 * 断言仅针对镜像值 / 返回值 / 调用序列 / 错误语义，不读源码关键词。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { store } from '../../src/moecat/store/store';
import { DEVICES_SLICE_ID, registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

// 夹具含 status（20261113 基线修复轮对齐）：DeviceRecord 自 d98fcb8 起接回设备在线态 status 字段，
// sim 应答器（ServerDevice）不携带 status 时经 api.ts 归一化为 'offline'，镜像记录恒为 4 字段
const PRESET = [
  { id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'offline' as const },
  { id: 'd2', name: '卧室小泡泡', isDefault: false, status: 'offline' as const },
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
}

/**
 * 有状态 sim 应答器：按服务端语义建模——详情屏挂载同步会把服务端真相应用到镜像，
 * 静态应答会把「动作后状态」提前泄漏进前置断言；记录调用序列供序列断言。
 */
function makeResponder(initialDevices: ServerDevice[], opts?: { failAll?: boolean; duplicateBind?: boolean }) {
  const state = {
    devices: initialDevices.map((d) => ({ ...d })),
    failAll: opts?.failAll ?? false,
    duplicateBind: opts?.duplicateBind ?? false,
  };
  const calls: RecordedCall[] = [];
  const responder: SimResponder = (spec) => {
    calls.push({ method: String(spec.method), path: String(spec.path), body: spec.body });
    if (state.failAll) {
      return { ok: false, code: 'NETWORK', message: '网络异常，请重试' };
    }
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: state.devices.map((d) => ({ ...d })) } };
    }
    if (spec.path === '/xiaozhi/device/bind') {
      const body = (spec.body ?? {}) as { device_id?: string; device_name?: string };
      if (state.duplicateBind || state.devices.some((d) => d.device_id === body.device_id)) {
        return { ok: false, message: '该设备ID已被绑定，不能重复绑定' };
      }
      // 服务端语义：仅当用户尚无默认设备时自动设默认；新设备加入台账
      const autoDefault = !state.devices.some((d) => d.is_default);
      state.devices = [
        ...state.devices.map((d) => ({ ...d, is_default: autoDefault ? false : d.is_default })),
        { device_id: body.device_id ?? '', device_name: body.device_name ?? '', is_default: autoDefault },
      ];
      return {
        ok: true,
        data: { device: { device_id: body.device_id, device_name: body.device_name, is_default: autoDefault } },
      };
    }
    if (spec.path === '/xiaozhi/device/set-default') {
      const body = (spec.body ?? {}) as { device_id?: string };
      if (!state.devices.some((d) => d.device_id === body.device_id)) {
        return { ok: false, message: '未找到该设备的绑定记录' };
      }
      // 服务端语义：清除全部默认标记后设目标为默认（幂等）
      state.devices = state.devices.map((d) => ({ ...d, is_default: d.device_id === body.device_id }));
      return { ok: true, data: {} };
    }
    if (String(spec.path).startsWith('/xiaozhi/device/unbind/')) {
      const id = decodeURIComponent(String(spec.path).split('/').pop() ?? '');
      if (!state.devices.some((d) => d.device_id === id)) {
        return { ok: false, message: '未找到该设备的绑定记录' };
      }
      // 服务端语义：解绑默认设备时自动顺延下一个为默认
      const wasDefault = state.devices.find((d) => d.device_id === id)?.is_default === true;
      state.devices = state.devices.filter((d) => d.device_id !== id);
      if (wasDefault && state.devices.length > 0) {
        const next = state.devices[0];
        state.devices = state.devices.map((d) => ({ ...d, is_default: d.device_id === next.device_id }));
      }
      return { ok: true, data: {} };
    }
    return { ok: true, data: {} };
  };
  return { responder, calls, state };
}

/** 读当前镜像快照（真实 store 单例；2026-11-08 裁定后镜像无 loaded 字段；记录含 status，同 DeviceRecord） */
function readMirror(): {
  list: Array<{ id: string; name: string; isDefault: boolean; status: 'online' | 'offline' }>;
  currentId: string | null;
} {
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

async function flush(ms = 700): Promise<void> {
  // 冲刷统一封装 120ms 防抖窗口与后续同步链（真实定时器；三连请求约 400ms 收敛）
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

describe('IP-1 DeviceApiIT', () => {
  it('AC4_bind_then_set_default_makes_new_device_default：bind 成功后紧跟 set-default，新设备成为默认', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceRegister');
    });
    setInput(root, 'device-register-name', '新设备');
    setInput(root, 'device-register-id', 'd9');
    press(root, 'device-register-submit');
    await flush();
    // 调用序列：bind 后紧跟 set-default（DEC-8）
    const bindIdx = calls.findIndex((c) => c.path === '/xiaozhi/device/bind');
    const setDefaultIdx = calls.findIndex((c) => c.path === '/xiaozhi/device/set-default');
    expect(bindIdx).toBeGreaterThanOrEqual(0);
    expect(setDefaultIdx).toBeGreaterThan(bindIdx);
    expect(calls[bindIdx].body).toEqual({ device_id: 'd9', device_name: '新设备' });
    expect(calls[setDefaultIdx].body).toEqual({ device_id: 'd9' });
    // 镜像：新设备 isDefault=true、其余 false、currentId 命中（值与结构层断言）
    const mirrored = readMirror();
    expect(mirrored.currentId).toBe('d9');
    expect(mirrored.list).toEqual([
      { id: 'd1', name: '客厅小泡泡', isDefault: false, status: 'offline' },
      { id: 'd9', name: '新设备', isDefault: true, status: 'offline' },
    ]);
    // 20261117_device-switch-page 成功流：返回来源屏（台账非空 → goBack，AC-20）——
    // 注册屏已卸载（提交按钮节点为 0），来源屏接续呈现
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-register-submit')).toHaveLength(0);
    expect(hostTexts(root)).not.toContain('设备注册');
  });

  it('AC5_bind_duplicate_rejected_no_set_default：重复 ID 被拒、不追加 set-default、镜像不变', async () => {
    // 2026-11-08 裁定后首页挂载会主动拉取清单并以服务端真相覆盖镜像——服务端夹具须与
    // 预置镜像（PRESET）一致，否则「镜像不变」断言会被挂载拉取的正常覆盖误伤
    const { responder, calls } = makeResponder(
      [
        { device_id: 'd1', device_name: '客厅小泡泡', is_default: true },
        { device_id: 'd2', device_name: '卧室小泡泡', is_default: false },
      ],
      { duplicateBind: true },
    );
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceRegister');
    });
    setInput(root, 'device-register-name', '客厅');
    setInput(root, 'device-register-id', 'd1');
    press(root, 'device-register-submit');
    await flush();
    expect(calls.some((c) => c.path === '/xiaozhi/device/bind')).toBe(true);
    expect(calls.some((c) => c.path === '/xiaozhi/device/set-default')).toBe(false); // 不追加
    expect(hostTexts(root)).toContain('注册失败：该设备ID已被绑定，不能重复绑定'); // 就地提示（fail 键插值服务端 message）
    const mirrored = readMirror();
    expect(mirrored.list).toEqual(PRESET); // 镜像不变
    expect(mirrored.currentId).toBe('d1');
  });

  it('AC6_list_only_default_rendered：三台设备应答 → 详情屏仅呈现默认项', async () => {
    const { responder } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false },
      { device_id: 'd3', device_name: '书房小泡泡', is_default: false },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    const texts = hostTexts(root);
    expect(texts).toContain('设备详情');
    expect(texts).toContain('客厅小泡泡'); // isDefault 项
    expect(texts).not.toContain('卧室小泡泡'); // 不逐台平铺
    expect(texts).not.toContain('书房小泡泡');
  });

  it('AC9_unbind_refreshes：解绑默认设备 → 镜像按服务端顺延结果重定默认', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false },
      { device_id: 'd3', device_name: '书房小泡泡', is_default: false },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    press(root, 'device-detail-unbind');
    expect(hostTexts(root)).toContain('确定解绑该设备？'); // 二次确认
    press(root, 'device-detail-unbind-ok');
    await flush();
    expect(calls.some((c) => c.method === 'DELETE' && c.path === '/xiaozhi/device/unbind/d1')).toBe(true);
    const mirrored = readMirror();
    expect(mirrored.currentId).toBe('d2'); // 服务端顺延的新默认
    expect(mirrored.list).toEqual([
      { id: 'd2', name: '卧室小泡泡', isDefault: true, status: 'offline' },
      { id: 'd3', name: '书房小泡泡', isDefault: false, status: 'offline' },
    ]);
    expect(hostTexts(root)).toContain('卧室小泡泡'); // 信息卡即时更新
  });

  it('AC10_set_default_switches_current：右上角入口 → 切换页拨动目标开关 → set-default → 镜像与开关态重排', async () => {
    const { responder, calls } = makeResponder([
      { device_id: 'd1', device_name: '客厅小泡泡', is_default: true },
      { device_id: 'd2', device_name: '卧室小泡泡', is_default: false },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    // 20261117_device-switch-page：右上角「切换设备」→ 设备切换页（全量平铺含默认项）
    press(root, 'device-detail-switch');
    await flush(700); // 跳转 + 切换页聚焦刷新（跨 comm 120ms 合并窗口）
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-switch-screen').length).toBeGreaterThan(0);
    // 拨动 d2 开关 → set-default → 成功刷新镜像（开关态重排）
    const d2Toggle = root.root.find(
      (n: any) => n.props?.testID === 'device-switch-toggle-d2',
    );
    act(() => {
      d2Toggle.props.onValueChange(true);
    });
    await flush(900); // set-default 与其后 list 刷新各占一个合并窗口
    expect(calls.some((c) => c.path === '/xiaozhi/device/set-default')).toBe(true);
    const mirrored = readMirror();
    expect(mirrored.currentId).toBe('d2');
    expect(mirrored.list.find((d) => d.id === 'd2')?.isDefault).toBe(true);
    expect(mirrored.list.find((d) => d.id === 'd1')?.isDefault).toBe(false);
    // 开关单选态即时重排（AC-23）：d2 开、d1 关（默认项禁用）
    const readToggle = (id: string): any =>
      root.root.find((n: any) => n.props?.testID === `device-switch-toggle-${id}`);
    expect(readToggle('d2').props.value).toBe(true);
    expect(readToggle('d1').props.value).toBe(false);
    expect(readToggle('d2').props.disabled).toBe(true); // 新默认项开关禁用（单选语义）
  });

  it('AC12_network_fail_keeps_mirror：网络失败 → 错误提示、镜像不变、不白屏', async () => {
    const { responder } = makeResponder(
      [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }],
      { failAll: true },
    );
    registerSimResponder(responder);
    applyServerList(PRESET);
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    expect(hostTexts(root)).toContain('加载失败，请下拉重试'); // 错误提示
    const mirrored = readMirror();
    expect(mirrored.list).toEqual(PRESET); // 镜像不被篡改
    expect(hostTexts(root)).toContain('客厅小泡泡'); // 信息卡仍渲染预置默认项，不白屏
  });
});
