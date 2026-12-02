/**
 * ai 域设备切换复位与逐设备在线沿单测（owner 20261115_ai-switch-recover，tasks.md T17）。
 * 覆盖（spec.md F-10 / AC-31~AC-33 / INV-3 / INV-5，20261115 冻结口径）：
 *  AC-31 镜像 currentId 变化 → aiSettings 整分区复位初始态（四值 undefined + reachable=false），
 *        复位零上行、不冒充旧设备值；A→B→C 链式切换逐次复位。
 *  AC-32 在线沿记忆按设备隔离：A 的记忆不抑制 B 首帧触发、B 首帧恰发 1 次 GET、
 *        同设备重复 online:true 不重复触发。
 *  AC-33 的「回放帧经监听器可见」依赖 comm 机制层派发（moecat-app AC-107），
 *        ai 域消费行为与普通在线沿同构——由 IT-11 真装配竞态编排承接，本单测不重复。
 *  AC-30 回归：ai 域零定时器/零轮询静态扫描仍 0；切换复位不写 device 分区。
 * 手法：devices 镜像按 moecat-device 形状注册、经 store 写入口切换（语义同 applyServerList）；
 * ai 域经 assembleAi() 真装配（复位订阅 + 收集器）；GET 计数沿 events-online-edge.test.ts 的
 * sim 通道手法（机制本体真实，仅最外层网络缝用 sim）；帧注入经收集器 subscribe 缝直注
 * （机制层归属过滤不在本单测面，真装配链路由 MoeCatAiSwitchRecoverIT 承接）。
 */
import * as fs from 'fs';
import * as path from 'path';
import { assembleAi, __resetAiDomainForTest } from '../../src/moecat/ai/index';
import { registerAiSlice, AI_SLICE_ID, type AiSettingsState } from '../../src/moecat/ai/state';
import { applyAiResponse, startAiOnlineRecoverCollector, __resetAiEventsForTest } from '../../src/moecat/ai/events';
import { store, registerSlice, __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetCommForTest, installChannel } from '../../src/moecat/comm/comm';
import { createSimChannel, registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { CommChannel, MoeCatComm, MoeCatResponse, PushFrame } from '../../src/moecat/comm/types';

type Spec = { method: string; path: string; body?: unknown };

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

/** 安装 sim 通道并按 handler 回包（记录全部上行请求形状；不真连网络） */
function installChannelWith(handler: (spec: Spec) => MoeCatResponse | Promise<MoeCatResponse>): { specs: Spec[] } {
  const specs: Spec[] = [];
  const channel: CommChannel = createSimChannel({});
  installChannel(channel);
  registerSimResponder((spec) => {
    specs.push({ method: spec.method, path: spec.path, body: spec.body });
    return handler(spec);
  });
  return { specs };
}

/**
 * 经收集器 subscribe 缝捕获帧监听器（comm 桩只承接订阅；GET 仍走真实 comm.request → sim 通道）。
 * 注入的帧 = 机制层已解码、已过归属过滤的形态（本域收到即当前默认设备帧）。
 */
function captureCollectorListener(): (frame: PushFrame) => void {
  let listener: ((frame: PushFrame) => void) | null = null;
  const commStub: MoeCatComm = {
    request: (() => Promise.resolve({ ok: false, code: 'SERVER_ERROR' })) as MoeCatComm['request'],
    subscribe: (l) => {
      listener = l;
      return () => {
        listener = null;
      };
    },
    getCounters: () => ({ sent: 0, ignoredFrames: 0, requestFailed: 0 }),
  };
  // 直接重挂一台收集器到桩上（assembleAi 挂的是真实 comm，帧注入互不干扰）
  startAiOnlineRecoverCollector(commStub);
  if (!listener) {
    throw new Error('在线沿收集器未订阅（实现缺失或装配缝断裂）');
  }
  return listener;
}

/** 注册 devices 台账镜像分区（形状同 moecat-device registerDevicesSlice：list + currentId） */
function registerDevicesMirror(): void {
  registerSlice({
    id: 'devices',
    initial: { list: [], currentId: null },
    owner: 'moecat-device',
  });
}

/** 落镜像（语义同 applyServerList：list/currentId 一体化，currentId = isDefault 项） */
function setCurrentDevice(id: string | null): void {
  if (id === null) {
    store.write('devices', { list: [], currentId: null });
    return;
  }
  store.write('devices', {
    list: [{ id, name: `设备-${id}`, isDefault: true, status: 'online' as const }],
    currentId: id,
  });
}

/** 构造一条机制层出站形态的 state 帧（t/n/s 键名沿 DEC-9 帧契约） */
function stateFrame(s: number, d: Record<string, unknown>): PushFrame {
  return { t: 'evt', n: 'state', s, d };
}

/** 等待跨过 120ms 合并窗口排空请求与应答链（真实计时器） */
async function flushRequests(): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, 150));
}

function aggregateGets(specs: Spec[]): Spec[] {
  return specs.filter((s) => s.path === '/xiaozhi/ai/settings');
}

const AGGREGATE_OK: MoeCatResponse = {
  ok: true,
  data: { volume: 60, brightness: 100, rgb: { r: 255, g: 120, b: 255 } },
};

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  __resetAiEventsForTest();
  __resetAiDomainForTest(); // 复位切换复位订阅基准（lastResetDeviceId + 退订）
  registerDevicesMirror();
  registerAiSlice();
  installChannelWith(() => AGGREGATE_OK);
  assembleAi(); // 真装配：复位订阅（首次回调只对齐基准不复位）+ 收集器
});

afterEach(() => {
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
});

describe('20261115_ai-switch-recover device-switch reset', () => {
  test('AC-31 mirror currentId A→B resets aiSettings to initial (four values undefined + reachable false), zero upstream, old values never impersonate the new device', async () => {
    const { specs } = installChannelWith(() => AGGREGATE_OK);

    // 设 A 为默认并经聚合取值回填（reachable=true + 三值）
    setCurrentDevice('dev-A');
    await flushRequests();
    applyAiResponse(AGGREGATE_OK.data);
    expect(readAi().reachable).toBe(true);
    expect(readAi().volume).toBe(60);
    const getsBefore = aggregateGets(specs).length;

    // 切换 A → B（镜像写入口，仅 currentId 变化；复位回调经 store 订阅通知，同 tick 批量 flush）
    setCurrentDevice('dev-B');
    await flushRequests();

    // 整分区复位为初始态（四值 undefined + reachable=false；旧设备值不得冒充新设备状态）
    expect(readAi()).toEqual({
      volume: undefined,
      brightness: undefined,
      rgb: undefined,
      dialect: undefined,
      reachable: false,
    });
    // 复位动作本身零上行（GET 数不增）；B 的取值只能由后续在线沿 / 聚焦重取获得
    expect(aggregateGets(specs)).toHaveLength(getsBefore);

    // B 在线沿到达 → 恰发 1 次取值、成功后恢复可编辑（复位不吞沿、恢复路径完好）
    const fire = captureCollectorListener();
    fire(stateFrame(1, { deviceId: 'dev-B', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(getsBefore + 1);
    expect(readAi().reachable).toBe(true);
  });

  test('AC-31 chained switches A→B→C reset each time; same-device mirror refresh does not reset', async () => {
    setCurrentDevice('dev-A');
    await flushRequests();
    applyAiResponse({ volume: 30, brightness: 40, rgb: { r: 1, g: 2, b: 3 } });
    expect(readAi().volume).toBe(30);

    // A → B：复位
    setCurrentDevice('dev-B');
    await flushRequests();
    expect(readAi()).toEqual({
      volume: undefined,
      brightness: undefined,
      rgb: undefined,
      dialect: undefined,
      reachable: false,
    });

    // B 取值回填后再切 C：再次复位
    applyAiResponse({ volume: 70, brightness: 80, rgb: { r: 4, g: 5, b: 6 } });
    setCurrentDevice('dev-C');
    await flushRequests();
    expect(readAi()).toEqual({
      volume: undefined,
      brightness: undefined,
      rgb: undefined,
      dialect: undefined,
      reachable: false,
    });

    // 同设备镜像刷新（currentId 不变）：不复位（分区保持）
    applyAiResponse({ volume: 10, brightness: 20, rgb: { r: 7, g: 8, b: 9 } });
    setCurrentDevice('dev-C');
    await flushRequests();
    expect(readAi().volume).toBe(10);
  });

  test('AC-30 regression: reset never writes the device partition (INV-5 read-only face unchanged)', async () => {
    setCurrentDevice('dev-A');
    await flushRequests();
    applyAiResponse(AGGREGATE_OK.data);

    const writeSpy = jest.spyOn(store, 'write');
    setCurrentDevice('dev-B');
    await flushRequests();
    // 切换触发一次镜像变化：comm 机制层 AC-104 复位本身合法写一次 device 分区（事实字段清除）；
    // INV-5 不变量 = ai 域不额外写 device——故断言恰 1 次且 patch 形状为纯复位（多出即 ai 域越界写）。
    const deviceWrites = writeSpy.mock.calls.filter((call) => call[0] === 'device');
    expect(deviceWrites).toHaveLength(1);
    expect(deviceWrites[0][1]).toEqual({
      battery: undefined,
      bound: undefined,
      charging: undefined,
      mood: undefined,
      online: undefined,
    });
    writeSpy.mockRestore();
  });
});

describe('20261115_ai-switch-recover per-device online edge (AC-32)', () => {
  test('AC-32 per-device edge memory: A memory does not suppress B first true; repeated same-device true does not refire; false→true refires', async () => {
    const { specs } = installChannelWith(() => AGGREGATE_OK);
    const fire = captureCollectorListener();

    // A（dev-A）在线沿 → 恰 1 次（该设备无在先记忆）
    fire(stateFrame(1, { deviceId: 'dev-A', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(1);

    // 切到 B（dev-B）后 B 首帧 online:true：A 的记忆（true）不得抑制 B → 恰发 1 次
    fire(stateFrame(2, { deviceId: 'dev-B', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(2);

    // 同设备重复 online:true：不重复触发（逐设备幂等）
    fire(stateFrame(3, { deviceId: 'dev-B', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(2);

    // A 的沿记忆与 B 互不影响：A false→true 仍触发
    fire(stateFrame(4, { deviceId: 'dev-A', online: false }));
    await flushRequests();
    fire(stateFrame(5, { deviceId: 'dev-A', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(3);

    // 缺 deviceId 的 state 帧不触发也不记忆（无法归属到设备）
    fire(stateFrame(6, { online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(3);
  });
});

describe('20261115_ai-switch-recover static scan regression (AC-30)', () => {
  test('AC-30 zero timers/polling across src/moecat/ai (incl. new reset subscription)', () => {
    const aiDir = path.resolve(process.cwd(), 'src/moecat/ai');
    const files: string[] = [];
    const walk = (dir: string): void => {
      for (const name of fs.readdirSync(dir)) {
        const full = path.join(dir, name);
        if (fs.statSync(full).isDirectory()) {
          walk(full);
        } else if (/\.tsx?$/.test(name)) {
          files.push(full);
        }
      }
    };
    walk(aiDir);
    expect(files.length).toBeGreaterThan(0);
    for (const file of files) {
      const text = fs
        .readFileSync(file, 'utf8')
        .replace(/\/\*[\s\S]*?\*\//g, '') // 块注释
        .replace(/(^|[^:])\/\/[^\n]*/g, '$1'); // 行注释（不误伤 URL 协议冒号）
      const hits = text.match(/setInterval|setTimeout|poll/g) ?? [];
      expect({ file: path.relative(process.cwd(), file), hits }).toEqual({
        file: path.relative(process.cwd(), file),
        hits: [],
      });
    }
  });
});
