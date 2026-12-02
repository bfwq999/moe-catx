/**
 * remind partition registration + pure state functions (owner 20261102_moecat-remind, tasks.md T7).
 * Single write entry for the `remind` slice (INV-3): pages read via useRemindSlice and never
 * write the partition directly; all mutations flow through the helpers in this module.
 * Machine functions (nextPomodoroTick / resetPomodoro / mask conversions / formatters /
 * validators) are pure and directly unit-testable (tasks.md T7/T8).
 * Semantics split (DM-6): alarm `repeat=0` means one-shot while reminder `days=0` means
 * every day — the two interpretations live in alarmRepeatKey vs reminderDaysKey and must
 * never be swapped. Bit math itself is shared by repeatMaskToDays / daysToRepeatMask.
 * Zero copy literals (S-1): subtitles are assembled via text-key interpolation params.
 */
import { useSyncExternalStore } from 'react';
import { store, registerSlice } from '../store/store';
import type { MoeCatTextKey } from '../i18n/schema';
import type {
  AlarmItem,
  PomodoroConfig,
  PomodoroRuntime,
  ReminderItem,
  RemindSliceState,
  RemindTextFn,
  SoundValue,
} from './types';

/** Partition id (module contract appendix B). */
export const REMIND_SLICE_ID = 'remind';
/** Requirement id used as the slice owner. */
export const REMIND_OWNER = '20261102_moecat-remind';

/** Partition declaration single source (appendix B: persist 'none'; asserted by IT-1). */
export const REMIND_SLICE_DECLARATION = {
  id: REMIND_SLICE_ID,
  persist: 'none',
  owner: REMIND_OWNER,
} as const;

/** Alarm list hard limit (AC-12). */
export const ALARM_LIMIT = 10;

/** Pomodoro default config (API-1: server returns {25,5,4} when no row exists). */
export const POMODORO_DEFAULT: PomodoroConfig = { focusMinutes: 25, restMinutes: 5, rounds: 4 };

/** Initial runtime derived from a config: focus phase, full remaining, round 1, stopped. */
export function pomodoroRuntimeFromConfig(config: PomodoroConfig): PomodoroRuntime {
  const total = config.focusMinutes * 60;
  return { phase: 'focus', totalSeconds: total, remainingSeconds: total, round: 1, running: false };
}

/** Partition initial value: three empty lists + pomodoro defaults (appendix B). */
export const REMIND_INITIAL: RemindSliceState = {
  alarms: [],
  reminders: [],
  pomodoro: POMODORO_DEFAULT,
  runtime: pomodoroRuntimeFromConfig(POMODORO_DEFAULT),
  deviceOnline: true,
  status: 'idle',
  errorCode: null,
  errorMessage: null,
  readOnly: false,
};

/** Register the remind partition (idempotent callers tolerate duplicate registration). */
export function registerRemindSlice(): void {
  try {
    registerSlice<RemindSliceState>({
      id: REMIND_SLICE_DECLARATION.id,
      initial: REMIND_INITIAL,
      persist: REMIND_SLICE_DECLARATION.persist,
      owner: REMIND_SLICE_DECLARATION.owner,
    });
  } catch {
    // Already registered (production re-assembly or test re-assembly) - tolerate.
  }
}

/** Single partition write entry (INV-3; shallow merge like the mechanism default). */
export function writeRemindState(patch: Partial<RemindSliceState>): void {
  store.write<RemindSliceState>(REMIND_SLICE_ID, patch);
}

/** Tolerant partition read for write-entry helpers (zero-assembly state stays safe). */
function readSlice(): RemindSliceState | null {
  try {
    return (store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState) ?? null;
  } catch {
    return null;
  }
}

/** Partition missing-state stable snapshot (useSyncExternalStore needs stable references). */
function fallbackState(): RemindSliceState {
  return REMIND_INITIAL;
}

/** Tolerant partition read hook (same pattern as the ai domain; zero-assembly safe). */
export function useRemindSlice(): RemindSliceState {
  const subscribe = (onStoreChange: () => void) => {
    try {
      return store.subscribe(REMIND_SLICE_ID, onStoreChange);
    } catch {
      return () => {};
    }
  };
  const getSnapshot = () => {
    try {
      return (store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState) ?? fallbackState();
    } catch {
      return fallbackState();
    }
  };
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

// ---------------------------------------------------------------------------
// Payload parsing (API-1 list bootstrap; all-or-nothing per AC-30 semantics)
// ---------------------------------------------------------------------------

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isInt(value: unknown): value is number {
  return typeof value === 'number' && Number.isInteger(value);
}

function isStr(value: unknown): value is string {
  return typeof value === 'string';
}

function toSound(value: unknown): SoundValue {
  return value === 'bird' ? 'bird' : 'meow';
}

function parseAlarm(raw: unknown): AlarmItem | null {
  if (!isObject(raw)) return null;
  if (!isInt(raw.id) || raw.id < 0) return null;
  if (!isInt(raw.hour) || raw.hour < 0 || raw.hour > 23) return null;
  if (!isInt(raw.minute) || raw.minute < 0 || raw.minute > 59) return null;
  if (!isInt(raw.repeat) || raw.repeat < 0 || raw.repeat > 127) return null;
  if (!isStr(raw.sound) || (raw.sound !== 'meow' && raw.sound !== 'bird')) return null;
  if (typeof raw.enabled !== 'boolean') return null;
  const label = raw.label === null || raw.label === undefined ? null : isStr(raw.label) ? raw.label : null;
  return { id: raw.id, hour: raw.hour, minute: raw.minute, repeat: raw.repeat, sound: toSound(raw.sound), label, enabled: raw.enabled };
}

const HH_MM_PATTERN = /^([01]\d|2[0-3]):([0-5]\d)$/;

function parseReminder(raw: unknown): ReminderItem | null {
  if (!isObject(raw)) return null;
  if (!isInt(raw.id) || raw.id < 0) return null;
  if (!isStr(raw.title) || raw.title.length < 1 || raw.title.length > 64) return null;
  if (!isStr(raw.content) || raw.content.length < 1 || raw.content.length > 256) return null;
  if (!isInt(raw.intervalMinutes) || raw.intervalMinutes < 1 || raw.intervalMinutes > 1440) return null;
  if (!isStr(raw.startTime) || !HH_MM_PATTERN.test(raw.startTime)) return null;
  if (!isStr(raw.endTime) || !HH_MM_PATTERN.test(raw.endTime)) return null;
  if (!isInt(raw.days) || raw.days < 0 || raw.days > 127) return null;
  if (typeof raw.enabled !== 'boolean') return null;
  return {
    id: raw.id,
    title: raw.title,
    content: raw.content,
    intervalMinutes: raw.intervalMinutes,
    startTime: raw.startTime,
    endTime: raw.endTime,
    days: raw.days,
    enabled: raw.enabled,
  };
}

function parseAlarmList(raw: unknown): AlarmItem[] | null {
  if (!Array.isArray(raw)) return null;
  const out: AlarmItem[] = [];
  for (const item of raw) {
    const alarm = parseAlarm(item);
    if (!alarm) return null;
    out.push(alarm);
  }
  return out;
}

function parseReminderList(raw: unknown): ReminderItem[] | null {
  if (!Array.isArray(raw)) return null;
  const out: ReminderItem[] = [];
  for (const item of raw) {
    const reminder = parseReminder(item);
    if (!reminder) return null;
    out.push(reminder);
  }
  return out;
}

function parsePomodoroConfig(raw: unknown): PomodoroConfig | null {
  if (!isObject(raw)) return null;
  if (!isInt(raw.focusMinutes) || raw.focusMinutes < 1 || raw.focusMinutes > 600) return null;
  if (!isInt(raw.restMinutes) || raw.restMinutes < 1 || raw.restMinutes > 600) return null;
  if (!isInt(raw.rounds) || raw.rounds < 1 || raw.rounds > 99) return null;
  return { focusMinutes: raw.focusMinutes, restMinutes: raw.restMinutes, rounds: raw.rounds };
}

/** Sort alarms by hour then minute ascending (AC-7). */
export function sortAlarms(alarms: AlarmItem[]): AlarmItem[] {
  return [...alarms].sort((a, b) => (a.hour - b.hour) || (a.minute - b.minute));
}

/**
 * API-1 list payload -> partition (hop #3). All-or-nothing: any malformed part keeps the
 * previous state untouched and returns false (AC-30; server remains the source of truth).
 * On success: writes the three lists + config + deviceOnline, resets the pomodoro runtime
 * from the (possibly new) config, and marks status ready (AC-28: re-entering the page
 * re-syncs from the server; unsubmitted editor state never persists in the partition).
 */
export function applyBootstrap(data: unknown): boolean {
  if (!isObject(data)) return false;
  const alarms = parseAlarmList(data.alarms);
  if (!alarms) return false;
  const reminders = parseReminderList(data.reminders);
  if (!reminders) return false;
  const pomodoro = parsePomodoroConfig(data.pomodoro);
  if (!pomodoro) return false;
  if (typeof data.deviceOnline !== 'boolean') return false;
  writeRemindState({
    alarms: sortAlarms(alarms),
    reminders: [...reminders].sort((a, b) => a.id - b.id),
    pomodoro,
    runtime: pomodoroRuntimeFromConfig(pomodoro),
    deviceOnline: data.deviceOnline,
    status: 'ready',
    errorCode: null,
    errorMessage: null,
  });
  return true;
}

/** Mark the loading state (AC-6; content area shows a text-free skeleton). */
export function markRemindLoading(): void {
  writeRemindState({ status: 'loading' });
}

/**
 * Failure-state write (AC-6/AC-30): passthrough code + message verbatim; UNAUTHORIZED
 * additionally switches the whole page into the read-only visual state (appendix E).
 */
export function markRemindError(code: string | undefined, message: string | undefined): void {
  writeRemindState({
    status: 'error',
    errorCode: code ?? null,
    errorMessage: message ?? null,
    ...(code === 'UNAUTHORIZED' ? { readOnly: true } : {}),
  });
}

// ---------------------------------------------------------------------------
// List item upsert / toggle (optimistic flip + failure rollback)
// ---------------------------------------------------------------------------

/** Replace-or-insert one alarm (response write-back for save/toggle). */
export function upsertAlarm(alarms: AlarmItem[], alarm: AlarmItem): AlarmItem[] {
  const index = alarms.findIndex((item) => item.id === alarm.id);
  if (index < 0) {
    return sortAlarms([...alarms, alarm]);
  }
  const next = [...alarms];
  next[index] = alarm;
  return next;
}

/** Replace-or-insert one reminder. */
export function upsertReminder(reminders: ReminderItem[], reminder: ReminderItem): ReminderItem[] {
  const index = reminders.findIndex((item) => item.id === reminder.id);
  if (index < 0) {
    return [...reminders, reminder].sort((a, b) => a.id - b.id);
  }
  const next = [...reminders];
  next[index] = reminder;
  return next;
}

/**
 * Set one item's enabled flag (kind-routed). Used for the optimistic flip and, with the
 * previous value, for the failure rollback (AC-9/AC-23: rollbackToggle).
 */
export function rollbackToggle(kind: 'alarm' | 'reminder', id: number, enabled: boolean): void {
  const current = readSlice();
  if (!current) return;
  if (kind === 'alarm') {
    if (!current.alarms.some((item) => item.id === id)) return;
    writeRemindState({ alarms: current.alarms.map((item) => (item.id === id ? { ...item, enabled } : item)) });
    return;
  }
  if (!current.reminders.some((item) => item.id === id)) return;
  writeRemindState({ reminders: current.reminders.map((item) => (item.id === id ? { ...item, enabled } : item)) });
}

/** Remove one alarm by id (delete flow). */
export function removeAlarm(id: number): void {
  const current = readSlice();
  if (!current?.alarms.some((item) => item.id === id)) return;
  writeRemindState({ alarms: current.alarms.filter((item) => item.id !== id) });
}

/** Remove one reminder by id (delete flow). */
export function removeReminder(id: number): void {
  const current = readSlice();
  if (!current?.reminders.some((item) => item.id === id)) return;
  writeRemindState({ reminders: current.reminders.filter((item) => item.id !== id) });
}

/**
 * API-2/API-4 save-response write-back ({alarm}/{reminder}). Returns false when the payload
 * is malformed (caller keeps the optimistic value untouched or rolls back, AC-30).
 */
export function applyAlarmResponse(raw: unknown): boolean {
  const alarm = parseAlarm(raw);
  if (!alarm) return false;
  const current = readSlice();
  writeRemindState({ alarms: upsertAlarm(current?.alarms ?? [], alarm) });
  return true;
}

/** API-4 save-response write-back ({reminder}). */
export function applyReminderResponse(raw: unknown): boolean {
  const reminder = parseReminder(raw);
  if (!reminder) return false;
  const current = readSlice();
  writeRemindState({ reminders: upsertReminder(current?.reminders ?? [], reminder) });
  return true;
}

/**
 * API-6 response write-back ({pomodoro}). resetRuntime=true (config gear select) also
 * resets the runtime from the new config (AC-16); false keeps the current runtime intact
 * (rest gear select keeps the remaining seconds, AC-16).
 */
export function applyPomodoroConfigResponse(raw: unknown, resetRuntime: boolean): boolean {
  const config = parsePomodoroConfig(raw);
  if (!config) return false;
  writeRemindState({
    pomodoro: config,
    ...(resetRuntime ? { runtime: pomodoroRuntimeFromConfig(config) } : {}),
  });
  return true;
}

// ---------------------------------------------------------------------------
// Pomodoro runtime write entries (session state; components drive the clock)
// ---------------------------------------------------------------------------

function readRuntime(): { runtime: PomodoroRuntime; config: PomodoroConfig } {
  const current = readSlice() ?? REMIND_INITIAL;
  return { runtime: current.runtime, config: current.pomodoro };
}

/** Start the local clock (called only after a successful start request, AC-20). */
export function startPomodoroRuntime(): void {
  const { runtime } = readRuntime();
  writeRemindState({ runtime: { ...runtime, running: true } });
}

/** Pause the local clock (remaining seconds frozen, AC-19). */
export function pausePomodoroRuntime(): void {
  const { runtime } = readRuntime();
  writeRemindState({ runtime: { ...runtime, running: false } });
}

/** Reset to the AC-15 initial shape derived from the current config (AC-16/AC-19). */
export function resetPomodoroRuntime(): void {
  const { config } = readRuntime();
  writeRemindState({ runtime: pomodoroRuntimeFromConfig(config) });
}

/** Advance the local clock by one second via the pure machine (AC-17/AC-18). */
export function tickPomodoroRuntime(): void {
  const { runtime, config } = readRuntime();
  writeRemindState({ runtime: nextPomodoroTick(runtime, config) });
}

// ---------------------------------------------------------------------------
// Pure machine (AC-16/AC-17/AC-18/AC-19)
// ---------------------------------------------------------------------------

/**
 * One-second state transition: focus -> rest -> round+1 -> stop after the final rest.
 * Focus hitting zero switches to rest immediately with the full rest seconds (AC-18);
 * the final rest hitting zero stops with the remaining at zero (round stays at rounds).
 * Paused runtimes are frozen (AC-19).
 */
export function nextPomodoroTick(runtime: PomodoroRuntime, config: PomodoroConfig): PomodoroRuntime {
  if (!runtime.running) return runtime;
  const remaining = runtime.remainingSeconds - 1;
  if (remaining > 0) {
    return { ...runtime, remainingSeconds: remaining };
  }
  if (runtime.phase === 'focus') {
    const restTotal = config.restMinutes * 60;
    return { phase: 'rest', totalSeconds: restTotal, remainingSeconds: restTotal, round: runtime.round, running: true };
  }
  if (runtime.round < config.rounds) {
    const focusTotal = config.focusMinutes * 60;
    return { phase: 'focus', totalSeconds: focusTotal, remainingSeconds: focusTotal, round: runtime.round + 1, running: true };
  }
  return { ...runtime, remainingSeconds: 0, running: false };
}

/** Alias of pomodoroRuntimeFromConfig kept for the module contract export list (AC-19 reset). */
export function resetPomodoro(config: PomodoroConfig): PomodoroRuntime {
  return pomodoroRuntimeFromConfig(config);
}

// ---------------------------------------------------------------------------
// Formatting / conversion helpers
// ---------------------------------------------------------------------------

function pad2(value: number): string {
  return String(value).padStart(2, '0');
}

/** 'HH:MM' with two digits for both fields (AC-7). */
export function formatAlarmClock(hour: number, minute: number): string {
  return `${pad2(hour)}:${pad2(minute)}`;
}

/** 'MM:SS' with two digits for both fields (AC-17). */
export function formatPomodoroClock(totalSeconds: number): string {
  const safe = Number.isFinite(totalSeconds) && totalSeconds > 0 ? Math.floor(totalSeconds) : 0;
  return `${pad2(Math.floor(safe / 60))}:${pad2(safe % 60)}`;
}

/** Alarm repeat mask -> selected weekday indexes (bit0..bit6 = Mon..Sun). */
export function repeatMaskToDays(mask: number): number[] {
  const days: number[] = [];
  for (let bit = 0; bit < 7; bit += 1) {
    if (((mask >>> bit) & 1) === 1) days.push(bit);
  }
  return days;
}

/** Selected weekday indexes -> weekday bit mask (reminder `days` side; DM-6). */
export function daysToRepeatMask(days: number[]): number {
  let mask = 0;
  for (const day of days) {
    if (Number.isInteger(day) && day >= 0 && day <= 6) mask |= 1 << day;
  }
  return mask;
}

/**
 * Alarm repeat mask -> text key. 0 means one-shot (DM-6); this must not be reused for
 * reminder days (reminderDaysKey interprets 0 as every day).
 */
export function alarmRepeatKey(mask: number): MoeCatTextKey {
  if (mask === 0) return 'remind.repeat.single';
  if (mask === 31) return 'remind.repeat.weekday';
  if (mask === 96) return 'remind.repeat.weekend';
  if (mask === 127) return 'remind.repeat.daily';
  return 'remind.repeat.custom';
}

/**
 * Reminder days mask -> text key. 0 means every day (DM-6) - intentionally different
 * from alarmRepeatKey(0) which is one-shot (semantics split in two places).
 */
export function reminderDaysKey(mask: number): MoeCatTextKey {
  if (mask === 0) return 'remind.repeat.daily';
  if (mask === 31) return 'remind.repeat.weekday';
  if (mask === 96) return 'remind.repeat.weekend';
  if (mask === 127) return 'remind.repeat.daily';
  return 'remind.repeat.custom';
}

/** Alarm row subtitle: '<repeat> - <sound label>' via the R-7 interpolation template. */
export function formatAlarmSub(alarm: AlarmItem, t: RemindTextFn): string {
  return t('remind.alarm.sub', {
    repeat: t(alarmRepeatKey(alarm.repeat)),
    sound: t(alarm.sound === 'bird' ? 'remind.sound.bird' : 'remind.sound.meow'),
  });
}

/**
 * Reminder row subtitle: days=0 (every day) renders the time-range form (R-20), any other
 * mask renders the days form (R-21) - matching the two prototype rows.
 */
export function formatReminderSub(reminder: ReminderItem, t: RemindTextFn): string {
  if (reminder.days === 0) {
    return t('remind.reminder.sub', {
      interval: reminder.intervalMinutes,
      from: reminder.startTime,
      to: reminder.endTime,
    });
  }
  return t('remind.reminder.subDays', {
    interval: reminder.intervalMinutes,
    days: t(reminderDaysKey(reminder.days)),
  });
}

// ---------------------------------------------------------------------------
// Form validation (AC-10/AC-24; save stays disabled and request-free while invalid)
// ---------------------------------------------------------------------------

/** Alarm form validation: hour 0-23, minute 0-59, repeat 0-127, optional label <= 128. */
export function isAlarmFormValid(hour: number, minute: number, repeat: number, label?: string): boolean {
  if (!Number.isInteger(hour) || hour < 0 || hour > 23) return false;
  if (!Number.isInteger(minute) || minute < 0 || minute > 59) return false;
  if (!Number.isInteger(repeat) || repeat < 0 || repeat > 127) return false;
  if (label !== undefined && label !== null && label.length > 128) return false;
  return true;
}

/** 'HH:MM' shape check (hour 00-23, minute 00-59). */
export function isHhMm(value: string): boolean {
  return HH_MM_PATTERN.test(value);
}

/** Reminder form validation: title 1-64, content 1-256, interval 1-1440, start<end, days 0-127. */
export function isReminderFormValid(
  title: string,
  content: string,
  intervalMinutes: number,
  startTime: string,
  endTime: string,
  days: number,
): boolean {
  const trimmedTitle = title.trim();
  if (trimmedTitle.length < 1 || trimmedTitle.length > 64) return false;
  const trimmedContent = content.trim();
  if (trimmedContent.length < 1 || trimmedContent.length > 256) return false;
  if (!Number.isInteger(intervalMinutes) || intervalMinutes < 1 || intervalMinutes > 1440) return false;
  if (!isHhMm(startTime) || !isHhMm(endTime)) return false;
  if (startTime >= endTime) return false;
  if (!Number.isInteger(days) || days < 0 || days > 127) return false;
  return true;
}

/** Alarm list refresh filter used when re-checking the add-entry availability (AC-12). */
export function canAddAlarm(alarms: AlarmItem[]): boolean {
  return alarms.length < ALARM_LIMIT;
}
