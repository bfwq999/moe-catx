/**
 * T11 / IT-11 (MoeCatSleepScreenIT): Sleep 屏 sim 装配全链路（integration-test.md IP-11 六组断言；tasks.md T11）。
 * 装配同构：真渲染 MoeCatApp 装配链（Store → LaunchGate(零守卫) → Comm(sim) → Navigator）+ 真实
 * nav/registry 接线 + 真实 SleepScreen 六区块；帧经机制层 sim 推送通道入口注入（不 store.write 直喂中间态）；
 * 「网络桩」= sim 回环应答器计数（Moe-Cat 上行只经统一请求封装 → sim 通道，不经 fetch）；tick 用虚拟时钟驱动。
 * 口径注记：AC-5「两次请求各自发出」在机制层 120ms 合并窗口（moecat-app AC-18 冻结口径）语义下，
 * 以间隔 > 合并窗口的连续点击验证「每次点击恰一次请求」；窗口内同键点击按最后一次合并属机制承接，不在本组件。
 */
import * as fs from 'fs';
import { MOECAT_SCREENS } from '../../../src/moecat/nav/registry';
import { assembleSleep } from '../../../src/moecat/sleep/index';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../../../__tests__/helpers/it-utils';
import { registerSimResponder, type SimPushHandle } from '../../../src/moecat/comm/channel/sim';
import {
  listSleepSourceFiles,
  scanCommandNameLiterals,
  scanPageForbidden,
} from '../../../__tests__/helpers/sleep-scan';

let push: SimPushHandle;
/** sim 回环应答器捕获的上行请求（方法/路径/参数形状断言与计数用） */
let sentSpecs: Array<{ method: string; path: string; body?: unknown }>;

/** 等待机制层防抖合并窗口（120ms）流出发出请求并回落应答 */
async function flushRequests(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 150));
  });
}

/** 注入一条下行推送帧（经机制层 sim 推送通道入口，帧解码/登记校验全走真实链路） */
async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** 冷启动并切至睡眠 Tab（真点击底部导航条目） */
async function mountOnSleepTab(): Promise<any> {
  const root = await mountApp();
  const sleepTab = root.root.find(
    (n: any) => n.props?.accessibilityLabel === '底部导航-睡眠' && typeof n.props?.onPress === 'function',
  );
  await act(async () => {
    sleepTab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
  return root;
}

/** 取 testID 节点 */
function byTestId(root: any, testId: string): any {
  return root.root.find((n: any) => n.props?.testID === testId);
}

/** 断言某 testID 节点的选中态 */
function expectSelected(root: any, testId: string, selected: boolean): void {
  const node = byTestId(root, testId);
  expect(node).toBeTruthy();
  expect(node.props.accessibilityState?.selected).toBe(selected);
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleSleep(); // 复位后重装 sleep 域（分区/事件/资源/回填搬运）
  push = installSimChannel();
  sentSpecs = [];
  registerSimResponder((spec) => {
    sentSpecs.push({ method: spec.method, path: spec.path, body: spec.body });
    return { ok: true };
  });
});

afterEach(() => {
  jest.useRealTimers();
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-11 MoeCatSleepScreenIT', () => {
  // 断言①：区块渲染齐备 + 两档（真实场景 id）+ 初始态 60/rain/rain/未播放（AC-1/AC-3/AC-7/AC-10/AC-12/AC-13，20261117 收敛）
  test('IT-11① AC-1/AC-3/AC-7/AC-10/AC-12/AC-13 zones render with two real-scene options and initial state', async () => {
    const root = await mountOnSleepTab();
    const texts = hostTexts(root);
    // 区块文案（底部导航由机制层承接；无「屏幕主题」入口文案）
    expect(texts).toContain('睡眠模式');
    expect(texts).toContain('陪你安心入睡');
    expect(texts).toContain('睡眠定时');
    // 20261202_sleep-ui-merge-scene：主题卡删除，「睡眠主题」标题文案随键退役；场景卡标题仍为「白噪音」
    expect(texts).toContain('白噪音');
    expect(texts).not.toContain('睡眠主题');
    expect(texts).not.toContain('屏幕主题');
    // 头图节点（Image 来源经资源注册表）
    expect(byTestId(root, 'sleep-header')).toBeTruthy();
    expect(byTestId(root, 'sleep-hero')).toBeTruthy();
    // 定时六档 + 噪音场景六档（20261202_sleep-ui-merge-scene：主题卡随 UI 合并删除，
    // 白噪音档即场景档）+ 播放条六类元素（档位 id = 真实场景 id）
    for (const option of [15, 30, 45, 60, 90, 0]) {
      expect(byTestId(root, `sleep-timer-opt-${option}`)).toBeTruthy();
    }
    for (const id of ['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr']) {
      expect(byTestId(root, `sleep-noise-opt-${id}`)).toBeTruthy();
      expect(byTestId(root, `sleep-noise-cover-${id}`)).toBeTruthy();
    }
    // 渲染树无主题卡残留（sleep-theme-opt-* 命中 0）
    expect(root.root.findAll((n: any) => typeof n.props?.testID === 'string' && n.props.testID.startsWith('sleep-theme-opt-'))).toHaveLength(0);
    expect(byTestId(root, 'sleep-now-cover')).toBeTruthy();
    expect(byTestId(root, 'sleep-now-name')).toBeTruthy();
    expect(byTestId(root, 'sleep-now-remain')).toBeTruthy();
    expect(byTestId(root, 'sleep-now-progress')).toBeTruthy();
    expect(byTestId(root, 'sleep-toggle-play')).toBeTruthy();
    expect(byTestId(root, 'sleep-stop')).toBeTruthy();
    // 初始态：60 档 / 雨声（场景档）选中，未播放，剩余 60:00（CHK-4 + 20261117 收敛 + 20261202 六档合并）
    expectSelected(root, 'sleep-timer-opt-60', true);
    expectSelected(root, 'sleep-timer-opt-30', false);
    expectSelected(root, 'sleep-noise-opt-rain', true);
    expectSelected(root, 'sleep-toggle-play', false);
    expect(texts).toContain('剩余 60:00');
    // AC-22 未知态（未注入 state 帧 / online 未上报）不渲染离线提示（回归锚点，全量断言见 MoeCatSleepOfflineHintIT）
    expect(root.root.findAll((n: any) => n.props?.testID === 'sleep-offline-hint').length).toBe(0);
  });

  // 断言②：交互下发——选中迁移 + 每次点击恰一次请求 + 播放条联动 + 停止重置（AC-4/AC-5/AC-6/AC-8/AC-11/AC-14/AC-16）
  test('IT-11② AC-4/AC-5/AC-6/AC-8/AC-11/AC-14/AC-16 interactions move selection, fire one request per click and sync the bar', async () => {
    const root = await mountOnSleepTab();
    // 2026-11-08 用户裁定：首页挂载会主动拉取设备台账（120ms 合并窗口后发出）——先等其
    // 发出并结算，再进入「每次点击恰一次上行」的逐条基线断言
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    const press = async (testId: string): Promise<{ method: string; path: string; body?: unknown }> => {
      const before = sentSpecs.length;
      await act(async () => {
        byTestId(root, testId).props.onPress();
        await flushRequests();
      });
      // 每次点击恰一次上行请求（方法/路径/参数形状在各自断言核对）
      expect(sentSpecs.length).toBe(before + 1);
      return sentSpecs[sentSpecs.length - 1];
    };

    // 定时档连点：选中态迁移且恰一档选中（AC-4），剩余重置为该档总秒数（AC-6）
    let spec = await press('sleep-timer-opt-30');
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/timer', body: { minutes: 30 } });
    expectSelected(root, 'sleep-timer-opt-30', true);
    expectSelected(root, 'sleep-timer-opt-60', false);
    expect(hostTexts(root)).toContain('剩余 30:00');

    spec = await press('sleep-timer-opt-0');
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/timer', body: { minutes: 0 } });
    expectSelected(root, 'sleep-timer-opt-0', true);
    expect(hostTexts(root)).toContain('持续播放中'); // AC-6 持续播放口径

    spec = await press('sleep-timer-opt-90');
    expect(hostTexts(root)).toContain('剩余 90:00');

    // 场景点击（20261202_sleep-ui-merge-scene）：白噪音档即场景档，一次 /noise 请求，
    // 主题绑定与下发由服务端既有链路自动完成（UI 不再发 /theme 请求）
    spec = await press('sleep-noise-opt-fireplace');
    // AC-11（20261117 收敛）：请求体直发档位 id，无 toRealSceneId 归一
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/noise', body: { noise: 'fireplace' } });
    expectSelected(root, 'sleep-noise-opt-fireplace', true);
    expectSelected(root, 'sleep-toggle-play', true); // 播放态转播放中
    expect(hostTexts(root)).toContain('壁炉');

    // 播放/暂停翻转 + 停止重置（AC-14）
    spec = await press('sleep-toggle-play');
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/play', body: { playing: false } });
    expectSelected(root, 'sleep-toggle-play', false);
    spec = await press('sleep-toggle-play');
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/play', body: { playing: true } });
    expectSelected(root, 'sleep-toggle-play', true);
    spec = await press('sleep-stop');
    expect(spec).toMatchObject({ method: 'POST', path: '/xiaozhi/app/sleep/stop', body: {} });
    expectSelected(root, 'sleep-toggle-play', false); // 播放态转暂停图形
    expect(hostTexts(root)).toContain('剩余 90:00'); // 剩余重置为当前档总秒数
  });

  // 断言③：倒计时——虚拟时钟推进 3 秒恰减 3、减至 0 转停止、持续播放档不减（AC-18）
  test('IT-11③ AC-18 virtual clock ticks exactly one second per second and honors both boundaries', async () => {
    // 虚拟时钟只伪造 setInterval 等；setTimeout 保持真实（装配链过渡等待与请求防抖依赖真实 setTimeout）
    jest.useFakeTimers({ doNotFake: ['setTimeout'] });
    const root = await mountOnSleepTab();
    // 进入播放态（初始 60 分钟档）
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 150));
    });
    expect(hostTexts(root)).toContain('剩余 60:00');

    await act(async () => {
      jest.advanceTimersByTime(3000);
      await Promise.resolve();
    });
    expect(hostTexts(root)).toContain('剩余 59:57'); // 3 秒 → 恰减 3

    // 减至 0：播放态转停止、剩余呈 0 值口径（AC-18 边界）
    await inject('sleep', 1, { remain: 2 });
    await act(async () => {
      jest.advanceTimersByTime(2000);
      await Promise.resolve();
    });
    expect(hostTexts(root)).toContain('剩余 0:00');
    expectSelected(root, 'sleep-toggle-play', false);

    // 持续播放档：推进 3 秒口径不变（AC-18 边界）
    await act(async () => {
      byTestId(root, 'sleep-timer-opt-0').props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 150));
    });
    await act(async () => {
      byTestId(root, 'sleep-toggle-play').props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 150));
    });
    await act(async () => {
      jest.advanceTimersByTime(3000);
      await Promise.resolve();
    });
    expect(hostTexts(root)).toContain('持续播放中');
    expectSelected(root, 'sleep-toggle-play', true);
  });

  // 断言④：回填——部分字段帧仅更新带到字段；未登记事件无呈现变化（AC-17）
  test('IT-11④ AC-17 partial sleep frames merge only carried fields; unregistered events change nothing', async () => {
    const root = await mountOnSleepTab();
    await inject('sleep', 1, { remain: 1200 });
    expect(hostTexts(root)).toContain('剩余 20:00'); // 仅剩余变化
    expectSelected(root, 'sleep-noise-opt-rain', true); // 场景档保持（噪音+主题单维度）
    expectSelected(root, 'sleep-toggle-play', false); // 播放态保持

    await inject('sleep', 2, { playing: false });
    expectSelected(root, 'sleep-toggle-play', false); // 播放态显式 false（仍保持）
    expect(hostTexts(root)).toContain('剩余 20:00'); // 剩余保持

    // 未登记事件：机制层整帧丢弃，本组件无呈现变化
    await inject('bogus-event', 3, { remain: 1 });
    expect(hostTexts(root)).toContain('剩余 20:00');
    // 非法字段：忽略不崩溃、不写入
    await inject('sleep', 4, { noise: 'not-a-noise', remain: 'x', bogus: true });
    expect(hostTexts(root)).toContain('剩余 20:00');
    expectSelected(root, 'sleep-noise-opt-rain', true);
  });

  // 断言⑤：去入口——渲染树与导航注册表均无「屏幕主题」入口 / SleepTheme 子屏（AC-9，20261117_sleep-converge-real）
  test('IT-11⑤ AC-9 no screen-theme entry, no SleepTheme screen in the render tree or the nav registry', async () => {
    const root = await mountOnSleepTab();
    // 渲染树：入口胶囊（sleep-screen-theme）与子屏文案命中 0
    expect(root.root.findAll((n: any) => n.props?.testID === 'sleep-screen-theme')).toHaveLength(0);
    expect(hostTexts(root)).not.toContain('屏幕主题');
    // 子屏文件已物理删除（AC-9 判据：SleepThemeSettingsScreen 文件不存在）
    expect(fs.existsSync('src/moecat/sleep/SleepThemeSettingsScreen.tsx')).toBe(false);
    // 导航注册表：无 SleepTheme 行（id 联合类型已删除该成员，按字符串集合比对），注册表恰 28 行
    expect(MOECAT_SCREENS.map((s) => String(s.id))).not.toContain('SleepTheme');
    expect(MOECAT_SCREENS).toHaveLength(28);
  });

  // 断言⑥：静态——页面/组件文件零定时器/分区直写/帧通道字面量/命令名（AC-19，与 S 系单测互证）
  test('IT-11⑥ AC-19 static assertions: pages hold zero timers, partition writes, frame/channel literals, command names', () => {
    for (const file of listSleepSourceFiles()) {
      if (/\/(state|index)\.ts$/.test(file)) {
        continue; // 登记模块豁免（tick 单定时器与唯一分区写入口所在，INV-3/DEC-4）
      }
      expect({ file, hits: scanPageForbidden(file) }).toEqual({ file, hits: [] });
    }
    for (const file of listSleepSourceFiles()) {
      expect({ file, hits: scanCommandNameLiterals(file) }).toEqual({ file, hits: [] });
    }
  });
});
