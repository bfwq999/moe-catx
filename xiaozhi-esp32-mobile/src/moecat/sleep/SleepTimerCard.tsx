/**
 * 睡眠定时卡（owner 20261102_moecat-sleep，tasks.md T6 / ui.md UI-C2 / F-2）。
 * 六档 chips（15/30/45/60/90 分钟 + 持续播放），选中态恰一档（由分区 minutes 单值驱动，AC-3）；
 * 点击回调交屏装配层处理（分区写入 + 语义请求），本组件零网络原语、零定时器（S-3）。
 * 视觉全令牌（选中 = 亮底 + 主强调描边 + 外发光；未选中 = 暗底 + 弱描边，AC-2）。
 */
import React from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Path } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { SLEEP_TIMER_OPTIONS } from './countdown';

/** 选中态样式（亮底 + 主紫描边 + 外发光，映射令牌 accent 系键） */
function chipStyle(selected: boolean) {
  return selected
    ? {
        ...styles.chipBase,
        backgroundColor: tokens.card,
        borderColor: tokens.accent,
        shadowColor: tokens.accent,
        shadowOpacity: 0.55,
        shadowRadius: 8,
        shadowOffset: { width: 0, height: 0 },
        elevation: 3,
      }
    : {
        ...styles.chipBase,
        backgroundColor: tokens.panel,
        borderColor: tokens.line,
        shadowOpacity: 0,
        elevation: 0,
      };
}

/** 卡片标题行时钟图标（矢量图形，无文案无资源登记） */
function ClockIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Circle cx="12" cy="12" r="9" stroke={tokens.accent} strokeWidth={1.9} />
      <Path d="M12 7v5l3 2" stroke={tokens.accent} strokeWidth={1.9} strokeLinecap="round" />
    </Svg>
  );
}

/** 持续播放档 ∞ 图形（原型矢量重绘） */
function EndlessIcon(): React.ReactElement {
  return (
    <Svg width={24} height={14} viewBox="0 0 24 14" fill="none">
      <Path
        d="M12 7c-2-3-4-5-6.5-5a5 5 0 0 0 0 10C8 12 10 10 12 7s4-5 6.5-5a5 5 0 0 1 0 10C16 12 14 10 12 7z"
        stroke={tokens.accent}
        strokeWidth={2.2}
      />
    </Svg>
  );
}

export interface SleepTimerCardProps {
  /** 当前选中档位（分区 minutes 单值驱动） */
  minutes: number;
  /** 点档回调（屏装配层：分区写入 + 语义请求） */
  onPick: (minutes: number) => void;
}

export function SleepTimerCard({ minutes, onPick }: SleepTimerCardProps): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.card} testID="sleep-timer-card">
      <View style={styles.titleRow}>
        <ClockIcon />
        <Text style={styles.titleText}>{t('sleep.timer.title')}</Text>
      </View>
      <View style={styles.grid}>
        {SLEEP_TIMER_OPTIONS.map((option) => (
          <Pressable
            key={option}
            testID={`sleep-timer-opt-${option}`}
            accessibilityState={{ selected: minutes === option }}
            style={chipStyle(minutes === option)}
            onPress={() => onPick(option)}
          >
            {option > 0 ? (
              <Text style={styles.minutesValue}>{option}</Text>
            ) : (
              <EndlessIcon />
            )}
            <Text style={styles.minutesUnit}>{option > 0 ? t('sleep.timer.minutes') : t('sleep.timer.endless')}</Text>
          </Pressable>
        ))}
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.panel,
    paddingVertical: tokens.space.md,
    paddingHorizontal: tokens.space.md,
    gap: tokens.space.md,
  },
  titleRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  titleText: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  grid: {
    flexDirection: 'row',
    flexWrap: 'wrap',
    gap: tokens.space.sm,
  },
  chipBase: {
    flexGrow: 1,
    flexBasis: '14%',
    height: 56,
    borderRadius: tokens.radius.md,
    borderWidth: 2,
    alignItems: 'center',
    justifyContent: 'center',
    gap: 2,
    paddingHorizontal: 2,
  },
  minutesValue: {
    color: tokens.text,
    fontFamily: tokens.fontDisplay,
    fontSize: tokens.fontSize.title,
    fontWeight: '600',
    lineHeight: tokens.fontSize.title,
  },
  minutesUnit: { color: tokens.subText, fontSize: tokens.fontSize.caption },
});
