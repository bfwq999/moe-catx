/**
 * T4 / IT-7 移动端侧 (MoeCatAiSettingsChainIT)：三端设置闭环（契约 fixture 驱动，integration-test.md IP-7）。
 * 装配同构：移动端侧全链真实——真渲染 MoeCatApp + nav/registry AI 行 + AIScreen 控件树 + 统一请求封装 +
 * 真实状态中心；仅网络缝用 sim responder 按 data-model.md TBL-4 载荷回包（服务端确认值口径）。
 * 契约 fixture（TBL-4 单点真源，值集与服务端侧 tests/test_ai_settings.py 同源）：路径 / body / data 形状逐项断言。
 * 每条路径走一次「控件事件 → request → 应答 → 回填 → 控件取值」闭环，断言请求体契约与三值一致（SC-1）。
 */
import { assembleAi } from '../../../src/moecat/ai/index';
import { AI_SLICE_ID, type AiSettingsState } from '../../../src/moecat/ai/state';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { store } from '../../../src/moecat/store/store';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../../src/moecat/comm/types';
import {
  act,
  installSimChannel,
  mountApp,
  resetAllRegistries,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';

type Spec = { method: string; path: string; body?: unknown };

/**
 * 契约 fixture（TBL-4）：聚合取值载荷 F-1、四 set 请求体 F-6 与确认值载荷 F-2~F-5。
 * 值集与设备工具回包格式（server-api.md API-2："60" / "100 (default)" / "10,20,30"）解析结果一致。
 */
const FIXTURE = {
  aggregate: { volume: 60, brightness: 100, rgb: { r: 255, g: 120, b: 255 } },
  volume: { request: { v: 66 }, confirm: { volume: 66 } },
  brightness: { request: { v: 77 }, confirm: { brightness: 77 } },
  rgb: { request: { v: 100 }, confirm: { rgb: { r: 255, g: 255, b: 255 } } },
  language: { request: { language: 'en' }, confirm: { language: 'en' } },
  languages: {
    languages: [
      { id: 'zh', name: '中文', icon: 'language-zh' },
      { id: 'en', name: 'English', icon: 'language-en' },
    ],
  },
} as const;

const PATHS = {
  aggregate: '/xiaozhi/ai/settings',
  volume: '/xiaozhi/ai/settings/volume',
  brightness: '/xiaozhi/ai/settings/brightness',
  rgb: '/xiaozhi/ai/settings/rgb',
  languages: '/xiaozhi/ai/languages',
  language: '/xiaozhi/ai/settings/language',
} as const;

let sentSpecs: Spec[] = [];

function setResponder(handler: (spec: Spec) => MoeCatResponse | Promise<MoeCatResponse>): void {
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return handler(spec);
  });
}

/** 按 TBL-4 fixture 回包：GET 聚合 → F-1；语言清单 → §1.15；四 set 路径 → 各自确认值载荷 F-2~F-5 */
function respondWithFixture(spec: Spec): MoeCatResponse {
  if (spec.method === 'GET' && spec.path === PATHS.aggregate) {
    return { ok: true, data: { ...FIXTURE.aggregate } };
  }
  if (spec.method === 'GET' && spec.path === PATHS.languages) {
    return { ok: true, data: { languages: FIXTURE.languages.languages.map((l) => ({ ...l })) } };
  }
  if (spec.method === 'POST' && spec.path === PATHS.volume) {
    return { ok: true, data: { ...FIXTURE.volume.confirm } };
  }
  if (spec.method === 'POST' && spec.path === PATHS.brightness) {
    return { ok: true, data: { ...FIXTURE.brightness.confirm } };
  }
  if (spec.method === 'POST' && spec.path === PATHS.rgb) {
    return { ok: true, data: { rgb: { ...FIXTURE.rgb.confirm.rgb } } };
  }
  if (spec.method === 'POST' && spec.path === PATHS.language) {
    return { ok: true, data: { ...FIXTURE.language.confirm } };
  }
  return { ok: false, code: 'INVALID_PARAM', message: 'fixture 外路径' };
}

async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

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

/**
 * testID 节点 props 合并视图：复合实例（原始 props，如 Pressable.onPress）与宿主实例（转发全集，如
 * onAccessibilityAction/accessibilityState）各持部分转发 props，合并后供断言与事件触发。
 */
function byTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return Object.assign({}, ...nodes.map((n: any) => n.props));
}

/** testID 首个实例（复合优先；子树文本游走用） */
function firstByTestId(root: any, testId: string): any {
  const nodes = root.root.findAll((n: any) => n.props?.testID === testId);
  expect(nodes.length).toBeGreaterThan(0);
  return nodes[0];
}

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

function selectedLanguageValues(root: any): string[] {
  return root.root
    .findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        typeof n.props?.testID === 'string' &&
        n.props.testID.startsWith('ai-language-') &&
        n.props.testID !== 'ai-language-cards' &&
        n.props.accessibilityState?.selected === true,
    )
    .map((n: any) => n.props.testID.replace('ai-language-', ''));
}

function fireSliderAction(root: any, testId: string, actionName: string, value?: number): void {
  const handler = byTestId(root, testId).onAccessibilityAction;
  expect(typeof handler).toBe('function');
  handler({ nativeEvent: { actionName, value } });
}

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleAi();
  registerLanguageSlice('20261102_moecat-ai');
  setLanguage('zh');
  installSimChannel();
  sentSpecs = [];
  setResponder(respondWithFixture);
});

afterEach(() => {
  jest.useRealTimers();
  unmountAllTrees();
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IT-7 MoeCatAiSettingsChainIT · 三端设置闭环（移动端侧，TBL-4 fixture）', () => {
  test('IP-7①a AC-1/AC-2/SC-1 volume loop: control event → request body {v} → confirmed data → backfill → control value all equal', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('60%'); // 聚合取值首屏

    fireSliderAction(root, 'ai-slider-volume', 'set', FIXTURE.volume.request.v);
    await flushRequests();
    // 请求体契约（TBL-4.F-6）：POST /xiaozhi/ai/settings/volume {v:66}
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: PATHS.volume,
      body: { v: FIXTURE.volume.request.v },
    });
    // 三值一致（SC-1）：请求体值 = 应答确认值（F-2）= 控件呈现值；分区同值（INV-3 唯一写入口）
    expect(FIXTURE.volume.confirm.volume).toBe(FIXTURE.volume.request.v);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('66%');
    expect(readAi().volume).toBe(FIXTURE.volume.confirm.volume);
  });

  test('IP-7①b AC-4/AC-5/SC-1 brightness loop: request body {v} → confirmed data → control value all equal', async () => {
    const root = await mountOnAiTab();
    await flushRequests();

    fireSliderAction(root, 'ai-slider-brightness', 'set', FIXTURE.brightness.request.v);
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: PATHS.brightness,
      body: { v: FIXTURE.brightness.request.v },
    });
    expect(FIXTURE.brightness.confirm.brightness).toBe(FIXTURE.brightness.request.v);
    expect(sliderValueText(root, 'ai-slider-brightness')).toBe('77%');
    expect(readAi().brightness).toBe(FIXTURE.brightness.confirm.brightness);
    expect(readAi().volume).toBe(FIXTURE.aggregate.volume); // 其余三项保持（AC-5）
    expect(readAi().rgb).toEqual(FIXTURE.aggregate.rgb);
  });

  test('IP-7①c AC-7/AC-8/SC-1 ambient loop: single slider v → mapped {r,g,b} body → confirmed three-channel data → slider echoes back', async () => {
    const root = await mountOnAiTab();
    await flushRequests();

    fireSliderAction(root, 'ai-slider-rgb', 'set', FIXTURE.rgb.request.v);
    await flushRequests();
    // 请求体契约（TBL-4.F-6）：单滑块 v 等比映射 r=g=b=round(v×2.55) 后三通道整体一次请求
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: PATHS.rgb,
      body: { r: 255, g: 255, b: 255 },
    });
    // 三值一致（SC-1）：确认值三通道（F-4）= 分区 rgb；滑块显示值 = 三通道均值反算 round(255/2.55)=100
    expect(readAi().rgb).toEqual(FIXTURE.rgb.confirm.rgb);
    expect(sliderValueText(root, 'ai-slider-rgb')).toBe('100%');
  });

  test('IP-7①d AC-10/AC-11/SC-1 language loop: card press → {language} body → acceptance echo drives the selected card (selection moves only on echo)', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(selectedLanguageValues(root)).toEqual([]); // 未知态无选中卡

    byTestId(root, 'ai-language-en').onPress();
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: PATHS.language,
      body: { language: FIXTURE.language.request.language },
    });
    expect(selectedLanguageValues(root)).toEqual(['en']); // 选中态 = 应答回显值（会话内）
    expect(readAi().language).toBe(FIXTURE.language.confirm.language);

    // AC-11 分段：再点另一卡，应答到达前选中卡仍为原值；回显到达后才切换（选中语义节点数恒为 1）
    let resolveLanguage!: (response: MoeCatResponse) => void;
    setResponder((spec) => {
      sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
      if (spec.method === 'POST' && spec.path === PATHS.language) {
        return new Promise<MoeCatResponse>((resolve) => {
          resolveLanguage = resolve;
        });
      }
      return respondWithFixture(spec);
    });
    byTestId(root, 'ai-language-zh').onPress();
    await flushRequests(); // 请求已发出、回显挂起
    expect(selectedLanguageValues(root)).toEqual(['en']); // 点选不立即高亮
    await act(async () => {
      resolveLanguage({ ok: true, data: { language: 'zh' } });
      await new Promise((resolve) => setTimeout(resolve, 20));
    });
    expect(selectedLanguageValues(root)).toEqual(['zh']); // 回显驱动切换
    expect(readAi().language).toBe('zh');
  });
});
