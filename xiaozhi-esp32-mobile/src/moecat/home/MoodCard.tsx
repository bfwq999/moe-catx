/**
 * Mood card (owner 20261102_moecat-home, tasks.md T9 / ui.md section 3.6, F-3).
 * 2026-11-07 按原型重做：76px 横排卡（Main.dc.html「当前心情」）— 爱心 + 卡标题 | 表情缩略 |
 * 档位配色大数字 | 竖分隔 | 档位标签 + 提示语。All four tier elements taken from the single
 * moodTier() output (INV-2) so they switch together (AC-10); the tier color reads the home token
 * group at render time (AC-11). RN 限制说明：原型数字为渐变文字（background-clip），RN 无
 * masked-view 依赖，取档位渐变首色实色承载（视觉近似，spec 已留痕）。
 * Unknown mood keeps the SAME prototype row structure (2026-11-08 用户验收纠偏：未知态不是
 * 缩略态——标题组 / 表情缩略占位 / 大数字「--」/ 竖分隔 / 档位区齐全，档位区单行呈现
 * `home.mood.unknown`；表情缩略取五档共用猫脸占位，F-3 元素表「占位资源」默认值)。
 * Mounted by HomeScreen while the device ledger is non-empty (prototype hasDevice sc-if;
 * empty-ledger slot shows the add-device card, EntryCards) — the mood value itself may still be
 * unknown (unknown-form card, AC-4).
 */
import React from 'react';
import { Image, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import type { GradientValue } from '../theme/tokens';
import { asset } from '../assets/registry';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';
import { moodTier } from './mood';
import { CardGradient, HeartIcon } from './visuals';
import type { HomeDeviceView } from './HomeScreen';

/** Resolve a tier gradient usage key to a concrete GradientValue from the home token group (render time). */
function tierGradient(gradientKey: string): GradientValue {
  const value = (tokens.home as unknown as Record<string, unknown>)[gradientKey];
  return Array.isArray(value) ? (value as GradientValue) : tokens.home.cardGradient;
}

export function MoodCard({ view }: { view: HomeDeviceView }): React.ReactElement {
  const t = useText();
  if (view.mood === undefined) {
    // 未知态整行结构（同原型行）：五档共用一张猫脸图，占位任取其一（视觉 = 原型表情）。
    return (
      <View style={styles.card} testID="home-mood-card">
        <CardGradient colors={tokens.home.cardGradient} radius={22} testId="home-mood-card-bg" />
        <View style={styles.titleGroup}>
          <HeartIcon color={tokens.home.cardHeart} />
          <Text style={styles.title}>{t('home.mood.title')}</Text>
        </View>
        <Image source={asset('home.mood.face.calm')} style={styles.face} testID="home-mood-face-unknown" />
        <Text style={styles.value} testID="home-mood-value">--</Text>
        <View style={styles.divider} />
        <View style={styles.tierGroup}>
          <Text style={styles.label} testID="home-mood-unknown-label">{t('home.mood.unknown')}</Text>
        </View>
      </View>
    );
  }
  const tier = moodTier(view.mood);
  const tierColor = tierGradient(tier.gradientKey)[0];
  return (
    <View style={styles.card} testID={`home-mood-card-${tier.level}`}>
      <CardGradient colors={tokens.home.cardGradient} radius={22} testId="home-mood-card-bg" />
      <View style={styles.titleGroup}>
        <HeartIcon color={tokens.home.cardHeart} />
        <Text style={styles.title}>{t('home.mood.title')}</Text>
      </View>
      <Image source={asset(tier.faceId)} style={styles.face} testID={`home-mood-face-${tier.level}`} />
      <Text style={[styles.value, { color: tierColor }]} testID="home-mood-value">
        {String(view.mood)}
      </Text>
      <View style={styles.divider} />
      <View style={styles.tierGroup}>
        <Text style={styles.label}>{t(tier.labelKey as MoeCatTextKey)}</Text>
        <Text style={styles.tip}>{t(tier.tipKey as MoeCatTextKey)}</Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    height: 76,
    borderRadius: 22,
    borderWidth: 1,
    borderColor: tokens.home.cardBorder,
    flexDirection: 'row',
    alignItems: 'center',
    paddingHorizontal: tokens.space.md + 6,
    gap: tokens.space.md,
    overflow: 'hidden',
  },
  titleGroup: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm - 2, width: 92 },
  title: { color: tokens.home.titleText, fontSize: tokens.home.font.cardTitle, fontWeight: '700' },
  face: { width: 62, height: 54, borderRadius: tokens.radius.md },
  divider: { width: 1, height: 30, backgroundColor: tokens.home.cardDivider },
  tierGroup: { gap: 2, flexShrink: 1 },
  label: { color: tokens.home.titleText, fontSize: tokens.home.font.moodLabel, fontWeight: '700' },
  tip: { color: tokens.home.cardHint, fontSize: tokens.fontSize.caption },
  value: {
    color: tokens.home.titleText,
    fontSize: tokens.home.font.moodNumber,
    fontWeight: '700',
    fontFamily: tokens.fontDisplay,
    minWidth: 58,
    textAlign: 'center',
  },
});
