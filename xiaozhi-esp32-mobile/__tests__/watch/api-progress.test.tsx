/**
 * Watch 屏下发进度轮询单测（T13 / 20261112_watch-align-themes，AC-28）。
 * 覆盖：getClockProgress 请求形态（legacy 透传）、1s 轮询间隔、completed/failed 终态复位、
 *       连续 120s 无字节进展判超时（banner + 停轮询）、progress=-1 无总量 40% 占位 + received/1MB 文案。
 * 替身：真实 comm + sim 通道回环应答（registerSimResponder），不真连后端；
 *       jest fake timers 驱动 1s 轮询与 120s 超时（advanceTimersByTime 同步推进虚钟 + act 冲刷微任务）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { act } from 'react-test-renderer';
import { WatchScreen } from '../../src/moecat/watch/WatchScreen';
import { getClockProgress } from '../../src/moecat/watch/api';
import type { ClockProgressTask } from '../../src/moecat/watch/api';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { getComm } from '../../src/moecat/comm/comm';
import { installSimChannel, resetAllRegistries } from '../helpers/it-utils';
import { render, textOf } from '../helpers/test-utils';

/** 服务端 /clock/list legacy 原始体（data 键，经 normalize 透传形状） */
const PACKS = [
  {
    id: 'cat-classic',
    name: '经典款',
    package_type: 'normal',
    is_default: true,
    default_theme_id: 'monday',
    items: [],
  },
  {
    id: 'cat-week-7d',
    name: '猫娘七天（自动切换）',
    package_type: 'week',
    is_default: false,
    default_theme_id: 'monday',
    items: [1, 2, 3, 4, 5, 6, 7].map((weekday) => ({ weekday, theme_id: `t${weekday}`, name: `星期${weekday}` })),
  },
];

const LEGACY_LIST = { success: true, count: PACKS.length, data: PACKS };

/** 轮询应答剧本：逐次出队；耗尽后重复最后一项 */
let progressScript: ClockProgressTask[] = [];
let progressCalls = 0;
let specs: Array<{ method: string; path: string; query?: Record<string, string | number | boolean> }> = [];

function task(partial: Partial<ClockProgressTask>): ClockProgressTask {
  return {
    task_id: 'task-1',
    progress: 0,
    received: 0,
    total: 1024,
    status: 'downloading',
    ...partial,
  };
}

function installResponder(): void {
  registerSimResponder((spec) => {
    specs.push(spec as { method: string; path: string; query?: Record<string, string | number | boolean> });
    if (spec.path === '/xiaozhi/clock/list') {
      return { ok: true, code: 'OK', data: LEGACY_LIST };
    }
    if (spec.path.startsWith('/xiaozhi/clock/update/')) {
      return { ok: true, code: 'OK', data: { success: true, code: 'OK', message: '已下发', task_id: 'task-1' } };
    }
    if (spec.path === '/xiaozhi/clock/progress') {
      progressCalls += 1;
      const body = progressScript.length > 0
        ? (progressScript.shift() as ClockProgressTask)
        : progressScriptLast;
      return { ok: true, code: 'OK', data: { success: true, task: body } };
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
}

// 剧本耗尽后的恒定应答（超时用例：received 恒定不进展）
let progressScriptLast: ClockProgressTask = task({ progress: 40, received: 400 });

/** 本文件渲染的树（afterEach 统一卸载） */
const trees: any[] = [];

/** fake timers 内渲染并等过初始 load 的 120ms 合并窗口 */
async function renderWatch(): Promise<any> {
  const tree = await render(<WatchScreen />); // act 内 create + 初始 effect（load 发出 list 请求）
  await flushAdvance(250); // 过统一封装 120ms 合并窗口，清单应答落地
  trees.push(tree);
  return tree;
}

/** 卸载本文件渲染的全部树（清除轮询/预览定时器，防跨用例泄漏） */
async function unmountTrees(): Promise<void> {
  for (const tree of trees.splice(0)) {
    await act(async () => {
      tree.unmount();
    });
  }
}

async function flushAdvance(ms: number): Promise<void> {
  await act(async () => {
    jest.advanceTimersByTime(ms);
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  installSimChannel();
  progressScript = [];
  progressCalls = 0;
  specs = [];
  progressScriptLast = task({ progress: 40, received: 400 });
  installResponder();
  jest.useFakeTimers();
});

afterEach(async () => {
  registerSimResponder(null);
  await unmountTrees();
  jest.useRealTimers();
  jest.restoreAllMocks();
});

describe('AC-28 getClockProgress（legacy 形状透传）', () => {
  test('AC-28 getClockProgress 打到 GET /xiaozhi/clock/progress?task_id=，应答 legacy { success, task } 透传', async () => {
    progressScript = [task({ task_id: 'task-9', progress: 55, received: 600, status: 'downloading' })];
    const pending = getClockProgress('task-9');
    await flushAdvance(250); // 过统一封装 120ms 合并窗口
    const res = await pending;
    expect(specs).toHaveLength(1);
    expect(specs[0].method).toBe('GET');
    expect(specs[0].path).toBe('/xiaozhi/clock/progress');
    expect(specs[0].query).toEqual({ task_id: 'task-9' });
    expect(res.ok).toBe(true);
    expect(res.data?.task?.task_id).toBe('task-9');
    expect(res.data?.task?.progress).toBe(55);
  });
});

describe('AC-28 应用后进度轮询状态机', () => {
  test('AC-28 应用返回 task_id → 1s 间隔轮询（999ms 不发、跨过 1s 才发第 1 次）', async () => {
    progressScript = [task({ progress: 40, received: 400 })];
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250); // update 应答 → 启动轮询
    const updateCount = specs.filter((s) => s.path === '/xiaozhi/clock/update/cat-classic').length;
    expect(updateCount).toBe(1);
    // 999ms：未到 1s 间隔，零轮询
    await flushAdvance(999);
    expect(progressCalls).toBe(0);
    // 再推进 200ms（覆盖 1s 轮询点 + 120ms 合并窗口）：恰发 1 次进度查询
    await flushAdvance(200);
    expect(progressCalls).toBe(1);
    // 按钮内呈现百分比
    expect(textOf(tree.toJSON())).toContain('40%');
  });

  test('AC-28 progress=-1 无总量 → 进度条 40% 占位 + received/1MB 文案', async () => {
    progressScript = [task({ progress: -1, received: 419430, total: 0 })]; // 419430/1048576 ≈ 0.4MB
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250);
    await flushAdvance(1500); // 第 1 次轮询
    const texts = textOf(tree.toJSON());
    expect(texts).toContain('0.4MB/1MB');
    // 进度条宽度按 40% 占位
    const bar = tree.root.find((n: any) => n.props?.testID === 'watch-progress-bar');
    const fillStyle = Array.isArray(bar.props.style) ? bar.props.style : [bar.props.style];
    const width = fillStyle.find((s: any) => s && s.width !== undefined)?.width;
    expect(width).toBe('40%');
  });

  test('AC-28 completed 终态复位：成功 banner、按钮恢复可用、轮询停止', async () => {
    progressScript = [task({ progress: 40, received: 400 }), task({ progress: 100, received: 1024, status: 'completed' })];
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250);
    await flushAdvance(1500); // 第 1 次：downloading 40%
    expect(textOf(tree.toJSON())).not.toContain('下发成功，时钟主题已更新');
    await flushAdvance(1500); // 第 2 次：completed
    const texts = textOf(tree.toJSON());
    expect(texts).toContain('下发成功，时钟主题已更新');
    // 终态复位：按钮恢复可用（不再禁用），按钮文案回到「应用到小泡泡」
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(btn.props.disabled).toBe(false);
    expect(texts).toContain('应用到小泡泡');
    // 轮询停止：再推进 5s，进度查询次数不变
    const stopped = progressCalls;
    await flushAdvance(5000);
    expect(progressCalls).toBe(stopped);
  });

  test('AC-28 failed 终态复位：banner 展示 detail、轮询停止、按钮复位', async () => {
    progressScript = [
      task({ progress: 40, received: 400 }),
      task({ progress: 40, received: 400, status: 'failed', detail: '设备下载超时，已保持当前主题' }),
    ];
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250);
    await flushAdvance(1500);
    await flushAdvance(1500);
    expect(textOf(tree.toJSON())).toContain('设备下载超时，已保持当前主题');
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(btn.props.disabled).toBe(false);
    const stopped = progressCalls;
    await flushAdvance(5000);
    expect(progressCalls).toBe(stopped);
  });

  test('AC-28 连续 120s 无字节进展判超时：banner 文案 + 停止轮询 + 按钮复位', async () => {
    // 恒定应答：received 恒 400 不进展（剧本耗尽后重复最后一项）
    progressScriptLast = task({ progress: 40, received: 400 });
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250);
    // 逐步推进：每步 1.5s 覆盖 1s 轮询 + 120ms 合并窗口；130 步 ≈ 195s > 120s
    for (let i = 0; i < 130; i += 1) {
      await flushAdvance(1500);
    }
    const texts = textOf(tree.toJSON());
    expect(texts).toContain('下发超时（进度长时间无变化），请到设备查看或重试');
    // 超时终态复位：按钮恢复可用、轮询停止
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(btn.props.disabled).toBe(false);
    const stopped = progressCalls;
    await flushAdvance(10000);
    expect(progressCalls).toBe(stopped);
  });

  test('AC-28 轮询期间按钮禁用（pushing）；应用失败（业务码）不进入轮询', async () => {
    // 失败分支：update 返回业务失败
    registerSimResponder((spec) => {
      specs.push(spec as any);
      if (spec.path === '/xiaozhi/clock/list') {
        return { ok: true, code: 'OK', data: LEGACY_LIST };
      }
      if (spec.path.startsWith('/xiaozhi/clock/update/')) {
        return { ok: false, code: 'DEVICE_OFFLINE', message: '默认设备「小泡泡」未在线' };
      }
      return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
    });
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250);
    const texts = textOf(tree.toJSON());
    expect(texts).toContain('默认设备「小泡泡」未在线');
    // 失败复位：按钮恢复可用、零进度查询
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(btn.props.disabled).toBe(false);
    expect(progressCalls).toBe(0);
    // 成功异步路径的 pushing 禁用态
    registerSimResponder((spec) => {
      specs.push(spec as any);
      if (spec.path === '/xiaozhi/clock/list') {
        return { ok: true, code: 'OK', data: LEGACY_LIST };
      }
      if (spec.path.startsWith('/xiaozhi/clock/update/')) {
        return { ok: true, code: 'OK', data: { success: true, code: 'OK', task_id: 'task-1' } };
      }
      if (spec.path === '/xiaozhi/clock/progress') {
        progressCalls += 1;
        return { ok: true, code: 'OK', data: { success: true, task: task({ progress: 40, received: 400 }) } };
      }
      return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
    });
    await act(async () => {
      btn.props.onPress();
    });
    await flushAdvance(250); // update 应答 → 轮询已启动（pushing）
    const pushingBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(pushingBtn.props.disabled).toBe(true); // pushing 期间禁用
    // 全程零未授权请求（comm 计数器口径：失败请求已计，轮询计数见上）
    expect(getComm().getCounters().sent).toBeGreaterThan(0);
  });
});
