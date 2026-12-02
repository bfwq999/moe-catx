/**
 * Pomodoro tab (owner 20261102_moecat-remind, tasks.md T14; UI-C1 pomodoro area / F-3).
 * Layout: 210 ring (track + progress arc driven by the partition runtime), phase text +
 * MM:SS + round text in the center, focus/rest gear capsules, reset + start/pause buttons.
 * Every action posts API-6 first; the local clock only starts after a successful response
 * (AC-20), failures keep the pre-request state and surface the response message.
 * The seconds tick is a setInterval that advances the partition runtime via the pure
 * nextPomodoroTick machine (AC-17/AC-18); the interval is cleaned up on unmount and on
 * running-state changes, so no callbacks fire after the tab is gone (AC-20).
 * Gear select: focus gear resets the runtime to the new gear (AC-16), rest gear only
 * updates the rest total and keeps the current remaining (AC-16).
 * Zero copy literals (t()) and zero color literals (tokens): S-1/S-2.
 */
import React, { useEffect, useState } from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Rect, Stop } from 'react-native-svg';
import { useText } from '../i18n/index';
import { tokens } from '../theme/tokens';
import {
  applyPomodoroConfigResponse,
  formatPomodoroClock,
  pausePomodoroRuntime,
  resetPomodoroRuntime,
  startPomodoroRuntime,
  tickPomodoroRuntime,
  useRemindSlice,
} from './state';
import { sendPomodoro } from './api';

const L = tokens.remind.layout;

/** Focus gear options (DM-6) and rest gear options (DM-6). */
const FOCUS_GEARS = [15, 25, 45] as const;
const REST_GEARS = [5, 10] as const;

const RING_STROKE = 12;
const RING_RADIUS = (L.ring - RING_STROKE) / 2;
const RING_CIRCUMFERENCE = 2 * Math.PI * RING_RADIUS;

export function PomodoroTab(): React.ReactElement {
  const t = useText();
  const state = useRemindSlice();
  const [tip, setTip] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const { runtime, pomodoro: config } = state;
  const controlsDisabled = state.readOnly || !state.deviceOnline;

  // Seconds clock: only mounts while running; unmount / running change clears it (AC-20).
  useEffect(() => {
    if (!runtime.running) {
      return undefined;
    }
    const timer = setInterval(() => {
      tickPomodoroRuntime();
    }, 1000);
    return () => {
      clearInterval(timer);
    };
  }, [runtime.running]);

  const onAction = (action: 'start' | 'pause' | 'reset'): void => {
    if (controlsDisabled || busy) return; // in-flight dedup: one uplink per action (AC-20)
    setBusy(true);
    sendPomodoro(action, config).then((response) => {
      setBusy(false);
      if (!response.ok) {
        setTip(response.message ?? t('remind.error.generic')); // clock never starts on failure
        return;
      }
      setTip(null);
      applyPomodoroConfigResponse(response.data?.pomodoro, false);
      if (action === 'start') {
        startPomodoroRuntime();
      } else if (action === 'pause') {
        pausePomodoroRuntime();
      } else {
        resetPomodoroRuntime();
      }
    });
  };

  const onGear = (kind: 'focus' | 'rest', minutes: number): void => {
    if (controlsDisabled || busy) return;
    setBusy(true);
    const nextConfig =
      kind === 'focus'
        ? { focusMinutes: minutes, restMinutes: config.restMinutes }
        : { focusMinutes: config.focusMinutes, restMinutes: minutes };
    sendPomodoro('config', nextConfig).then((response) => {
      setBusy(false);
      if (!response.ok) {
        setTip(response.message ?? t('remind.error.generic')); // keep the previous gear
        return;
      }
      setTip(null);
      // Focus gear resets the runtime to the new gear; rest gear keeps remaining (AC-16).
      applyPomodoroConfigResponse(response.data?.pomodoro, kind === 'focus');
    });
  };

  const progress = runtime.totalSeconds > 0 ? (runtime.totalSeconds - runtime.remainingSeconds) / runtime.totalSeconds : 0;
  const phaseText = runtime.phase === 'focus' ? t('remind.pomo.phase.focus') : t('remind.pomo.phase.rest');

  return (
    <View style={styles.area} testID="remind-pomo-area">
      <View style={styles.ringWrap} testID="remind-pomo-ring">
        <Svg width={L.ring} height={L.ring}>
          <Circle
            cx={L.ring / 2}
            cy={L.ring / 2}
            r={RING_RADIUS}
            stroke={tokens.remind.pomoTrack}
            strokeWidth={RING_STROKE}
            fill="none"
          />
          <Circle
            testID="remind-pomo-ring-progress"
            cx={L.ring / 2}
            cy={L.ring / 2}
            r={RING_RADIUS}
            stroke={tokens.remind.pomoProgress}
            strokeWidth={RING_STROKE}
            fill="none"
            strokeLinecap="round"
            strokeDasharray={RING_CIRCUMFERENCE}
            strokeDashoffset={RING_CIRCUMFERENCE * (1 - progress)}
            transform={`rotate(-90 ${L.ring / 2} ${L.ring / 2})`}
          />
        </Svg>
        <View style={styles.ringCenter} pointerEvents="none">
          <Text style={styles.phase} testID="remind-pomo-phase">
            {phaseText}
          </Text>
          <Text style={styles.clock} testID="remind-pomo-clock">
            {formatPomodoroClock(runtime.remainingSeconds)}
          </Text>
          <Text style={styles.round} testID="remind-pomo-round">
            {t('remind.pomo.round', { round: runtime.round })}
          </Text>
        </View>
      </View>

      <View style={styles.gears}>
        <Text style={styles.gearTitle}>{t('remind.pomo.focus')}</Text>
        <View style={styles.gearRow}>
          {FOCUS_GEARS.map((minutes) => (
            <GearChip
              key={minutes}
              label={t('remind.pomo.minutes', { n: minutes })}
              selected={config.focusMinutes === minutes}
              disabled={controlsDisabled || busy}
              testID={`remind-pomo-focus-gear-${minutes}`}
              onPress={() => onGear('focus', minutes)}
            />
          ))}
        </View>
      </View>
      <View style={styles.gears}>
        <Text style={styles.gearTitle}>{t('remind.pomo.rest')}</Text>
        <View style={styles.gearRow}>
          {REST_GEARS.map((minutes) => (
            <GearChip
              key={minutes}
              label={t('remind.pomo.minutes', { n: minutes })}
              selected={config.restMinutes === minutes}
              disabled={controlsDisabled || busy}
              testID={`remind-pomo-rest-gear-${minutes}`}
              onPress={() => onGear('rest', minutes)}
            />
          ))}
        </View>
      </View>

      <View style={styles.actions}>
        <Pressable
          style={styles.resetButton}
          onPress={() => onAction('reset')}
          disabled={controlsDisabled || busy}
          testID="remind-pomo-reset"
          accessibilityRole="button"
          accessibilityLabel={t('remind.pomo.reset')}
        >
          <Text style={styles.resetText}>{t('remind.pomo.reset')}</Text>
        </Pressable>
        <Pressable
          style={styles.startButton}
          onPress={() => onAction(runtime.running ? 'pause' : 'start')}
          disabled={controlsDisabled || busy}
          testID="remind-pomo-start"
          accessibilityRole="button"
          accessibilityLabel={runtime.running ? t('remind.pomo.pause') : t('remind.pomo.start')}
        >
          <Svg width={168} height={52} style={StyleSheet.absoluteFill}>
            <Defs>
              <LinearGradient id="remindPomoPrimaryGradient" x1="0" y1="0" x2="1" y2="0">
                <Stop offset="0" stopColor={tokens.remind.primaryGradient[0]} />
                <Stop offset="1" stopColor={tokens.remind.primaryGradient[1]} />
              </LinearGradient>
            </Defs>
            <Rect x={0} y={0} width={168} height={52} rx={26} fill="url(#remindPomoPrimaryGradient)" />
          </Svg>
          <Text style={styles.startText} testID="remind-pomo-start-text">
            {runtime.running ? t('remind.pomo.pause') : t('remind.pomo.start')}
          </Text>
        </Pressable>
      </View>

      {tip ? (
        <Text style={styles.tip} testID="remind-pomo-tip">
          {tip}
        </Text>
      ) : null}

      <Text style={styles.hint} testID="remind-pomo-hint">
        {t('remind.pomo.hint')}
      </Text>
    </View>
  );
}

interface GearChipProps {
  label: string;
  selected: boolean;
  disabled: boolean;
  testID: string;
  onPress: () => void;
}

/** Gear capsule: gradient background when selected, bordered chip otherwise (UI-C1). */
function GearChip({ label, selected, disabled, testID, onPress }: GearChipProps): React.ReactElement {
  return (
    <Pressable
      onPress={onPress}
      disabled={disabled}
      testID={testID}
      accessibilityRole="button"
      accessibilityState={{ selected, disabled }}
      style={styles.gearChipBase}
      hitSlop={4}
    >
      {selected ? (
        <Svg width={76} height={36} style={StyleSheet.absoluteFill}>
          <Defs>
            <LinearGradient id={`remindGearGradient-${testID}`} x1="0" y1="0" x2="1" y2="0">
              <Stop offset="0" stopColor={tokens.remind.tabActiveGradient[0]} />
              <Stop offset="1" stopColor={tokens.remind.tabActiveGradient[1]} />
            </LinearGradient>
          </Defs>
          <Rect x={0} y={0} width={76} height={36} rx={18} fill={`url(#remindGearGradient-${testID})`} />
        </Svg>
      ) : null}
      <Text style={[styles.gearText, selected ? styles.gearTextSelected : styles.gearTextIdle]}>{label}</Text>
    </Pressable>
  );
}

const styles = StyleSheet.create({
  area: {
    paddingHorizontal: L.inset,
    gap: 16,
    alignItems: 'center',
  },
  ringWrap: { width: L.ring, height: L.ring, marginTop: 8 },
  ringCenter: {
    position: 'absolute',
    top: 0,
    left: 0,
    right: 0,
    bottom: 0,
    alignItems: 'center',
    justifyContent: 'center',
    gap: 6,
  },
  phase: { color: tokens.remind.pomoPhase, fontSize: tokens.fontSize.body, fontWeight: '600' },
  clock: { color: tokens.text, fontSize: tokens.fontSize.hero, fontWeight: '700', fontVariant: ['tabular-nums'] },
  round: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  gears: { width: '100%', gap: 8 },
  gearTitle: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  gearRow: { flexDirection: 'row', gap: 10 },
  gearChipBase: {
    width: 76,
    height: 36,
    borderRadius: 18,
    borderWidth: 1,
    borderColor: tokens.remind.addBorder,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
  },
  gearText: { fontSize: tokens.fontSize.caption, fontWeight: '600' },
  gearTextSelected: { color: tokens.text },
  gearTextIdle: { color: tokens.subText },
  actions: { width: '100%', flexDirection: 'row', gap: 12, justifyContent: 'space-between' },
  resetButton: {
    flex: 1,
    height: 52,
    borderRadius: 26,
    borderWidth: 1,
    borderColor: tokens.remind.addBorder,
    alignItems: 'center',
    justifyContent: 'center',
  },
  resetText: { color: tokens.subText, fontSize: tokens.fontSize.body, fontWeight: '600' },
  startButton: {
    width: 168,
    height: 52,
    borderRadius: 26,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
    shadowColor: tokens.remind.primaryShadow,
    shadowOpacity: 1,
    shadowRadius: 10,
    shadowOffset: { width: 0, height: 4 },
  },
  startText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  tip: { color: tokens.err, fontSize: tokens.fontSize.caption, alignSelf: 'flex-start' },
  hint: { color: tokens.hint, fontSize: tokens.fontSize.caption, lineHeight: 18, alignSelf: 'flex-start' },
});
