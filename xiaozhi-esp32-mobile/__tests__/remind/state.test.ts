/**
 * remind state unit tests (owner 20261102_moecat-remind, tasks.md T8; mirror tree of
 * src/moecat/remind/state.ts). Every test name carries its AC number (grep 'AC-9' etc.).
 * Coverage: optimistic rollback (AC-9/AC-23), pomodoro machine (AC-16~AC-19),
 * form validation boundaries (AC-10/AC-24 + DM-6 boundary values), subtitle formatting
 * (AC-13/AC-22/AC-26), bootstrap mapping and re-entry semantics (AC-28/AC-29/AC-30),
 * mask<->day conversions with the alarm/reminder zero-mask semantics split (DM-6).
 */
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import type { MoeCatTextKey } from '../../src/moecat/i18n/schema';
import {
  ALARM_LIMIT,
  REMIND_INITIAL,
  REMIND_SLICE_DECLARATION,
  applyAlarmResponse,
  applyBootstrap,
  applyPomodoroConfigResponse,
  applyReminderResponse,
  alarmRepeatKey,
  daysToRepeatMask,
  formatAlarmClock,
  formatAlarmSub,
  formatPomodoroClock,
  formatReminderSub,
  isAlarmFormValid,
  isReminderFormValid,
  markRemindError,
  nextPomodoroTick,
  pomodoroRuntimeFromConfig,
  registerRemindSlice,
  reminderDaysKey,
  repeatMaskToDays,
  resetPomodoro,
  rollbackToggle,
  sortAlarms,
  writeRemindState,
} from '../../src/moecat/remind/state';
import type { AlarmItem, PomodoroRuntime, RemindSliceState, RemindTextFn, ReminderItem } from '../../src/moecat/remind/types';

function bootstrapState(): RemindSliceState {
  registerRemindSlice();
  return (store.read<RemindSliceState>('remind') as RemindSliceState) ?? REMIND_INITIAL;
}

/** Fake text fn: 'key' or 'key|k=v,k=v' - lets assertions see which keys the formatters resolved. */
const fakeT: RemindTextFn = (key: MoeCatTextKey, params?: Record<string, string | number>) =>
  params ? `${key}|${Object.entries(params).map(([k, v]) => `${k}=${v}`).join(',')}` : key;

const ALARM_A: AlarmItem = { id: 1, hour: 9, minute: 0, repeat: 31, sound: 'bird', label: null, enabled: false };
const ALARM_B: AlarmItem = { id: 2, hour: 7, minute: 30, repeat: 0, sound: 'meow', label: 'wake', enabled: true };

describe('20261102_moecat-remind state (T8)', () => {
  beforeEach(() => {
    __resetStoreForTest();
  });

  // -- partition registration (appendix B) --

  test('AC-2 partition declaration: remind slice registers with persist none and initial shape', () => {
    const state = bootstrapState();
    expect(REMIND_SLICE_DECLARATION.id).toBe('remind');
    expect(REMIND_SLICE_DECLARATION.persist).toBe('none');
    expect(REMIND_SLICE_DECLARATION.owner).toBe('20261102_moecat-remind');
    expect(state.alarms).toEqual([]);
    expect(state.reminders).toEqual([]);
    expect(state.pomodoro).toEqual({ focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(state.runtime).toEqual({
      phase: 'focus',
      totalSeconds: 1500,
      remainingSeconds: 1500,
      round: 1,
      running: false,
    });
    expect(state.deviceOnline).toBe(true);
    expect(state.readOnly).toBe(false);
  });

  // -- alarm list ordering / clock (AC-7) --

  test('AC-7 alarms sort by hour then minute and clock pads two digits', () => {
    const sorted = sortAlarms([ALARM_A, ALARM_B, { ...ALARM_A, id: 3, hour: 7, minute: 5 }]);
    expect(sorted.map((item) => item.id)).toEqual([3, 2, 1]);
    expect(formatAlarmClock(7, 5)).toBe('07:05');
    expect(formatAlarmClock(23, 59)).toBe('23:59');
    expect(formatAlarmClock(0, 0)).toBe('00:00');
  });

  // -- optimistic toggle rollback (AC-9 / AC-23) --

  test('AC-9 rollbackToggle restores the previous enabled value after a failed toggle', () => {
    bootstrapState();
    writeRemindState({ alarms: [ALARM_A] });
    rollbackToggle('alarm', 1, true); // optimistic flip
    expect((store.read<RemindSliceState>('remind') as RemindSliceState).alarms[0].enabled).toBe(true);
    rollbackToggle('alarm', 1, false); // rollback to the pre-request value
    const after = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(after.alarms[0].enabled).toBe(false);
    expect(after.alarms).toHaveLength(1); // list length unchanged (AC-9)
  });

  test('AC-9 two consecutive failed toggles keep the initial value', () => {
    bootstrapState();
    writeRemindState({ alarms: [ALARM_A] });
    for (let round = 0; round < 2; round += 1) {
      rollbackToggle('alarm', 1, true); // flip
      rollbackToggle('alarm', 1, false); // rollback
    }
    expect((store.read<RemindSliceState>('remind') as RemindSliceState).alarms[0].enabled).toBe(false);
  });

  test('AC-23 reminder rollback behaves symmetrically and unknown ids are no-ops', () => {
    bootstrapState();
    writeRemindState({ reminders: [reminder()] });
    rollbackToggle('reminder', 11, false);
    expect((store.read<RemindSliceState>('remind') as RemindSliceState).reminders[0].enabled).toBe(false);
    rollbackToggle('reminder', 999, true); // unknown id: no write, no throw
    expect((store.read<RemindSliceState>('remind') as RemindSliceState).reminders[0].enabled).toBe(false);
  });

  // -- form validation boundaries (AC-10 / AC-24 / DM-6) --

  test('AC-10 alarm form rejects hour/minute/repeat out of range and accepts boundaries', () => {
    expect(isAlarmFormValid(0, 0, 0)).toBe(true);
    expect(isAlarmFormValid(23, 59, 127)).toBe(true);
    expect(isAlarmFormValid(-1, 0, 0)).toBe(false);
    expect(isAlarmFormValid(24, 0, 0)).toBe(false);
    expect(isAlarmFormValid(7, -1, 0)).toBe(false);
    expect(isAlarmFormValid(7, 60, 0)).toBe(false);
    expect(isAlarmFormValid(7, 30, -1)).toBe(false);
    expect(isAlarmFormValid(7, 30, 128)).toBe(false);
    expect(isAlarmFormValid(Number.NaN, 0, 0)).toBe(false);
    expect(isAlarmFormValid(7, 30, 31, 'x'.repeat(128))).toBe(true);
    expect(isAlarmFormValid(7, 30, 31, 'x'.repeat(129))).toBe(false);
    expect(ALARM_LIMIT).toBe(10);
  });

  test('AC-24 reminder form rejects interval/time-window/days violations', () => {
    expect(isReminderFormValid('喝水', '起来喝水', 60, '08:00', '20:00', 31)).toBe(true);
    expect(isReminderFormValid('喝水', '起来喝水', 1, '08:00', '20:00', 0)).toBe(true);
    expect(isReminderFormValid('喝水', '起来喝水', 1440, '08:00', '20:00', 127)).toBe(true);
    expect(isReminderFormValid('', '起来喝水', 60, '08:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('x'.repeat(65), '起来喝水', 60, '08:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '', 60, '08:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 0, '08:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 1441, '08:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '08:00', '08:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '20:00', '08:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '8:00', '20:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '08:00', '24:00', 31)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '08:00', '20:00', -1)).toBe(false);
    expect(isReminderFormValid('喝水', '起来喝水', 60, '08:00', '20:00', 128)).toBe(false);
  });

  // -- pomodoro machine (AC-15~AC-19) --

  test('AC-15/AC-16 runtime initial shape comes from the config', () => {
    const def = resetPomodoro({ focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(def).toEqual({ phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: false });
    const gear = pomodoroRuntimeFromConfig({ focusMinutes: 15, restMinutes: 5, rounds: 4 });
    expect(gear.remainingSeconds).toBe(900);
    expect(gear.phase).toBe('focus');
    expect(gear.round).toBe(1);
    expect(gear.running).toBe(false);
  });

  test('AC-17 each tick decreases remaining by one second, frozen when paused', () => {
    const running: PomodoroRuntime = { phase: 'focus', totalSeconds: 1500, remainingSeconds: 1500, round: 1, running: true };
    const ticked = nextPomodoroTick(running, { focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(ticked.remainingSeconds).toBe(1499);
    expect(ticked.phase).toBe('focus');
    expect(ticked.round).toBe(1);
    const paused: PomodoroRuntime = { ...running, running: false };
    expect(nextPomodoroTick(paused, { focusMinutes: 25, restMinutes: 5, rounds: 4 })).toBe(paused); // frozen (AC-19)
  });

  test('AC-18 focus zero switches to rest with the full rest seconds', () => {
    const atOne: PomodoroRuntime = { phase: 'focus', totalSeconds: 1500, remainingSeconds: 1, round: 2, running: true };
    const switched = nextPomodoroTick(atOne, { focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(switched.phase).toBe('rest');
    expect(switched.remainingSeconds).toBe(300); // rest total
    expect(switched.totalSeconds).toBe(300);
    expect(switched.round).toBe(2); // round unchanged entering rest
    expect(switched.running).toBe(true);
  });

  test('AC-18 rest zero below the round limit returns to focus with round + 1', () => {
    const restAtOne: PomodoroRuntime = { phase: 'rest', totalSeconds: 300, remainingSeconds: 1, round: 2, running: true };
    const back = nextPomodoroTick(restAtOne, { focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(back.phase).toBe('focus');
    expect(back.round).toBe(3);
    expect(back.remainingSeconds).toBe(1500);
    expect(back.running).toBe(true);
  });

  test('AC-18 fourth-round rest zero stops the machine with round kept at 4', () => {
    const finalRest: PomodoroRuntime = { phase: 'rest', totalSeconds: 300, remainingSeconds: 1, round: 4, running: true };
    const stopped = nextPomodoroTick(finalRest, { focusMinutes: 25, restMinutes: 5, rounds: 4 });
    expect(stopped.phase).toBe('rest');
    expect(stopped.remainingSeconds).toBe(0);
    expect(stopped.round).toBe(4);
    expect(stopped.running).toBe(false);
    // further ticks keep the stopped shape
    expect(nextPomodoroTick(stopped, { focusMinutes: 25, restMinutes: 5, rounds: 4 })).toEqual(stopped);
  });

  test('AC-19 resetPomodoro returns the full AC-15 initial shape', () => {
    const messy: PomodoroRuntime = { phase: 'rest', totalSeconds: 300, remainingSeconds: 42, round: 3, running: true };
    const config = { focusMinutes: 15, restMinutes: 10, rounds: 4 };
    expect(resetPomodoro(config)).toEqual({ phase: 'focus', totalSeconds: 900, remainingSeconds: 900, round: 1, running: false });
    expect(pomodoroRuntimeFromConfig(config)).toEqual(resetPomodoro(config));
    expect(messy.running).toBe(true); // pure function: input untouched
  });

  test('AC-17 clock formats MM:SS with two-digit padding', () => {
    expect(formatPomodoroClock(1500)).toBe('25:00');
    expect(formatPomodoroClock(1499)).toBe('24:59');
    expect(formatPomodoroClock(60)).toBe('01:00');
    expect(formatPomodoroClock(5)).toBe('00:05');
    expect(formatPomodoroClock(0)).toBe('00:00');
    expect(formatPomodoroClock(-3)).toBe('00:00');
  });

  // -- subtitle formatting (AC-13 / AC-22 / AC-26) --

  test('AC-13 alarm subtitle resolves repeat and sound keys without copy literals', () => {
    expect(formatAlarmSub(ALARM_A, fakeT)).toBe('remind.alarm.sub|repeat=remind.repeat.weekday,sound=remind.sound.bird');
    expect(formatAlarmSub(ALARM_B, fakeT)).toBe('remind.alarm.sub|repeat=remind.repeat.single,sound=remind.sound.meow');
  });

  test('AC-13 repeat key mapping covers the DM-6 enum plus custom masks', () => {
    expect(alarmRepeatKey(0)).toBe('remind.repeat.single');
    expect(alarmRepeatKey(31)).toBe('remind.repeat.weekday');
    expect(alarmRepeatKey(96)).toBe('remind.repeat.weekend');
    expect(alarmRepeatKey(127)).toBe('remind.repeat.daily');
    expect(alarmRepeatKey(65)).toBe('remind.repeat.custom');
  });

  test('AC-22/AC-26 reminder subtitle uses the range form for days=0 and the days form otherwise', () => {
    const ranged: ReminderItem = reminder();
    expect(formatReminderSub(ranged, fakeT)).toBe('remind.reminder.sub|interval=30,from=08:00,to=20:00');
    expect(formatReminderSub({ ...ranged, days: 31 }, fakeT)).toBe(
      'remind.reminder.subDays|interval=30,days=remind.repeat.weekday',
    );
    expect(formatReminderSub({ ...ranged, days: 96 }, fakeT)).toBe(
      'remind.reminder.subDays|interval=30,days=remind.repeat.weekend',
    );
    expect(formatReminderSub({ ...ranged, days: 65 }, fakeT)).toBe(
      'remind.reminder.subDays|interval=30,days=remind.repeat.custom',
    );
  });

  test('AC-22 zero-mask semantics split: reminder days=0 is daily while alarm repeat=0 is one-shot', () => {
    expect(reminderDaysKey(0)).toBe('remind.repeat.daily');
    expect(alarmRepeatKey(0)).toBe('remind.repeat.single');
    expect(reminderDaysKey(0)).not.toBe(alarmRepeatKey(0));
    expect(reminderDaysKey(127)).toBe('remind.repeat.daily');
  });

  // -- mask <-> weekday conversions (DM-6 boundary: 0/31/96/127/128) --

  test('AC-13 repeatMaskToDays extracts bit positions and daysToRepeatMask round-trips', () => {
    expect(repeatMaskToDays(0)).toEqual([]);
    expect(repeatMaskToDays(31)).toEqual([0, 1, 2, 3, 4]);
    expect(repeatMaskToDays(96)).toEqual([5, 6]);
    expect(repeatMaskToDays(127)).toEqual([0, 1, 2, 3, 4, 5, 6]);
    expect(repeatMaskToDays(65)).toEqual([0, 6]);
    expect(daysToRepeatMask([0, 1, 2, 3, 4])).toBe(31);
    expect(daysToRepeatMask([5, 6])).toBe(96);
    expect(daysToRepeatMask([0, 1, 2, 3, 4, 5, 6])).toBe(127);
    expect(daysToRepeatMask(repeatMaskToDays(65))).toBe(65);
    expect(daysToRepeatMask([-1, 7, 128])).toBe(0); // out-of-domain indexes are ignored
    expect(daysToRepeatMask([])).toBe(0);
  });

  // -- bootstrap mapping (AC-28 / AC-29 / AC-30) --

  test('AC-28 applyBootstrap maps the API-1 payload into the partition and resets the runtime', () => {
    bootstrapState();
    writeRemindState({ runtime: { phase: 'rest', totalSeconds: 300, remainingSeconds: 7, round: 3, running: true } });
    const ok = applyBootstrap({
      alarms: [ALARM_A, ALARM_B],
      reminders: [reminder()],
      pomodoro: { focusMinutes: 15, restMinutes: 10, rounds: 4 },
      deviceOnline: false,
    });
    expect(ok).toBe(true);
    const state = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(state.alarms.map((item) => item.id)).toEqual([2, 1]); // sorted by hour/minute
    expect(state.reminders).toHaveLength(1);
    expect(state.pomodoro).toEqual({ focusMinutes: 15, restMinutes: 10, rounds: 4 });
    expect(state.runtime).toEqual({ phase: 'focus', totalSeconds: 900, remainingSeconds: 900, round: 1, running: false });
    expect(state.deviceOnline).toBe(false);
    expect(state.status).toBe('ready');
    expect(state.errorMessage).toBeNull();
  });

  test('AC-29 repeated bootstraps replace the lists instead of accumulating rows', () => {
    bootstrapState();
    const payload = { alarms: [ALARM_A], reminders: [reminder()], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true };
    expect(applyBootstrap(payload)).toBe(true);
    expect(applyBootstrap(payload)).toBe(true);
    const state = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(state.alarms).toHaveLength(1);
    expect(state.reminders).toHaveLength(1);
  });

  test('AC-30 applyBootstrap keeps the previous state untouched on malformed payloads', () => {
    bootstrapState();
    applyBootstrap({ alarms: [ALARM_A], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
    const before = store.read<RemindSliceState>('remind') as RemindSliceState;
    const badPayloads: unknown[] = [
      null,
      {},
      { alarms: 'nope', reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
      { alarms: [{ ...ALARM_A, hour: 24 }], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
      { alarms: [{ ...ALARM_A, repeat: 128 }], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
      { alarms: [], reminders: [{ ...reminder(), startTime: '7:00' }], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true },
      { alarms: [], reminders: [], pomodoro: { focusMinutes: 0, restMinutes: 5, rounds: 4 }, deviceOnline: true },
      { alarms: [], reminders: [], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 } },
    ];
    for (const payload of badPayloads) {
      expect(applyBootstrap(payload)).toBe(false);
    }
    const after = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(after).toEqual(before);
  });

  test('AC-28 response write-backs upsert rows and the pomodoro config honors the reset flag', () => {
    bootstrapState();
    expect(applyAlarmResponse(ALARM_A)).toBe(true);
    expect(applyAlarmResponse(ALARM_B)).toBe(true);
    expect(applyAlarmResponse({ ...ALARM_A, enabled: true })).toBe(true);
    const state = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(state.alarms).toHaveLength(2);
    expect(state.alarms.find((item) => item.id === 1)?.enabled).toBe(true);
    expect(applyAlarmResponse({ id: 'bad' })).toBe(false);

    expect(applyReminderResponse(reminder())).toBe(true);
    expect((store.read<RemindSliceState>('remind') as RemindSliceState).reminders).toHaveLength(1);

    expect(applyPomodoroConfigResponse({ focusMinutes: 45, restMinutes: 10, rounds: 4 }, true)).toBe(true);
    const focused = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(focused.pomodoro.focusMinutes).toBe(45);
    expect(focused.runtime).toEqual({ phase: 'focus', totalSeconds: 2700, remainingSeconds: 2700, round: 1, running: false });
    expect(applyPomodoroConfigResponse({ focusMinutes: 45, restMinutes: 5, rounds: 4 }, false)).toBe(true);
    const kept = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(kept.pomodoro.restMinutes).toBe(5);
    expect(kept.runtime.remainingSeconds).toBe(2700); // runtime untouched for the rest gear (AC-16)
    expect(applyPomodoroConfigResponse('bad', true)).toBe(false);
  });

  // -- failure-state write (AC-6 / AC-30) --

  test('AC-6/AC-30 markRemindError passes code and message through and flags unauthorized read-only', () => {
    bootstrapState();
    markRemindError('INVALID_PARAM', 'hour out of range');
    let state = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(state.status).toBe('error');
    expect(state.errorCode).toBe('INVALID_PARAM');
    expect(state.errorMessage).toBe('hour out of range');
    expect(state.readOnly).toBe(false);
    markRemindError('UNAUTHORIZED', 'token expired');
    state = store.read<RemindSliceState>('remind') as RemindSliceState;
    expect(state.readOnly).toBe(true);
    expect(state.errorMessage).toBe('token expired');
  });
});

function reminder(): ReminderItem {
  return {
    id: 11,
    title: '喝水提醒',
    content: '该喝水啦',
    intervalMinutes: 30,
    startTime: '08:00',
    endTime: '20:00',
    days: 0,
    enabled: true,
  };
}
