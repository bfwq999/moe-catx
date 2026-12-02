/**
 * IP-6 / IT-5（DeviceSwitchOnlineIT · 20261111_device-switch-online，jest 段）：
 * 切换默认设备 ↔ 台账镜像 currentId ↔ 机制层 `device` 分区归属过滤（3 组断言照
 * moecat-device integration-test.md IT-5，测试名带 AC 号）。服务端 pytest 段由
 * tests/test_device_switch_snapshot_it.py 承接（真实 handler + snapshot_state 恰推 1 帧）。
 * 〔20261117_device-switch-page 改装〕切换交互入口由详情屏弹层选项改为「右上角小按钮 →
 * 设备切换页逐台开关」（链路与断言不变，装配同构声明同步）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator）
 * → navigateTo('DeviceDetail')，不桩中间容器；set-default 经真实 device/api.ts →
 * comm.request → sim 回环应答（统一响应体 `{ok,data}` / `{ok,code,message}`，形状零变更，
 * 与 DeviceApiIT 同款建模）；服务端补推帧样本经真实 sim 推送通道注入（不 store.write
 * 直喂分区）。双设备样本：旧设备 offline（切换前默认）/ 新设备 online（切换目标）；
 * 服务端 device/list 契约带 status（实时推导在线态），应答按该契约建模。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { store } from '../../src/moecat/store/store';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { getComm } from '../../src/moecat/comm/comm';
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';

/** 旧设备（切换前默认，offline 样本）与新设备（切换目标，online 样本） */
const OLD_DEVICE_ID = 'dev-old';
const NEW_DEVICE_ID = 'dev-new';

/** 台账镜像预置（与应答器初始 list 同值：isDefault 重排前旧设备为默认） */
const PRESET = [
  { id: OLD_DEVICE_ID, name: '旧设备', isDefault: true, status: 'offline' as const },
  { id: NEW_DEVICE_ID, name: '新设备', isDefault: false, status: 'online' as const },
];

interface RecordedCall {
  method: string;
  path: string;
  body?: unknown;
}

/**
 * 有状态 sim 应答器：按服务端语义建模——list 返回当前台账（含 status 实时推导字段），
 * set-default 成功清除全部默认标记后设目标为默认（幂等）、失败按统一失败体返回；
 * 记录调用序列供请求形状断言。`failSetDefault` 注入失败态（AC-18）。
 */
function makeResponder(
  initialDevices: Array<{ device_id: string; device_name: string; is_default: boolean; status: 'online' | 'offline' }>,
  opts?: { failSetDefault?: boolean },
) {
  const state = {
    devices: initialDevices.map((d) => ({ ...d })),
    failSetDefault: opts?.failSetDefault ?? false,
  };
  const calls: RecordedCall[] = [];
  const responder: SimResponder = (spec) => {
    calls.push({ method: String(spec.method), path: String(spec.path), body: spec.body });
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: state.devices.map((d) => ({ ...d })) } };
    }
    if (spec.path === '/xiaozhi/device/set-default') {
      const body = (spec.body ?? {}) as { device_id?: string };
      if (state.failSetDefault) {
        // 失败态统一响应体 `{ok,code,message}`（形状与既有失败体零变更）
        return { ok: false, code: 'DEVICE_NOT_BOUND', message: '未找到该设备的绑定记录' };
      }
      if (!state.devices.some((d) => d.device_id === body.device_id)) {
        return { ok: false, message: '未找到该设备的绑定记录' };
      }
      // 服务端语义：清除全部默认标记后设目标为默认（幂等；status 实时字段不变）
      state.devices = state.devices.map((d) => ({
        ...d,
        is_default: d.device_id === body.device_id,
      }));
      // 成功响应体形状零变更：统一体 `{ok,data}`（与 DeviceApiIT set-default 应答同款）
      return { ok: true, data: {} };
    }
    return { ok: true, data: {} };
  };
  return { responder, calls, state };
}

let push: SimPushHandle;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

function ignoredCount(): number {
  return getComm().getCounters().ignoredFrames;
}

/** 机制分区快照（device 分区：帧归属过滤的唯一写入目标） */
function deviceSnapshot(): Record<string, unknown> {
  return store.read('device') as Record<string, unknown>;
}

function press(tree: any, testID: string): void {
  const node = tree.root.find(
    (n: any) => n.props?.testID === testID && typeof n.props?.onPress === 'function',
  );
  act(() => {
    node.props.onPress();
  });
}

/** 切换页开关拨动（20261117_device-switch-page：切换交互由弹层选项改为逐台开关） */
function toggleSwitch(tree: any, id: string): void {
  const node = tree.root.find((n: any) => n.props?.testID === `device-switch-toggle-${id}`);
  act(() => {
    node.props.onValueChange(true);
  });
}

/** 读切换页某设备开关当前值（镜像受控） */
function treeToggleValue(tree: any, id: string): boolean {
  return tree.root.find((n: any) => n.props?.testID === `device-switch-toggle-${id}`).props.value as boolean;
}

/** 详情右上角「切换设备」→ 设备切换页（跳转 + 聚焦刷新须跨 comm 120ms 合并窗口） */
async function gotoSwitchPage(root: any): Promise<void> {
  press(root, 'device-detail-switch');
  await flush(700);
}

async function flush(ms = 700): Promise<void> {
  // 冲刷统一封装 120ms 防抖窗口与后续同步链（真实定时器）
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  // 事件登记表复位后须经 assembleHome 重登记 state/imu/touch（resetAllRegistries 清空
  // 机制层零预置的登记表——未重登记则所有注入帧按未登记事件整帧丢弃）
  assembleHome();
  registerDevicesSlice();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-5 DeviceSwitchOnlineIT', () => {
  // 断言①（AC-17）：切换成功 → 镜像 currentId = 新设备；服务端恰 1 帧
  // state{deviceId:新设备,online:true} 补推帧被 device 分区接纳（不被归属过滤丢弃）；
  // set-default 成功响应体形状零变更（stub 应答按统一响应体 `{ok,data}` 建模）
  test('IT-5① AC-17 切换成功：镜像 currentId=新设备，补推帧被分区接纳（归属变更复位旧事实），响应体形状零变更', async () => {
    const { responder, calls } = makeResponder([
      { device_id: OLD_DEVICE_ID, device_name: '旧设备', is_default: true, status: 'offline' },
      { device_id: NEW_DEVICE_ID, device_name: '新设备', is_default: false, status: 'online' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    push = installSimChannel();
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    // 切换前注入旧设备帧（deviceId = 镜像 currentId）：建立归属基准（lastOwned=旧设备），
    // 分区持有旧设备在线事实——为「新设备帧不被误丢 + 旧事实复位」提供可观察前提
    await inject('state', 1, { deviceId: OLD_DEVICE_ID, bound: true, online: true, battery: 75 });
    expect(deviceSnapshot().deviceId).toBe(OLD_DEVICE_ID);
    const ignoredBefore = ignoredCount();
    // 切换交互（20261117 改装）：右上角入口 → 切换页 → 拨动新设备开关
    await gotoSwitchPage(root);
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-switch-screen').length).toBeGreaterThan(0);
    // 切换页平铺全部设备（含默认项——旧弹层排除默认项口径已废止）
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-switch-toggle-dev-old').length).toBeGreaterThan(0);
    toggleSwitch(root, NEW_DEVICE_ID);
    await flush();
    // set-default 请求形状零变更：body 恰为 {device_id}（统一封装 + 统一响应体链路）
    const setDefaultCall = calls.find((c) => c.path === '/xiaozhi/device/set-default');
    expect(setDefaultCall).toBeDefined();
    expect(setDefaultCall?.body).toEqual({ device_id: NEW_DEVICE_ID });
    // 镜像 currentId = 新设备（devices 分区快照断言；isDefault 重排）
    const mirror = store.read('devices') as { currentId: string | null; list: Array<{ id: string; isDefault: boolean }> };
    expect(mirror.currentId).toBe(NEW_DEVICE_ID);
    expect(mirror.list.find((d) => d.id === NEW_DEVICE_ID)?.isDefault).toBe(true);
    expect(mirror.list.find((d) => d.id === OLD_DEVICE_ID)?.isDefault).toBe(false);
    // 服务端恰 1 帧补推（jest 段按契约注入该帧样本，恰注入 1 帧）：
    // state{deviceId:新设备, bound:true, online:true} → 被 device 分区接纳
    await inject('state', 2, { deviceId: NEW_DEVICE_ID, bound: true, online: true });
    expect(ignoredCount()).toBe(ignoredBefore); // 零丢弃（未被归属过滤误杀）
    const snapshot = deviceSnapshot();
    expect(snapshot.deviceId).toBe(NEW_DEVICE_ID); // 接纳并落分区
    expect(snapshot.online).toBe(true);
    expect(snapshot.battery).toBeUndefined(); // 归属变更复位：旧设备事实字段清空（键不存在=未知）
    // 切换页开关状态即时重排（新设备开、旧设备关；AC-23 口径在 IT-6 详验）
    expect(treeToggleValue(root, NEW_DEVICE_ID)).toBe(true);
    expect(treeToggleValue(root, OLD_DEVICE_ID)).toBe(false);
  });

  // 断言②（AC-18）：set-default 返回失败态 → currentId 保持原值、镜像不变、
  // device 分区保持原设备状态、（服务端）推送帧数 0——jest 段口径：注入面在测试
  // 控制内，失败后不注入任何 state 帧（零帧流动），分区不变即为该口径的可观察结果
  test('IT-5② AC-18 切换失败：currentId 保持、镜像不变、device 分区保持原设备状态、零推送帧', async () => {
    const { responder, calls } = makeResponder(
      [
        { device_id: OLD_DEVICE_ID, device_name: '旧设备', is_default: true, status: 'offline' },
        { device_id: NEW_DEVICE_ID, device_name: '新设备', is_default: false, status: 'online' },
      ],
      { failSetDefault: true },
    );
    registerSimResponder(responder);
    applyServerList(PRESET);
    push = installSimChannel();
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    // 切换前旧设备帧被接纳：分区持有旧设备在线事实
    await inject('state', 1, { deviceId: OLD_DEVICE_ID, bound: true, online: true, battery: 75 });
    const ignoredBefore = ignoredCount();
    const mirrorBefore = store.read('devices');
    const snapshotBefore = deviceSnapshot();
    // 切换交互（20261117 改装）：请求发出、应答失败态
    await gotoSwitchPage(root);
    toggleSwitch(root, NEW_DEVICE_ID);
    await flush();
    expect(calls.some((c) => c.path === '/xiaozhi/device/set-default')).toBe(true); // 请求确已发出并被拒
    // currentId 保持原值、镜像不变（失败不改写镜像——真相只在服务端）
    expect(store.read('devices')).toEqual(mirrorBefore);
    expect((store.read('devices') as { currentId: string | null }).currentId).toBe(OLD_DEVICE_ID);
    // device 分区保持原设备状态；零推送帧（未注入任何 state 帧 → 零忽略、零写入）
    expect(deviceSnapshot()).toEqual(snapshotBefore);
    expect(ignoredCount()).toBe(ignoredBefore);
  });

  // 断言③（AC-43 时序复用）：连续切到不同设备 → 以最后一次成功响应为准
  //（镜像 currentId 与分区终态均为最后成功设备；交错到达的滞后帧被归属过滤丢弃）
  test('IT-5③ AC-43 连续切换以最后一次成功响应为准：滞后帧丢弃，分区终态=最后成功设备', async () => {
    const { responder } = makeResponder([
      { device_id: OLD_DEVICE_ID, device_name: '旧设备', is_default: true, status: 'offline' },
      { device_id: NEW_DEVICE_ID, device_name: '新设备', is_default: false, status: 'online' },
    ]);
    registerSimResponder(responder);
    applyServerList(PRESET);
    push = installSimChannel();
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    // 第一次切换：旧 → 新（成功），新设备帧被接纳
    await gotoSwitchPage(root);
    toggleSwitch(root, NEW_DEVICE_ID);
    await flush();
    expect((store.read('devices') as { currentId: string | null }).currentId).toBe(NEW_DEVICE_ID);
    await inject('state', 1, { deviceId: NEW_DEVICE_ID, bound: true, online: true });
    expect(deviceSnapshot().deviceId).toBe(NEW_DEVICE_ID);
    // 第二次切换：新 → 旧（成功）——连续切到不同设备（切换页全量平铺、同页直接再拨）
    toggleSwitch(root, OLD_DEVICE_ID);
    await flush();
    expect((store.read('devices') as { currentId: string | null }).currentId).toBe(OLD_DEVICE_ID);
    // 交错注入滞后帧：已非默认的新设备帧 → 被归属过滤丢弃（分区不被覆盖）
    await inject('state', 2, { deviceId: NEW_DEVICE_ID, bound: true, online: false });
    expect(deviceSnapshot().deviceId).toBe(NEW_DEVICE_ID); // 滞后帧未生效（分区仍持切换前事实）
    expect(ignoredCount()).toBe(1);
    // 最后一帧「最后成功设备」快照到达 → 接纳生效（归属变更：清空旧事实 + 合入本帧）
    await inject('state', 3, { deviceId: OLD_DEVICE_ID, bound: true, online: true, battery: 66 });
    const snapshot = deviceSnapshot();
    expect(snapshot.deviceId).toBe(OLD_DEVICE_ID); // 分区终态 = 最后成功设备
    expect(snapshot.online).toBe(true);
    expect(snapshot.battery).toBe(66);
    // 镜像 currentId 亦为最后成功设备（isDefault 重排同步）
    const mirror = store.read('devices') as { currentId: string | null; list: Array<{ id: string; isDefault: boolean }> };
    expect(mirror.currentId).toBe(OLD_DEVICE_ID);
    expect(mirror.list.find((d) => d.id === OLD_DEVICE_ID)?.isDefault).toBe(true);
    expect(mirror.list.find((d) => d.id === NEW_DEVICE_ID)?.isDefault).toBe(false);
    expect(treeToggleValue(root, OLD_DEVICE_ID)).toBe(true); // 开关态呈最后成功设备
  });
});
