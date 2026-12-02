/**
 * Alarm tab (owner 20261102_moecat-remind, tasks.md T12; UI-C1 alarm area / F-2).
 * Rows (height 80 per DM-5): HH:MM time + repeat/sound subtitle + optimistic switch.
 * Toggle: optimistic flip -> POST alarm/save -> response write-back on ok, rollbackToggle
 * plus failure tip on failure (AC-8/AC-9); in-flight per-row dedup so a repeated press on
 * the same switch produces a single uplink (AC-8 concurrency clause + IT-6 window merge).
 * Add entry: dashed button, disabled at the 10-row limit (AC-12) or in read-only/offline
 * states (zero uplink, CHK-8). Empty state guides to the add entry (AC-13/AC-6).
 * Zero copy literals (t() only) and zero color literals (tokens only): S-1/S-2.
 */
import React, { useRef, useState } from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import { useText } from '../i18n/index';
import { tokens } from '../theme/tokens';
import {
  applyAlarmResponse,
  canAddAlarm,
  formatAlarmClock,
  formatAlarmSub,
  rollbackToggle,
  useRemindSlice,
} from './state';
import { saveAlarm } from './api';
import type { AlarmItem } from './types';
import { AddIcon, RemindSwitch } from './icons';

const L = tokens.remind.layout;

interface AlarmTabProps {
  /** Open the alarm editor (new when no id) - the screen owns the editing state. */
  onEdit: (alarm: AlarmItem) => void;
  /** Open the alarm editor in create mode. */
  onAdd: () => void;
}

export function AlarmTab({ onEdit, onAdd }: AlarmTabProps): React.ReactElement {
  const t = useText();
  const state = useRemindSlice();
  const inFlight = useRef<Set<number>>(new Set());
  const [tip, setTip] = useState<string | null>(null);
  const controlsDisabled = state.readOnly || !state.deviceOnline;
  const atLimit = !canAddAlarm(state.alarms);

  const onToggle = (alarm: AlarmItem): void => {
    if (controlsDisabled || inFlight.current.has(alarm.id)) return;
    const prev = alarm.enabled;
    rollbackToggle('alarm', alarm.id, !prev); // optimistic flip
    inFlight.current.add(alarm.id);
    saveAlarm({ ...alarm, enabled: !prev }).then((response) => {
      inFlight.current.delete(alarm.id);
      if (response.ok && applyAlarmResponse(response.data?.alarm)) {
        setTip(null);
        return;
      }
      rollbackToggle('alarm', alarm.id, prev); // failure / malformed payload -> rollback
      setTip(response.ok ? t('remind.error.generic') : response.message ?? t('remind.error.generic'));
    });
  };

  return (
    <View style={styles.area} testID="remind-alarm-area">
      {state.alarms.length === 0 ? (
        <Text style={styles.empty} testID="remind-alarm-empty">
          {t('remind.empty.alarm')}
        </Text>
      ) : (
        <View style={styles.list}>
          {state.alarms.map((alarm) => (
            <Pressable
              key={alarm.id}
              style={styles.row}
              onPress={() => onEdit(alarm)}
              disabled={controlsDisabled}
              testID={`remind-alarm-row-${alarm.id}`}
            >
              <View style={styles.rowTexts}>
                <Text style={styles.time}>{formatAlarmClock(alarm.hour, alarm.minute)}</Text>
                <Text style={styles.sub}>{formatAlarmSub(alarm, t)}</Text>
              </View>
              <RemindSwitch
                on={alarm.enabled}
                onToggle={() => onToggle(alarm)}
                disabled={controlsDisabled || inFlight.current.has(alarm.id)}
                accessibilityLabel={t('remind.alarm.switch.a11y', { time: formatAlarmClock(alarm.hour, alarm.minute) })}
                testID={`remind-alarm-switch-${alarm.id}`}
              />
            </Pressable>
          ))}
        </View>
      )}

      <Pressable
        style={[styles.add, (atLimit || controlsDisabled) && styles.addDisabled]}
        onPress={onAdd}
        disabled={atLimit || controlsDisabled}
        testID="remind-alarm-add"
        accessibilityRole="button"
      >
        <AddIcon />
        <Text style={[styles.addText, (atLimit || controlsDisabled) && styles.addTextDisabled]}>
          {t('remind.alarm.add')}
        </Text>
      </Pressable>
      {atLimit ? (
        <Text style={styles.limit} testID="remind-alarm-limit">
          {t('remind.alarm.limit')}
        </Text>
      ) : null}

      {tip ? (
        <Text style={styles.tip} testID="remind-alarm-tip">
          {tip}
        </Text>
      ) : null}

      <Text style={styles.hint} testID="remind-alarm-hint">
        {t('remind.alarm.hint')}
      </Text>
    </View>
  );
}

const styles = StyleSheet.create({
  area: {
    paddingHorizontal: L.inset,
    gap: 12,
  },
  list: {
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.cardGradient,
    overflow: 'hidden',
  },
  row: {
    height: L.alarmRow,
    paddingHorizontal: L.inset,
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
  },
  rowTexts: { flex: 1, marginRight: 12, gap: 4 },
  time: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  sub: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  empty: { color: tokens.hint, fontSize: tokens.fontSize.body, textAlign: 'center', paddingVertical: 32 },
  add: {
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderStyle: 'dashed',
    borderColor: tokens.remind.addBorder,
    paddingVertical: 14,
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'center',
    gap: 8,
  },
  addDisabled: { opacity: 0.4 },
  addText: { color: tokens.remind.addText, fontSize: tokens.fontSize.body, fontWeight: '600' },
  addTextDisabled: { color: tokens.hint },
  limit: { color: tokens.warn, fontSize: tokens.fontSize.caption, textAlign: 'center' },
  tip: { color: tokens.err, fontSize: tokens.fontSize.caption },
  hint: { color: tokens.hint, fontSize: tokens.fontSize.caption, lineHeight: 18 },
});
