/**
 * IT-6 RemindContractShapeIT (owner 20261102_moecat-remind, tasks.md T17; integration-test.md IP-6).
 * Assembly-faithful: the real MoeCatApp root assembly renders, the sim channel replaces ONLY
 * the network layer (registered through the real comm install entry), so every uplink here
 * is a real comm.request with the real 120ms merge window and every response is consumed by
 * the real state mapping. Assertions never claim what the server WOULD return (that duty
 * belongs to IP-7/IT-7) - they check the shape the client sends and how it consumes the
 * unified response body.
 * Assertions (6): six request method/path/body shapes vs API-1~API-6, list mapping to the
 * rendered rows, ok=false toggle rollback with untouched business data, merge-window
 * dedup to one request, days=0 vs repeat=0 semantics split, message/code passthrough.
 */
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { assembleRemind } from '../../../src/moecat/remind/index';
import { REMIND_SLICE_ID } from '../../../src/moecat/remind/state';
import { store } from '../../../src/moecat/store/store';
import type { RemindSliceState } from '../../../src/moecat/remind/types';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../../helpers/it-utils';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';

/* eslint-disable @typescript-eslint/no-explicit-any */

interface CapturedSpec {
  method: string;
  path: string;
  body?: unknown;
}

let captured: CapturedSpec[] = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({ ok: true, data: {} });

const ALARM_ROW = { id: 1, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: true };
const ALARM_ZERO_REPEAT = { id: 2, hour: 9, minute: 0, repeat: 0, sound: 'bird', label: null, enabled: false };
const REMINDER_RANGE = { id: 11, title: '喝水提醒', content: '该喝水啦', intervalMinutes: 30, startTime: '08:00', endTime: '20:00', days: 0, enabled: true };
const REMINDER_DAYS = { id: 12, title: '久坐提醒', content: '站起来走走', intervalMinutes: 60, startTime: '09:00', endTime: '18:00', days: 31, enabled: true };

const LIST_PAYLOAD = {
  alarms: [ALARM_ROW, ALARM_ZERO_REPEAT],
  reminders: [REMINDER_RANGE, REMINDER_DAYS],
  pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 },
  deviceOnline: true,
};

function readRemind(): RemindSliceState {
  return store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function existsByTestID(root: any, id: string): boolean {
  return root.root.findAll((n: any) => n.props?.testID === id).length > 0;
}

async function settle(ms = 260): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

/** Navigate home -> Me -> Remind and wait for the bootstrap list to land. */
async function openRemind(root: any): Promise<void> {
  const meTab = root.root.findAll(
    (n: any) => n.props?.accessibilityLabel === '底部导航-我的' && typeof n.props?.onPress === 'function',
  )[0];
  await act(async () => {
    meTab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
  await act(async () => {
    pressableByTestID(root, 'me-row-remind').props.onPress();
  });
  await settle(320);
}

/** Confirm the delete inside the editor page (in-page confirm dialog; settles the navigateTo transition first). */
async function confirmDelete(root: any): Promise<void> {
  await settle(180); // UI-CHA-02: the editor is now a pushed sub-screen - wait for the transition
  await act(async () => {
    pressableByTestID(root, 'remind-editor-delete').props.onPress();
  });
  await act(async () => {
    pressableByTestID(root, 'remind-editor-confirm-delete').props.onPress();
  });
  await settle();
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerLanguageSlice();
  setLanguage('zh');
  assembleRemind();
  captured = [];
  respond = () => ({ ok: true, code: 'OK', message: '', data: {} });
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return respond(spec) as never;
  });
  installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  registerSimResponder(null);
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('IP-6 RemindContractShapeIT', () => {
  test('IP-6① AC-8/AC-20/AC-23 the six requests hit the API-1~API-6 method/path/body shapes through the real UI', async () => {
    respond = (spec) => {
      if (spec.path === '/xiaozhi/app/remind/list') {
        return { ok: true, code: 'OK', message: '', data: LIST_PAYLOAD };
      }
      if (spec.path === '/xiaozhi/app/remind/alarm/save') {
        return { ok: true, code: 'OK', message: '', data: { alarm: ALARM_ROW } };
      }
      if (spec.path === '/xiaozhi/app/remind/reminder/save') {
        return { ok: true, code: 'OK', message: '', data: { reminder: REMINDER_RANGE } };
      }
      if (spec.path === '/xiaozhi/app/remind/alarm/delete') {
        return { ok: true, code: 'OK', message: '', data: { id: 1 } };
      }
      if (spec.path === '/xiaozhi/app/remind/reminder/delete') {
        return { ok: true, code: 'OK', message: '', data: { id: 11 } };
      }
      if (spec.path === '/xiaozhi/app/remind/pomodoro') {
        return { ok: true, code: 'OK', message: '', data: { pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 } } };
      }
      return { ok: true, code: 'OK', message: '', data: {} };
    };
    const root = await mountApp();
    await openRemind(root);

    // API-2 alarm/save via the optimistic switch
    await act(async () => {
      pressableByTestID(root, 'remind-alarm-switch-1').props.onPress();
    });
    await settle();
    // API-4 reminder/save via the custom tab switch
    await act(async () => {
      pressableByTestID(root, 'remind-tab-custom').props.onPress();
    });
    await act(async () => {
      pressableByTestID(root, 'remind-reminder-switch-11').props.onPress();
    });
    await settle();
    // API-3 alarm/delete via row -> editor -> delete -> confirm
    await act(async () => {
      pressableByTestID(root, 'remind-tab-alarm').props.onPress();
    });
    await act(async () => {
      pressableByTestID(root, 'remind-alarm-row-1').props.onPress();
    });
    await confirmDelete(root);
    // API-5 reminder/delete
    await act(async () => {
      pressableByTestID(root, 'remind-tab-custom').props.onPress();
    });
    await settle(80);
    await act(async () => {
      pressableByTestID(root, 'remind-reminder-row-11').props.onPress();
    });
    await confirmDelete(root);
    // API-6 pomodoro via the start button
    await act(async () => {
      pressableByTestID(root, 'remind-tab-pomo').props.onPress();
    });
    await settle(80);
    await act(async () => {
      pressableByTestID(root, 'remind-pomo-start').props.onPress();
    });
    await settle();

    // API-1 GET list (bootstrap; the Me screen fires its own device/list first)
    const listCalls = captured.filter((c) => c.path === '/xiaozhi/app/remind/list');
    // entry bootstrap + one refresh per successful delete (server is the source of truth)
    expect(listCalls.length).toBeGreaterThanOrEqual(1);
    for (const call of listCalls) {
      expect(call.method).toBe('GET');
      expect(call.body).toBeUndefined(); // API-1 takes no request body
    }
    const alarmSaves = captured.filter((c) => c.path === '/xiaozhi/app/remind/alarm/save');
    expect(alarmSaves).toHaveLength(1);
    expect(alarmSaves[0].method).toBe('POST');
    expect(alarmSaves[0].body).toEqual({ id: 1, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: false });
    const reminderSaves = captured.filter((c) => c.path === '/xiaozhi/app/remind/reminder/save');
    expect(reminderSaves).toHaveLength(1);
    expect(reminderSaves[0].method).toBe('POST');
    expect(reminderSaves[0].body).toEqual({
      id: 11,
      title: '喝水提醒',
      content: '该喝水啦',
      intervalMinutes: 30,
      startTime: '08:00',
      endTime: '20:00',
      days: 0,
      enabled: false,
    });
    expect(captured).toContainEqual({ method: 'POST', path: '/xiaozhi/app/remind/alarm/delete', body: { id: 1 } });
    expect(captured).toContainEqual({ method: 'POST', path: '/xiaozhi/app/remind/reminder/delete', body: { id: 11 } });
    const pomodoroCalls = captured.filter((c) => c.path === '/xiaozhi/app/remind/pomodoro');
    expect(pomodoroCalls).toHaveLength(1);
    expect(pomodoroCalls[0].method).toBe('POST');
    expect(pomodoroCalls[0].body).toEqual({ action: 'start', focusMinutes: 25, restMinutes: 5 });
  });

  test('IP-6② AC-7/AC-22 the list response maps into the rendered rows (repeat/sound/label/clock)', async () => {
    respond = () => ({ ok: true, code: 'OK', message: '', data: LIST_PAYLOAD });
    const root = await mountApp();
    await openRemind(root);
    const texts = hostTexts(root);
    expect(texts).toContain('07:30'); // HH:MM clock from hour/minute
    expect(texts).toContain('工作日 · 铃声：喵喵起床'); // repeat=31 + sound=meow mapped to copy
    // reminder rows: days=0 renders the range form; days=31 renders the weekday form
    await act(async () => {
      pressableByTestID(root, 'remind-tab-custom').props.onPress();
    });
    const customTexts = hostTexts(root);
    expect(customTexts).toContain('每 30 分钟 · 08:00–20:00');
    expect(customTexts).toContain('每 60 分钟 · 工作日');
  });

  test('IP-6③ AC-9/AC-30 an ok=false toggle rolls the switch back and leaves the partition business data unchanged', async () => {
    respond = (spec) => {
      if (spec.path === '/xiaozhi/app/remind/list') {
        return { ok: true, code: 'OK', message: '', data: LIST_PAYLOAD };
      }
      return { ok: false, code: 'SERVER_ERROR', message: '下行失败' }; // every save fails
    };
    const root = await mountApp();
    await openRemind(root);
    const before = readRemind().alarms;
    await act(async () => {
      pressableByTestID(root, 'remind-alarm-switch-1').props.onPress();
    });
    await settle();
    const after = readRemind().alarms;
    expect(after).toEqual(before); // rollback restored the pre-request business data
    expect(after).toHaveLength(2);
    expect(after.find((a) => a.id === 1)?.enabled).toBe(true);
    expect(existsByTestID(root, 'remind-alarm-tip')).toBe(true); // failure reason surfaced
  });

  test('IP-6④ AC-8 two rapid toggle presses inside the merge window produce exactly one request', async () => {
    respond = (spec) => {
      if (spec.path === '/xiaozhi/app/remind/list') {
        return { ok: true, code: 'OK', message: '', data: LIST_PAYLOAD };
      }
      return { ok: true, code: 'OK', message: '', data: { alarm: ALARM_ROW } };
    };
    const root = await mountApp();
    await openRemind(root);
    await act(async () => {
      pressableByTestID(root, 'remind-alarm-switch-1').props.onPress();
      pressableByTestID(root, 'remind-alarm-switch-1').props.onPress(); // in-flight dedup
      pressableByTestID(root, 'remind-alarm-switch-1').props.onPress(); // still in flight
    });
    await settle(300);
    const saves = captured.filter((c) => c.path === '/xiaozhi/app/remind/alarm/save');
    expect(saves).toHaveLength(1); // one uplink despite three presses
  });

  test('IP-6⑤ AC-13/AC-22 repeat=0 renders one-shot while days=0 renders the range form (no cross-use)', async () => {
    respond = () => ({ ok: true, code: 'OK', message: '', data: LIST_PAYLOAD });
    const root = await mountApp();
    await openRemind(root);
    const texts = hostTexts(root);
    expect(texts).toContain('单次 · 铃声：轻柔鸟鸣'); // alarm repeat=0 -> one-shot wording
    expect(texts).not.toContain('每天 · 铃声'); // the days=0 wording never leaks into alarm rows
    await act(async () => {
      pressableByTestID(root, 'remind-tab-custom').props.onPress();
    });
    const customTexts = hostTexts(root);
    expect(customTexts).toContain('每 30 分钟 · 08:00–20:00'); // days=0 -> range form
    expect(customTexts).not.toContain('每天 · 08:00'); // and not the alarm single-shot form
  });

  test('IP-6⑥ AC-6/AC-30 failure code and message pass through verbatim to the error state', async () => {
    respond = () => ({ ok: false, code: 'INVALID_PARAM', message: 'bad payload shape' });
    const root = await mountApp();
    await openRemind(root);
    expect(existsByTestID(root, 'remind-error')).toBe(true);
    expect(root.root.findAll((n: any) => n.props?.testID === 'remind-error-text')[0].props.children).toBe('bad payload shape');
    expect(readRemind().errorCode).toBe('INVALID_PARAM');
    expect(readRemind().errorMessage).toBe('bad payload shape');
    expect(readRemind().alarms).toEqual([]); // no business data written from a failed bootstrap
  });
});
