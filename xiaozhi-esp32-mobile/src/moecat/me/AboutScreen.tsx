/**
 * 关于我们屏（归属 20261102_moecat-me；spec F-5 / AC-8）。
 * 视觉真源 = 原型 About.dc.html（规格见 specs/specs/moecat-me/specify/xiaozhi-esp32-mobile-ui.md §1.5）。
 * 强制口径：信息为静态呈现——检查更新仅 UI 呈现（点击不发请求、无定时器；
 * 原型的模拟 1.2s 延迟收敛为纯静态状态文案，本期状态文案位不放文案）；
 * 信息 4 行点击零请求（onPress 空实现，INV-1）；App 图标经 asset('about.appIcon') 取用
 * （缺项灰块口径由 asset() 兜底，AC-14）；底部备案号与版权静态两行。
 * 零文案字面量（全部走 t()，AC-37）、零色值字面量（全部走 tokens，AC-12）。
 */
import React from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { asset } from '../assets/registry';
import type { MoeCatTextKey } from '../i18n/schema';

/** 信息与条款 4 行（键冻结于 data-model.md §2.5；渲染顺序 = 检查更新/服务条款/隐私政策/公司名） */
const INFO_ROWS: MoeCatTextKey[] = [
  'about.checkUpdate',
  'about.terms',
  'about.policy',
  'about.company',
];

export function AboutScreen(): React.ReactElement {
  const t = useText();

  return (
    <View style={styles.container}>
      <ScrollView contentContainerStyle={styles.content}>
        {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50） */}

        {/* 品牌区（居中列）：App 图标 + 品牌字 + 副文 + 版本徽标；原型 X 三色渐变字收敛为单色 tokens.text */}
        <View style={styles.brand}>
          <Image source={asset('about.appIcon')} style={styles.appIcon} testID="me-about-icon" />
          <Text style={styles.brandName}>{t('about.brand')}</Text>
          <Text style={styles.tagline}>{t('about.tagline')}</Text>
          <View style={styles.versionBadge}>
            <Text style={styles.versionText}>{t('about.version')}</Text>
          </View>
        </View>

        {/* 信息与条款卡：4 行（行高约 54、分隔线 tokens.line）；点击仅 UI 呈现（零请求、零跳转，INV-1） */}
        <View style={styles.card}>
          {INFO_ROWS.map((key, i) => (
            <View key={key} style={[styles.row, i < INFO_ROWS.length - 1 && styles.rowDivider]}>
              <Pressable
                style={styles.rowPress}
                onPress={() => undefined}
                testID={`me-about-row-${i}`}
                accessibilityLabel={t(key)}
              >
                <Text style={styles.rowTitle}>{t(key)}</Text>
                {/* 检查更新行状态文案位（本期静态，不放文案） */}
                <Text style={styles.rowChevron}>{'›'}</Text>
              </Pressable>
            </View>
          ))}
        </View>

        {/* 底部：备案号 + 版权（居中两行，12px hint） */}
        <View style={styles.footer}>
          <Text style={styles.footerText}>{t('about.icp')}</Text>
          <Text style={styles.footerText}>{t('about.copyright')}</Text>
        </View>
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  // 屏容器（底色 tokens.bg，内容 ScrollView；内容边距对齐原型 left/right 16）
  container: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: tokens.space.lg, paddingTop: tokens.space.xl, paddingBottom: tokens.space.xl },
  // 品牌区（居中列；间距对齐原型 gap 12、区块上留白 24）
  brand: { alignItems: 'center', gap: tokens.space.md, marginTop: tokens.space.xl },
  // App 图标（104×104、圆角 30、描边 accent、阴影 panel；对齐原型 0 0 34 发光）
  appIcon: {
    width: 104,
    height: 104,
    borderRadius: 30,
    borderWidth: 2,
    borderColor: tokens.accent,
    shadowColor: tokens.panel,
    shadowOpacity: 0.5,
    shadowRadius: 17,
    shadowOffset: { width: 0, height: 0 },
  },
  // 品牌字（26px 700 tokens.text，fontDisplay；原型渐变 X 收敛为单色）
  brandName: { color: tokens.text, fontSize: 26, fontWeight: '700', fontFamily: tokens.fontDisplay },
  // 品牌副文（14px tokens.subText）
  tagline: { color: tokens.subText, fontSize: 14 },
  // 版本徽标（胶囊：panel 底、line 描边、pill 圆角；28 高、左右 12 对齐原型）
  versionBadge: {
    height: 28,
    paddingHorizontal: tokens.space.md,
    borderRadius: tokens.radius.pill,
    backgroundColor: tokens.panel,
    borderWidth: 1,
    borderColor: tokens.line,
    alignItems: 'center',
    justifyContent: 'center',
  },
  versionText: { color: tokens.subText, fontSize: 13, fontWeight: '600', fontFamily: tokens.fontDisplay },
  // 信息与条款单卡（底色 card、描边 line、圆角 radius.lg=20 对齐原型）
  card: {
    borderRadius: tokens.radius.lg,
    backgroundColor: tokens.card,
    borderWidth: 1,
    borderColor: tokens.line,
    overflow: 'hidden',
    marginTop: tokens.space.xl,
  },
  row: { overflow: 'hidden' },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  // 信息行（行高约 54；间距对齐原型 padding 0 16）
  rowPress: {
    minHeight: 54,
    flexDirection: 'row',
    alignItems: 'center',
    paddingHorizontal: tokens.space.lg,
    paddingVertical: tokens.space.xs,
  },
  rowTitle: { flex: 1, color: tokens.text, fontSize: 15 },
  // 行尾 ›（16px tokens.subText）
  rowChevron: { color: tokens.subText, fontSize: 16, fontWeight: '600' },
  // 底部备案/版权（居中两行，12px hint；行距对齐原型 gap 6）
  footer: { alignItems: 'center', gap: tokens.space.sm, marginTop: tokens.space.xl },
  footerText: { color: tokens.hint, fontSize: 12, lineHeight: 19 },
});
