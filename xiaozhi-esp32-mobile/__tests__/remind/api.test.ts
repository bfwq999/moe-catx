/**
 * remind api layer tests (owner 20261102_moecat-remind, tasks.md T9).
 * Verifies the six request functions against server-api.md API-1~API-6: method/path/body
 * shapes captured via the real sim channel responder, MoeCatResponse passthrough, and the
 * never-reject contract (mechanism AC-41; failures are failure-shaped response bodies).
 */
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel, MoeCatResponse } from '../../src/moecat/comm/types';
import {
  REMIND_API_PATHS,
  deleteAlarm,
  deleteReminder,
  fetchRemindList,
  saveAlarm,
  saveReminder,
  sendPomodoro,
} from '../../src/moecat/remind/api';
import type { AlarmItem, ReminderItem } from '../../src/moecat/remind/types';

interface CapturedSpec {
  method: string;
  path: string;
  body?: unknown;
}

let captured: CapturedSpec[] = [];
let nextResponse: MoeCatResponse = { ok: true, data: {} };

beforeEach(() => {
  __resetCommForTest();
  captured = [];
  nextResponse = { ok: true, code: 'OK', message: '', data: {} };
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return nextResponse;
  });
  installChannel(createSimChannel({}) as CommChannel);
});

afterEach(() => {
  registerSimResponder(null);
  __resetCommForTest();
});

const ALARM: AlarmItem = { id: 3, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: true };
const REMINDER: ReminderItem = {
  id: 5,
  title: '喝水提醒',
  content: '该喝水啦',
  intervalMinutes: 30,
  startTime: '08:00',
  endTime: '20:00',
  days: 0,
  enabled: true,
};

describe('20261102_moecat-remind api (T9 / AC-8 / AC-20 / AC-30)', () => {
  test('AC-8/AC-20 six request functions hit the API-1~API-6 method/path/body shapes', async () => {
    await fetchRemindList();
    expect(captured[0]).toEqual({ method: 'GET', path: REMIND_API_PATHS.list, body: undefined });

    await saveAlarm({ ...ALARM, id: Number.NaN, label: null }); // create: no id / no label keys
    expect(captured[1]).toEqual({
      method: 'POST',
      path: REMIND_API_PATHS.alarmSave,
      body: { hour: 7, minute: 30, repeat: 31, sound: 'meow', enabled: true },
    });

    await saveAlarm(ALARM); // update: id + label carried
    expect(captured[2]).toEqual({
      method: 'POST',
      path: REMIND_API_PATHS.alarmSave,
      body: { id: 3, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: true },
    });

    await deleteAlarm(3);
    expect(captured[3]).toEqual({ method: 'POST', path: REMIND_API_PATHS.alarmDelete, body: { id: 3 } });

    await saveReminder({ ...REMINDER, id: Number.NaN });
    expect(captured[4]).toEqual({
      method: 'POST',
      path: REMIND_API_PATHS.reminderSave,
      body: {
        title: '喝水提醒',
        content: '该喝水啦',
        intervalMinutes: 30,
        startTime: '08:00',
        endTime: '20:00',
        days: 0,
        enabled: true,
      },
    });

    await deleteReminder(5);
    expect(captured[5]).toEqual({ method: 'POST', path: REMIND_API_PATHS.reminderDelete, body: { id: 5 } });

    await sendPomodoro('config', { focusMinutes: 45, restMinutes: 10 });
    expect(captured[6]).toEqual({
      method: 'POST',
      path: REMIND_API_PATHS.pomodoro,
      body: { action: 'config', focusMinutes: 45, restMinutes: 10 },
    });

    await sendPomodoro('start', { focusMinutes: 25, restMinutes: 5 });
    expect(captured[7]).toEqual({
      method: 'POST',
      path: REMIND_API_PATHS.pomodoro,
      body: { action: 'start', focusMinutes: 25, restMinutes: 5 },
    });
  });

  test('AC-30 responses pass through verbatim (data on ok, code+message on failure)', async () => {
    nextResponse = { ok: true, code: 'OK', message: '', data: { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true } };
    const okResponse = await fetchRemindList();
    expect(okResponse.ok).toBe(true);
    expect(okResponse.data).toEqual({
      alarms: [],
      reminders: [],
      pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 },
      deviceOnline: true,
    });

    nextResponse = { ok: false, code: 'INVALID_PARAM', message: 'hour out of range' };
    const failResponse = await saveAlarm(ALARM);
    expect(failResponse.ok).toBe(false);
    expect(failResponse.code).toBe('INVALID_PARAM');
    expect(failResponse.message).toBe('hour out of range');
    expect(failResponse.data).toBeUndefined();
  });

  test('AC-20/AC-30 the six functions resolve with failure-shaped bodies and never reject', async () => {
    // Contract-conforming failure path: the channel normalizes every outcome into a
    // MoeCatResponse (mechanism AC-41) - failures resolve, they never reject.
    registerSimResponder((spec) => ({ ok: false, code: 'SERVER_ERROR', message: `down: ${spec.path}` }));
    const results = await Promise.all([
      fetchRemindList(),
      saveAlarm(ALARM),
      deleteAlarm(1),
      saveReminder(REMINDER),
      deleteReminder(2),
      sendPomodoro('reset', { focusMinutes: 25, restMinutes: 5 }),
    ]);
    for (const response of results) {
      expect(response.ok).toBe(false);
      expect(response.code).toBe('SERVER_ERROR');
      expect(typeof response.message).toBe('string');
    }
  });

  test('S-4 path constants live only in the api module (registry shape)', () => {
    expect(Object.values(REMIND_API_PATHS)).toEqual([
      '/xiaozhi/app/remind/list',
      '/xiaozhi/app/remind/alarm/save',
      '/xiaozhi/app/remind/alarm/delete',
      '/xiaozhi/app/remind/reminder/save',
      '/xiaozhi/app/remind/reminder/delete',
      '/xiaozhi/app/remind/pomodoro',
    ]);
  });
});
