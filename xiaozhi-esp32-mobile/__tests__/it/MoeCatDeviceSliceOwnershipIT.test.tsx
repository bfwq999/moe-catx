/**
 * IP-15 / IT-15（MoeCatDeviceSliceOwnershipIT · 20261111_device-switch-online）：
 * 机制层 `device` 分区归属过滤真装配链（4 组断言照 integration-test.md IP-15）。
 * 链路：真实 app 推送通道注入两设备 state 帧 → 帧单点解码 → 事件登记校验 → comm 唯一写入点
 * 归属判定（比对 devices 镜像 currentId）→ device 分区 → 首页屏跨屏读取。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator → 屏），
 * 不桩中间容器；帧一律经真实推送通道注入（不 store.write 直喂中间态）。
 * 两设备样本：旧设备 offline（非默认）/ 新设备 online（默认，镜像 currentId 推导指向）。
 * server 侧重连快照顺序（非默认在前、默认末帧）由 T36 pytest（tests/test_user_snapshot_order_it.py）
 * 承接，本 IT 只按该顺序注入并断言客户端侧结果。
 */
import * as fs from 'fs';
import * as path from 'path';
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { getComm } from '../../src/moecat/comm/comm';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { HomeEventItem, HomeSliceState } from '../../src/moecat/home/slices';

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

function feed(): HomeEventItem[] {
  return (store.read<HomeSliceState>('home') as HomeSliceState).events;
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

describe('IP-15 MoeCatDeviceSliceOwnershipIT', () => {
  // 断言①（AC-55）：非默认设备 state 帧零写入 + 忽略计数 +1；当前默认设备帧两字段生效且跨屏可读
  test('IP-15① AC-55 非默认设备 state{online:false} 丢弃（快照不变+忽略+1），默认设备 state{online:true,battery:80} 生效且跨屏可读', async () => {
    const root = await mountApp();
    const snapshotBefore = store.read('device');
    // 非默认设备帧（deviceId ≠ 镜像 currentId）
    await inject('state', 1, { deviceId: OLD_DEVICE_ID, online: false });
    expect(store.read('device')).toEqual(snapshotBefore); // device 分区快照不变
    expect(ignoredCount()).toBe(1); // 域内忽略计数 +1
    // 当前默认设备帧（deviceId = currentId）
    await inject('state', 2, { deviceId: NEW_DEVICE_ID, online: true, battery: 80 });
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot.online).toBe(true); // 两字段生效（机制分区快照一处）
    expect(snapshot.battery).toBe(80);
    // 跨屏可读：首页屏读值（另一处）——分区为应用级单例，屏经 useStore 消费
    const texts = hostTexts(root);
    expect(texts).toContain('80%'); // 状态条电量
    expect(texts.join()).not.toContain('未连接'); // 徽标离开未知态
  });

  // 断言②（AC-56）：缺 deviceId 帧零写入 + 忽略 +1；非默认设备 imu/touch 帧不过滤、事件条照旧各记一条
  test('IP-15② AC-56 缺 deviceId 帧忽略；非默认设备 imu/touch 帧照旧各记一条事件', async () => {
    const root = await mountApp();
    await inject('state', 3, { online: false }); // 缺 deviceId
    expect(store.read('device')).toEqual({}); // 零写入
    expect(ignoredCount()).toBe(1); // 忽略计数 +1
    // 非默认设备归属叙事的 imu / touch 帧：不按设备归属过滤，事件条照旧各记一条
    await inject('imu', 4, { action: 'picked' });
    await inject('touch', 5);
    const events = feed();
    expect(events.map((e) => e.kind)).toEqual(['touch', 'imu']); // 各记一条、最新在前
    expect(events.map((e) => e.id)).toEqual(['5', '4']);
    // 事件条为单条状态条：只呈现最新一条（touch）——流水两条由上方 feed 断言证明
    const texts = hostTexts(root);
    expect(texts).toContain('被轻触了一下'); // newest (touch) rendered
    expect(texts).not.toContain('被拿了起来'); // older item (imu) stays in the feed only
  });

  // 断言③（moecat-home AC-43）：重连两帧非默认在前、默认在后 → 末帧生效；交错注入新上线/旧断线 → 终态仍在线
  test('IP-15③ AC-43 重连快照末帧（默认设备）生效；交错注入新上线 true/旧断线 false 终态仍在线', async () => {
    const root = await mountApp();
    // app 重连快照顺序（冻结契约：非默认在前、当前默认末帧；顺序断言归 T36 server pytest）
    await inject('state', 10, { deviceId: OLD_DEVICE_ID, online: false, battery: 10 });
    await inject('state', 11, { deviceId: NEW_DEVICE_ID, online: true, battery: 80 });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(80); // 末帧生效（旧设备帧未覆盖）
    expect((store.read('device') as Record<string, unknown>).online).toBe(true);
    expect(hostTexts(root)).toContain('80%');
    // 交错序列：新设备上线 true → 旧设备断线 false（旧帧被归属判定丢弃）
    await inject('state', 12, { deviceId: NEW_DEVICE_ID, online: true });
    await inject('state', 13, { deviceId: OLD_DEVICE_ID, online: false });
    expect((store.read('device') as Record<string, unknown>).online).toBe(true); // 终态仍在线
    expect(hostTexts(root).join()).not.toContain('未连接'); // 首页未切离线/未知态
  });

  // 断言④（AC-30）：device 分区写入点唯一——`store.write('device'`（含 DEVICE_SLICE_ID 常量形态）
  // 在 src/moecat/ 内命中仅 comm.ts 一处（沿既有静态扫描测试做法）
  test('IP-15④ AC-30 静态扫描：store.write(device) 写入点仅 comm.ts 一处', () => {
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
