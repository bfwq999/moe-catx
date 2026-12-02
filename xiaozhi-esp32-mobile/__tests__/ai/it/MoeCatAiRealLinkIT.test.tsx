/**
 * IP-9 / IT-9 真实链路档 MoeCatAiRealLinkIT：移动端 → 真实服务端 → 真实设备（三端闭环，零模拟数据）。
 *
 * 双档口径（integration-test.md IP-9，落实 FB-20261107-it-real-link-tier）：IT-1~IT-8 为【装配链档·sim 回环】，
 * 验移动端消费义务；本 IT 为【真实链路档】，对运行中的真实 xiaozhi-esp32-server 验服务端产出义务与三端真值一致
 * （SC-1）：真实渲染 AIScreen + 真实统一请求封装（真实 fetch + 真实 Bearer JWT）→ 真实服务端按需拉取/转发 →
 * 真实 QEMU 固件设备（embedded2，device-id=000000000003，六类 device.* 工具 + NVS 真源）→ 确认值/聚合值逐跳回填。
 *
 * 真实依赖：
 *   - 运行中的真实 xiaozhi-esp32-server（http_port 8003；独立 IT 库 + 已 bind 默认设备 000000000003）；
 *   - MOECAT_AIT_DEVICE_EXPECT=offline 时跑失败链路（真实设备离线：服务端真实失败态响应体 + 只读视觉），
 *     缺省跑在线闭环；设备恢复后重跑在线档即「恢复重进屏聚合取值」场景。
 *   - 服务端进程重启后重跑在线档 = 零存储重放场景（IP-8 真实链路版）。
 * 未设 MOECAT_REAL_SERVER_BASE_URL 时整组 it.skip（登记 SKIPPED(env)，不污染 npm test）。
 *
 * 运行：
 *   MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:8003 \
 *   npx jest __tests__/ai/it/MoeCatAiRealLinkIT.test.tsx
 */
import { assembleAi } from '../../../src/moecat/ai/index';
import { AI_SLICE_ID, type AiSettingsState } from '../../../src/moecat/ai/state';
import { tokens } from '../../../src/moecat/theme/tokens';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { registerSlice, store } from '../../../src/moecat/store/store';
import { createChannel } from '../../../src/moecat/comm/channel';
import { installChannel } from '../../../src/moecat/comm/comm';
import {
  act,
  mountApp,
  resetAllRegistries,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';

const BASE = process.env.MOECAT_REAL_SERVER_BASE_URL || '';
const PHONE = process.env.MOECAT_AIT_PHONE || '13800000003';
const CODE = process.env.MOECAT_AIT_CODE || '123456';
const EXPECT_OFFLINE = process.env.MOECAT_AIT_DEVICE_EXPECT === 'offline';

const PATHS = {
  login: '/xiaozhi/user/login',
  aggregate: '/xiaozhi/ai/settings',
  volume: '/xiaozhi/ai/settings/volume',
  brightness: '/xiaozhi/ai/settings/brightness',
  rgb: '/xiaozhi/ai/settings/rgb',
  languages: '/xiaozhi/ai/languages',
  language: '/xiaozhi/ai/settings/language',
} as const;

// 真实 fetch（Node 全局；RN preset 环境为 node 基，透传真实网络能力）
const realFetch = (globalThis as any).fetch;

/** 预置设备真值（经真实服务端 → 真实设备 NVS 写入；每次全文件执行重置一次） */
const SEED = { volume: 66, brightness: 40, rgb: { r: 10, g: 20, b: 30 } } as const;

const Suite = BASE ? describe : describe.skip;

/** 真实 HTTP 调用（统一响应体原样返回，不 reject） */
async function api(
  method: 'GET' | 'POST',
  path: string,
  body?: unknown,
  token?: string,
): Promise<any> {
  const res = await realFetch(`${BASE}${path}`, {
    method,
    headers: {
      'Content-Type': 'application/json',
      ...(token ? { Authorization: `Bearer ${token}` } : {}),
    },
    ...(body === undefined ? {} : { body: JSON.stringify(body) }),
  });
  return res.json();
}

/** 轮询等待真实网络链路落地（真实定时器；每轮包 act 刷新渲染） */
async function waitForReal(assert: () => void, timeoutMs = 15000): Promise<void> {
  const deadline = Date.now() + timeoutMs;
  let lastError: unknown;
  for (;;) {
    try {
      assert();
      return;
    } catch (error) {
      lastError = error;
    }
    if (Date.now() > deadline) {
      throw lastError;
    }
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 60));
    });
  }
}

async function flushDebounce(): Promise<void> {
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

function queryByTestId(root: any, testId: string): any {
  return root.root.findAll((n: any) => n.props?.testID === testId)[0] ?? null;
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

function fireSliderAction(root: any, testId: string, actionName: string, value?: number): void {
  const handler = byTestId(root, testId).onAccessibilityAction;
  expect(typeof handler).toBe('function');
  handler({ nativeEvent: { actionName, value } });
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

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

/** RGB 单滑块显示值 = 三通道均值反算 round((r+g+b)/3 ÷ 2.55)（AC-8） */
function rgbDisplayPercent(rgb: { r: number; g: number; b: number }): number {
  return Math.round((rgb.r + rgb.g + rgb.b) / 3 / 2.55);
}

Suite('IP-9 MoeCatAiRealLinkIT · 真实链路档（移动端 → 真实服务端 → 真实 QEMU 设备）', () => {
  let token = '';

  beforeAll(async () => {
    expect(typeof realFetch).toBe('function');
    token = process.env.MOECAT_AIT_TOKEN || '';
    if (!token) {
      const json = await api('POST', PATHS.login, { phone: PHONE, code: CODE });
      expect(json?.ok).toBe(true);
      token = json.data.token;
    }
    expect(typeof token).toBe('string');
    if (!EXPECT_OFFLINE) {
      // 预置设备真值（真实写入设备 NVS；echo 即确认值语义）——为进屏聚合断言定标
      const volume = await api('POST', PATHS.volume, { v: SEED.volume }, token);
      expect(volume?.ok).toBe(true);
      expect(volume.data).toEqual({ volume: SEED.volume });
      const brightness = await api('POST', PATHS.brightness, { v: SEED.brightness }, token);
      expect(brightness?.ok).toBe(true);
      expect(brightness.data).toEqual({ brightness: SEED.brightness });
      const rgb = await api('POST', PATHS.rgb, { ...SEED.rgb }, token);
      expect(rgb?.ok).toBe(true);
      expect(rgb.data).toEqual({ rgb: { ...SEED.rgb } });
    }
  }, 30000);

  beforeEach(() => {
    jest.spyOn(console, 'warn').mockImplementation(() => {});
    jest.spyOn(console, 'error').mockImplementation(() => {});
    resetAllRegistries();
    assembleAi();
    registerLanguageSlice('20261102_moecat-ai');
    setLanguage('zh');
    // 真实通道：真实统一请求封装 + 真实 fetch（Bearer 由 session 分区注入），无 sim responder
    registerSlice({
      id: 'session',
      initial: { signedIn: false, token: null as string | null, registered: false },
      owner: 'it',
    });
    store.write('session', { token, signedIn: true });
    installChannel(createChannel('net', { http: { baseUrl: BASE } }));
  });

  afterEach(() => {
    unmountAllTrees();
    jest.restoreAllMocks();
  });

  (EXPECT_OFFLINE ? describe.skip : describe)('IT-9 在线闭环（真实设备在线）', () => {
    test('IT-9① 真实 login 统一响应体：真实 JWT + 失败语义（ok:false + code）', async () => {
      const json = await api('POST', PATHS.login, { phone: PHONE, code: CODE });
      expect(json.ok).toBe(true);
      expect(typeof json.data.token).toBe('string');
      expect(json.data.token.length).toBeGreaterThan(0);
      expect(json.data.user).toBeTruthy(); // 自动注册真实用户

      const bad = await api('POST', PATHS.login, { phone: PHONE }); // 缺 code → 真实失败态
      expect(bad.ok).toBe(false);
      expect(typeof bad.code).toBe('string');
    });

    test('IT-9② 进屏聚合：未知态 → 服务端按需拉取真实设备真值回填（三端一致 SC-1）', async () => {
      const root = await mountOnAiTab();

      // 防抖窗口内请求未发出：分区呈未知态、屏显未知占位（不以 0 或本地初值冒充，AC-21）
      expect(readAi().volume).toBeUndefined();
      expect(readAi().reachable).toBe(false);
      expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');

      await waitForReal(() => {
        expect(readAi().volume).toBe(SEED.volume);
        expect(readAi().brightness).toBe(SEED.brightness);
        expect(readAi().rgb).toEqual({ ...SEED.rgb });
        expect(readAi().reachable).toBe(true);
        // language（20261121）：聚合响应含设备上报镜像；未上报（null）= 未知态（AC-140 宽容收口）
        expect(readAi().language).toBeUndefined();
      });
      await flushDebounce();
      expect(sliderValueText(root, 'ai-slider-volume')).toBe(`${SEED.volume}%`);
      expect(sliderValueText(root, 'ai-slider-brightness')).toBe(`${SEED.brightness}%`);
      expect(sliderValueText(root, 'ai-slider-rgb')).toBe(`${rgbDisplayPercent({ ...SEED.rgb })}%`);

      // 服务端真值 = 设备真值 = 屏值（GET 聚合独立读回设备 NVS 确认三端一致）
      const aggregate = await api('GET', PATHS.aggregate, undefined, token);
      expect(aggregate.ok).toBe(true);
      expect(aggregate.data).toEqual({
        volume: SEED.volume,
        brightness: SEED.brightness,
        rgb: { ...SEED.rgb },
      });
    });

    test('IT-9③ 真实设置闭环：滑块/方言卡 → 真实服务端转发 → 真实设备确认值回显（含 light=no-lamp 回执解析）', async () => {
      const root = await mountOnAiTab();
      await waitForReal(() => {
        expect(readAi().volume).toBe(SEED.volume);
      });

      fireSliderAction(root, 'ai-slider-volume', 'set', 40);
      await waitForReal(() => {
        expect(readAi().volume).toBe(40); // 设备确认值回显
      });
      expect(sliderValueText(root, 'ai-slider-volume')).toBe('40%');

      fireSliderAction(root, 'ai-slider-brightness', 'set', 77);
      await waitForReal(() => {
        expect(readAi().brightness).toBe(77);
      });
      expect(readAi().volume).toBe(40); // 单项设置只更新对应项（AC-19）

      // RGB 单滑块 v=40 → r=g=b=round(40×2.55)=102；真实固件回执 "102,102,102 (light=no-lamp)"
      // 的标注由服务端剥除、数值本体回填（真实链路缺陷修复回归点）
      fireSliderAction(root, 'ai-slider-rgb', 'set', 40);
      await waitForReal(() => {
        expect(readAi().rgb).toEqual({ r: 102, g: 102, b: 102 });
      });
      expect(sliderValueText(root, 'ai-slider-rgb')).toBe('40%');

      // 语言链路（F-4 真链路）：点选 → 服务端转发 device.set_language 写设备 NVS → 确认值回显
      // 选中态（AC-10/AC-11）；语言清单来自 GET /xiaozhi/ai/languages，点选值在清单内
      byTestId(root, 'ai-language-zh').onPress();
      await waitForReal(() => {
        expect(readAi().language).toBe('zh');
        expect(selectedLanguageValues(root)).toEqual(['zh']);
      });

      // 三端真值一致（SC-1）：服务端 GET 独立读回设备 NVS 真值 = 屏分区值
      const aggregate = await api('GET', PATHS.aggregate, undefined, token);
      expect(aggregate.ok).toBe(true);
      expect(aggregate.data).toEqual({
        volume: 40,
        brightness: 77,
        rgb: { r: 102, g: 102, b: 102 },
      });
      expect(readAi().volume).toBe(aggregate.data.volume);
      expect(readAi().brightness).toBe(aggregate.data.brightness);
      expect(readAi().rgb).toEqual(aggregate.data.rgb);
    });
  });

  (EXPECT_OFFLINE ? describe : describe.skip)('IT-9 离线失败链路（真实设备离线）', () => {
    test('IT-9④ 设备离线：服务端真实失败态响应体 + 只读视觉 + 零状态文案', async () => {
      const root = await mountOnAiTab();
      await flushDebounce();

      // 服务端真实失败语义（AC-3/AC-23 真实链路版）：SERVER_ERROR + 设备离线或不可达
      const aggregate = await api('GET', PATHS.aggregate, undefined, token);
      expect(aggregate.ok).toBe(false);
      expect(aggregate.code).toBe('SERVER_ERROR');
      expect(aggregate.message).toBe('设备离线或不可达');
      const setReply = await api('POST', PATHS.volume, { v: 66 }, token);
      expect(setReply.ok).toBe(false);
      expect(setReply.code).toBe('SERVER_ERROR');

      // 屏侧：未知态 + 只读视觉（整卡降透明度 + disabled），零状态文案，不崩溃（AC-23）
      expect(readAi().volume).toBeUndefined();
      expect(sliderValueText(root, 'ai-slider-volume')).toBe('未知');
      expect(queryByTestId(root, 'ai-offline')).toBeNull();
      expect(opacityOf(root, 'ai-slider-volume')).toBe(tokens.ai.layout.readonlyOpacity);
      expect(opacityOf(root, 'ai-slider-brightness')).toBe(tokens.ai.layout.readonlyOpacity);
      expect(opacityOf(root, 'ai-language-cards')).toBe(tokens.ai.layout.readonlyOpacity);
      expect(byTestId(root, 'ai-slider-volume').accessibilityState?.disabled).toBe(true);
      expect(byTestId(root, 'ai-slider-brightness').accessibilityState?.disabled).toBe(true);
      expect(byTestId(root, 'ai-language-cards').accessibilityState?.disabled).toBe(true);
    });
  });
});
