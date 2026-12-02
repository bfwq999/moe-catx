/**
 * IT-3 RemindPomodoroTickIT (owner 20261102_moecat-remind, tasks.md T17; integration-test.md IP-3).
 * Assembly-faithful: the real PomodoroTab renders and reads the real remind partition; every
 * action flows through the real comm.request with its 120ms merge window into the real sim
 * channel (no fetch stub, no direct store writes); Jest fake timers advance the real clock
 * while the real nextPomodoroTick state machine stays untouched.
 * Assertions (8): initial shape, clock gated on request success, failed start never starts,
 * one-second tick + ring ratio <= 0.01, focus->rest at zero, fourth-round stop, pause freeze,
 * unmount cleanup.
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { store, __resetStoreForTest } from '../../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../../src/moecat/comm/types';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { assembleRemind } from '../../../src/moecat/remind/index';
import { REMIND_SLICE_ID } from '../../../src/moecat/remind/state';
import type { PomodoroRuntime, RemindSliceState } from '../../../src/moecat/remind/types';
import { PomodoroTab } from '../../../src/moecat/remind/PomodoroTab';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({ ok: true, data: {} });

function readRuntime(): PomodoroRuntime {
  return (store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState).runtime;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodeByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id)[0];
}

async function flushRequests(): Promise<void> {
  await act(async () => {
    await jest.advanceTimersByTimeAsync(140); // past the 120ms merge window + promise chain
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
  respond = (spec) => {
    const body = (spec.body ?? {}) as { action?: string; focusMinutes?: number; restMinutes?: number };
    return {
      ok: true,
      code: 'OK',
      message: '',
      data: { pomodoro: { focusMinutes: body.focusMinutes ?? 25, restMinutes: body.restMinutes ?? 5, rounds: 4 } },
    };
  };
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return respond(spec) as never;
  });
  installChannel(createSimChannel({}) as CommChannel);
  registerLanguageSlice();
  setLanguage('zh');
  assembleRemind();
});

afterEach(() => {
  jest.useRealTimers();
  registerSimResponder(null);
  __resetCommForTest();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('IP-3 RemindPomodoroTickIT', () => {
  test('IP-3① AC-15 initial state is 25:00 focus round 1 with the start button', async () => {
    const tree = await renderTab();
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('25:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-phase').props.children).toBe('专注中');
    expect(nodeByTestID(tree.root, 'remind-pomo-round').props.children).toBe('第 1 / 4 轮');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    expect(readRuntime()).toEqual({ phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: false });
  });

  test('IP-3② AC-20 the clock does not start before the start request succeeds', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
      await jest.advanceTimersByTimeAsync(100); // still inside the 120ms merge window
    });
    expect(captured).toHaveLength(0); // request not even sent yet
    expect(readRuntime().running).toBe(false); // and the clock certainly not started
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    await flushRequests();
    expect(readRuntime().running).toBe(true); // only now, after the success response
    expect(captured).toHaveLength(1);
  });

  test('IP-3③ AC-20 a failed start leaves the clock at zero ticks with the start button intact', async () => {
    const tree = await renderTab();
    respond = () => ({ ok: false, code: 'SERVER_ERROR', message: '设备未响应' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(5000); // no interval may have mounted
    });
    expect(readRuntime()).toEqual({ phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: false });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('25:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
    expect(nodeByTestID(tree.root, 'remind-pomo-tip').props.children).toBe('设备未响应');
  });

  test('IP-3④ AC-17 after one second the clock reads 24:59 and the ring ratio is within 0.01', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(1000);
    });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('24:59');
    const circle = nodeByTestID(tree.root, 'remind-pomo-ring-progress');
    const circumference = circle.props.strokeDasharray as number;
    const ratio = 1 - (circle.props.strokeDashoffset as number) / circumference;
    expect(Math.abs(ratio - (1500 - 1499) / 1500)).toBeLessThanOrEqual(0.01);
  });

  test('IP-3⑤ AC-18 focus zero flips to rest carrying the full rest seconds', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(1500 * 1000);
    });
    expect(readRuntime().phase).toBe('rest');
    expect(readRuntime().remainingSeconds).toBe(300);
    expect(readRuntime().totalSeconds).toBe(300);
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('05:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-phase').props.children).toBe('休息一下');
  }, 60000);

  test('IP-3⑥ AC-18 the fourth-round rest zero stops the machine and keeps round 4', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync((1500 + 300 + 1500 + 300 + 1500 + 300 + 1500 + 300) * 1000);
    });
    const runtime = readRuntime();
    expect(runtime.phase).toBe('rest');
    expect(runtime.remainingSeconds).toBe(0);
    expect(runtime.round).toBe(4);
    expect(runtime.running).toBe(false);
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('00:00');
    expect(nodeByTestID(tree.root, 'remind-pomo-start-text').props.children).toBe('开始专注');
  }, 120000);

  test('IP-3⑦ AC-19 pause freezes the remaining across three advanced seconds', async () => {
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress();
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(2000);
    });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-pomo-start').props.onPress(); // labeled pause while running
    });
    await flushRequests();
    await act(async () => {
      await jest.advanceTimersByTimeAsync(3000);
    });
    expect(nodeByTestID(tree.root, 'remind-pomo-clock').props.children).toBe('24:58');
    expect(readRuntime().remainingSeconds).toBe(1498);
    expect(readRuntime().running).toBe(false);
  });

  test('IP-3⑧ AC-20 unmounting the tab stops the clock: no partition writes afterwards', async () => {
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
    // Unmount first and flush the scheduled effect cleanup, then advance the clock in a
    // separate act - the cleanup must be in force before the fake timers move again.
    await act(async () => {
      tree.unmount();
      await Promise.resolve();
      await Promise.resolve();
    });
    await act(async () => {
      await jest.advanceTimersByTimeAsync(10000);
    });
    expect(readRuntime()).toEqual(before); // timer callbacks no longer fire (AC-20)
  });
});
