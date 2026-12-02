/**
 * T4 / IT-4~IT-6 (MoeCatAiScreenIT)：AI 设置屏 sim 装配全链路。
 * 装配同构（integration-test.md IP-4/IP-5/IP-6 声明）：真渲染 MoeCatApp 装配链 + 真实 nav/registry AI 行
 * 接线 + 真实 AIScreen 分组容器与控件树（不桩父级、不由测试直喂 props 给叶子控件）；统一请求封装本体真实，
 * 仅以 sim 通道替换最外层网络缝（registerSimResponder 回环应答）；状态中心与分区注册真实（reset → assembleAi）。
 * 语言分区经生产同一装配入口 registerLanguageSlice 注册（IP-6 装配同构），只写初值驱动分支。
 */
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { assembleAi } from '../../../src/moecat/ai/index';
import { AIScreen } from '../../../src/moecat/ai/AIScreen';
import { LanguageCards } from '../../../src/moecat/ai/controls/LanguageCards';
import { __resetAiEventsForTest, getAiIgnoredCount } from '../../../src/moecat/ai/events';
import { AI_SLICE_ID, type AiSettingsState } from '../../../src/moecat/ai/state';
import { tokens } from '../../../src/moecat/theme/tokens';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { __resetStoreForTest, store } from '../../../src/moecat/store/store';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../../src/moecat/comm/types';
import {
  act,
  create,
  hostTexts,
  installSimChannel,
  mountApp,
  resetAllRegistries,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';

type Spec = { method: string; path: string; body?: unknown };

let sentSpecs: Spec[] = [];

/** 注册回环应答器（记录全部上行请求形状 + 按 handler 回包） */
function setResponder(handler: (spec: Spec) => MoeCatResponse | Promise<MoeCatResponse>): void {
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return handler(spec);
  });
}

/** 缺省应答：GET 聚合回健康三值，POST 回成功空 data（各用例按需覆写） */
const BASE_AGGREGATE = { volume: 50, brightness: 50, rgb: { r: 100, g: 100, b: 100 } };

/** 等待机制层防抖合并窗口（120ms）流出请求并回落应答 */
async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

/** 冷启动并切至 AI Tab（真点击底部导航条目；AIScreen 经 nav 注册表真实挂载） */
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

function queryByTestId(root: any, testId: string): any {
  return root.root.findAll((n: any) => n.props?.testID === testId)[0] ?? null;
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

/** 节点子树全部文本（实例树游走，字符串子节点即文本；值文本节点断言用） */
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

/** 语言卡 testID 序（宿主节点；容器 ai-language-cards 不计入；findAll 保持渲染顺序） */
function languageCardValues(root: any): string[] {
  return root.root
    .findAll(
      (n: any) => typeof n.type === 'string' && typeof n.props?.testID === 'string' && n.props.testID.startsWith('ai-language-'),
    )
    .map((n: any) => n.props.testID.slice('ai-language-'.length))
    .filter((v: string) => v !== 'cards');
}

/** 选中态语言卡取值（选中语义节点；AC-11 分段断言用） */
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

/** 服务端语言清单应答（T49：{languages:[{id,name,icon}]}，卡组清单驱动数据源） */
const LANGUAGES_PAYLOAD = {
  languages: [
    { id: 'zh', name: '中文', icon: 'language-zh' },
    { id: 'en', name: 'English', icon: 'language-en' },
  ],
};

/** 触发滑块无障碍动作（控件真实事件入口：increment/decrement/set；set 携带原始目标值） */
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
  __resetAiEventsForTest(); // 语言清单缓存 / 忽略计数 / 在线沿记忆复位（跨用例隔离）
  assembleAi(); // 复位后重装 ai 域（分区注册）
  registerLanguageSlice('20261102_moecat-ai'); // 生产同一装配入口（IP-6 装配同构）
  setLanguage('zh');
  installSimChannel();
  sentSpecs = [];
  setResponder((spec) => {
    // 语言清单端点（T49）：进屏拉取，恒成功返回两语言清单
    if (spec.method === 'GET' && spec.path === '/xiaozhi/ai/languages') {
      return { ok: true, data: LANGUAGES_PAYLOAD };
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

describe('IT-4 MoeCatAiScreenIT · 控件事件 → 统一请求封装 → 端点参数', () => {
  // IP-4 断言①（4 条）：四控件各触发 1 次 request，method/path/body 与 API-1 逐字段一致
  test('IP-4① AC-1/AC-4/AC-7/AC-10 volume/brightness/rgb/language controls each fire exactly one request with API-1 method/path/body', async () => {
    const root = await mountOnAiTab();
    await flushRequests(); // 进屏聚合取值 + 语言清单拉取回填（reachable → true，控件可编辑）

    // 音量：POST /xiaozhi/ai/settings/volume {v}
    fireSliderAction(root, 'ai-slider-volume', 'set', 42);
    await flushRequests();
    expect(sentSpecs).toEqual([
      { method: 'GET', path: '/xiaozhi/device/list' }, // 2026-11-08 裁定：App 挂载即拉设备台账
      { method: 'GET', path: '/xiaozhi/ai/languages' }, // T49：进屏语言清单拉取（卡组清单驱动）
      { method: 'GET', path: '/xiaozhi/ai/settings' }, // 进屏聚合取值
      { method: 'POST', path: '/xiaozhi/ai/settings/volume', body: { v: 42 } },
    ]);

    // 亮度：POST /xiaozhi/ai/settings/brightness {v}
    fireSliderAction(root, 'ai-slider-brightness', 'set', 33);
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: '/xiaozhi/ai/settings/brightness',
      body: { v: 33 },
    });

    // 氛围灯：单滑块（原型口径）v→r=g=b 等比映射，POST /xiaozhi/ai/settings/rgb {r,g,b} 一次请求
    fireSliderAction(root, 'ai-slider-rgb', 'set', 100);
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: '/xiaozhi/ai/settings/rgb',
      body: { r: 255, g: 255, b: 255 },
    });

    // 语言（F-4 真链路）：点选卡 POST /xiaozhi/ai/settings/language {language}
    byTestId(root, 'ai-language-en').onPress();
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: '/xiaozhi/ai/settings/language',
      body: { language: 'en' },
    });
  });

  // IP-4 断言②：120ms 合并窗口内多次变更只发 1 次且取末值（虚拟时钟推进合并窗口）
  test('IP-4② AC-1 three changes inside the 120ms merge window send exactly one request carrying the last value', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    const before = sentSpecs.length;

    // 虚拟时钟只接管 setTimeout/clearTimeout（防抖合并窗口）；其余计时 API 保持真实（doNotFake 取补集）
    jest.useFakeTimers({
      doNotFake: [
        'Date',
        'hrtime',
        'nextTick',
        'performance',
        'queueMicrotask',
        'requestAnimationFrame',
        'cancelAnimationFrame',
        'requestIdleCallback',
        'cancelIdleCallback',
        'setImmediate',
        'clearImmediate',
        'setInterval',
        'clearInterval',
      ],
    });
    act(() => {
      fireSliderAction(root, 'ai-slider-volume', 'set', 30);
      fireSliderAction(root, 'ai-slider-volume', 'set', 50);
      fireSliderAction(root, 'ai-slider-volume', 'set', 90);
    });
    act(() => {
      jest.advanceTimersByTime(150); // 推进跨过合并窗口 → 恰发出 1 次
    });
    jest.useRealTimers();
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 30)); // 真实微任务/macrotask 排空应答链
    });

    expect(sentSpecs.length).toBe(before + 1);
    expect(sentSpecs[sentSpecs.length - 1]).toMatchObject({
      method: 'POST',
      path: '/xiaozhi/ai/settings/volume',
      body: { v: 90 }, // 窗口内最后一次调用值（AC-18 机制口径）
    });
  });

  // IP-4 断言③：越界 v 夹紧进 body；非清单 language 请求数 0
  test('IP-4③ AC-6/AC-12 out-of-range v clamps into the request body; non-catalog language produces zero requests', async () => {
    const root = await mountOnAiTab();
    await flushRequests();

    fireSliderAction(root, 'ai-slider-volume', 'set', 101);
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toMatchObject({ path: '/xiaozhi/ai/settings/volume', body: { v: 100 } });

    fireSliderAction(root, 'ai-slider-volume', 'set', -1);
    await flushRequests();
    expect(sentSpecs[sentSpecs.length - 1]).toMatchObject({ path: '/xiaozhi/ai/settings/volume', body: { v: 0 } });

    // 非清单语言：经 LanguageCards 容器事件入口注入清单外值（屏层 isValidLanguageId 校验拦截，不产生上行）
    const requestsBefore = sentSpecs.length;
    const cards = root.root.findByType(LanguageCards);
    expect(() => cards.props.onSelect('klingon')).not.toThrow();
    expect(() => cards.props.onSelect(undefined)).not.toThrow();
    await flushRequests();
    expect(sentSpecs.length).toBe(requestsBefore);
  });

  // IP-4 断言④：请求成功应答到达前分区快照不变（无乐观更新）
  test('IP-4④ AC-2 partition snapshot stays untouched between request send and response arrival (no optimistic update)', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');

    // 挂起应答：请求发出但确认值不返回
    let resolveVolume!: (response: MoeCatResponse) => void;
    setResponder((spec) => {
      if (spec.method === 'POST' && spec.path === '/xiaozhi/ai/settings/volume') {
        return new Promise<MoeCatResponse>((resolve) => {
          resolveVolume = resolve;
        });
      }
      return { ok: true };
    });

    fireSliderAction(root, 'ai-slider-volume', 'set', 66);
    await flushRequests(); // 请求已发出（应答仍挂起）
    expect(sentSpecs[sentSpecs.length - 1]).toMatchObject({ path: '/xiaozhi/ai/settings/volume', body: { v: 66 } });
    // 应答到达前：分区与屏值均保持上一次回填值（无乐观更新，INV-3）
    expect(readAi().volume).toBe(50);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');

    await act(async () => {
      resolveVolume({ ok: true, data: { volume: 66 } });
      await new Promise((resolve) => setTimeout(resolve, 20));
    });
    expect(readAi().volume).toBe(66); // 应答确认值回填
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('66%');
  });
});

describe('IT-5 MoeCatAiScreenIT · 响应回填 → 分区校验 → 屏控件', () => {
  // IP-5 断言①：进屏触发 1 次聚合取值；到达前三组呈未知态；到达后控件取值等于 data 三值
  test('IP-5① AC-18/AC-21/AC-2/AC-5/AC-8 entry fires exactly one aggregate fetch; unknown placeholders first, then controls equal data', async () => {
    setResponder((spec) =>
      spec.method === 'GET'
        ? { ok: true, data: { volume: 60, brightness: 100, rgb: { r: 255, g: 120, b: 255 } } }
        : { ok: true },
    );
    const root = await mountOnAiTab();

    // 响应到达前：三路数值全部呈未知占位（不以 0 / 出厂默认冒充），请求尚在合并窗口内未发出
    expect(sentSpecs.length).toBe(0);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');
    expect(sliderValueText(root, 'ai-slider-brightness')).toBe('未知');
    expect(sliderValueText(root, 'ai-slider-rgb')).toBe('未知');

    await flushRequests();
    expect(sentSpecs.filter((s) => s.path === '/xiaozhi/ai/settings')).toHaveLength(1); // 恰 1 次聚合取值
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('60%');
    expect(sliderValueText(root, 'ai-slider-brightness')).toBe('100%');
    // 氛围灯单滑块显示值 = 三通道均值反算 round((255+120+255)/3/2.55) = 82（AC-8 整体回填驱动）
    expect(sliderValueText(root, 'ai-slider-rgb')).toBe('82%');
    expect(hostTexts(root)).not.toContain('未知'); // 未知态消失
    expect(readAi().rgb).toEqual({ r: 255, g: 120, b: 255 }); // 三通道整体回填（无单通道中间态，AC-8）
  });

  // IP-5 断言②：单项设置应答只更新对应项、其余保持；同项连续设置收敛末次确认值
  test('IP-5② AC-19/AC-5/AC-20 single-item response updates only its own field; consecutive settings converge to the last confirmed value', async () => {
    setResponder((spec) => {
      // 设备确认值口径：set_volume 回传实际写入值（fixture = 请求值）
      if (spec.method === 'POST' && spec.path === '/xiaozhi/ai/settings/volume') {
        return { ok: true, data: { volume: (spec.body as { v: number }).v } };
      }
      return spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true };
    });
    const root = await mountOnAiTab();
    await flushRequests();

    fireSliderAction(root, 'ai-slider-volume', 'set', 66);
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('66%'); // 只更音量
    expect(sliderValueText(root, 'ai-slider-brightness')).toBe('50%'); // 亮度保持
    expect(sliderValueText(root, 'ai-slider-rgb')).toBe('39%'); // 氛围灯保持（三通道 100 均值反算）
    expect(readAi()).toMatchObject({ volume: 66, brightness: 50, rgb: { r: 100, g: 100, b: 100 } });

    // AC-20：同项连续两次设置（值不同）→ 最终屏值等于设备最后一次确认值
    fireSliderAction(root, 'ai-slider-volume', 'set', 88);
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('88%');
    expect(readAi().volume).toBe(88);
  });

  // IP-5 断言③④：坏载荷不写入对应项、分区不变、忽略计数 +1
  test('IP-5③ AC-9/AC-27 invalid payloads via the real screen leave the partition untouched and bump the ignored counter', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    const ignoredBefore = getAiIgnoredCount();

    setResponder((spec) => {
      if (spec.method === 'POST' && spec.path === '/xiaozhi/ai/settings/volume') {
        return { ok: true, data: { volume: 'not-a-number' } }; // 非数字
      }
      if (spec.method === 'POST' && spec.path === '/xiaozhi/ai/settings/rgb') {
        return { ok: true, data: { rgb: { r: 10 } } }; // rgb 缺通道
      }
      return { ok: true };
    });

    fireSliderAction(root, 'ai-slider-volume', 'set', 66);
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%'); // 不写入半截值
    expect(getAiIgnoredCount()).toBe(ignoredBefore + 1);

    fireSliderAction(root, 'ai-slider-rgb', 'set', 30);
    await flushRequests();
    expect(sliderValueText(root, 'ai-slider-rgb')).toBe('39%'); // 三通道整体保持
    expect(getAiIgnoredCount()).toBe(ignoredBefore + 2);

    // 聚合取值遇非 JSON 语义 data：忽略且界面保持原状（AC-27 第二类注入）
    unmountAllTrees();
    setResponder(() => ({ ok: true, data: 'oops' as unknown as MoeCatResponse['data'] }));
    const remounted = await mountOnAiTab();
    await flushRequests();
    expect(sliderValueText(remounted, 'ai-slider-volume')).toBe('50%');
    expect(sliderValueText(remounted, 'ai-slider-brightness')).toBe('50%');
    expect(getAiIgnoredCount()).toBe(ignoredBefore + 3);
  });

  // IP-5 断言⑦⑧：失败态响应后 reachable=false → 纯视觉只读（零状态文案）；恢复成功后恢复可编辑
  test('IP-5④ AC-3/AC-23 failed aggregate turns controls read-only visually with zero status copy; recovery restores editing', async () => {
    setResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    const root = await mountOnAiTab();
    await flushRequests();

    expect(queryByTestId(root, 'ai-offline')).toBeNull(); // 未绑定/离线态零状态文案
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity); // 只读视觉
    expect(opacityOf(root, 'ai-slider-brightness')).toBe(tokens.ai.layout.readonlyOpacity);
    expect(opacityOf(root, 'ai-language-cards')).toBe(tokens.ai.layout.readonlyOpacity);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(byTestId(root, 'ai-slider-brightness').accessibilityState?.disabled).toBe(true);
    expect(byTestId(root, 'ai-language-cards').accessibilityState?.disabled).toBe(true);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知'); // 不显示上一次值或 0
    const requestsBefore = sentSpecs.length;
    fireSliderAction(root, 'ai-slider-volume', 'set', 66);
    await flushRequests();
    expect(sentSpecs.length).toBe(requestsBefore); // 只读态不产生上行

    // 设备恢复 → 重进屏由聚合取值恢复（AC-23）
    unmountAllTrees();
    setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
    const remounted = await mountOnAiTab();
    await flushRequests();
    expect(queryByTestId(remounted, 'ai-offline')).toBeNull(); // 恢复后仍零状态文案
    expect(opacityOf(remounted, 'ai-slider-volume')).toBeUndefined(); // 恢复不透明度
    expect(byTestId(remounted, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
    expect(sliderValueText(remounted, 'ai-slider-volume')).toBe('50%');
  });

  // IP-5 断言（AC-3 失败态轻提示）：set 失败 → 页内轻提示 + 纯视觉只读 + 保持旧值
  test('IP-5⑤ AC-3 failed set response shows the in-page tip, turns visually read-only and keeps the last backfilled value', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    setResponder((spec) =>
      spec.method === 'POST' && spec.path === '/xiaozhi/ai/settings/volume'
        ? { ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }
        : { ok: true },
    );

    fireSliderAction(root, 'ai-slider-volume', 'set', 66);
    await flushRequests();
    expect(textOfNode(byTestId(root, 'ai-tip'))).toContain('设备离线或不可达'); // 页内轻提示
    expect(queryByTestId(root, 'ai-offline')).toBeNull(); // 零状态文案（只读只以视觉表达）
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity); // 转只读视觉
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%'); // 保持上一次回填值
    expect(readAi().reachable).toBe(false);
  });

  // IP-5 断言⑥：屏外不取值；再进屏重新发起聚合请求且首帧读到最新值
  test('IP-5⑥ AC-19 no fetching off-screen; re-entry re-issues the aggregate fetch and shows the fresh value', async () => {
    // 2026-11-08 用户裁定：App 挂载即主动拉取设备台账（GET /xiaozhi/device/list，120ms 合并窗口）
    // ——每次挂载各计 1 次 GET；GET 计数口径 = 台账拉取 + AI 聚合取值
    await mountOnAiTab();
    await flushRequests();
    expect(sentSpecs.filter((s) => s.method === 'GET')).toHaveLength(3); // 台账 + 语言清单 + AI 聚合（T49 增语言清单）

    unmountAllTrees();
    await flushRequests();
    expect(sentSpecs.filter((s) => s.method === 'GET')).toHaveLength(3); // 屏外零取值（无轮询）

    setResponder((spec) =>
      spec.method === 'GET'
        ? { ok: true, data: { volume: 70, brightness: 50, rgb: { r: 100, g: 100, b: 100 } } }
        : { ok: true },
    );
    const remounted = await mountOnAiTab();
    await flushRequests();
    expect(sentSpecs.filter((s) => s.method === 'GET')).toHaveLength(6); // 第二次挂载：台账 + 语言清单 + 聚合取值
    expect(sliderValueText(remounted, 'ai-slider-volume')).toBe('70%'); // 首帧即新值
  });

  // IP-5⑦（2026-11-09 缺陷驱动补测）：Tab 主入口首次挂载后常驻不重挂，设备恢复后**切走再切回**
  // 须重新聚合取值并恢复可编辑（AC-18/AC-23「重进屏恢复」的真实 Tab 语义）。
  // 旧实现缺陷：进屏取值只挂 useEffect([])（挂载恰好一次），Tab 屏切走再切回不重挂 → 不重取，
  // reachable 永久 false、滑块永久只读（线上「亮度调节失败后 AI 屏永久只读」现场）；既有 IP-5④/⑥
  // 恢复断言均走 unmountAllTrees 重挂载路径、会重跑挂载期副作用，恰好掩盖本缺陷——本用例以
  // 真实 Tab 切换（同一次 App 挂载内点走点回、不卸载）复现：旧实现不重发聚合请求（红），新实现重取并恢复（绿）。
  test('IP-5⑦ AC-18/AC-23 tab re-focus without remount re-issues the aggregate fetch and recovers editing after device returns', async () => {
    setResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    const root = await mountOnAiTab();
    await flushRequests();
    // 失败半场（AC-23）：未知态 + 纯视觉只读，仅 1 次聚合取值
    expect(sentSpecs.filter((s) => s.path === '/xiaozhi/ai/settings')).toHaveLength(1);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');
    expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);

    // 设备恢复；用户切到首页再切回 AI——同一次 App 挂载内真实 Tab 切换（AI 屏保持挂载、不卸载）
    setResponder((spec) => (spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true }));
    const pressTab = async (label: string): Promise<void> => {
      const tab = root.root.find(
        (n: any) => n.props?.accessibilityLabel === label && typeof n.props?.onPress === 'function',
      );
      await act(async () => {
        tab.props.onPress();
        await new Promise((resolve) => setTimeout(resolve, 60));
      });
    };
    await pressTab('底部导航-首页');
    await pressTab('底部导航-AI');
    await flushRequests();

    // 恢复半场：重聚焦重新发起聚合取值（第 2 次）→ 三值恢复设备真值 + 可编辑 + 不透明度恢复
    expect(sentSpecs.filter((s) => s.path === '/xiaozhi/ai/settings')).toHaveLength(2);
    expect(sliderValueText(root, 'ai-slider-volume')).toBe('50%');
    expect(sliderValueText(root, 'ai-slider-brightness')).toBe('50%');
    expect(opacityOf(root, 'ai-slider-volume')).toBeUndefined();
    expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(false);
  });
});

describe('IT-6 MoeCatAiScreenIT · 语言清单 → 语言卡 → 设置请求', () => {
  // IP-6 断言①：语言卡清单驱动（服务端 {id,name,icon}），顺序一致；点选发 1 次 language 请求
  // （20261121_ai-settings-relocate：原「7 方言卡 + App 界面语言分叉」废止（CHK-2/CHK-6），
  // 卡组 = 服务端清单驱动、端上零硬编码；语言不再随 App 界面语言切换分叉）
  test('IP-6① AC-10/AC-13 server catalog drives the language cards in order; picking one fires one language request', async () => {
    const root = await mountOnAiTab();
    await flushRequests();
    expect(languageCardValues(root)).toEqual(['zh', 'en']); // 清单顺序（桩 LANGUAGES_PAYLOAD）
    expect(selectedLanguageValues(root)).toEqual([]); // 未知态无选中卡

    const before = sentSpecs.length;
    byTestId(root, 'ai-language-zh').onPress();
    await flushRequests();
    expect(sentSpecs.length).toBe(before + 1);
    expect(sentSpecs[sentSpecs.length - 1]).toEqual({
      method: 'POST',
      path: '/xiaozhi/ai/settings/language',
      body: { language: 'zh' },
    });
  });

  // IP-6 断言②：语言清单端点失败 → 卡组零选项渲染、不白屏（清单未取到不缓存、无兜底词表）
  test('IP-6② AC-13 languages endpoint failure renders an empty card group without crashing', async () => {
    setResponder((spec) => {
      if (spec.method === 'GET' && spec.path === '/xiaozhi/ai/languages') {
        return { ok: false, code: 'SERVER_ERROR', message: '清单不可用' };
      }
      return spec.method === 'GET' ? { ok: true, data: BASE_AGGREGATE } : { ok: true };
    });
    const root = await mountOnAiTab();
    await flushRequests();
    expect(languageCardValues(root)).toEqual([]); // 清单未取到：卡组零选项
    expect(queryByTestId(root, 'ai-language-cards')).toBeTruthy(); // 容器仍渲染（不白屏）
  });

  // IP-6 断言③：语言分区未注册时屏渲染不抛异常（AC-14 容错语义延续——零装配态不白屏）。
  // 注记：语言分区缺失是零装配态——机制层 useText 首次取值会容错自愈注册该分区（i18n ensureRegistered），
  // 故「未注册」只能在首帧观察（此后注册值驱动文案，属机制自愈语义）。此处直渲染 AIScreen 断言首帧
  // （不经导航容器，避开 tab 过渡重渲染冲刷；等待 < 120ms 防抖窗口，聚合回填不写入）。
  test('IP-6③ AC-14 with the language partition unregistered the screen renders without throwing', async () => {
    __resetStoreForTest(); // 语言分区随复位消失（零装配态）
    // 2026-11-09 装置适配（IP-5⑦ 聚焦重取缺陷修复）：进屏取值改经 useFocusEffect，要求导航上下文——
    // 与生产一致（屏始终经 MoeCatApp 装配挂在 Navigator 内），本用例补最小容器；断言本体（零装配态下
    // 渲染不抛错）不变。聚焦触发的聚合请求走 sim 通道缺省失败应答，不影响本组断言。
    const Stack = createNativeStackNavigator();
    let root: any;
    await act(async () => {
      root = create(
        <NavigationContainer>
          <Stack.Navigator>
            <Stack.Screen name="AI" component={AIScreen} />
          </Stack.Navigator>
        </NavigationContainer>,
      );
      await new Promise((resolve) => setTimeout(resolve, 20));
    });
    expect(queryByTestId(root, 'ai-language-cards')).toBeTruthy(); // 语言卡容器渲染（零选项态不白屏）
    expect(queryByTestId(root, 'ai-slider-volume')).toBeTruthy(); // 滑块正常渲染
  });
});
