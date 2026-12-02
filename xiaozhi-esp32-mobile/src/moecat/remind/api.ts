/**
 * remind request layer (owner 20261102_moecat-remind, tasks.md T9).
 * The six semantic requests of xiaozhi-esp32-server-api.md API-1~API-6. All calls go through
 * the unified request wrapper (the only network exit) and resolve to MoeCatResponse<T> -
 * they never reject (mechanism AC-41); failures are failure-shaped response bodies.
 * Path constants live ONLY in this file (module contract appendix C; S-4: zero '/xiaozhi/'
 * literals in any .tsx). Method/path/body shapes mirror API-1~API-6 one for one.
 */
import { comm } from '../comm/comm';
import type { MoeCatResponse } from '../comm/types';
import type { AlarmItem, PomodoroConfig, ReminderItem, RemindListData } from './types';

/** Request path registry (S-4 unique location; API-1~API-6). */
export const REMIND_API_PATHS = {
  list: '/xiaozhi/app/remind/list',
  alarmSave: '/xiaozhi/app/remind/alarm/save',
  alarmDelete: '/xiaozhi/app/remind/alarm/delete',
  reminderSave: '/xiaozhi/app/remind/reminder/save',
  reminderDelete: '/xiaozhi/app/remind/reminder/delete',
  pomodoro: '/xiaozhi/app/remind/pomodoro',
} as const;

/** Pomodoro actions accepted by API-6. */
export type PomodoroAction = 'start' | 'pause' | 'reset' | 'config';

/**
 * API-1 GET list (no request body; user identity is injected by the middleware).
 * Returns {alarms, reminders, pomodoro, deviceOnline} on success.
 */
export function fetchRemindList(): Promise<MoeCatResponse<RemindListData>> {
  return comm.request<RemindListData>({ method: 'GET', path: REMIND_API_PATHS.list });
}

/**
 * API-2 POST alarm/save: create (no id) or update (with id, must belong to the caller).
 * Body: {id?, hour, minute, repeat, sound, label?, enabled}.
 */
export function saveAlarm(alarm: AlarmItem): Promise<MoeCatResponse<{ alarm: AlarmItem }>> {
  return comm.request<{ alarm: AlarmItem }>({
    method: 'POST',
    path: REMIND_API_PATHS.alarmSave,
    body: {
            // API-2 契约：id 缺省（缺失）= 新增；id:0 是「编辑态占位」不算缺省，必须剥除（IT-7 真实链路暴露）
      ...(Number.isInteger(alarm.id) && alarm.id > 0 ? { id: alarm.id } : {}),
      hour: alarm.hour,
      minute: alarm.minute,
      repeat: alarm.repeat,
      sound: alarm.sound,
      ...(alarm.label ? { label: alarm.label } : {}),
      enabled: alarm.enabled,
    },
  });
}

/** API-3 POST alarm/delete: {id}; hard delete. */
export function deleteAlarm(id: number): Promise<MoeCatResponse<{ id: number }>> {
  return comm.request<{ id: number }>({
    method: 'POST',
    path: REMIND_API_PATHS.alarmDelete,
    body: { id },
  });
}

/**
 * API-4 POST reminder/save: create or update a custom reminder.
 * Body: {id?, title, content, intervalMinutes, startTime, endTime, days, enabled}.
 */
export function saveReminder(reminder: ReminderItem): Promise<MoeCatResponse<{ reminder: ReminderItem }>> {
  return comm.request<{ reminder: ReminderItem }>({
    method: 'POST',
    path: REMIND_API_PATHS.reminderSave,
    body: {
            // API-4 契约：id 缺省（缺失）= 新增；id:0 必须剥除（同 saveAlarm，IT-7 真实链路暴露）
      ...(Number.isInteger(reminder.id) && reminder.id > 0 ? { id: reminder.id } : {}),
      title: reminder.title,
      content: reminder.content,
      intervalMinutes: reminder.intervalMinutes,
      startTime: reminder.startTime,
      endTime: reminder.endTime,
      days: reminder.days,
      enabled: reminder.enabled,
    },
  });
}

/** API-5 POST reminder/delete: {id}; hard delete. */
export function deleteReminder(id: number): Promise<MoeCatResponse<{ id: number }>> {
  return comm.request<{ id: number }>({
    method: 'POST',
    path: REMIND_API_PATHS.reminderDelete,
    body: { id },
  });
}

/**
 * API-6 POST pomodoro: accept an action and persist the user config (rounds is fixed 4 and
 * never sent). focusMinutes/restMinutes carry the current values for start/pause/reset and
 * the new gear values for 'config'.
 */
export function sendPomodoro(
  action: PomodoroAction,
  config: Pick<PomodoroConfig, 'focusMinutes' | 'restMinutes'>,
): Promise<MoeCatResponse<{ pomodoro: PomodoroConfig }>> {
  return comm.request<{ pomodoro: PomodoroConfig }>({
    method: 'POST',
    path: REMIND_API_PATHS.pomodoro,
    body: {
      action,
      focusMinutes: config.focusMinutes,
      restMinutes: config.restMinutes,
    },
  });
}
