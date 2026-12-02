/**
 * IP-16 / IT-16（MoeCatDeviceSwitchResetIT · 20261112_device-switch-reset）：
 * 归属复位触发点与快照竞态回放真装配链（4 组断言照 integration-test.md IP-16）。
 * 链路：真实 app 推送通道注入设备 B 快照帧（**先于** devices 镜像更新——真实时序：WS 快照早于
 * GET /device/list 落镜像）→ 归属判定丢弃 + 暂存 → 镜像 currentId 更新为 B（applyServerList
 * 真实写入口）→ comm 复位触发点清空旧设备事实字段 → 暂存帧回放合入 → device 分区 → 首页跨屏读取。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm(sim) → Navigator → 屏），
 * 不桩中间容器；帧一律经真实推送通道注入；镜像更新经 `applyServerList` 真实写入口、
 * 不直写 devices 分区；**竞态时序真实编排**——B 帧必须先于镜像更新注入（既有 IT-15 的
 * 「先落镜像再注帧」安全顺序天然掩盖本竞态，安全顺序下断言①必假绿）。
 */
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { getComm } from '../../src/moecat/comm/comm';
import { store } from '../../src/moecat/store/store';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { DeviceRecord } from '../../src/moecat/device/store';

/** 三设备样本：A（初始默认）/ B（待切换）/ C（无关第三设备） */
const DEVICE_A = 'dev-a';
const DEVICE_B = 'dev-b';
const DEVICE_C = 'dev-c';

let push: SimPushHandle;

const record = (id: string, isDefault: boolean): DeviceRecord => ({
  id,
  name: `设备-${id}`,
  isDefault,
  status: 'online',
});

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** 镜像更新（业务真实写入口 applyServerList：currentId 由 isDefault 推导；不直写分区） */
async function switchMirror(defaultId: string): Promise<void> {
  await act(async () => {
    applyServerList([
      record(DEVICE_A, defaultId === DEVICE_A),
      record(DEVICE_B, defaultId === DEVICE_B),
      record(DEVICE_C, defaultId === DEVICE_C),
    ]);
    await Promise.resolve();
    await Promise.resolve();
  });
}

function ignoredCount(): number {
  return getComm().getCounters().ignoredFrames;
}

async function flush(ms: number): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  registerDevicesSlice();
  // sim 回环应答：首页挂载设备清单真实拉取（applyServerList 落镜像，A 默认）
  registerSimResponder((spec) => {
    if (String(spec.path).includes('/device/list')) {
      return { ok: true, data: { devices: [
        { device_id: DEVICE_A, device_name: '设备-A', is_default: true, status: 'online' },
        { device_id: DEVICE_B, device_name: '设备-B', is_default: false, status: 'offline' },
        { device_id: DEVICE_C, device_name: '设备-C', is_default: false, status: 'offline' },
      ] } };
    }
    return { ok: true };
  });
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-16 MoeCatDeviceSwitchResetIT', () => {
  // 断言①（AC-105，竞态时序真实编排）：B 快照帧先到被丢 → 镜像切 B → 暂存回放合入，
  // 终态分区呈 B 快照值、首页跨屏可读，全程 B 仅一帧
  test('IP-16① AC-105 切换竞态编排（帧先到、镜像后更新）终态回填 B 快照且首页可读', async () => {
    const root = await mountApp();
    await flush(300); // 首页挂载清单拉取结算（镜像 A 默认）
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50, mood: 30 });
    expect(hostTexts(root).join()).toContain('50%'); // A 结论呈现

    // 真实时序：B 快照帧先于镜像更新到达（WS 快照早于 GET list 落镜像）→ 丢弃 + 暂存
    await inject('state', 2, { deviceId: DEVICE_B, online: false, battery: 7, mood: 5 });
    expect(ignoredCount()).toBe(1);
    expect(hostTexts(root).join()).toContain('50%'); // B 帧未覆盖（仍是 A 的事实）

    // 镜像更新 currentId = B（applyServerList 真实写入口）→ 暂存帧自动回放
    await switchMirror(DEVICE_B);
    expect((store.read('device') as Record<string, unknown>).battery).toBe(7); // 分区呈 B 快照值
    expect((store.read('device') as Record<string, unknown>).mood).toBe(5);
    const texts = hostTexts(root).join();
    expect(texts).toContain('7%'); // 首页跨屏可读
    expect(texts).not.toContain('50%'); // A 的结论已让位
    // 全程 B 仅一帧：无需 B 的第二次推送
  }, 30000);

  // 断言②（AC-104）：镜像更新后、B 快照到达前——分区事实字段键不存在（未知态）、
  // 首页呈 `--`/「未连接」、不显示 A 的结论；B 快照到达后按该帧回填
  test('IP-16② AC-104 镜像切 B 后 B 帧到达前分区为未知态，首页呈 --/未连接且无 A 结论', async () => {
    const root = await mountApp();
    await flush(300);
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50, charging: true, mood: 30, bound: true });
    expect(hostTexts(root).join()).toContain('50%');

    await switchMirror(DEVICE_B); // B 快照未到达
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot).not.toHaveProperty('online'); // 事实字段键不存在 = 未知态
    expect(snapshot).not.toHaveProperty('battery');
    expect(snapshot).not.toHaveProperty('charging');
    expect(snapshot).not.toHaveProperty('mood');
    expect(snapshot).not.toHaveProperty('bound');
    const texts = hostTexts(root).join();
    expect(texts).toContain('--'); // 数值元素未知态
    expect(texts).toContain('未连接'); // 徽标未知态
    expect(texts).not.toContain('50%'); // 不显示 A 的结论

    // B 快照到达后按该帧回填
    await inject('state', 2, { deviceId: DEVICE_B, online: true, battery: 90 });
    expect((store.read('device') as Record<string, unknown>).battery).toBe(90);
    expect(hostTexts(root).join()).toContain('90%');
  }, 30000);

  // 断言③：镜像切第三设备 C 不回放 B 的暂存帧、分区保持未知态
  test('IP-16③ 镜像切无关设备 C 不回放 B 暂存帧，分区保持未知态', async () => {
    const root = await mountApp();
    await flush(300);
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 });
    await inject('state', 2, { deviceId: DEVICE_B, online: true, battery: 7 }); // B 帧被丢 + 暂存

    await switchMirror(DEVICE_C); // 切无关设备
    const snapshot = store.read('device') as Record<string, unknown>;
    expect(snapshot).not.toHaveProperty('battery'); // B 暂存帧未回放、A 事实已复位
    expect(snapshot).not.toHaveProperty('online');
    expect(hostTexts(root).join()).toContain('未连接'); // 首页保持未知态
  }, 30000);

  // 断言④：被丢弃帧忽略计数 +1 且回放不补偿计数（与 AC-55/AC-56 计数口径一致）
  test('IP-16④ 忽略计数 +1 且回放不补偿，正常帧不计数', async () => {
    await mountApp(); // 真装配（首页挂载清单拉取落镜像 A 默认）；本组断言计数与分区，不取渲染文本
    await flush(300);
    await inject('state', 1, { deviceId: DEVICE_A, online: true, battery: 50 });
    expect(ignoredCount()).toBe(0); // 正常帧不计数

    await inject('state', 2, { deviceId: DEVICE_B, online: false, battery: 7 });
    expect(ignoredCount()).toBe(1); // 被丢弃帧 +1

    await switchMirror(DEVICE_B); // 暂存回放
    expect(ignoredCount()).toBe(1); // 回放不补偿计数
    expect((store.read('device') as Record<string, unknown>).battery).toBe(7); // 回放确已发生

    await inject('state', 3, { deviceId: DEVICE_B, online: true });
    expect(ignoredCount()).toBe(1); // 后续正常帧不计数
    expect((store.read('device') as Record<string, unknown>).online).toBe(true); // 新帧正常合入
  }, 30000);
});
