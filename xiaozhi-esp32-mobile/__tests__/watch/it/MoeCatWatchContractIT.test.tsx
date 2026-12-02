/**
 * IP-8 / IT-14（MoeCatWatchContractIT · 20261112_watch-align-themes）：
 * Watch 屏契约对齐重写真装配链（5 组断言照 integration-test.md IP-8 小节）。
 * 链路：统一外壳（title-back）→ 真渲染 MoeCatApp 全链（Store → LaunchGate → Comm(sim) → Navigator
 *       → 外壳 + WatchScreen，不桩屏）→ watch/api.ts（list/update/progress 经统一请求封装）
 *       → sim 通道应答（stub 形状对齐服务端 legacy 原始体：{success, count, data} / {success, task}，
 *         经真实通道 normalize 透传注入，不直喂 props）。
 * 包样本（对齐 T12 服务端 data/clock/index.json 交付口径）：经典款 / 极简款（normal）、猫娘七天（week，weekdays 1~7）。
 * 定时器口径：装配与断言③⑤用真实定时器（沿 MoeCatHeaderBackIT/WatchClockThemeIT 实跑先例）；
 *             断言④的 120s 超时在装配完成后切 jest fake timers 驱动虚钟（advanceTimersByTime 同步推进 + act 冲刷）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { navigateTo } from '../../../src/moecat/nav';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../../src/moecat/comm/types';
import { getComm } from '../../../src/moecat/comm/comm';
import { registerDevicesSlice, applyServerList } from '../../../src/moecat/device/store';
import {
  installSimChannel,
  resetAllRegistries,
  hostTexts,
  act,
  mountApp,
  unmountAllTrees,
} from '../../helpers/it-utils';

/** 包样本（legacy 形状，对齐 server clock_handler._package_items 输出 + is_default 置顶标记） */
const PACKS = [
  {
    id: 'cat-classic',
    name: '经典款',
    cover: 'cover.jpg',
    type: 'package',
    package_type: 'normal',
    url: '/xiaozhi/clock/download/cat-classic',
    is_default: true,
    default_theme_id: 'monday',
    items: [],
  },
  {
    id: 'cat-minimal',
    name: '极简款',
    cover: 'cover.jpg',
    type: 'package',
    package_type: 'normal',
    url: '/xiaozhi/clock/download/cat-minimal',
    is_default: false,
    default_theme_id: 'sunday',
    items: [],
  },
  {
    id: 'cat-week-7d',
    name: '猫娘七天（自动切换）',
    cover: 'cover.jpg',
    type: 'package',
    package_type: 'week',
    url: '/xiaozhi/clock/download/cat-week-7d',
    is_default: false,
    default_theme_id: 'monday',
    items: [1, 2, 3, 4, 5, 6, 7].map((weekday) => ({
      weekday,
      theme_id: `t${weekday}`,
      name: ['星期一', '星期二', '星期三', '星期四', '星期五', '星期六', '星期日'][weekday - 1],
    })),
  },
];

/** 服务端 /clock/list legacy 原始体（handle_list 形状：{ success, count, data }） */
const LEGACY_LIST = { success: true, count: PACKS.length, data: PACKS };

/** 服务端 /clock/progress legacy 原始体（handle_progress 形状：{ success, task }） */
const TASK_DOWN = { task_id: 'task-it', progress: 40, received: 400, total: 1024, status: 'downloading' };
const TASK_DONE = { task_id: 'task-it', progress: 100, received: 1024, total: 1024, status: 'completed' };
const TASK_STALL = { task_id: 'task-it', progress: 40, received: 400, total: 1024, status: 'downloading' };

/** 轮询应答模式：sequence=按次序 [down, done]（断言③）；stall=恒定不进展（断言④） */
let progressMode: 'sequence' | 'stall' = 'sequence';
let progressCalls = 0;
let specs: Array<{ method: string; path: string; query?: Record<string, string | number | boolean>; body?: unknown }> = [];

/** legacy 原始体 → 经真实通道 normalize 透传后的统一响应体（MoeCatResponse.data = 原始响应对象） */
function legacy(body: unknown): MoeCatResponse {
  return { ok: true, code: 'OK', data: body };
}

function installResponder(): void {
  // 设备端表盘配置模拟状态（20261126_clock-device-config：GET 读 / POST 写同源）
  let deviceUse24h = true;
  registerSimResponder((spec) => {
    specs.push(spec as { method: string; path: string; query?: Record<string, string | number | boolean>; body?: unknown });
    if (spec.path === '/xiaozhi/clock/list') {
      return legacy(LEGACY_LIST);
    }
    if (spec.path === '/xiaozhi/clock/device-config') {
      if (spec.method === 'GET') {
        return legacy({ success: true, source: 'device', device_online: true, package_id: '', use_24h: deviceUse24h });
      }
      deviceUse24h = Boolean((spec.body as { use_24h?: boolean })?.use_24h);
      return legacy({ success: true, source: 'device', use_24h: deviceUse24h });
    }
    if (spec.path === '/xiaozhi/clock/update/cat-classic') {
      return legacy({ success: true, code: 'OK', message: '已向默认设备「小泡泡」异步下发时钟主题更新', task_id: 'task-it' });
    }
    if (spec.path === '/xiaozhi/clock/progress') {
      progressCalls += 1;
      if (progressMode === 'stall') {
        return legacy({ success: true, task: TASK_STALL });
      }
      // sequence：第 1 次 downloading 40%，其后 completed
      return legacy({ success: true, task: progressCalls >= 2 ? TASK_DONE : TASK_DOWN });
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
}

async function wait(ms: number): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, ms));
}

/** 真装配打开 Watch 屏：mountApp → navigateTo('Watch') → 等 list 应答落地 */
async function openWatch(): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo('Watch');
    await wait(400); // 导航过渡 + list 请求 120ms 合并窗口 + 应答结算
  });
  return root;
}

/** 宿主 JSON 树按 testID 计数（testID 落宿主节点，一节点一计） */
function countByTestId(root: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    for (const child of node.children ?? []) walk(child);
  };
  walk(root.toJSON());
  return count;
}

/** 按 testID 取 Text 节点直接文本（实例树） */
function textByTestId(root: any, testId: string): string {
  const node = root.root.find((n: any) => n.props?.testID === testId);
  const children = Array.isArray(node.props.children) ? node.props.children : [node.props.children];
  return children.filter((c: any) => typeof c === 'string').join('');
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '小泡泡', isDefault: true, status: 'online' }]);
  progressMode = 'sequence';
  progressCalls = 0;
  specs = [];
  installSimChannel();
  installResponder();
});

afterEach(() => {
  registerSimResponder(null);
  unmountAllTrees();
  jest.useRealTimers();
  jest.restoreAllMocks();
});

describe('IP-8 MoeCatWatchContractIT（IT-14 · 20261112_watch-align-themes）', () => {
  // 断言①（AC-25）：屏内自绘返回/标题头部节点数 0——返回与标题由统一外壳（title-back）承担
  test('IT-14① AC-25 屏内零自绘返回与标题节点，统一外壳承担返回与头部', async () => {
    const root = await openWatch();
    expect(countByTestId(root, 'watch-screen')).toBe(1); // 屏根仍在
    expect(countByTestId(root, 'watch-back')).toBe(0); // 屏内零自绘返回按钮（旧实现的 watch-back 已删）
    expect(countByTestId(root, 'nav-shell-back')).toBe(1); // 统一外壳返回按钮恰 1
    expect(countByTestId(root, 'nav-shell-header')).toBe(1); // 统一外壳标题头部恰 1
    expect(hostTexts(root).join()).toContain('时钟表盘'); // 标题由外壳渲染（nav.title.Watch）
  }, 30000);

  // 断言②（AC-25）：页内呈现齐备——通用预览圆盘 + 两行开关卡片（自绘）+ 4 列包网格置顶角标 + 应用按钮；week 选中开 7 张星期网格卡
  test('IT-14② AC-25 圆盘预览/星期自动切换开关/24h 开关/包网格置顶角标/应用按钮齐备；week 选中开 7 张星期网格卡', async () => {
    const root = await openWatch();
    const texts = hostTexts(root).join('|');
    // 页内元素齐备（原型逐元素对齐后的 testID 面）
    expect(countByTestId(root, 'watch-preview-dial')).toBe(1);
    expect(countByTestId(root, 'watch-switch-row-auto')).toBe(1);
    expect(countByTestId(root, 'watch-switch-row-24h')).toBe(1);
    expect(countByTestId(root, 'watch-switch-thumb-auto')).toBe(1);
    expect(countByTestId(root, 'watch-switch-thumb-24h')).toBe(1);
    expect(texts).toContain('按星期自动切换');
    expect(texts).toContain('24 小时制');
    expect(texts).toContain('应用到小泡泡');
    // normal 网格（清单驱动）：is_default（经典款）置顶 + 「当前」角标恰 1
    expect(texts).toContain('经典款');
    expect(texts).toContain('极简款');
    expect(texts.indexOf('经典款')).toBeLessThan(texts.indexOf('极简款'));
    expect(countByTestId(root, 'watch-badge-current')).toBe(1);
    // week 模式 → watch-week-grid 渲染 7 张星期网格卡（统一样式、不区分今天，AC-32）
    const thumbAuto = root.root.find(
      (n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function',
    );
    await act(async () => {
      thumbAuto.props.onPress();
      await wait(50);
    });
    expect(countByTestId(root, 'watch-week-grid')).toBe(1);
    for (let weekday = 1; weekday <= 7; weekday += 1) {
      expect(countByTestId(root, `watch-week-card-${weekday}`)).toBe(1);
    }
    const weekTexts = hostTexts(root).join('|');
    for (const day of ['星期一', '星期二', '星期三', '星期四', '星期五', '星期六', '星期日']) {
      expect(weekTexts).toContain(day);
    }
  }, 30000);

  // 断言③（AC-28）：应用 normal 包 → update 恰发 1 次，task_id 轮询 1s 间隔、按钮内进度、终态复位
  test('IT-14③ AC-28 应用经典款 → update 恰 1 次 + 1s 轮询按钮内进度 + completed 终态复位', async () => {
    const root = await openWatch();
    // 选中经典款（normal 包，is_default 置顶缺省已选中）并应用（「应用到小泡泡」按钮 testID 固定）
    const classicCard = root.root.find((n: any) => n.props?.testID === 'watch-pkg-card-cat-classic');
    await act(async () => {
      classicCard.props.onPress();
      await wait(50);
    });
    const applyBtn = root.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
      await wait(300); // update 请求 120ms 合并窗口 + 应答
    });
    // update 恰发 1 次：GET /xiaozhi/clock/update/cat-classic，无演示命令字面量
    const updates = specs.filter((s) => s.path === '/xiaozhi/clock/update/cat-classic');
    expect(updates).toHaveLength(1);
    expect(updates[0].method).toBe('GET');
    expect(JSON.stringify(updates[0].body ?? {})).not.toMatch(/"(cmd|net|sim)"/);
    // 1s 间隔轮询：恰 1 次进度查询 + 按钮内进度呈现
    await act(async () => {
      await wait(1300);
    });
    expect(progressCalls).toBe(1);
    expect(hostTexts(root).join()).toContain('40%');
    // 再一轮询：completed 终态 → 成功 banner + 按钮复位
    await act(async () => {
      await wait(1400);
    });
    expect(progressCalls).toBe(2);
    expect(hostTexts(root).join()).toContain('下发成功，时钟主题已更新');
    const resetBtn = root.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(resetBtn.props.disabled).toBe(false);
    // 终态复位后轮询停止
    const stopped = progressCalls;
    await act(async () => {
      await wait(2500);
    });
    expect(progressCalls).toBe(stopped);
  }, 30000);

  // 断言④（AC-28）：120s 无字节进展 → 超时 banner（装配用真实定时器，120s 由 fake timers 虚钟驱动）
  test('IT-14④ AC-28 连续 120s 无字节进展 → 超时 banner + 停止轮询', async () => {
    const root = await openWatch();
    progressMode = 'stall'; // received 恒 400 不进展
    jest.useFakeTimers();
    try {
      const applyBtn = root.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
      await act(async () => {
        applyBtn.props.onPress();
      });
      await act(async () => {
        jest.advanceTimersByTime(300); // update 应答 → 启动轮询
      });
      // 每步 1.5s（覆盖 1s 轮询间隔 + 120ms 合并窗口），130 步 ≈ 195s > 120s
      for (let i = 0; i < 130; i += 1) {
        await act(async () => {
          jest.advanceTimersByTime(1500);
        });
      }
    } finally {
      jest.useRealTimers();
    }
    expect(hostTexts(root).join()).toContain('下发超时（进度长时间无变化），请到设备查看或重试');
    const resetBtn = root.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(resetBtn.props.disabled).toBe(false); // 超时终态复位按钮
    // 轮询已停止（真实定时器下再等一段，计数不变）
    const stopped = progressCalls;
    await act(async () => {
      await wait(1500);
    });
    expect(progressCalls).toBe(stopped);
  }, 60000);

  // 断言⑤（AC-29 · 20261126_clock-device-config 新契约）：24h 开关切换即时改预览
  // 文本格式（24h↔12h 含上午/下午标识），且经 POST 写设备端真源（恰 2 次）
  test('IT-14⑤ AC-29 24h 开关切换即时改预览格式且 POST 写设备恰 2 次', async () => {
    const root = await openWatch();
    // 默认 24h：HH:mm（任意真实时刻均无上午/下午标识）
    expect(textByTestId(root, 'watch-dial-time')).toMatch(/^\d{2}:\d{2}$/);
    const sw = root.root.find(
      (n: any) => n.props?.testID === 'watch-switch-thumb-24h' && typeof n.props?.onPress === 'function',
    );
    // 切 12h：带上午/下午标识（自绘开关 onPress 翻转）
    await act(async () => {
      sw.props.onPress();
      await wait(300); // POST 写设备 + 回滚窗口均已过
    });
    expect(textByTestId(root, 'watch-dial-time')).toMatch(/上午|下午/);
    // 再切回 24h
    await act(async () => {
      sw.props.onPress();
      await wait(300);
    });
    expect(textByTestId(root, 'watch-dial-time')).toMatch(/^\d{2}:\d{2}$/);
    // 上行契约：device-config 恰 1 GET（进页拉真源）+ 2 POST（切换写设备），
    // 推送/更新路径零请求（装配期请求不计入差值）
    const cfgCalls = specs.filter((s) => s.path === '/xiaozhi/clock/device-config');
    expect(cfgCalls.filter((s) => s.method === 'GET')).toHaveLength(1);
    const postCalls = cfgCalls.filter((s) => s.method === 'POST');
    expect(postCalls).toHaveLength(2);
    expect((postCalls[0].body as { use_24h?: boolean })?.use_24h).toBe(false);
    expect((postCalls[1].body as { use_24h?: boolean })?.use_24h).toBe(true);
    expect(specs.filter((s) => s.path.startsWith('/xiaozhi/clock/update') || s.path.startsWith('/xiaozhi/clock/progress'))).toHaveLength(0);
  }, 30000);
});
