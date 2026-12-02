/**
 * T25 / IT-5 (MoeCatHomeDeviceStateIT · mobile segment): cross-end device-fact chain,
 * mobile side (integration-test.md IP-5 assertion groups ①②③⑥ on the mobile leg;
 * server leg = xiaozhi-esp32-server/tests/test_moecat_home_device_state_it.py, device
 * leg = embedded2 QEMU captures with byte-identical shapes).
 * Sample frames mirror the frozen server forwarding contract (server-api §1.3/§1.4):
 * state{deviceId,battery,charging,mood} / touch{deviceId} / imu{deviceId,action} —
 * the same shapes the server pytest samples and the QEMU frames.log carry, so all three
 * ends are chained by ONE set of samples (no per-end invented data).
 * Real assembly: real MoeCatApp chain + sim channel; frames injected ONLY via the sim
 * push handle (never direct store writes). AC-35: sim assembly alone proves the home
 * rendering contract with zero real network.
 */
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { HomeEventItem, HomeSliceState } from '../../src/moecat/home/slices';

let push: SimPushHandle;
let fetchSpy: jest.SpyInstance;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

function feed(): HomeEventItem[] {
  return (store.read<HomeSliceState>('home') as HomeSliceState).events;
}

/** Count host-tree nodes carrying a testID (host nodes only — see MoeCatHomeFrameIT note). */
function countTestId(root: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    (node.children ?? []).forEach(walk);
  };
  walk(root.toJSON());
  return count;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  fetchSpy = jest.spyOn(global, 'fetch');
  resetAllRegistries();
  assembleHome();
  // 预置非空台账：404 卡槽二分判据 = 台账（2026-11-08 ui.md §3.6），心情卡在台账非空态呈现；
  // 直写分区镜像、不走 listDevices（保持 AC-35 零真实网络断言成立）
  registerDevicesSlice();
  // 台账 id 与跨端样本帧 deviceId=dev1 对齐（20261111 归属过滤：currentId 真源）
  applyServerList([{ id: 'dev1', name: '测试设备', isDefault: true }]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  fetchSpy.mockRestore();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-5 MoeCatHomeDeviceStateIT (mobile segment)', () => {
  // 断言①（AC-30）：server state 样本 {deviceId,battery,charging} → 状态条字段值一致
  test('IP-5① AC-30 device_state sample battery/charging land on the status bar unchanged', async () => {
    const root = await mountApp();
    // server 段样本：{"session_id":"sess-a","type":"device_state","payload":{"battery":85,"charging":false}}
    // 经转写映射 → app 帧 {"t":"evt","n":"state","d":{"deviceId":"dev1","battery":85,"charging":false}}
    await inject('state', 1, { deviceId: 'dev1', battery: 85, charging: false });
    expect(hostTexts(root)).toContain('85%');
    expect(countTestId(root, 'home-connection-badge')).toBe(1);

    // 充电样本（battery 72, charging true）→ 电量更新 + 徽标「充电中」
    await inject('state', 2, { deviceId: 'dev1', battery: 72, charging: true });
    const texts = hostTexts(root);
    expect(texts).toContain('72%');
    expect(texts).toContain('充电中');
  });

  // 断言②（AC-31）：device_event 样本 → touch/imu 帧 → 事件条文案一致、最新在上
  test('IP-5② AC-31 device_event samples land on the event bar with server-side wording', async () => {
    const root = await mountApp();
    await inject('touch', 1, { deviceId: 'dev1' });
    await inject('imu', 2, { deviceId: 'dev1', action: 'picked' });
    await inject('imu', 3, { deviceId: 'dev1', action: 'shaken' });

    const items = feed();
    expect(items.map((i) => i.kind)).toEqual(['imu', 'imu', 'touch']); // 最新在上
    // 2026-11-07 拍板：事件条单条呈现最新一条（流水三措辞经 feed 断言，条上只出最新）
    const texts = hostTexts(root);
    expect(texts).toContain('被摇晃了一下');
    expect(texts).not.toContain('被拿了起来');
    expect(texts).not.toContain('被轻触了一下');
  });

  // 断言③（AC-32/INV-6）：mood 只由服务端 state 帧回填；App 侧零上行、零本地 +1
  test('IP-5③ AC-32 server-maintained mood frame fills the mood card with zero uplink', async () => {
    const root = await mountApp();
    // server 段：device_event 受理后推 state{deviceId,mood}（初值 100 +1 钳制语义在 server 侧已验）
    await inject('state', 1, { deviceId: 'dev1', mood: 81, bound: true }); // bound 驱动徽标；心情卡由台账非空呈现（2026-11-08 卡槽二分）
    expect(hostTexts(root)).toContain('81');
    expect(countTestId(root, 'home-mood-card-good')).toBe(1); // 81 → 开心档（AC-9 边界表）
    // 全过程零真实网络（sim 装配 + 帧注入；AC-35 的移动端独立验收前提）
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  // 断言⑥（AC-35）：sim 装配独立完成首页呈现——五区齐备、全程零真实网络调用
  test('IP-5⑥ AC-35 sim assembly proves the home contract standalone with zero real network', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'dev1', online: true, battery: 85, charging: false, mood: 95, bound: true });
    await inject('touch', 2, { deviceId: 'dev1' });

    const texts = hostTexts(root);
    expect(countTestId(root, 'home-status-bar')).toBe(1);
    expect(countTestId(root, 'home-mood-card-happy')).toBe(1); // 95 → 超开心
    expect(countTestId(root, 'home-interact-hint')).toBe(1);
    expect(countTestId(root, 'home-entry-expr')).toBe(1);
    expect(countTestId(root, 'home-entry-watch')).toBe(1);
    expect(countTestId(root, 'home-event-item-2')).toBe(1);
    expect(texts).not.toContain('未绑定设备'); // bound:true → 入口消失
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  // 断言①②加强（AC-30/AC-31）：回放 embedded2 QEMU 真实抓帧（固件 SendTyped 真产物，
  // fixture 来自 /tmp/moecat_mock/frames.log 逐字提取），按冻结转写映射（server-api §1.5）
  // 得到期望 app 帧后经真实通道注入——mobile 段消费的不再是手写样本而是固件真产物。
  test('IP-5①② AC-30 AC-31 replay REAL QEMU-captured firmware frames end to end', async () => {
    const fixture = require('../fixtures/moecat-home-qemu-frames.json');
    const root = await mountApp();

    // 冻结转写映射（§1.5）在测试内对真实抓帧重放：device_state→state{battery,charging}、
    // touch→touch{deviceId}、picked/shaken→imu{deviceId,action}——与 fixture.expectedAppFrames
    // 逐帧比对（映射契约回归锁），再注入真实序列。
    const mapped = fixture.captured.map((f: any) => {
      const p = f.payload;
      if (f.type === 'device_state') {
        return { t: 'evt', n: 'state', d: { deviceId: 'dev1', battery: p.battery, charging: p.charging } };
      }
      if (p.action === 'touch') {
        return { t: 'evt', n: 'touch', d: { deviceId: 'dev1' } };
      }
      return { t: 'evt', n: 'imu', d: { deviceId: 'dev1', action: p.action } };
    });
    expect(mapped).toEqual(fixture.expectedAppFrames); // 映射表回归锁（§1.5）

    let seq = 0;
    for (const frame of mapped) {
      await inject(frame.n, ++seq, frame.d);
    }

    // 真实序列终态：最后一次 device_state（battery 76, charging true）+ 真实互动流水
    const texts = hostTexts(root);
    expect(texts).toContain('76%');
    expect(texts).toContain('充电中');
    const items = feed();
    const kinds = items.map((i) => i.kind);
    expect(kinds).toEqual(['touch', 'imu', 'imu', 'touch', 'touch']); // 最新在上（真实时序）
    // 2026-11-07 拍板：事件条单条呈现最新一条 touch（历史措辞经上方 kinds/feed 断言）
    expect(texts).toContain('被轻触了一下');
    expect(texts).not.toContain('被拿了起来');
    expect(texts).not.toContain('被摇晃了一下');
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});
