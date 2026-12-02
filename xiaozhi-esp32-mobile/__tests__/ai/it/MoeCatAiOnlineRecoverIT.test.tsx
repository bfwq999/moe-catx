/**
 * T19 / IT-10 (MoeCatAiOnlineRecoverIT)：设备上线沿 → AI 页自动重取 → 只读恢复
 * （owner 20261111_device-switch-online，integration-test.md IP-10；spec.md F-10 / AC-28~AC-30）。
 * 装配同构（IP-10 装配链档声明）：真渲染 MoeCatApp 装配链（Store → Comm(sim) → Navigator）+
 * 真实 AIScreen 常驻挂载（同一次挂载内不切走不重挂，断言「设备后上线而页面不动」场景）；
 * devices 镜像装配 currentId=默认设备（assembleDevicesMirror——机制层 state 帧归属过滤真源）；
 * 帧一律经真实推送通道注入（sim push handle，机制层解码/登记校验/归属过滤/device 分区写入/派发全真实，
 * 不由测试直写分区喂值）；网络桩仅计数（registerSimResponder 记录上行形状），不伪造分区写入。
 * 断言 4 组：① AC-28 上线沿（首次 true / false→true）各恰 1 次重取、成功后三控件恢复可编辑与不透明度；
 * ② AC-29 失败态保持只读、四值不变、无第二次请求，下一沿再恰 1 次；③ AC-30 静态扫描零定时器/零轮询 +
 * ai 消费路径 device 分区写入数 0；④ F-10 并发口径：在线沿与 Tab 聚焦重取同键合并窗口内不放大请求数、
 * 终值以最后一次成功应答为准。
 */
import { assembleAi } from '../../../src/moecat/ai/index';
import { __resetAiEventsForTest } from '../../../src/moecat/ai/events';
import { assembleHome } from '../../../src/moecat/home/assemble';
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
import * as fs from 'fs';
import * as path from 'path';

type Spec = { method: string; path: string; body?: unknown };

/** 台账镜像当前默认设备 id（帧 deviceId 与之对齐才过机制层归属过滤） */
const DEVICE_ID = 'dev1';

/** 缺省成功应答三值（滑块显示 50%，氛围灯均值反算 39%） */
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

/** 经真实推送通道注入一帧（解码/登记校验/归属过滤/分区写入/监听器派发全真实） */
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

/** 同一次挂载内真点击另一底部导航入口（AI 屏保持挂载，回切触发 useFocusEffect 聚焦重取） */
async function pressTab(root: any, label: string): Promise<void> {
  const tab = root.root.find(
    (n: any) => n.props?.accessibilityLabel === label && typeof n.props?.onPress === 'function',
  );
  await act(async () => {
    tab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
}

function queryByTestId(root: any, testId: string): any {
  return root.root.findAll((n: any) => n.props?.testID === testId)[0] ?? null;
}

/** testID 节点 props 合并视图（复合实例与宿主实例各持部分转发 props，沿 MoeCatAiScreenIT 手法） */
function byTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return Object.assign({}, ...nodes.map((n: any) => n.props));
}

function firstByTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return nodes[0];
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

/** 只读视觉断言：合并 testID 节点的 style（数组形态）取 opacity（沿 MoeCatAiScreenIT 手法） */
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

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  // 生产登记行恢复（state/imu/touch 归属 moecat-home 装配，同 MoeCatDeviceSliceOwnershipIT 先例）：
  // __resetEventsForTest 清空登记表后，state 帧未登记即整帧丢弃——须经登记行 owner 的生产装配入口重挂
  assembleHome();
  assembleAi(); // 复位后重装 ai 域（分区注册 + 在线沿收集器订阅，生产同一装配入口）
  __resetAiEventsForTest(); // 在线沿「上一已知值」模块级记忆复位（跨用例隔离）
  registerLanguageSlice('20261102_moecat-ai'); // 生产同一装配入口（IP-6 装配同构先例）
  setLanguage('zh');
  push = installSimChannel(); // sim 装配 + 真实推送注入句柄（帧只经此进入机制层）
  assembleDevicesMirror(DEVICE_ID); // devices 镜像装配 currentId=默认设备（归属过滤真源）
  sentSpecs = [];
  setResponder((spec) => {
    // 语言清单端点（20261121 T49）：进屏拉取，返回两语言清单供语言卡渲染
    if (spec.method === 'GET' && spec.path === '/xiaozhi/ai/languages') {
      return { ok: true, data: { languages: [{ id: 'zh', name: '中文', icon: 'language-zh' }, { id: 'en', name: 'English', icon: 'language-en' }] } };
    }
    return spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true };
  });
});

afterEach(() => {
  jest.useRealTimers();
  unmountAllTrees();
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-10 MoeCatAiOnlineRecoverIT · 设备上线沿 → AI 页自动重取 → 只读恢复', () => {
  // 断言①（AC-28）：常驻 AI 页注入在线沿（首次 true 与 false→true 两形态各一例）→ 恰 1 次重取 + 可编辑恢复
  test('IP-10① AC-28 persistent AI tab: first-true and false→true online edges each fire exactly one refetch and restore editing', async () => {
    // 起始应答失败：进屏聚合取值失败 → 只读现场（设备离线，页面常驻不重聚焦）；
    // 语言清单端点不受影响（清单独立于聚合可达性，进屏拉取一次）
    setResponder((spec) => {
      if (spec.method === 'GET' && spec.path === '/xiaozhi/ai/languages') {
        return { ok: true, data: { languages: [{ id: 'zh', name: '中文', icon: 'language-zh' }, { id: 'en', name: 'English', icon: 'language-en' }] } };
      }
      return { ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' };
    });
    const root = await mountOnAiTab();
    await flushRequests();
    expect(aggregateGetCount()).toBe(1);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');

    // 应答转成功；设备上线（首次 true 沿）→ 页面不动，自动重取恰 1 次
    setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
    await inject('state', 1, { deviceId: DEVICE_ID, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2); // 恰 +1（无聚焦重取、无轮询参与）
    // 三控件恢复可编辑 + 不透明度恢复 + 数值回填（渲染树断言，沿 MoeCatAiScreenIT 只读视觉反推手法）
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    expect(byTestId(root, 'ai-slider-brightness').accessibilityState?.disabled).toBe(false);
    expect(byTestId(root, 'ai-language-zh').accessibilityState?.disabled).toBe(false);
    expect(opacityOf(root, 'ai-slider-volume')).toBeUndefined();
    expect(opacityOf(root, 'ai-slider-brightness')).toBeUndefined();
    expect(opacityOf(root, 'ai-language-cards')).toBeUndefined();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');
    expect(readAi().reachable).toBe(true);

    // 同一在线沿重复 true 只触发 1 次（F-10 并发与幂等）
    await inject('state', 2, { deviceId: DEVICE_ID, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);

    // false→true 形态：下线帧不触发、只记已知值；再上线恰 +1 次
    await inject('state', 3, { deviceId: DEVICE_ID, online: false });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);
    await inject('state', 4, { deviceId: DEVICE_ID, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(3);
  });

  // 断言②（AC-29）：自动重取遇 SERVER_ERROR → 只读保持、四值不变、无第二次请求；下一沿再恰 1 次
  test('IP-10② AC-29 SERVER_ERROR on the auto refetch keeps read-only and the four values, sends no second request; the next edge fires exactly one more', async () => {
    // 先成功回填（四值有值，「四值不变」断言才有意义）
    const root = await mountOnAiTab();
    await flushRequests();
    expect(aggregateGetCount()).toBe(1);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');

    // 应答改 SERVER_ERROR；在线沿（先下线再上线构造新沿）→ 恰 1 次重取且失败
    setResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    await inject('state', 1, { deviceId: DEVICE_ID, online: false }); // 下线帧不触发
    await flushRequests();
    expect(aggregateGetCount()).toBe(1);
    await inject('state', 2, { deviceId: DEVICE_ID, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);
    // reachable 只由取值成功与否驱动 → false；四值保持上一次回填值（不清值不造值）+ 只读视觉回归
    expect(readAi().reachable).toBe(false);
    expect(readAi()).toMatchObject({ volume: 50, brightness: 50, rgb: { r: 100, g: 100, b: 100 } });
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');

    // 不重试不轮询：再等一个合并窗口请求数不增
    await flushRequests();
    expect(aggregateGetCount()).toBe(2);

    // 下一在线沿：再发恰 1 次（不排队不补发）
    await inject('state', 3, { deviceId: DEVICE_ID, online: false });
    await flushRequests();
    await inject('state', 4, { deviceId: DEVICE_ID, online: true });
    await flushRequests();
    expect(aggregateGetCount()).toBe(3);
  });

  // 断言③（AC-30）：静态扫描 ai 域零定时器/零轮询 + ai 消费路径 device 分区写入数 0
  test('IP-10③ AC-30 static scan zero timers/polling and zero device-partition writes from the ai consumption path', async () => {
    // ① 静态扫描：src/moecat/ai 全域（含登记模块）零 setInterval/setTimeout/poll 命中（注释剔除）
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
        .replace(/\/\*[\s\S]*?\*\//g, '')
        .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
      const hits = text.match(/setInterval|setTimeout|poll/g) ?? [];
      expect({ file: path.relative(process.cwd(), file), hits }).toEqual({
        file: path.relative(process.cwd(), file),
        hits: [],
      });
    }

    // ② device 分区写入数 0（ai 消费路径）：spy store.write——机制层对每条被接纳 state 帧恰写 1 次
    //    'device' 分区（归属过滤真源写入），AI 消费路径必须零追加；回填只写 aiSettings（唯一写入口）
    const writeSpy = jest.spyOn(store, 'write');
    const root = await mountOnAiTab();
    await flushRequests();
    writeSpy.mockClear();

    await inject('state', 1, { deviceId: DEVICE_ID, online: true }); // 首次 true 沿 → 重取
    await flushRequests();
    await inject('state', 2, { deviceId: DEVICE_ID, online: false }); // 下线帧不触发
    await flushRequests();
    await inject('state', 3, { deviceId: DEVICE_ID, online: true }); // false→true 沿 → 重取
    await flushRequests();

    expect(aggregateGetCount()).toBe(3); // 挂载取值 1 + 两个在线沿各 1（页面常驻，无轮询参与）
    const deviceWrites = writeSpy.mock.calls.filter((call) => call[0] === 'device');
    // AC-104（20261112_device-switch-reset）：镜像 currentId 变化即写入复位 patch（事实字段全集
    // 显式 undefined）——device 写入 = 注入的 3 条 state 帧 + 1 次复位对账，全部来自机制层 comm，
    // ai 消费路径零写入不变。复位 patch 结构化识别：恰 5 个事实字段键且值全 undefined。
    const isResetPatch = (patch: unknown): boolean => {
      const FACT_FIELDS = ['online', 'battery', 'charging', 'mood', 'bound'];
      const p = patch as Record<string, unknown>;
      return Array.isArray(Object.keys(p)) && Object.keys(p).length === FACT_FIELDS.length && FACT_FIELDS.every((k) => p[k] === undefined);
    };
    expect(deviceWrites).toHaveLength(4); // 3 帧写入 + 1 次复位对账（AC-104 机制写入）
    expect(deviceWrites.filter((call) => isResetPatch(call[1]))).toHaveLength(1); // 恰 1 次复位
    expect(deviceWrites.filter((call) => !isResetPatch(call[1]))).toHaveLength(3); // 恰 = 注入的 state 帧数
    expect(readAi().reachable).toBe(true); // 恢复来自聚合取值成功（AC-30 口径）
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    writeSpy.mockRestore();
  });

  // 断言④（F-10 并发口径）：在线沿期间另触发一次 Tab 聚焦重取 → 同键合并窗口内不放大请求数、末次成功应答为准
  test('IP-10④ F-10 concurrency: focus refetch during an online edge stays within the merge window and the last successful response wins', async () => {
    // 起始失败 → 只读现场
    setResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    const root = await mountOnAiTab();
    await flushRequests();
    const baseline = aggregateGetCount();
    expect(baseline).toBe(1);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);

    // 应答转成功；上线沿触发重取（同键第 1 个调用开窗）后、120ms 窗口内切走再切回 AI（聚焦重取，同键第 2 调用）
    setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
    await inject('state', 1, { deviceId: DEVICE_ID, online: true });
    await pressTab(root, '底部导航-首页');
    await pressTab(root, '底部导航-AI');
    await flushRequests();

    // 合并窗口自然合并（1 次发出）或先后各 1 次（2 次）——绝不放大到 3 次以上
    const gets = aggregateGetCount() - baseline;
    expect(gets).toBeLessThanOrEqual(2);
    // 终值以最后一次成功应答为准：可编辑恢复 + 设备真值回填
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    expect(opacityOf(root, 'ai-slider-volume')).toBeUndefined();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');
    expect(readAi().reachable).toBe(true);
  });
});
