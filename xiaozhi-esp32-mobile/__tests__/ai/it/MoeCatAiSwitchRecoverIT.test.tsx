/**
 * T19 / IT-11 (MoeCatAiSwitchRecoverIT)：设备切换 → AI 分区复位 → 逐设备在线沿 → 自动重取恢复
 * （owner 20261115_ai-switch-recover，integration-test.md IP-11；spec.md F-10 / AC-31~AC-33）。
 * 装配同构（IP-11 装配链档声明）：真渲染 MoeCatApp 装配链（Store → Comm(sim) → Navigator）+
 * 真实 AIScreen 常驻挂载；devices 镜像经 assembleDevicesMirror 装配、切换一律经业务真实写入口
 * applyServerList（moecat-device/store.ts——不得测试直写分区）；帧一律经真实推送通道注入
 * （sim push handle，机制层解码/登记校验/归属过滤/竞态暂存/回放派发/device 分区写入全真实）；
 * 网络桩仅计数（registerSimResponder 记录上行形状），不伪造分区写入。
 * 断言 5 组：① AC-31 切换即复位（B 帧未到即整分区初始态 + 只读视觉 + 零上行、旧值不冒充）+
 * B 在线沿恰 1 次重取恢复可编辑；② AC-32 逐设备沿隔离（A 记忆不抑制 B 首帧、同设备重复不重触发）；
 * ③ AC-33 回放可见（B 快照先于镜像更新到达被暂存 → 回放派发 → AI 收集器消费触发恰 1 次取值，
 * 全程 B 无第二次推送）；④ AC-32 幂等（重复 online:true 不重复触发，并入②）；⑤ A/B 沿互不影响
 * （并入②的 false→true 变体）。
 */
import { assembleAi, __resetAiDomainForTest } from '../../../src/moecat/ai/index';
import { __resetAiEventsForTest } from '../../../src/moecat/ai/events';
import { assembleHome } from '../../../src/moecat/home/assemble';
import { applyServerList } from '../../../src/moecat/device/store';
import { AI_SLICE_ID, type AiSettingsState } from '../../../src/moecat/ai/state';
import { tokens } from '../../../src/moecat/theme/tokens';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { store } from '../../../src/moecat/store/store';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import type { SimPushHandle } from '../../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../../src/moecat/comm/types';
import { assembleDevicesMirror } from '../../../__tests__/helpers/test-utils';
import {
  act,
  installSimChannel,
  mountApp,
  resetAllRegistries,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';

type Spec = { method: string; path: string; body?: unknown };

/** 初始默认设备 A（帧 deviceId 与镜像 currentId 对齐才过机制层归属过滤） */
const DEVICE_A = 'dev1';
/** 切换目标设备 B */
const DEVICE_B = 'dev2';

/** 缺省成功应答三值 */
const BASE_AGGREGATE = { volume: 50, brightness: 50, rgb: { r: 100, g: 100, b: 100 } };

let push: SimPushHandle;
let sentSpecs: Spec[] = [];

/** 注册回环应答器（记录全部上行请求形状 + 按 handler 回包；网络桩仅计数） */
function setResponder(handler: (spec: Spec) => MoeCatResponse | Promise<MoeCatResponse>): void {
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return handler(spec);
  });
}

/** AI 聚合取值请求计数（GET /xiaozhi/ai/settings；挂载期设备台账 GET /xiaozhi/device/list 不计） */
function aggregateGetCount(): number {
  return sentSpecs.filter((s) => s.path === '/xiaozhi/ai/settings').length;
}

/** 等待机制层防抖合并窗口（120ms）流出请求并回落应答 */
async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

/** 等待 devices 镜像写入的订阅通知 flush（同 tick 批量，AC-27） */
async function flushMirror(): Promise<void> {
  await act(async () => {
    await Promise.resolve();
  });
}

/** 经真实推送通道注入一帧（解码/登记校验/归属过滤/竞态暂存/回放派发/分区写入/派发全真实） */
async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** 冷启动并切至 AI Tab（真点击底部导航条目；AIScreen 经 nav 注册表真实挂载，此后常驻不重挂） */
async function mountOnAiTab(): Promise<any> {
  const root = await mountApp();
  const aiTab = root.root.find(
    (n: any) => n.props?.accessibilityLabel === '底部导航-AI' && typeof n.props?.onPress === 'function',
  );
  await act(async () => {
    aiTab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
  return root;
}

function firstByTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return nodes[0];
}

/** testID 节点 props 合并视图（复合实例与宿主实例各持部分转发 props，沿 MoeCatAiScreenIT 手法） */
function byTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return Object.assign({}, ...nodes.map((n: any) => n.props));
}

/** 节点子树全部文本（实例树游走；滑块值文本断言用） */
function textOfNode(node: any): string {
  const texts: string[] = [];
  const walk = (n: any): void => {
    if (n == null) return;
    if (typeof n === 'string' || typeof n === 'number') {
      texts.push(String(n));
      return;
    }
    for (const child of n.children ?? []) {
      walk(child);
    }
  };
  walk(node);
  return texts.join('');
}

function sliderValueText(root: any, testId: string): string {
  return textOfNode(firstByTestId(root, `${testId}-value`));
}

/** 只读视觉断言：合并 testID 节点的 style（数组形态）取 opacity */
function opacityOf(root: any, testId: string): number | undefined {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  for (const node of nodes) {
    const style = node.props?.style;
    const list = Array.isArray(style) ? style : [style];
    for (const item of list) {
      if (item && typeof item.opacity === 'number') {
        return item.opacity;
      }
    }
  }
  return undefined;
}

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

/** AC-31 复位后分区应等于初始态（四值 undefined + reachable false） */
const INITIAL_AI: AiSettingsState = {
  volume: undefined,
  brightness: undefined,
  rgb: undefined,
  dialect: undefined,
  reachable: false,
};

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  // 生产登记行恢复（state/imu/touch 归属 moecat-home 装配，同 MoeCatDeviceSliceOwnershipIT 先例）
  assembleHome();
  // 注意顺序：devices 镜像先于 ai 域装配——复位订阅建立即对齐基准（currentId=dev-A），随后切换才触发复位；
  // __resetAiDomainForTest 先清空模块级订阅基准（resetAllRegistries 清 slices 后旧订阅作废，须重建）
  __resetAiDomainForTest();
  assembleDevicesMirror(DEVICE_A);
  assembleAi(); // 复位后重装 ai 域（分区注册 + 收集器 + 切换复位订阅，生产同一装配入口）
  __resetAiEventsForTest(); // 逐设备在线沿记忆复位（跨用例隔离）
  registerLanguageSlice('20261102_moecat-ai'); // 生产同一装配入口（IP-6 装配同构先例）
  setLanguage('zh');
  push = installSimChannel(); // sim 装配 + 真实推送注入句柄（帧只经此进入机制层）
  sentSpecs = [];
  setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
});

afterEach(() => {
  jest.useRealTimers();
  unmountAllTrees();
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-11 MoeCatAiSwitchRecoverIT · 设备切换 → AI 分区复位 → 逐设备在线沿 → 自动重取恢复', () => {
  // 断言①（AC-31）：切换即复位（B 帧未到）+ 复位零上行 + 旧值不冒充 + B 在线沿恰 1 次恢复
  test('IP-11① AC-31 switching A→B resets aiSettings to initial with read-only visuals and zero upstream before any B frame; then the B online edge refetches exactly once', async () => {
    // 起始应答失败：进屏聚合取值失败 → 只读现场；随后转成功（复位断言不受应答影响）
    setResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    const root = await mountOnAiTab();
    await flushRequests();
    expect(aggregateGetCount()).toBe(1);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);

    // 应答转成功；切换 A → B（applyServerList 真实写入口；B 的任何帧未到达）
    setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
    applyServerList([{ id: DEVICE_B, name: DEVICE_B, isDefault: true, status: 'online' }]);
    await flushMirror();

    // 整分区复位初始态（四值 undefined + reachable=false；A 的旧值不冒充 B 的状态）
    expect(readAi()).toEqual(INITIAL_AI);
    // 复位动作本身零上行（GET 计数不增）
    expect(aggregateGetCount()).toBe(1);
    // 屏级呈现：未知占位 + 只读视觉（复用既有只读令牌，零新增文案键）
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);

    // B 在线沿到达 → 恰发 1 次取值、成功后恢复可编辑与不透明度（复位不吞沿）
    await inject('state', 1, { deviceId: DEVICE_B, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);
    expect(readAi().reachable).toBe(true);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    expect(opacityOf(root, 'ai-slider-volume')).toBeUndefined();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');
  });

  // 断言②④⑤（AC-32）：逐设备沿隔离——A 在线沿（记忆 true）不抑制 B 首帧；同设备重复不重触发；A/B 沿互不影响
  test('IP-11② AC-32 per-device edge isolation: the A memory does not suppress the B first true; repeated B true does not refire; A/B edges are independent', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(aggregateGetCount()).toBe(1); // 挂载聚焦取值

    // A 在线沿 → 恰 +1（A 无在先记忆），A 沿记忆 = true
    await inject('state', 1, { deviceId: DEVICE_A, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);

    // 切换 A → B（真实写入口）：复位（分区初始态），旧 A 值不冒充
    applyServerList([{ id: DEVICE_B, name: DEVICE_B, isDefault: true, status: 'online' }]);
    await flushMirror();
    expect(readAi()).toEqual(INITIAL_AI);

    // B 首帧 online:true：A 的沿记忆（true）不得抑制 B → 恰 +1
    await inject('state', 2, { deviceId: DEVICE_B, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(3);
    expect(readAi().reachable).toBe(true);

    // 同设备重复 online:true：不重复触发（逐设备幂等，断言④）
    await inject('state', 3, { deviceId: DEVICE_B, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(3);

    // A 的沿记忆与 B 互不影响（断言⑤变体）：A false→true 仍触发（镜像 currentId 仍为 B，
    // A 帧被归属判定丢弃——此处验证的是收集器逐设备记忆的独立性，机制层过滤不回注）
    await inject('state', 4, { deviceId: DEVICE_A, online: false });
    await flushRequests();
    await inject('state', 5, { deviceId: DEVICE_B, online: false }); // B 下线帧：不触发只记忆
    await flushRequests();
    expect(aggregateGetCount()).toBe(3);
    await inject('state', 6, { deviceId: DEVICE_B, online: true }); // B false→true：恰 +1
    await flushRequests();
    expect(aggregateGetCount()).toBe(4);
    expect(root).toBeTruthy();
  });

  // 断言③（AC-33）：竞态回放可见——B 快照先于镜像更新到达被暂存 → 回放派发 → AI 收集器消费触发恰 1 次取值
  test('IP-11③ AC-33 the stashed B snapshot replayed after the mirror update reaches the collector and fires exactly one refetch with no second B push', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(aggregateGetCount()).toBe(1);

    // B 快照帧先到（currentId 仍 A → 归属判定丢弃 + 竞态暂存，机制层真实路径）
    await inject('state', 1, { deviceId: DEVICE_B, online: true, battery: 7 });
    await flushRequests();
    expect(aggregateGetCount()).toBe(1); // 被丢弃帧不触发取值（AI 收集器不可见——暂存前）
    expect((store.read('device') as Record<string, unknown>).battery).toBeUndefined();

    // 镜像切换 A → B（applyServerList 真实写入口）→ comm 复位 + 回放合入 + 补派发（AC-107）
    // → AI 收集器按正常帧到达路径消费：B 首帧 true 构成沿 → 恰 1 次聚合取值
    applyServerList([{ id: DEVICE_B, name: DEVICE_B, isDefault: true, status: 'online' }]);
    await flushMirror();
    await flushRequests();

    expect(aggregateGetCount()).toBe(2); // 恰 +1：全程 B 无第二次推送
    expect(readAi().reachable).toBe(true);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    expect(opacityOf(root, 'ai-slider-volume')).toBeUndefined();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');
    // 机制层回放合入断言（AC-105 既有口径）：device 分区呈 B 快照值
    expect((store.read('device') as Record<string, unknown>).battery).toBe(7);
  });
});
