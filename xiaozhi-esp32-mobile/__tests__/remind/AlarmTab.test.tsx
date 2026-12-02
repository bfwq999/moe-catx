/**
 * AlarmTab unit tests (owner 20261102_moecat-remind, tasks.md T12; mirror tree of
 * src/moecat/remind/AlarmTab.tsx). Real partition + real sim channel; the responder
 * stands in for the server (L1 discipline: no real network).
 * Coverage: AC-7 row rendering/ordering/clock/subtitle, AC-8 toggle success write-back,
 * AC-9 failure rollback x2 + failure reason, AC-12 add-entry limit, AC-13 empty guide,
 * AC-6 read-only / offline disable (zero uplink).
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import type { SimResponder } from '../../src/moecat/comm/channel/sim';
import { registerRemindSlice, applyBootstrap, writeRemindState } from '../../src/moecat/remind/state';
import { REMIND_SLICE_ID } from '../../src/moecat/remind/state';
import type { AlarmItem, RemindSliceState } from '../../src/moecat/remind/types';
import { AlarmTab } from '../../src/moecat/remind/AlarmTab';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: SimResponder = () => ({ ok: true, data: {} });

function readState(): RemindSliceState {
  return store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState;
}

/** testID propagates to inner host Views; prefer the interactive node carrying onPress. */
function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodeByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id)[0];
}

const SEED: AlarmItem[] = [
  { id: 1, hour: 9, minute: 5, repeat: 96, sound: 'bird', label: null, enabled: false },
  { id: 2, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: true },
];

function flushRequests(): Promise<void> {
  // The unified request wrapper debounces by 120ms; wait past the window + resolution.
  return act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 200));
  });
}

async function renderTab(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <AlarmTab onEdit={(alarm) => captured.push({ method: 'edit', path: `row-${alarm.id}` })} onAdd={() => captured.push({ method: 'add', path: 'add' })} />,
    );
  });
  return tree;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  captured = [];
  respond = () => ({ ok: true, data: {} });
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return respond(spec);
  });
  installChannel(createSimChannel({}) as CommChannel);
  registerRemindSlice();
});

afterEach(() => {
  registerSimResponder(null);
  __resetCommForTest();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('20261102_moecat-remind AlarmTab (T12)', () => {
  test('AC-7 rows render HH:MM two-digit time, repeat/sound subtitle, switch states, sorted by hour then minute', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    const texts = tree.root.findAll((n: any) => typeof n.props?.testID === 'string' && n.props.testID.startsWith('remind-alarm-row-') && typeof n.props?.onPress === 'function');
    expect(texts.map((n: any) => n.props.testID)).toEqual(['remind-alarm-row-2', 'remind-alarm-row-1']); // 07:30 before 09:05
    const allText = JSON.stringify(tree.toJSON()).match(/"([^"]*[悄铃工周单每][^"]*)"/g) ?? [];
    expect(JSON.stringify(tree.toJSON())).toContain('07:30');
    expect(JSON.stringify(tree.toJSON())).toContain('09:05');
    expect(allText.length).toBeGreaterThan(0); // subtitle strings rendered
    const switch2 = pressableByTestID(tree.root, 'remind-alarm-switch-2');
    expect(switch2.props.accessibilityLabel).toBe('07:30 闹钟');
    expect(switch2.props.accessibilityState).toMatchObject({ checked: true });
    const switch1 = pressableByTestID(tree.root, 'remind-alarm-switch-1');
    expect(switch1.props.accessibilityLabel).toBe('09:05 闹钟');
    expect(switch1.props.accessibilityState).toMatchObject({ checked: false });
  });

  test('AC-7 subtitle joins the repeat wording and the sound wording via keys', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    const json = JSON.stringify(tree.toJSON());
    expect(json).toContain('工作日 · 铃声：喵喵起床'); // row 2 (repeat 31 + meow)
    expect(json).toContain('周六、周日 · 铃声：轻柔鸟鸣'); // row 1 (repeat 96 + bird)
  });

  test('AC-8 toggle issues one uplink and adopts the response state on success', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    respond = () => ({ ok: true, code: 'OK', message: '', data: { alarm: { ...SEED[0], enabled: true } } });
    const before = captured.length;
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-switch-1').props.onPress();
    });
    expect(readState().alarms.find((a: AlarmItem) => a.id === 1)?.enabled).toBe(true); // optimistic flip
    await flushRequests();
    expect(captured.length).toBe(before + 1); // exactly one uplink
    expect(captured.at(-1)).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/alarm/save' });
    expect((captured.at(-1) as any).body).toMatchObject({ id: 1, hour: 9, minute: 5, repeat: 96, sound: 'bird', enabled: true });
    expect(readState().alarms.find((a: AlarmItem) => a.id === 1)?.enabled).toBe(true); // response write-back
    expect(pressableByTestID(tree.root, 'remind-alarm-switch-1').props.accessibilityState).toMatchObject({ checked: true });
  });

  test('AC-9 failed toggle rolls back, keeps the list, and surfaces the failure reason; two failures keep the initial value', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    respond = () => ({ ok: false, code: 'SERVER_ERROR', message: '下行失败' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-switch-1').props.onPress();
    });
    await flushRequests();
    expect(readState().alarms.find((a: AlarmItem) => a.id === 1)?.enabled).toBe(false); // rolled back
    expect(readState().alarms).toHaveLength(2); // row count unchanged
    expect(nodeByTestID(tree.root, 'remind-alarm-tip').props.children).toBe('下行失败');
    // second failure: flip again, fail again, state stays at the initial value
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-switch-1').props.onPress();
    });
    await flushRequests();
    expect(readState().alarms.find((a: AlarmItem) => a.id === 1)?.enabled).toBe(false);
    expect(readState().alarms).toHaveLength(2);
  });

  test('AC-12 add entry is disabled at the 10-alarm limit with the limit hint, and recovers after a delete', async () => {
    const ten: AlarmItem[] = Array.from({ length: 10 }, (_, i) => ({ id: i + 1, hour: i, minute: 0, repeat: 0, sound: 'meow', label: null, enabled: true }));
    applyBootstrap({ alarms: ten, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    const add = pressableByTestID(tree.root, 'remind-alarm-add');
    expect(add.props.disabled).toBe(true);
    expect(nodeByTestID(tree.root, 'remind-alarm-limit').props.children).toBe('最多只能添加 10 个闹钟');
    // delete one row (as the delete flow does) -> the entry recovers
    await act(async () => {
      writeRemindState({ alarms: readState().alarms.slice(1) });
    });
    expect(pressableByTestID(tree.root, 'remind-alarm-add').props.disabled).toBe(false);
  });

  test('AC-12/AC-6 add entry press is wired to the editor-open callback and blocked when disabled', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-add').props.onPress();
    });
    expect(captured.some((c) => c.method === 'add')).toBe(true);
    // read-only: press is disabled so the editor cannot open (zero uplink)
    await act(async () => {
      writeRemindState({ readOnly: true });
    });
    expect(pressableByTestID(tree.root, 'remind-alarm-add').props.disabled).toBe(true);
  });

  test('AC-13 empty list shows the add guide and the prototype sample rows never appear', async () => {
    applyBootstrap({ alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    expect(nodeByTestID(tree.root, 'remind-alarm-empty').props.children).toBe('暂无闹钟，点下方添加');
    const json = JSON.stringify(tree.toJSON());
    expect(json).not.toContain('07:30');
    expect(json).not.toContain('09:00');
  });

  test('AC-13 the behavior hint is always rendered below the list', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    expect(nodeByTestID(tree.root, 'remind-alarm-hint').props.children).toContain('到点后小泡泡亮灯');
  });

  test('AC-6 row press opens the editor with the row (edit hop), switches and rows disabled offline', async () => {
    applyBootstrap({ alarms: SEED, reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-row-2').props.onPress();
    });
    expect(captured.some((c) => c.method === 'edit' && c.path === 'row-2')).toBe(true);
    // offline: controls disabled, zero uplink
    await act(async () => {
      writeRemindState({ deviceOnline: false });
    });
    expect(pressableByTestID(tree.root, 'remind-alarm-switch-2').props.disabled).toBe(true);
    expect(pressableByTestID(tree.root, 'remind-alarm-row-2').props.disabled).toBe(true);
    const before = captured.filter((c) => c.method === 'POST').length;
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-switch-2').props.onPress();
    });
    await flushRequests();
    expect(captured.filter((c) => c.method === 'POST').length).toBe(before); // zero uplink (CHK-8)
  });
});
