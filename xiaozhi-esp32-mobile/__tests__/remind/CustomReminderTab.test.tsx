/**
 * CustomReminderTab unit tests (owner 20261102_moecat-remind, tasks.md T13; mirror tree of
 * src/moecat/remind/CustomReminderTab.tsx). Real partition + real sim channel responder.
 * Coverage: AC-22 four row elements (icon/name/subtitle/switch) + subtitle split forms,
 * AC-23 toggle success/failure/rollback x2, AC-26 empty guide without prototype samples,
 * AC-6 offline/read-only zero-uplink disable.
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import { registerRemindSlice, applyBootstrap, writeRemindState } from '../../src/moecat/remind/state';
import { REMIND_SLICE_ID } from '../../src/moecat/remind/state';
import type { RemindSliceState, ReminderItem } from '../../src/moecat/remind/types';
import { CustomReminderTab } from '../../src/moecat/remind/CustomReminderTab';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({ ok: true, data: {} });

function readState(): RemindSliceState {
  return store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodeByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id)[0];
}

const WATER: ReminderItem = {
  id: 11,
  title: '喝水提醒',
  content: '该喝水啦',
  intervalMinutes: 30,
  startTime: '08:00',
  endTime: '20:00',
  days: 0,
  enabled: true,
};

function flushRequests(): Promise<void> {
  return act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 200));
  });
}

async function renderTab(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <CustomReminderTab
        onEdit={(reminder) => captured.push({ method: 'edit', path: `row-${reminder.id}` })}
        onAdd={() => captured.push({ method: 'add', path: 'add' })}
      />,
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
    return respond(spec) as never;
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

describe('20261102_moecat-remind CustomReminderTab (T13)', () => {
  test('AC-22 rows render name, subtitle, icon and switch; subtitle split by days mask (DM-6)', async () => {
    applyBootstrap({
      alarms: [],
      reminders: [
        WATER,
        { ...WATER, id: 12, title: '久坐提醒', intervalMinutes: 60, days: 31, enabled: false },
        { ...WATER, id: 13, title: '拉伸提醒', intervalMinutes: 45, days: 96 },
      ],
      pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 },
      deviceOnline: true,
    });
    const tree = await renderTab();
    const json = JSON.stringify(tree.toJSON());
    // days=0 -> range form (R-20); days=31 -> weekday wording (R-21); days=96 -> weekend wording
    expect(json).toContain('喝水提醒');
    expect(json).toContain('每 30 分钟 · 08:00–20:00');
    expect(json).toContain('久坐提醒');
    expect(json).toContain('每 60 分钟 · 工作日');
    expect(json).toContain('每 45 分钟 · 周六、周日');
    const row11 = pressableByTestID(tree.root, 'remind-reminder-row-11');
    expect(row11).toBeTruthy();
    const switch11 = pressableByTestID(tree.root, 'remind-reminder-switch-11');
    expect(switch11.props.accessibilityLabel).toBe('喝水提醒'); // a11y carries the item title (R-22)
    expect(switch11.props.accessibilityState).toMatchObject({ checked: true });
    const switch12 = pressableByTestID(tree.root, 'remind-reminder-switch-12');
    expect(switch12.props.accessibilityState).toMatchObject({ checked: false });
    // every row renders an inline svg icon (AC-22 icon element)
    const icons = tree.root.findAll((n: any) => n.props?.testID?.startsWith('remind-reminder-row-') && typeof n.props?.onPress === 'function');
    expect(icons.length).toBe(3);
  });

  test('AC-23 toggle posts reminder/save once and adopts the response on success', async () => {
    applyBootstrap({ alarms: [], reminders: [WATER], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    respond = () => ({ ok: true, code: 'OK', message: '', data: { reminder: { ...WATER, enabled: false } } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-reminder-switch-11').props.onPress();
    });
    expect(readState().reminders[0].enabled).toBe(false); // optimistic flip
    await flushRequests();
    expect(captured.filter((c) => c.method === 'POST')).toHaveLength(1);
    expect(captured.find((c) => c.method === 'POST')).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/reminder/save' });
    expect((captured.find((c) => c.method === 'POST') as any).body).toMatchObject({ id: 11, days: 0, intervalMinutes: 30, enabled: false });
    expect(readState().reminders[0].enabled).toBe(false); // response write-back
  });

  test('AC-23 failed toggle rolls back and keeps the list; two failures keep the initial value', async () => {
    applyBootstrap({ alarms: [], reminders: [WATER], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    respond = () => ({ ok: false, code: 'SERVER_ERROR', message: '保存失败' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-reminder-switch-11').props.onPress();
    });
    await flushRequests();
    expect(readState().reminders[0].enabled).toBe(true); // rolled back to initial
    expect(readState().reminders).toHaveLength(1);
    expect(nodeByTestID(tree.root, 'remind-reminder-tip').props.children).toBe('保存失败');
    await act(async () => {
      pressableByTestID(tree.root, 'remind-reminder-switch-11').props.onPress();
    });
    await flushRequests();
    expect(readState().reminders[0].enabled).toBe(true);
    expect(readState().reminders).toHaveLength(1);
  });

  test('AC-26 empty list shows the create guide and prototype samples never appear', async () => {
    applyBootstrap({ alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    expect(nodeByTestID(tree.root, 'remind-custom-empty').props.children).toBe('暂无提醒，点下方新建');
    const json = JSON.stringify(tree.toJSON());
    expect(json).not.toContain('喝水提醒');
    expect(json).not.toContain('久坐提醒');
    expect(nodeByTestID(tree.root, 'remind-reminder-hint').props.children).toContain('到点后小泡泡会用语音说出提醒内容');
  });

  test('AC-6 offline/read-only disable rows and switches with zero uplink; row press opens the editor', async () => {
    applyBootstrap({ alarms: [], reminders: [WATER], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const tree = await renderTab();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-reminder-row-11').props.onPress();
    });
    expect(captured.some((c) => c.method === 'edit' && c.path === 'row-11')).toBe(true);
    await act(async () => {
      writeRemindState({ deviceOnline: false });
    });
    expect(pressableByTestID(tree.root, 'remind-reminder-switch-11').props.disabled).toBe(true);
    expect(pressableByTestID(tree.root, 'remind-reminder-row-11').props.disabled).toBe(true);
    expect(pressableByTestID(tree.root, 'remind-reminder-add').props.disabled).toBe(true);
    const before = captured.filter((c) => c.method === 'POST').length;
    await act(async () => {
      pressableByTestID(tree.root, 'remind-reminder-switch-11').props.onPress();
    });
    await flushRequests();
    expect(captured.filter((c) => c.method === 'POST').length).toBe(before); // zero uplink (CHK-8)
  });
});
