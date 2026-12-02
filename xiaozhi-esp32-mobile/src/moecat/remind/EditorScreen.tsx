/**
 * Shared editor sub-screen for UI-C2 (alarm) and UI-C3 (custom reminder) - owner
 * 20261102_moecat-remind, tasks.md T23 (UI-CHA-02: the round-1 EditorModal overlay became a
 * navigation-registered sub-screen). Registered key `RemindEditor` in nav/registry.ts with
 * header:'none' (UI-CHA-03: the title depends on params.kind so the shell's static titleKey
 * cannot express it - the screen draws its own back + dynamic title and stays the only
 * self-drawn-header screen in this batch; no shell overlay, no double back).
 * Hop #4 (逐跳清单): the list screen jumps with `navigateTo('RemindEditor', {kind, id?})` and
 * this screen reads the navigation params (route.params) to seed the form - the target is
 * never hand-fed through props. Edit mode finds the row in the partition; create mode uses
 * the DM-6 defaults. Validation gate (AC-10/AC-24): the pure validators from state.ts drive
 * both the save button disabled state and the invalid hint; an invalid form never issues a
 * request. Save: POST alarm/save or reminder/save - success goes back (hop #5: the list
 * screen refetches on focus), failure keeps the page and shows the response message.
 * Delete: edit mode only (hidden in create mode), guarded by a small in-page confirm Modal
 * (AC-11/AC-25: confirm removes and goes back, cancel keeps the row). Cancel/back never
 * leaves residue: the partition never stores editing state (AC-28).
 * Time entry uses the self-built dual-column wheel picker (round-5 DEC-10: the round-1
 * numeric TextInputs went back to the prototype wheel) - hour/minute are structurally
 * bounded 0-23 / 0-59 by the picker, and the state.ts validators stay the save-gate
 * (AC-10/AC-24: an invalid form never issues a request).
 * Zero copy literals (t()) and zero color literals (tokens): S-1/S-2.
 */
import React, { useState } from 'react';
import { Modal, Pressable, ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import Svg, { Path } from 'react-native-svg';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { useText } from '../i18n/index';
import { tokens } from '../theme/tokens';
import { goBack } from '../nav/index';
import {
  isAlarmFormValid,
  isReminderFormValid,
  repeatMaskToDays,
  useRemindSlice,
} from './state';
import { deleteAlarm, deleteReminder, saveAlarm, saveReminder } from './api';
import type { SoundValue } from './types';
import { RemindSwitch } from './icons';
import { TimeWheelField, formatHHMM, parseHHMM } from './wheel/TimeWheelPicker';

const L = tokens.remind.layout;

const WEEKDAY_KEYS = [
  'remind.weekday.mon',
  'remind.weekday.tue',
  'remind.weekday.wed',
  'remind.weekday.thu',
  'remind.weekday.fri',
  'remind.weekday.sat',
  'remind.weekday.sun',
] as const;

interface RepeatModeOption {
  /** capsule id used in testIDs */
  key: string;
  /** mask applied when pressed; undefined = custom (keeps current bits) */
  mask?: number;
  labelKey:
    | 'remind.repeat.single'
    | 'remind.repeat.weekday'
    | 'remind.repeat.weekend'
    | 'remind.repeat.daily'
    | 'remind.repeat.custom';
}

const ALARM_MODES: RepeatModeOption[] = [
  { key: 'single', mask: 0, labelKey: 'remind.repeat.single' },
  { key: 'weekday', mask: 31, labelKey: 'remind.repeat.weekday' },
  { key: 'weekend', mask: 96, labelKey: 'remind.repeat.weekend' },
  { key: 'daily', mask: 127, labelKey: 'remind.repeat.daily' },
  { key: 'custom', labelKey: 'remind.repeat.custom' },
];

/** Reminder days modes: daily maps to 0 (every day, DM-6) - unlike alarm single=0. */
const REMINDER_MODES: RepeatModeOption[] = [
  { key: 'daily', mask: 0, labelKey: 'remind.repeat.daily' },
  { key: 'weekday', mask: 31, labelKey: 'remind.repeat.weekday' },
  { key: 'weekend', mask: 96, labelKey: 'remind.repeat.weekend' },
  { key: 'custom', labelKey: 'remind.repeat.custom' },
];

/** 导航 params 形状（逐跳清单 #4：navigateTo('RemindEditor', {kind, id?}) 唯一入参）。 */
export interface RemindEditorParams {
  kind: 'alarm' | 'reminder';
  id?: number;
}

interface EditorScreenProps {
  route?: { params?: RemindEditorParams };
}

export function EditorScreen({ route }: EditorScreenProps): React.ReactElement {
  const t = useText();
  const state = useRemindSlice();
  const insets = useSafeAreaInsets();
  // 编辑目标只来自导航 params（TC-CHA-03：读 params 回填，不由父屏直喂 props）。
  const target: RemindEditorParams = route?.params ?? { kind: 'alarm' };
  const isAlarm = target.kind === 'alarm';
  const existingAlarm =
    isAlarm && target.id !== undefined ? state.alarms.find((item) => item.id === target.id) : undefined;
  const existingReminder =
    !isAlarm && target.id !== undefined ? state.reminders.find((item) => item.id === target.id) : undefined;

  // -- alarm form state --
  const [hourValue, setHourValue] = useState(existingAlarm ? existingAlarm.hour : 8);
  const [minuteValue, setMinuteValue] = useState(existingAlarm ? existingAlarm.minute : 0);
  const [repeat, setRepeat] = useState(existingAlarm ? existingAlarm.repeat : 0);
  const [sound, setSound] = useState<SoundValue>(existingAlarm ? existingAlarm.sound : 'meow');
  const [labelText, setLabelText] = useState(existingAlarm?.label ?? '');
  // -- reminder form state --
  const [titleText, setTitleText] = useState(existingReminder ? existingReminder.title : '');
  const [contentText, setContentText] = useState(existingReminder ? existingReminder.content : '');
  const [intervalText, setIntervalText] = useState(existingReminder ? String(existingReminder.intervalMinutes) : '60');
  const [startText, setStartText] = useState(existingReminder ? existingReminder.startTime : '08:00');
  const [endText, setEndText] = useState(existingReminder ? existingReminder.endTime : '20:00');
  const [days, setDays] = useState(existingReminder ? existingReminder.days : 31);
  // Custom-picker mode flag: the enum capsules write masks directly; the custom capsule
  // opens the weekday chips seeded from the current bits (mask-derived mode alone would
  // never open when the current mask is itself an enum value).
  const [customMode, setCustomMode] = useState(
    isAlarm
      ? existingAlarm !== undefined && ![0, 31, 96, 127].includes(existingAlarm.repeat)
      : existingReminder !== undefined && ![0, 31, 96].includes(existingReminder.days),
  );
  const [enabled, setEnabled] = useState(existingAlarm?.enabled ?? existingReminder?.enabled ?? true);
  // -- shared ui state --
  const [confirmVisible, setConfirmVisible] = useState(false);
  const [tip, setTip] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);

  const hour = hourValue;
  const minute = minuteValue;
  const intervalMinutes = Number.parseInt(intervalText, 10);
  const alarmValid = isAlarm ? isAlarmFormValid(hour, minute, repeat, labelText) : true;
  const reminderValid = !isAlarm
    ? isReminderFormValid(titleText, contentText, intervalMinutes, startText, endText, days)
    : true;
  const valid = isAlarm ? alarmValid : reminderValid;
  const editMode = target.id !== undefined;

  const maskToKey = (mask: number): string => {
    if (mask === 0) return isAlarm ? 'single' : 'daily';
    if (mask === 31) return 'weekday';
    if (mask === 96) return 'weekend';
    if (mask === 127) return 'daily';
    return 'custom';
  };
  const selectedMode = customMode ? 'custom' : maskToKey(isAlarm ? repeat : days);
  const modes = isAlarm ? ALARM_MODES : REMINDER_MODES;
  const maskValue = isAlarm ? repeat : days;
  const selectedBits = repeatMaskToDays(maskValue);

  const onModePress = (option: RepeatModeOption): void => {
    if (option.mask === undefined) {
      setCustomMode(true); // custom keeps the current bits for the chips
      return;
    }
    setCustomMode(false);
    if (isAlarm) setRepeat(option.mask);
    else setDays(option.mask);
  };

  const onDayToggle = (bit: number): void => {
    const next = maskValue ^ (1 << bit);
    if (isAlarm) setRepeat(next);
    else setDays(next);
  };

  const onSave = (): void => {
    if (!valid || submitting) return; // invalid form: disabled button + zero request (AC-10/AC-24)
    setSubmitting(true);
    const request =
      isAlarm
        ? saveAlarm({
            id: target.id ?? -1,
            hour,
            minute,
            repeat,
            sound,
            label: labelText.trim() === '' ? null : labelText.trim(),
            enabled,
          })
        : saveReminder({
            id: target.id ?? -1,
            title: titleText.trim(),
            content: contentText.trim(),
            intervalMinutes,
            startTime: startText,
            endTime: endText,
            days,
            enabled,
          });
    request.then((response) => {
      setSubmitting(false);
      if (response.ok) {
        goBack(); // 保存成功：返回列表页（hop #5：UI-C1 焦点刷新，AC-10/AC-24）
        return;
      }
      setTip(response.message ?? t('remind.error.generic')); // 编辑页保留 + 失败态
    });
  };

  const onDeleteConfirm = (): void => {
    if (target.id === undefined || submitting) return;
    setSubmitting(true);
    const request = isAlarm ? deleteAlarm(target.id) : deleteReminder(target.id);
    request.then((response) => {
      setSubmitting(false);
      setConfirmVisible(false);
      if (response.ok) {
        goBack(); // 删除成功：返回列表页（AC-11/AC-25）
        return;
      }
      setTip(response.message ?? t('remind.error.generic'));
    });
  };

  const titleKey = isAlarm ? 'remind.editor.title.alarm' : 'remind.editor.title.reminder';

  return (
    <View style={styles.screen}>
      <View style={[styles.header, { paddingTop: insets.top }]}>
        <Pressable
          onPress={() => goBack()}
          testID="remind-editor-back"
          accessibilityRole="button"
          accessibilityLabel={t('nav.back.a11y')}
          hitSlop={8}
        >
          <BackArrowIcon />
        </Pressable>
        <Text style={styles.title} testID="remind-editor-title">
          {t(titleKey)}
        </Text>
      </View>

      <ScrollView
        style={styles.body}
        contentContainerStyle={styles.bodyInner}
        keyboardShouldPersistTaps="handled"
      >
        <View style={styles.card} testID="remind-editor">
          {isAlarm ? (
            <>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.time')}</Text>
                <TimeWheelField
                  hour={hour}
                  minute={minute}
                  onHourChange={setHourValue}
                  onMinuteChange={setMinuteValue}
                  testID="remind-editor-time"
                  a11yLabel={t('remind.form.time')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.repeat')}</Text>
                <View style={styles.chipRow}>
                  {modes.map((option) => (
                    <Chip
                      key={option.key}
                      label={t(option.labelKey)}
                      selected={selectedMode === option.key}
                      testID={`remind-editor-repeat-${option.key}`}
                      onPress={() => onModePress(option)}
                    />
                  ))}
                </View>
                {selectedMode === 'custom' ? (
                  <View style={styles.chipRow}>
                    {WEEKDAY_KEYS.map((key, bit) => (
                      <Chip
                        key={key}
                        label={t(key)}
                        selected={selectedBits.includes(bit)}
                        testID={`remind-editor-day-${bit}`}
                        onPress={() => onDayToggle(bit)}
                      />
                    ))}
                  </View>
                ) : null}
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.sound')}</Text>
                <View style={styles.chipRow}>
                  <Chip
                    label={t('remind.sound.meow')}
                    selected={sound === 'meow'}
                    testID="remind-editor-sound-meow"
                    onPress={() => setSound('meow')}
                  />
                  <Chip
                    label={t('remind.sound.bird')}
                    selected={sound === 'bird'}
                    testID="remind-editor-sound-bird"
                    onPress={() => setSound('bird')}
                  />
                </View>
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.label')}</Text>
                <TextInput
                  style={styles.input}
                  value={labelText}
                  onChangeText={setLabelText}
                  testID="remind-editor-label"
                  accessibilityLabel={t('remind.form.label')}
                />
              </View>
            </>
          ) : (
            <>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.title')}</Text>
                <TextInput
                  style={styles.input}
                  value={titleText}
                  onChangeText={setTitleText}
                  testID="remind-editor-title-input"
                  accessibilityLabel={t('remind.form.title')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.content')}</Text>
                <TextInput
                  style={styles.input}
                  value={contentText}
                  onChangeText={setContentText}
                  testID="remind-editor-content"
                  accessibilityLabel={t('remind.form.content')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.interval')}</Text>
                <TextInput
                  style={styles.input}
                  value={intervalText}
                  onChangeText={setIntervalText}
                  keyboardType="number-pad"
                  testID="remind-editor-interval"
                  accessibilityLabel={t('remind.form.interval')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.start')}</Text>
                <TimeWheelField
                  hour={parseHHMM(startText).hour}
                  minute={parseHHMM(startText).minute}
                  onHourChange={(h) => setStartText((prev) => formatHHMM(h, parseHHMM(prev).minute))}
                  onMinuteChange={(m) => setStartText((prev) => formatHHMM(parseHHMM(prev).hour, m))}
                  testID="remind-editor-start"
                  a11yLabel={t('remind.form.start')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.end')}</Text>
                <TimeWheelField
                  hour={parseHHMM(endText).hour}
                  minute={parseHHMM(endText).minute}
                  onHourChange={(h) => setEndText((prev) => formatHHMM(h, parseHHMM(prev).minute))}
                  onMinuteChange={(m) => setEndText((prev) => formatHHMM(parseHHMM(prev).hour, m))}
                  testID="remind-editor-end"
                  a11yLabel={t('remind.form.end')}
                />
              </View>
              <View style={styles.field}>
                <Text style={styles.label}>{t('remind.form.days')}</Text>
                <View style={styles.chipRow}>
                  {modes.map((option) => (
                    <Chip
                      key={option.key}
                      label={t(option.labelKey)}
                      selected={selectedMode === option.key}
                      testID={`remind-editor-days-${option.key}`}
                      onPress={() => onModePress(option)}
                    />
                  ))}
                </View>
                {selectedMode === 'custom' ? (
                  <View style={styles.chipRow}>
                    {WEEKDAY_KEYS.map((key, bit) => (
                      <Chip
                        key={key}
                        label={t(key)}
                        selected={selectedBits.includes(bit)}
                        testID={`remind-editor-day-${bit}`}
                        onPress={() => onDayToggle(bit)}
                      />
                    ))}
                  </View>
                ) : null}
              </View>
            </>
          )}

          <View style={styles.field}>
            <Text style={styles.label}>{t('remind.form.enabled')}</Text>
            <RemindSwitch
              on={enabled}
              onToggle={() => setEnabled(!enabled)}
              accessibilityLabel={t('remind.form.enabled')}
              testID="remind-editor-enabled"
            />
          </View>

          {!valid ? (
            <Text style={styles.invalid} testID="remind-editor-invalid">
              {t('remind.form.invalid')}
            </Text>
          ) : null}
          {tip ? (
            <Text style={styles.tip} testID="remind-editor-tip">
              {tip}
            </Text>
          ) : null}

          <View style={styles.actions}>
            {editMode ? (
              <Pressable
                style={[styles.actionButton, styles.deleteButton]}
                onPress={() => setConfirmVisible(true)}
                disabled={submitting}
                testID="remind-editor-delete"
                accessibilityRole="button"
                accessibilityLabel={t('remind.form.delete')}
              >
                <Text style={styles.deleteText}>{t('remind.form.delete')}</Text>
              </Pressable>
            ) : null}
            <Pressable
              style={[styles.actionButton, styles.cancelButton]}
              onPress={() => goBack()} // 取消：返回列表页，不残留编辑（AC-28）
              disabled={submitting}
              testID="remind-editor-cancel"
              accessibilityRole="button"
              accessibilityLabel={t('remind.form.cancel')}
            >
              <Text style={styles.cancelText}>{t('remind.form.cancel')}</Text>
            </Pressable>
            <Pressable
              style={[styles.actionButton, styles.saveButton, !valid && styles.saveDisabled]}
              onPress={onSave}
              disabled={!valid || submitting}
              testID="remind-editor-save"
              accessibilityRole="button"
              accessibilityLabel={t('remind.form.save')}
            >
              <Text style={styles.saveText}>{t('remind.form.save')}</Text>
            </Pressable>
          </View>
        </View>
      </ScrollView>

      {confirmVisible ? (
        <Modal visible transparent animationType="fade" onRequestClose={() => setConfirmVisible(false)}>
          <View style={styles.confirmMask}>
            <View style={styles.confirmCard} testID="remind-editor-confirm">
              <Text style={styles.confirmText}>{t('remind.form.confirm')}</Text>
              <View style={styles.actions}>
                <Pressable
                  style={[styles.actionButton, styles.cancelButton]}
                  onPress={() => setConfirmVisible(false)}
                  testID="remind-editor-confirm-cancel"
                  accessibilityRole="button"
                  accessibilityLabel={t('remind.form.cancel')}
                >
                  <Text style={styles.cancelText}>{t('remind.form.cancel')}</Text>
                </Pressable>
                <Pressable
                  style={[styles.actionButton, styles.deleteButton]}
                  onPress={onDeleteConfirm}
                  disabled={submitting}
                  testID="remind-editor-confirm-delete"
                  accessibilityRole="button"
                  accessibilityLabel={t('remind.form.delete')}
                >
                  <Text style={styles.deleteText}>{t('remind.form.delete')}</Text>
                </Pressable>
              </View>
            </View>
          </View>
        </Modal>
      ) : null}
    </View>
  );
}

/** Editor back arrow (inline SVG, tokens only). */
function BackArrowIcon(): React.ReactElement {
  return (
    <Svg width={22} height={22} viewBox="0 0 24 24" fill="none">
      <Path
        d="M15 5l-7 7 7 7"
        stroke={tokens.text}
        strokeWidth={2}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </Svg>
  );
}

interface ChipProps {
  label: string;
  selected: boolean;
  testID: string;
  onPress: () => void;
}

/** Capsule chip used by repeat/days/sound pickers (selected = accent background). */
function Chip({ label, selected, testID, onPress }: ChipProps): React.ReactElement {
  return (
    <Pressable
      onPress={onPress}
      testID={testID}
      accessibilityRole="button"
      accessibilityState={{ selected }}
      style={[styles.chip, selected ? styles.chipSelected : styles.chipIdle]}
      hitSlop={2}
    >
      <Text style={[styles.chipText, selected ? styles.chipTextSelected : styles.chipTextIdle]}>{label}</Text>
    </Pressable>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  header: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 12,
    paddingHorizontal: L.inset,
    paddingBottom: 8,
  },
  title: { color: tokens.text, fontSize: tokens.fontSize.header, fontWeight: '700' },
  body: { flex: 1 },
  bodyInner: { padding: L.inset, paddingBottom: 48 },
  card: {
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.cardGradient,
    padding: L.inset,
    gap: 14,
  },
  field: { gap: 8 },
  label: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  input: {
    flex: 1,
    minHeight: 40,
    borderRadius: 12,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.tabBar,
    color: tokens.text,
    paddingHorizontal: 12,
    paddingVertical: 8,
    fontSize: tokens.fontSize.body,
  },
  chipRow: { flexDirection: 'row', flexWrap: 'wrap', gap: 8 },
  chip: {
    borderRadius: 16,
    borderWidth: 1,
    paddingHorizontal: 12,
    paddingVertical: 6,
  },
  chipSelected: { backgroundColor: tokens.accent, borderColor: tokens.accent },
  chipIdle: { borderColor: tokens.remind.addBorder },
  chipText: { fontSize: tokens.fontSize.caption, fontWeight: '600' },
  chipTextSelected: { color: tokens.text },
  chipTextIdle: { color: tokens.subText },
  invalid: { color: tokens.warn, fontSize: tokens.fontSize.caption },
  tip: { color: tokens.err, fontSize: tokens.fontSize.caption },
  actions: { flexDirection: 'row', gap: 10, justifyContent: 'flex-end' },
  actionButton: {
    borderRadius: 22,
    paddingVertical: 10,
    paddingHorizontal: 16,
    alignItems: 'center',
    justifyContent: 'center',
    minWidth: 76,
  },
  deleteButton: { borderWidth: 1, borderColor: tokens.err },
  deleteText: { color: tokens.err, fontSize: tokens.fontSize.body, fontWeight: '600' },
  cancelButton: { borderWidth: 1, borderColor: tokens.remind.addBorder },
  cancelText: { color: tokens.subText, fontSize: tokens.fontSize.body, fontWeight: '600' },
  saveButton: { backgroundColor: tokens.accent },
  saveDisabled: { opacity: 0.4 },
  saveText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  confirmMask: {
    flex: 1,
    backgroundColor: tokens.remind.primaryShadow,
    alignItems: 'center',
    justifyContent: 'center',
  },
  confirmCard: {
    width: 322,
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.cardGradient,
    padding: L.inset,
    gap: 14,
  },
  confirmText: { color: tokens.text, fontSize: tokens.fontSize.body, lineHeight: 22 },
});
