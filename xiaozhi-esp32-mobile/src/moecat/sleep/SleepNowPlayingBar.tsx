/**
 * 当前播放条（owner 20261102_moecat-sleep，tasks.md T9 / ui.md UI-C5 / F-5）。
 * 名称/封面随分区 noise；剩余与进度**只经 computeCountdown 单点**取值（INV-4 / AC-15，
 * 不复制算式）；播放/暂停图标二态 + 停止钮；点击只回调屏装配层（分区写入 + 语义请求，AC-14）。
 * 设备明确离线时控件禁用灰化（AC-22，owner 20261109_sleep-offline-play-guard）。
 */
import React from 'react';
import { Image, Pressable, StyleSheet, Text, View } from 'react-native';
import Svg, { Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { asset } from '../assets/registry';
import { useText } from '../i18n/index';
import { computeCountdown } from './countdown';
import type { SleepNoiseId } from './state';

export interface SleepNowPlayingBarProps {
  /** 当前噪音（封面/名称随它联动，AC-16） */
  noise: SleepNoiseId;
  /** 定时档位（分钟；0 = 持续播放） */
  minutes: number;
  /** 剩余秒数 */
  remain: number;
  /** 播放态（图标二态驱动） */
  playing: boolean;
  /** 播放/暂停回调 */
  onToggle: () => void;
  /** 停止回调 */
  onStop: () => void;
  /** 设备明确离线时禁用播放/暂停与停止钮（AC-22，owner 20261109_sleep-offline-play-guard） */
  controlsDisabled?: boolean;
}

export function SleepNowPlayingBar({
  noise,
  minutes,
  remain,
  playing,
  onToggle,
  onStop,
  controlsDisabled = false,
}: SleepNowPlayingBarProps): React.ReactElement {
  const t = useText();
  // 呈现值单点输出（INV-4）：剩余口径/进度宽度/持续播放判定只经倒计时纯函数
  const view = computeCountdown(minutes, remain);
  const remainText = view.isEndless
    ? t('sleep.now.endless')
    : `${t('sleep.now.remainPrefix')} ${view.clockText}`;
  return (
    <View style={styles.bar} testID="sleep-now-playing-bar">
      <Image
        testID="sleep-now-cover"
        source={asset(`sleep.noise.${noise}`)}
        style={styles.cover}
        resizeMode="cover"
      />
      <View style={styles.infoColumn}>
        <View style={styles.nameRow}>
          <Text testID="sleep-now-name" style={styles.name}>
            {t(`sleep.noise.${noise}`)}
          </Text>
          <Text testID="sleep-now-remain" style={styles.remain}>
            {remainText}
          </Text>
        </View>
        <View style={styles.track} testID="sleep-now-progress">
          <Svg width="100%" height={4}>
            <Defs>
              <LinearGradient id="sleepProgressFill" x1="0" y1="0" x2="1" y2="0">
                <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
              </LinearGradient>
            </Defs>
            <Rect x="0" y="0" width={`${view.progressPercent}%`} height={4} rx={2} fill="url(#sleepProgressFill)" />
          </Svg>
        </View>
      </View>
      <Pressable
        testID="sleep-toggle-play"
        accessibilityState={{ selected: playing, disabled: controlsDisabled }}
        style={[styles.toggleButton, controlsDisabled && styles.controlsDisabled]}
        disabled={controlsDisabled}
        onPress={onToggle}
      >
        {playing ? (
          // 播放中 → 暂停图形（两竖条）
          <Svg width={16} height={16} viewBox="0 0 24 24">
            <Rect x="6" y="4" width="4" height="16" rx="1.2" fill={tokens.text} />
            <Rect x="14" y="4" width="4" height="16" rx="1.2" fill={tokens.text} />
          </Svg>
        ) : (
          // 未播放 → 播放图形（三角）
          <Svg width={16} height={16} viewBox="0 0 24 24">
            <Path d="M7 4.5v15l12-7.5z" fill={tokens.text} />
          </Svg>
        )}
      </Pressable>
      <Pressable
        testID="sleep-stop"
        accessibilityState={{ disabled: controlsDisabled }}
        style={[styles.stopButton, controlsDisabled && styles.controlsDisabled]}
        disabled={controlsDisabled}
        onPress={onStop}
      >
        <Svg width={14} height={14} viewBox="0 0 24 24">
          <Rect x="5" y="5" width="14" height="14" rx="2" fill={tokens.text} />
        </Svg>
      </Pressable>
    </View>
  );
}

const styles = StyleSheet.create({
  bar: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.sm,
    height: 64,
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.panel,
    paddingVertical: 0,
    paddingHorizontal: tokens.space.md,
  },
  cover: {
    width: 44,
    height: 44,
    borderRadius: tokens.radius.md,
  },
  infoColumn: {
    flex: 1,
    gap: 3,
  },
  nameRow: {
    flexDirection: 'row',
    alignItems: 'baseline',
    gap: tokens.space.sm,
  },
  name: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  remain: { color: tokens.subText, fontSize: tokens.fontSize.caption, fontWeight: '500' },
  track: {
    height: 4,
    borderRadius: 2,
    backgroundColor: tokens.panel,
    overflow: 'hidden',
  },
  toggleButton: {
    width: 44,
    height: 44,
    borderRadius: tokens.radius.pill,
    borderWidth: 2,
    borderColor: tokens.accent,
    backgroundColor: tokens.panel,
    alignItems: 'center',
    justifyContent: 'center',
    shadowColor: tokens.accent,
    shadowOpacity: 0.6,
    shadowRadius: 8,
    shadowOffset: { width: 0, height: 0 },
    elevation: 3,
  },
  stopButton: {
    width: 40,
    height: 40,
    borderRadius: tokens.radius.pill,
    alignItems: 'center',
    justifyContent: 'center',
    backgroundColor: tokens.panel,
  },
  // 明确离线时的禁用灰化（AC-22）：透明度降级 + 去外发光，零色值字面量（tokens 不新增键）
  controlsDisabled: {
    opacity: 0.4,
    shadowOpacity: 0,
    elevation: 0,
  },
});
