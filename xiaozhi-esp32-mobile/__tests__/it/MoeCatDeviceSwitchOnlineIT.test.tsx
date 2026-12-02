/**
 * IP-8 / IT-8（MoeCatDeviceSwitchOnlineIT · 20261111_device-switch-online）：
 * 切换默认设备 → 快照重发 → 机制层 `device` 分区归属过滤 → `HomeScreen` 状态条
 * （5 组断言照 integration-test.md IP-8，测试名带 AC 号）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator → HomeScreen），
 * 不桩中间容器、不直喂 props；帧一律经真实 sim 推送通道注入（不 store.write 直喂中间态）；
 * devices 镜像经生产唯一业务写入口 applyServerList 装配 / 切换（双设备样本：旧设备 offline / 新设备 online）。
 * 服务端「set-default 成功后恰推 1 帧 / 重连快照非默认在前默认末帧」契约由 server pytest 段
 * （tests/test_device_switch_snapshot_it.py）承接，本 IT 按该契约注入帧并断言客户端侧结果；
 * AC-44 的「尚无 state 缓存」快照帧形状（仅 {deviceId, bound}，无 online 等事实字段）
 * 按服务端 _snapshot_d 真实语义建模。
 */
import * as fs from 'fs';
import * as path from 'path';
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { getComm } from '../../src/moecat/comm/comm';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';

/** 非默认设备（旧，offline 样本）与当前默认设备（新，online 样本） */
const OLD_DEVICE_ID = 'dev-old';
const NEW_DEVICE_ID = 'dev-new';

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

/** 按 testID 精确读单个元素文本（实例树；徽标 / 心情大数字等数值元素用，避免全文歧义） */
function textByTestId(root: any, testID: string): string | null {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testID);
  if (nodes.length === 0) return null;
  const kids = ([] as any[])
    .concat(nodes[0].props?.children ?? [])
    .filter((c: any) => typeof c === 'string');
  return kids.join('') || null;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  // 两设备台账镜像：list 含旧（非默认）/ 新（默认），currentId 由 isDefault===true 推导 = 新设备
  registerDevicesSlice();
  applyServerList([
    { id: OLD_DEVICE_ID, name: '旧设备', isDefault: false, status: 'offline' },
    { id: NEW_DEVICE_ID, name: '新设备', isDefault: true, status: 'online' },
  ]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-8 MoeCatDeviceSwitchOnlineIT', () => {
  // 断言①（AC-41）：切换成功后服务端补推的新默认设备快照帧恰 1 帧被接纳——
  // 机制分区快照恰含该帧字段（零丢弃、零多余载荷），首页呈现其在线态
  test('IP-8① AC-41 新默认设备 state{deviceId:新,online:true} 恰 1 帧被接纳：分区含其字段且首页呈现在线态', async () => {
    const root = await mountApp();
    // 切换后服务端恰推 1 帧（帧数与 deviceId/online 由 server pytest 段断言）：
    // state{deviceId:新, bound:true, online:true, battery:80, charging:false, mood:66}
    await inject('state', 1, {
      deviceId: NEW_DEVICE_ID,
      bound: true,
      online: true,
      battery: 80,
      charging: false,
      mood: 66,
    });
    // 恰 1 帧被接纳：注入恰 1 帧、零忽略（归属判定放行）→ 分区快照恰为该帧载荷
    expect(ignoredCount()).toBe(0);
    expect(deviceSnapshot()).toEqual({
      deviceId: NEW_DEVICE_ID,
      bound: true,
      online: true,
      battery: 80,
      charging: false,
      mood: 66,
    });
    // 首页呈现其在线态：徽标「设备在线」+ 电量 80%（数值元素经 testID 精确读）
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(hostTexts(root)).toContain('80%');
    expect(textByTestId(root, 'home-mood-value')).toBe('66');
  });

  // 断言②（AC-42 / moecat-app AC-55）：旧设备帧被归属过滤丢弃——分区快照不变、
  // 首页仍在线、电量/心情/充电值不变；随后当前默认设备帧两值生效
  test('IP-8② AC-42 旧设备 state{online:false} 零覆盖（分区快照不变+首页值不变），默认设备 {online:true,battery:80} 两值生效', async () => {
    const root = await mountApp();
    // 先建立当前默认设备（新）在线基线：在线 / 75% / 心情 60 / 未充电
    await inject('state', 1, {
      deviceId: NEW_DEVICE_ID,
      bound: true,
      online: true,
      battery: 75,
      charging: false,
      mood: 60,
    });
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(textByTestId(root, 'home-mood-value')).toBe('60');
    const snapshotBefore = deviceSnapshot();
    // 旧设备帧（deviceId ≠ 镜像 currentId）：整帧丢弃 + 忽略计数 +1
    await inject('state', 2, { deviceId: OLD_DEVICE_ID, online: false });
    expect(deviceSnapshot()).toEqual(snapshotBefore); // device 分区快照不变
    expect(ignoredCount()).toBe(1); // 忽略计数 +1
    // 首页仍在线、电量/心情/充电值不变（不切离线形态、不出「充电中」）
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(hostTexts(root)).toContain('75%');
    expect(textByTestId(root, 'home-mood-value')).toBe('60');
    expect(hostTexts(root).join()).not.toContain('设备离线');
    expect(hostTexts(root).join()).not.toContain('重新配网');
    expect(hostTexts(root).join()).not.toContain('充电中');
    // 随后注入当前默认设备帧：online / battery 两值生效（其余保持）
    await inject('state', 3, { deviceId: NEW_DEVICE_ID, bound: true, online: true, battery: 80 });
    const snapshot = deviceSnapshot();
    expect(snapshot.online).toBe(true);
    expect(snapshot.battery).toBe(80);
    expect(snapshot.mood).toBe(60); // 未携带字段保持
    expect(hostTexts(root)).toContain('80%');
  });

  // 断言③（AC-43）：重连快照两帧（旧设备帧在前、默认设备帧在后）→ 末帧生效、首页终态在线；
  // 交错注入「新设备上线 true → 旧设备断线 false」→ 终态仍在线
  test('IP-8③ AC-43 重连两帧末帧（默认设备）生效首页终态在线；交错注入新上线/旧断线终态仍在线', async () => {
    const root = await mountApp();
    // app 重连快照顺序（冻结契约：非默认在前、当前默认末帧；顺序断言归 server pytest 段）
    await inject('state', 10, { deviceId: OLD_DEVICE_ID, bound: true, online: false, battery: 10 });
    await inject('state', 11, { deviceId: NEW_DEVICE_ID, bound: true, online: true, battery: 80 });
    expect(deviceSnapshot().battery).toBe(80); // 末帧生效（旧设备帧未覆盖）
    expect(deviceSnapshot().online).toBe(true);
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(hostTexts(root)).toContain('80%');
    // 交错序列：新设备上线 true → 旧设备断线 false（旧帧被归属判定丢弃）
    await inject('state', 12, { deviceId: NEW_DEVICE_ID, bound: true, online: true });
    await inject('state', 13, { deviceId: OLD_DEVICE_ID, online: false });
    expect(deviceSnapshot().online).toBe(true); // 终态仍在线
    expect(hostTexts(root).join()).not.toContain('未连接'); // 首页未切离线/未知态
    expect(hostTexts(root).join()).not.toContain('设备离线');
    expect(hostTexts(root).join()).not.toContain('重新配网');
  });

  // 断言④（AC-44）：切换后新设备「尚无 state 缓存」快照（仅 {deviceId, bound}，服务端
  // _snapshot_d 真实形状）到达触发归属变更复位——旧设备事实字段清空 → 首页三组数值元素
  // 呈未知态（电量/心情 `--`、充电不呈「充电中」）、徽标不显示旧设备「在线/离线」结论
  // （呈未知态「未连接」）、不切离线形态；完整快照到达后按该帧回填
  test('IP-8④ AC-44 切换后快照未到前（归属变更清空）首页数值未知态徽标「未连接」，快照到达后按帧回填', async () => {
    // 切换前：旧设备为当前默认设备（isDefault 重排即生产 set-default 成功后的镜像写入口径）
    applyServerList([
      { id: OLD_DEVICE_ID, name: '旧设备', isDefault: true, status: 'online' },
      { id: NEW_DEVICE_ID, name: '新设备', isDefault: false, status: 'offline' },
    ]);
    const root = await mountApp();
    // 旧设备帧被接纳：分区满、首页呈旧设备在线态（75% / 心情 60）
    await inject('state', 1, {
      deviceId: OLD_DEVICE_ID,
      bound: true,
      online: true,
      battery: 75,
      charging: false,
      mood: 60,
    });
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(hostTexts(root)).toContain('75%');
    // 切换默认设备（生产入口：set-default 成功 → syncDevicesFromServer → applyServerList）
    applyServerList([
      { id: OLD_DEVICE_ID, name: '旧设备', isDefault: false, status: 'offline' },
      { id: NEW_DEVICE_ID, name: '新设备', isDefault: true, status: 'online' },
    ]);
    // 新默认设备「尚无 state 缓存」的快照帧（服务端 _snapshot_d：state 为 null 时仅 deviceId+bound，
    // 无 online/battery/mood/charging）→ 归属变更：先清空旧设备事实字段（键不存在 = 未知）再合入本帧
    await inject('state', 2, { deviceId: NEW_DEVICE_ID, bound: true });
    // 分区恰为该帧载荷：旧设备事实字段已清空（online/battery/mood/charging 键不存在）
    expect(deviceSnapshot()).toEqual({ deviceId: NEW_DEVICE_ID, bound: true });
    // 首页三组数值元素呈未知态：电量 `--`、心情 `--`、充电不呈「充电中」；徽标「未连接」
    // （不残留旧设备「设备在线/设备离线」结论）；未知态不切离线形态（无重新配网表单）
    expect(textByTestId(root, 'home-connection-badge')).toBe('未连接');
    expect(textByTestId(root, 'home-mood-value')).toBe('--');
    const texts = hostTexts(root).join();
    expect(texts).toContain('--'); // 电量数值占位（StatusBar 未知态渲染 `--`）
    expect(texts).not.toContain('%'); // 无任何电量百分比
    expect(texts).not.toContain('设备在线');
    expect(texts).not.toContain('设备离线');
    expect(texts).not.toContain('充电中');
    expect(texts).not.toContain('重新配网');
    // 完整快照到达后按该帧回填：徽标「设备在线」、电量 80%、心情 77
    await inject('state', 3, {
      deviceId: NEW_DEVICE_ID,
      bound: true,
      online: true,
      battery: 80,
      charging: false,
      mood: 77,
    });
    expect(textByTestId(root, 'home-connection-badge')).toBe('设备在线');
    expect(hostTexts(root)).toContain('80%');
    expect(textByTestId(root, 'home-mood-value')).toBe('77');
    expect(hostTexts(root).join()).not.toContain('未连接');
    expect(hostTexts(root).join()).not.toContain('--');
  });

  // 断言⑤（AC-30）：device 分区写入点唯一——`store.write('device'`（含 DEVICE_SLICE_ID
  // 常量形态）在 src/moecat/ 内命中仅 comm.ts 一处（IP-8 与 IT-15 共同的机制护栏，
  // 沿 MoeCatDeviceSliceOwnershipIT 同款静态扫描）
  test('IP-8⑤ AC-30 静态扫描：store.write(device) 写入点仅 comm.ts 一处', () => {
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) files.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    const writers = walk('src/moecat').filter((f) =>
      /write\(\s*DEVICE_SLICE_ID|write\(\s*['"]device/.test(fs.readFileSync(f, 'utf8')),
    );
    expect(writers).toEqual(['src/moecat/comm/comm.ts']); // 唯一写入入口（通信层）
  });
});
