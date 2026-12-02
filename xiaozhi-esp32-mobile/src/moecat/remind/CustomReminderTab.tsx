/**
 * Custom reminder tab (owner 20261102_moecat-remind, tasks.md T13; UI-C1 custom area / F-4).
 * Rows (height 76 per DM-5): icon + name + interval/window-or-days subtitle + switch.
 * Subtitle split (DM-6): days=0 renders the time-range form via remind.reminder.sub while
 * any other mask renders the days form via remind.reminder.subDays - the alarm-side
 * repeat=0 one-shot semantics never applies here (two conversion call sites in state.ts).
 * Toggle: optimistic flip -> POST reminder/save -> write-back on ok / rollback + tip on
 * failure (AC-23); in-flight per-row dedup keeps one uplink per switch (AC-23 concurrency).
 * Row icons alternate water/sedentary by position (DM-1 carries no icon column - see the
 * implementation report note). Empty state guides to the create entry (AC-26/AC-6).
 */
import React, { useRef, useState } from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import { useText } from '../i18n/index';
import { tokens } from '../theme/tokens';
import { applyReminderResponse, formatReminderSub, rollbackToggle, useRemindSlice } from './state';
import { saveReminder } from './api';
import type { ReminderItem } from './types';
import { AddIcon, RemindSwitch, SedentaryIcon, WaterIcon } from './icons';

const L = tokens.remind.layout;

interface CustomReminderTabProps {
  /** Open the reminder editor (edit mode) - the screen owns the editing state. */
  onEdit: (reminder: ReminderItem) => void;
  /** Open the reminder editor in create mode. */
  onAdd: () => void;
}

export function CustomReminderTab({ onEdit, onAdd }: CustomReminderTabProps): React.ReactElement {
  const t = useText();
  const state = useRemindSlice();
  const inFlight = useRef<Set<number>>(new Set());
  const [tip, setTip] = useState<string | null>(null);
  const controlsDisabled = state.readOnly || !state.deviceOnline;

  const onToggle = (reminder: ReminderItem): void => {
    if (controlsDisabled || inFlight.current.has(reminder.id)) return;
    const prev = reminder.enabled;
    rollbackToggle('reminder', reminder.id, !prev); // optimistic flip
    inFlight.current.add(reminder.id);
    saveReminder({ ...reminder, enabled: !prev }).then((response) => {
      inFlight.current.delete(reminder.id);
      if (response.ok && applyReminderResponse(response.data?.reminder)) {
        setTip(null);
        return;
      }
      rollbackToggle('reminder', reminder.id, prev);
      setTip(response.ok ? t('remind.error.generic') : response.message ?? t('remind.error.generic'));
    });
  };

  return (
    <View style={styles.area} testID="remind-custom-area">
      {state.reminders.length === 0 ? (
        <Text style={styles.empty} testID="remind-custom-empty">
          {t('remind.empty.reminder')}
        </Text>
      ) : (
        <View style={styles.list}>
          {state.reminders.map((reminder, index) => (
            <Pressable
              key={reminder.id}
              style={styles.row}
              onPress={() => onEdit(reminder)}
              disabled={controlsDisabled}
              testID={`remind-reminder-row-${reminder.id}`}
            >
              <View style={[styles.iconWrap, index % 2 === 0 ? styles.iconWaterBg : styles.iconSedentaryBg]}>
                {index % 2 === 0 ? <WaterIcon /> : <SedentaryIcon />}
              </View>
              <View style={styles.rowTexts}>
                <Text style={styles.title}>{reminder.title}</Text>
                <Text style={styles.sub}>{formatReminderSub(reminder, t)}</Text>
              </View>
              <RemindSwitch
                on={reminder.enabled}
                onToggle={() => onToggle(reminder)}
                disabled={controlsDisabled || inFlight.current.has(reminder.id)}
                accessibilityLabel={t('remind.reminder.switch.a11y', { title: reminder.title })}
                testID={`remind-reminder-switch-${reminder.id}`}
              />
            </Pressable>
          ))}
        </View>
      )}

      <Pressable
        style={[styles.add, controlsDisabled && styles.addDisabled]}
        onPress={onAdd}
        disabled={controlsDisabled}
        testID="remind-reminder-add"
        accessibilityRole="button"
      >
        <AddIcon />
        <Text style={[styles.addText, controlsDisabled && styles.addTextDisabled]}>
          {t('remind.reminder.add')}
        </Text>
      </Pressable>

      {tip ? (
        <Text style={styles.tip} testID="remind-reminder-tip">
          {tip}
        </Text>
      ) : null}

      <Text style={styles.hint} testID="remind-reminder-hint">
        {t('remind.reminder.hint')}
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
    height: L.reminderRow,
    paddingHorizontal: L.inset,
    flexDirection: 'row',
    alignItems: 'center',
    gap: 12,
  },
  iconWrap: {
    width: 40,
    height: 40,
    borderRadius: 20,
    alignItems: 'center',
    justifyContent: 'center',
  },
  iconWaterBg: { backgroundColor: tokens.remind.iconWaterBg },
  iconSedentaryBg: { backgroundColor: tokens.remind.iconSedentaryBg },
  rowTexts: { flex: 1, marginRight: 4, gap: 4 },
  title: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '600' },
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
  tip: { color: tokens.err, fontSize: tokens.fontSize.caption },
  hint: { color: tokens.hint, fontSize: tokens.fontSize.caption, lineHeight: 18 },
});
