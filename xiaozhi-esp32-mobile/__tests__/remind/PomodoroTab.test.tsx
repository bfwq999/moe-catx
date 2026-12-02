/**
 * PomodoroTab unit tests (owner 20261102_moecat-remind, tasks.md T14; mirror tree of
 * src/moecat/remind/PomodoroTab.tsx). Real component + real partition + real sim channel;
 * Jest fake timers advance the real debounce window and the real setInterval clock
 * (the state machine itself is never stubbed).
 * Coverage: AC-15 initial shape, AC-16 gear select semantics, AC-17 second tick + ring
 * progress ratio (error <= 0.01), AC-18 phase/round transitions incl. final stop,
 * AC-19 pause freeze + reset, AC-20 request-gated start / in-flight dedup / unmount cleanup.
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import { registerRemindSlice } from '../../src/moecat/remind/state';
import { REMIND_SLICE_ID } from '../../src/moecat/remind/state';
import type { PomodoroRuntime, RemindSliceState } from '../../src/moecat/remind/types';
import { PomodoroTab } from '../../src/moecat/remind/PomodoroTab';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({ ok: true, data: {} });

function readRuntime(): PomodoroRuntime {
  return (store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState).runtime;
}

function readConfig(): { focusMinutes: number; restMinutes: number; rounds: number } {
  return (store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState).pomodoro;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodeByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id)[0];
}

/** Advance past the 120ms request merge window and flush the promise chain. */
async function flushRequests(): Promise<void> {
  await act(async () => {
    await jest.advanceTimersByTimeAsync(140);
  });
}

async function renderTab(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(<PomodoroTab />);
  });
  return tree;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  jest.useFakeTimers();
  __resetStoreForTest();
  __resetCommForTest();
  captured = [];
  // Server-echo behavior per API-6: the response carries the currently effective config
  // (the requested gear for 'config', the stored config otherwise).
  respond = (spec) => {
    const body = (spec.body ?? {}) as { action?: string; focusMinutes?: number; restMinutes?: number };
    const pomodoro =
      body.action === 'config'
        ? { focusMinutes: body.focusMinutes ?? 25, restMinutes: body.restMinutes ?? 5, rounds: 4 }
        : { focusMinutes: 25, restMinutes: 5, rounds: 4 };
    return { ok: true, code: 'OK', message: '', data: { pomodoro } };
  };
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return respond(spec) as never;
  });
  installChannel(createSimChannel({}) as CommChannel);
  registerRemindSlice();
});

afterEach(() => {
  jest.useRealTimers();
  registerSimResponder(null);
  __resetCommForTest();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('20261102_moecat-remind PomodoroTab (T14)', () => {
  test('AC-15 initial render: 25:00 focus round 1 of 4 with the start button', async () => {
    const tree = await renderTab();
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('25:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-phase').props.children).toBe('专注中');
    expect(nodeByTestID(tree.root, 'remind-pomo-round').props.children).toBe('第 1 / 4 轮');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    expect(readRuntime()).toEqual({ phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: false });
    // progress circle starts empty (full remaining)
    const circle = nodeByTestID(tree.root, 'remind-pomo-ring-progress');
    expect(circle.props.strokeDashoffset).toBeCloseTo(circle.props.strokeDasharray, 6);
  });

  test('AC-16 focus gear select resets to the gear total; rest gear only changes the rest total', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-focus-gear-15').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)?.body).toEqual({ action: 'config', focusMinutes: 15, restMinutes: 5 });
    expect(readConfig().focusMinutes).toBe(15);
    expect(readRuntime()).toEqual({ phase: 'focus', totalSeconds: 900, remainingSeconds: 900, round: 1, running: false });
    await act(async () => {
      await jest.advanceTimersByTimeAsync(3000); // no ticks: the clock never started
    });
    expect(readRuntime().remainingSeconds).toBe(900);
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('15:00');

    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-rest-gear-10').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)?.body).toEqual({ action: 'config', focusMinutes: 15, restMinutes: 10 });
    expect(readConfig().restMinutes).toBe(10);
    expect(readRuntime().remainingSeconds).toBe(900); // current remaining unchanged (AC-16)
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('15:00');
  });

  test('AC-17 start posts once, the clock ticks every second, and the ring ratio stays within 0.01', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    expect(captured).toHaveLength(1);
    expect(captured[0]).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/pomodoro', body: { action: 'start', focusMinutes: 25, restMinutes: 5 } });
    expect(readRuntime().running).toBe(true); // clock starts only after success
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('暂停');

    await act(async () => {
      await jest.advanceTimersByTimeAsync(1000);
    });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('24:59');
    const circle = nodeByTestID(tree.root, 'remind-pomo-ring-progress');
    const circumference = circle.props.strokeDasharray as number;
    const ratio = 1 - (circle.props.strokeDashoffset as number) / circumference;
    expect(Math.abs(ratio - 1 / 1500)).toBeLessThanOrEqual(0.01);
  });

  test('AC-18 focus zero switches to rest; fourth-round rest zero stops at round 4', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    // 1500 one-second ticks: focus runs out and flips to rest with the full rest seconds
    await act(async () => {
      await jest.advanceTimersByTimeAsync(1500 * 1000);
    });
    expect(readRuntime().phase).toBe('rest');
    expect(readRuntime().remainingSeconds).toBe(300);
    expect(readRuntime().round).toBe(1);
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('05:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-phase').props.children).toBe('休息一下');
    // 300 rest ticks -> back to focus round 2
    await act(async () => {
      await jest.advanceTimersByTimeAsync(300 * 1000);
    });
    expect(readRuntime().phase).toBe('focus');
    expect(readRuntime().round).toBe(2);
    expect(readRuntime().remainingSeconds).toBe(1500);
    // run the remaining rounds to the final stop (7200 ticks total)
    await act(async () => {
      await jest.advanceTimersByTimeAsync((5400 + 300) * 1000);
    });
    const finalRuntime = readRuntime();
    expect(finalRuntime.phase).toBe('rest');
    expect(finalRuntime.remainingSeconds).toBe(0);
    expect(finalRuntime.round).toBe(4);
    expect(finalRuntime.running).toBe(false);
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('00:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-round').props.children).toBe('第 4 / 4 轮');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注'); // button restored (AC-18)
    // stopped: extra time changes nothing
    await act(async () => {
      await jest.advanceTimersByTimeAsync(5000);
    });
    expect(readRuntime()).toEqual(finalRuntime);
  }, 120000);

  test('AC-19 pause freezes the remaining and reset returns the full initial shape', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(2000);
    });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('24:58');
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress(); // now labeled pause
    });
    await flushRequests();
    expect(captured.at(-1)?.body).toEqual({ action: 'pause', focusMinutes: 25, restMinutes: 5 });
    await act(async () => {
      await jest.advanceTimersByTimeAsync(3000); // frozen: no change (AC-19)
    });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('24:58');
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-reset').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)?.body).toEqual({ action: 'reset', focusMinutes: 25, restMinutes: 5 });
    expect(readRuntime()).toEqual({ phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: false });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('25:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-round').props.children).toBe('第 1 / 4 轮');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    await act(async () => {
      await jest.advanceTimersByTimeAsync(3000); // stopped after reset
    });
    expect(readRuntime().remainingSeconds).toBe(1500);
  }, 30000);

  test('AC-20 a failed start never starts the clock, keeps the state, and dedupes in-flight presses', async () => {
    const tree = await renderTab();
    respond = () => ({ ok: false, code: 'SERVER_ERROR', message: '设备未响应' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress(); // in-flight: deduped
    });
    await flushRequests();
    expect(captured).toHaveLength(1); // one uplink despite the double press
    expect(readRuntime().running).toBe(false); // clock never started (AC-20)
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('25:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    expect(nodeByTestID(tree.root, 'remind-pomo-tip').props.children).toBe('设备未响应');
  });

  test('AC-20 unmount stops the clock: no tick callbacks fire afterwards', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(2000);
    });
    const before = readRuntime();
    expect(before.remainingSeconds).toBe(1498);
    await act(async () => {
      tree.unmount();
    });
    await act(async () => {
      await jest.advanceTimersByTimeAsync(10000);
    });
    expect(readRuntime()).toEqual(before); // no writes after unmount (AC-20)
  });
});
