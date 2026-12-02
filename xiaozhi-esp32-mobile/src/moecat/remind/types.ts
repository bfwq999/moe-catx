/**
 * remind domain business types (owner 20261102_moecat-remind, tasks.md T7).
 * Field keys match the server contract exactly (data-model.md DM-1 external keys via
 * xiaozhi-esp32-server-api.md API-1~API-6; mobile-ui.md module contract appendix C).
 * Zero copy literals here: user-visible strings live in i18n locales only.
 */
import type { MoeCatTextKey } from '../i18n/schema';

/** Text lookup function injected into formatting helpers (keeps state.ts free of copy). */
export type RemindTextFn = (key: MoeCatTextKey, params?: Record<string, string | number>) => string;

/** Alarm ring sound enum (DM-6). */
export type SoundValue = 'meow' | 'bird';

/** One alarm row (server API-1 `Alarm`; DM-1 kind=alarm external keys). */
export interface AlarmItem {
  id: number;
  /** 0-23 */
  hour: number;
  /** 0-59 */
  minute: number;
  /** weekday bit mask 0-127; 0 means one-shot (single) for alarms (DM-6) */
  repeat: number;
  sound: SoundValue;
  /** optional label, up to 128 chars; server may return null */
  label: string | null;
  enabled: boolean;
}

/** One custom reminder row (server API-1 `Reminder`; DM-1 kind=custom external keys). */
export interface ReminderItem {
  id: number;
  /** 1-64 chars */
  title: string;
  /** 1-256 chars; playback itself is out of scope this phase (AC-27) */
  content: string;
  /** 1-1440 */
  intervalMinutes: number;
  /** 'HH:MM', must be earlier than endTime */
  startTime: string;
  /** 'HH:MM' */
  endTime: string;
  /** weekday bit mask 0-127; 0 means every day for reminders (DM-6, differs from alarm repeat=0) */
  days: number;
  enabled: boolean;
}

/** Pomodoro persisted config (DM-1 kind=pomodoro; runtime state is session-only). */
export interface PomodoroConfig {
  /** 15 | 25 | 45 */
  focusMinutes: number;
  /** 5 | 10 */
  restMinutes: number;
  /** fixed 4 this phase */
  rounds: number;
}

/** Pomodoro phase. */
export type PomodoroPhase = 'focus' | 'rest';

/** Pomodoro session runtime (never persisted; reset on bootstrap/unmount). */
export interface PomodoroRuntime {
  phase: PomodoroPhase;
  /** total seconds of the current phase (progress denominator) */
  totalSeconds: number;
  remainingSeconds: number;
  /** 1..config.rounds */
  round: number;
  running: boolean;
}

/** Screen data status (loading / empty / error / ready four-state matrix, AC-6). */
export type RemindStatus = 'idle' | 'loading' | 'ready' | 'error';

/** remind partition state (single slice; persist 'none' — server is the source of truth). */
export interface RemindSliceState {
  alarms: AlarmItem[];
  reminders: ReminderItem[];
  pomodoro: PomodoroConfig;
  runtime: PomodoroRuntime;
  /** default device online flag from API-1 (offline => controls disabled + zero uplink, CHK-8) */
  deviceOnline: boolean;
  status: RemindStatus;
  errorCode: string | null;
  /** failure description passthrough (module contract appendix E; keys only carry fallbacks) */
  errorMessage: string | null;
  /** read-only visual state, triggered by UNAUTHORIZED only (appendix E) */
  readOnly: boolean;
}

/** API-1 list payload shape. */
export interface RemindListData {
  alarms: AlarmItem[];
  reminders: ReminderItem[];
  pomodoro: PomodoroConfig;
  deviceOnline: boolean;
}

/** Editor target shape carried by the RemindEditor navigation params (UI-C2/UI-C3 hop #4, UI-CHA-02). */
export type EditorTarget =
  | { kind: 'alarm'; id?: number }
  | { kind: 'reminder'; id?: number };
