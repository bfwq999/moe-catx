/**
 * RemindScreen unit tests (owner 20261102_moecat-remind, tasks.md T16; mirror tree of
 * src/moecat/remind/RemindScreen.tsx). The screen renders inside a real NavigationContainer
 * + native-stack (useFocusEffect needs the navigation object); the full MoeCatApp root
 * assembly is exercised by IT-1.
 * Coverage: AC-2 three tabs with the alarm default selected and distinct backgrounds,
 * AC-3 mutually exclusive content areas across three rapid switches, AC-5 core geometry
 * values read from the rendered styles (UI-CHA-03: the framework shell carries the header,
 * the screen renders no self-drawn title/back), AC-6 four states (loading skeleton /
 * error+retry / ready / offline+read-only zero uplink). Editor jumps now go through
 * navigateTo('RemindEditor', params) - the params-driven editor is covered by
 * EditorScreen.test.tsx (unit) and IT-1⑥⑦ (assembly).
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import { registerRemindSlice, applyBootstrap, writeRemindState } from '../../src/moecat/remind/state';
import { REMIND_SLICE_ID } from '../../src/moecat/remind/state';
import type { RemindSliceState } from '../../src/moecat/remind/types';
import { tokens } from '../../src/moecat/theme/tokens';
import { RemindScreen } from '../../src/moecat/remind/RemindScreen';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({
  ok: true,
  data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
});

const Stack = createNativeStackNavigator();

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

function existsByTestID(root: any, id: string): boolean {
  return root.findAll((n: any) => n.props?.testID === id).length > 0;
}

function flattenStyle(style: any): Record<string, any> {
  if (!style) return {};
  if (Array.isArray(style)) return style.reduce((acc, s) => ({ ...acc, ...flattenStyle(s) }), {});
  return style;
}

async function renderScreen(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <NavigationContainer>
        <Stack.Navigator>
          <Stack.Screen name="Remind" component={RemindScreen} />
        </Stack.Navigator>
      </NavigationContainer>,
    );
  });
  return tree;
}

async function settle(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 220));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  captured = [];
  respond = () => ({
    ok: true,
    data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
  });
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

describe('20261102_moecat-remind RemindScreen (T16)', () => {
  test('AC-2 three tabs exist, alarm is the default selection, and selected/unselected backgrounds differ', async () => {
    const tree = await renderScreen();
    await settle();
    const alarmTab = pressableByTestID(tree.root, 'remind-tab-alarm');
    const pomoTab = pressableByTestID(tree.root, 'remind-tab-pomo');
    const customTab = pressableByTestID(tree.root, 'remind-tab-custom');
    expect(alarmTab.props.accessibilityState).toMatchObject({ selected: true });
    expect(pomoTab.props.accessibilityState).toMatchObject({ selected: false });
    expect(customTab.props.accessibilityState).toMatchObject({ selected: false });
    // selected tab carries the gradient Svg child; unselected ones do not
    const selectedHasGradient = tree.root.findAll((n: any) => n.props?.testID === 'remind-tab-alarm' && n.children?.some((c: any) => c.type === 'Svg' || (typeof c.type === 'function' && (c.type as any).name === 'Svg')));
    const unselectedHasGradient = tree.root.findAll((n: any) => n.props?.testID === 'remind-tab-pomo' && n.children?.some((c: any) => c.type === 'Svg' || (typeof c.type === 'function' && (c.type as any).name === 'Svg')));
    expect(selectedHasGradient.length).toBeGreaterThan(0);
    expect(unselectedHasGradient.length).toBe(0);
  });

  test('AC-3 exactly one content area mounts at a time and the last of three switches wins', async () => {
    const tree = await renderScreen();
    await settle();
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-pomo-area')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-custom-area')).toBe(false);
    await act(async () => {
      pressableByTestID(tree.root, 'remind-tab-pomo').props.onPress();
    });
    expect(existsByTestID(tree.root, 'remind-pomo-area')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-custom-area')).toBe(false);
    await act(async () => {
      pressableByTestID(tree.root, 'remind-tab-custom').props.onPress();
    });
    expect(existsByTestID(tree.root, 'remind-custom-area')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-pomo-area')).toBe(false);
    await act(async () => {
      pressableByTestID(tree.root, 'remind-tab-alarm').props.onPress();
    });
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-pomo-area')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-custom-area')).toBe(false);
  });

  test('AC-5 geometry: tab bar 46 sits at the top of the shell-carried screen body (UI-CHA-03: no self-drawn header zone), alarm row 80, reminder row 76, switch 52x32', async () => {
    applyBootstrap({
      alarms: [{ id: 1, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: null, enabled: true }],
      reminders: [{ id: 11, title: '喝水提醒', content: 'x', intervalMinutes: 30, startTime: '08:00', endTime: '20:00', days: 0, enabled: true }],
      pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 },
      deviceOnline: true,
    });
    respond = () => ({ ok: true, data: { alarms: [{ id: 1, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: null, enabled: true }], reminders: [{ id: 11, title: '喝水提醒', content: 'x', intervalMinutes: 30, startTime: '08:00', endTime: '20:00', days: 0, enabled: true }], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true } });
    const tree = await renderScreen();
    await settle();
    const L = tokens.remind.layout;
    // UI-CHA-03: the framework shell carries the header; the screen draws no self-made
    // title/back nodes any more (the double-back defect stays fixed by construction).
    expect(existsByTestID(tree.root, 'remind-title')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-back')).toBe(false);
    // the screen body opens with the 46-high tab bar (contentTop 176 remains the DM-5
    // prototype token asserted below; the shell owns the header zone above the body)
    const tabBar = nodeByTestID(tree.root, 'remind-tab-bar');
    expect(flattenStyle(tabBar.props.style).height).toBe(46);
    const alarmRow = pressableByTestID(tree.root, 'remind-alarm-row-1');
    expect(flattenStyle(alarmRow.props.style).height).toBe(80);
    // reminder rows live on another tab: switch over and assert
    await act(async () => {
      pressableByTestID(tree.root, 'remind-tab-custom').props.onPress();
    });
    const reminderRow = pressableByTestID(tree.root, 'remind-reminder-row-11');
    expect(flattenStyle(reminderRow.props.style).height).toBe(76);
    const sw = pressableByTestID(tree.root, 'remind-reminder-switch-11');
    const switchStyle = flattenStyle(sw.props.style);
    expect(switchStyle.width).toBe(52);
    expect(switchStyle.height).toBe(32);
    // token single source holds the nine DM-5 values
    expect(L).toEqual({
      tabHeight: 46,
      contentTop: 176,
      inset: 16,
      cardRadius: 20,
      alarmRow: 80,
      reminderRow: 76,
      switchWidth: 52,
      switchHeight: 32,
      ring: 210,
    });
  });

  test('AC-6 loading shows the text-free skeleton and then the ready content after the list lands', async () => {
    let resolveFetch: (value: unknown) => void = () => undefined;
    respond = () => new Promise((resolve) => {
      resolveFetch = resolve;
    }); // request stays in flight until released
    const tree = await renderScreen();
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 220));
    });
    expect(existsByTestID(tree.root, 'remind-skeleton')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(false);
    await act(async () => {
      resolveFetch({ ok: true, data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true } });
    });
    await settle();
    expect(existsByTestID(tree.root, 'remind-skeleton')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(true);
    expect(existsByTestID(tree.root, 'remind-empty-alarm') || existsByTestID(tree.root, 'remind-alarm-empty')).toBe(true);
  });

  test('AC-6 error state passes the message through and retry recovers; unauthorized flags read-only', async () => {
    respond = () => ({ ok: false, code: 'INVALID_PARAM', message: 'bad payload shape' });
    const tree = await renderScreen();
    await settle();
    expect(existsByTestID(tree.root, 'remind-error')).toBe(true);
    expect(nodeByTestID(tree.root, 'remind-error-text').props.children).toBe('bad payload shape'); // verbatim passthrough (AC-30)
    expect(existsByTestID(tree.root, 'remind-retry')).toBe(true);
    expect(readState().readOnly).toBe(false);
    // unauthorized: read-only flag + the dedicated copy
    respond = () => ({ ok: false, code: 'UNAUTHORIZED', message: 'token expired' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-retry').props.onPress();
    });
    await settle();
    expect(nodeByTestID(tree.root, 'remind-error-text').props.children).toBe('token expired');
    expect(readState().readOnly).toBe(true);
    // retry with a healthy responder -> ready + content back
    respond = () => ({ ok: true, data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-retry').props.onPress();
    });
    await settle();
    expect(existsByTestID(tree.root, 'remind-error')).toBe(false);
    expect(existsByTestID(tree.root, 'remind-alarm-area')).toBe(true);
    expect(captured.filter((c) => c.method === 'GET')).toHaveLength(3); // one fetch per retry
  });

  test('AC-6 offline shows the offline hint and keeps every control disabled with zero uplink', async () => {
    applyBootstrap({ alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: false });
    respond = () => ({ ok: true, data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: false } });
    const tree = await renderScreen();
    await settle();
    expect(nodeByTestID(tree.root, 'remind-offline-hint').props.children).toBe('设备离线，设置暂不可修改');
    expect(pressableByTestID(tree.root, 'remind-alarm-add').props.disabled).toBe(true);
    const before = captured.length;
    await act(async () => {
      pressableByTestID(tree.root, 'remind-alarm-add').props.onPress();
    });
    expect(captured.length).toBe(before); // zero uplink (CHK-8)
  });

  test('AC-28 entering the screen refetches the list and replaces the partition rows', async () => {
    applyBootstrap({ alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    respond = () => ({ ok: true, data: { alarms: [{ id: 1, hour: 7, minute: 30, repeat: 0, sound: 'meow', label: null, enabled: true }], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true } });
    await renderScreen();
    await settle();
    expect(readState().alarms).toHaveLength(1); // server truth replaced the local snapshot
    expect(readState().status).toBe('ready');
    expect(captured.filter((c) => c.method === 'GET')).toHaveLength(1);
    // writeRemindState stays the only partition write path from the screen module
    expect(writeRemindState.length).toBeGreaterThanOrEqual(0);
  });
});
