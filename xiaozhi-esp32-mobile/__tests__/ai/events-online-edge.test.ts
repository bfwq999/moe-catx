/**
 * ai 域在线沿收集器单测（owner 20261111_device-switch-online，tasks.md T17；spec.md F-10 / AC-28~AC-30 / INV-5）。
 * 覆盖：
 *  AC-28 在线沿（首次 true / false→true 两形态各一例）各恰触发 1 次聚合取值、成功后 reachable=true 四值回填；
 *  AC-29 失败态（SERVER_ERROR）保持只读、四值不变、不重试不轮询，下一在线沿再触发恰 1 次；
 *  AC-30 静态扫描 ai 域零定时器/零轮询 + ai 消费路径 device 分区写入数 0 + reachable 不得由在线事实直接置真
 *        + online:false 与非 state 帧不触发。
 * 帧注入手法：经 startAiOnlineRecoverCollector 的 subscribe 缝捕获监听器直注已解码帧
 * （机制层归属过滤不在本单测面，真装配链路由 MoeCatAiOnlineRecoverIT 承接）；GET 计数沿
 * events.test.ts 的 sim 通道手法（机制本体真实，仅最外层网络缝用 sim）。
 */
import * as fs from 'fs';
import * as path from 'path';
import {
  startAiOnlineRecoverCollector,
  __resetAiEventsForTest,
} from '../../src/moecat/ai/events';
import { registerAiSlice, AI_SLICE_ID, type AiSettingsState } from '../../src/moecat/ai/state';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetCommForTest, installChannel } from '../../src/moecat/comm/comm';
import { createSimChannel, registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { CommChannel, MoeCatComm, MoeCatResponse, PushFrame } from '../../src/moecat/comm/types';

type Spec = { method: string; path: string; body?: unknown };

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

/** 安装 sim 通道并按 handler 回包（记录全部上行请求形状；不真连网络），同 events.test.ts 手法 */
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
 * 注入的帧 = 机制层已解码、已过归属过滤的形态（本域收到即当前默认设备帧，20261111 冻结口径）。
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
  startAiOnlineRecoverCollector(commStub);
  if (!listener) {
    throw new Error('在线沿收集器未订阅（实现缺失或装配缝断裂）');
  }
  return listener;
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
  __resetAiEventsForTest(); // 复位忽略计数 + 在线沿「上一已知值」记忆
  registerAiSlice();
});

afterEach(() => {
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
});

describe('20261111_device-switch-online events online-edge collector', () => {
  test('AC-28 online edge (first true, and false→true) each fires exactly one aggregate GET; success backfills four values and reachable true', async () => {
    const { specs } = installChannelWith(() => AGGREGATE_OK);
    const fire = captureCollectorListener();

    // 形态一：首次 true（尚无上一已知值）→ 恰发 1 次聚合取值
    fire(stateFrame(1, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(1);
    // 成功后 reachable=true + 四值回填（dialect 不在聚合载荷，INV-6②）
    expect(readAi()).toEqual({
      volume: 60,
      brightness: 100,
      rgb: { r: 255, g: 120, b: 255 },
      dialect: undefined,
      reachable: true,
    });

    // 同一在线沿重复 true 只触发 1 次（F-10 并发与幂等）
    fire(stateFrame(2, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(1);

    // 形态二：false→true 沿（先下线——不触发、只记已知值——再上线恰 +1 次）
    fire(stateFrame(3, { deviceId: 'dev1', online: false }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(1);
    fire(stateFrame(4, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(2);
  });

  test('AC-29 failed auto refetch (SERVER_ERROR) keeps reachable false and the four values, sends no second request; next edge fires exactly one more', async () => {
    // 先经在线沿成功回填一次（四值有值，「四值不变」断言才有意义）
    let respond: MoeCatResponse = AGGREGATE_OK;
    const { specs } = installChannelWith(() => respond);
    const fire = captureCollectorListener();
    fire(stateFrame(1, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(readAi().reachable).toBe(true);
    expect(aggregateGets(specs)).toHaveLength(1);

    // 应答改 SERVER_ERROR：新在线沿（先下线再上线）→ 恰发 1 次且失败
    respond = { ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' };
    fire(stateFrame(2, { deviceId: 'dev1', online: false })); // 下线帧不触发
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(1);
    fire(stateFrame(3, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(2);
    // reachable 只由取值成功与否驱动 → false；四值保持上一次回填值（不造值不清值）
    expect(readAi().reachable).toBe(false);
    expect(readAi().volume).toBe(60);
    expect(readAi().brightness).toBe(100);
    expect(readAi().rgb).toEqual({ r: 255, g: 120, b: 255 });

    // 不重试不轮询：再等一个合并窗口请求数不增
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(2);

    // 下一在线沿：再发恰 1 次（不排队不补发）
    fire(stateFrame(4, { deviceId: 'dev1', online: false }));
    await flushRequests();
    fire(stateFrame(5, { deviceId: 'dev1', online: true }));
    await flushRequests();
    expect(aggregateGets(specs)).toHaveLength(3);
  });

  test('AC-30 zero timers/polling static scan + zero device-partition writes from the ai path + reachable not driven by the online fact + non-trigger frames', async () => {
    // ① 静态扫描：src/moecat/ai 全域（含登记模块 events/index/state）零定时器 / 零轮询命中（注释剔除）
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

    // ② reachable 不得由在线事实直接置真（AC-30）：应答永挂起（取值未成功）时在线沿后 reachable 仍 false
    const { specs } = installChannelWith(() => new Promise<MoeCatResponse>(() => {}));
    const writeSpy = jest.spyOn(store, 'write');
    const fire = captureCollectorListener();

    fire(stateFrame(1, { deviceId: 'dev1', online: true })); // 在线沿 → 恰 1 次取值（应答挂起）
    fire(stateFrame(2, { deviceId: 'dev1', online: false })); // online:false 不触发
    fire(stateFrame(3, { deviceId: 'dev1', battery: 85 })); // 未携带 online 的 state 帧不触发
    fire({ t: 'evt', n: 'imu', s: 4, d: { deviceId: 'dev1', action: 'picked' } }); // 非 state 帧不触发
    fire({ t: 'evt', n: 'touch', s: 5, d: { deviceId: 'dev1' } });
    await flushRequests();

    expect(aggregateGets(specs)).toHaveLength(1); // 恰 1 次取值（其余四帧零请求）
    expect(readAi().reachable).toBe(false); // 取值未成功 → reachable 保持 false（在线事实不置真）

    // ③ ai 消费路径 device 分区写入数 0：本单测帧直注收集器（不经机制层），
    //    全程对 'device' 分区的写调用必须为 0（INV-5 只读消费；aiSettings 回填另走唯一写入口）
    const deviceWrites = writeSpy.mock.calls.filter((call) => call[0] === 'device');
    expect(deviceWrites).toEqual([]);
    writeSpy.mockRestore();
  });
});
