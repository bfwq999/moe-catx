/**
 * 隐私与权限屏（归属 20261102_moecat-me；spec F-3 / AC-6）。
 * 视觉真源 = 原型 Privacy.dc.html（规格见 specs/specs/moecat-me/specify/xiaozhi-esp32-mobile-ui.md §1.3）。
 * 强制口径（DEC-4 定稿）：权限状态纯 UI 呈现——蓝牙/位置/通知/本地网络 4 行恒「已开启」，
 * 相册·相机行初始「去开启」、点击仅本地 UI 态就地翻转（同原型 askPhoto），单向、无确认；
 * 全程零真实系统权限请求（不 import 任何权限库）、零上行请求（INV-1）、零分区写入。
 * 零文案字面量（全部走 t()，AC-37）、零色值字面量（全部走 tokens，AC-12）。
 */
import React, { useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Path, Rect } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';

/** 权限行图标种类（复刻原型 Privacy.dc.html 线条图标；无文案装饰） */
type PermIconKind = 'ble' | 'location' | 'notify' | 'lan' | 'photo';

/** App 权限卡前 4 行（状态恒「已开启」；相册·相机行单独承载本地 UI 态） */
const FIXED_PERM_ROWS: Array<{ icon: PermIconKind; title: MoeCatTextKey; sub: MoeCatTextKey }> = [
  { icon: 'ble', title: 'privacy.permBle', sub: 'privacy.permBleSub' },
  { icon: 'location', title: 'privacy.permLocation', sub: 'privacy.permLocationSub' },
  { icon: 'notify', title: 'privacy.permNotify', sub: 'privacy.permNotifySub' },
  { icon: 'lan', title: 'privacy.permLan', sub: 'privacy.permLanSub' },
];

/** 数据与隐私卡 4 行（末行撤回授权文字取 err，其余取 text） */
const DATA_ROW_KEYS: MoeCatTextKey[] = [
  'privacy.policy',
  'privacy.collectList',
  'privacy.shareList',
  'privacy.revoke',
];

/** 权限行 24×24 线条图标（复刻原型 stroke 1.9；色取语义令牌：蓝牙/相册 accent、位置/通知 warn、本地网络 ok） */
function PermIcon({ kind }: { kind: PermIconKind }): React.ReactElement {
  if (kind === 'ble') {
    return (
      <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
        <Path
          d="M7 7l10 10-5 5V2l5 5L7 17"
          stroke={tokens.accent}
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </Svg>
    );
  }
  if (kind === 'location') {
    return (
      <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
        <Path
          d="M12 21s-7-6.2-7-11.5A7 7 0 0 1 19 9.5C19 14.8 12 21 12 21z"
          stroke={tokens.warn}
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
        />
        <Circle cx={12} cy={9.5} r={2.5} stroke={tokens.warn} strokeWidth={1.9} />
      </Svg>
    );
  }
  if (kind === 'notify') {
    return (
      <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
        <Path
          d="M6 9a6 6 0 0 1 12 0v4l1.6 3H4.4L6 13z"
          stroke={tokens.warn}
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
        />
        <Path
          d="M10 19a2 2 0 0 0 4 0"
          stroke={tokens.warn}
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </Svg>
    );
  }
  if (kind === 'lan') {
    return (
      <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
        <Rect x={3} y={4} width={18} height={12} rx={2} stroke={tokens.ok} strokeWidth={1.9} />
        <Path
          d="M8 20h8M12 16v4"
          stroke={tokens.ok}
          strokeWidth={1.9}
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </Svg>
    );
  }
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Rect x={4} y={6} width={16} height={13} rx={2} stroke={tokens.accent} strokeWidth={1.9} />
      <Circle cx={12} cy={12.5} r={3} stroke={tokens.accent} strokeWidth={1.9} />
      <Path
        d="M9 6l1.5-2h3L15 6"
        stroke={tokens.accent}
        strokeWidth={1.9}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </Svg>
  );
}

export function PrivacyScreen(): React.ReactElement {
  const t = useText();
  // DEC-4：相册·相机行状态 = 纯本地 UI 态（同原型 askPhoto：点击后就地翻转为「已开启」，单向、零请求零写入）
  const [photoOn, setPhotoOn] = useState(false);

  return (
    <View style={styles.container}>
      <ScrollView contentContainerStyle={styles.content}>
        {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50） */}

        {/* 分区一：App 权限（单卡 5 行，行高约 62，1px 描边分隔） */}
        <Text style={styles.sectionTitle}>{t('privacy.sectionPerm')}</Text>
        <View style={styles.card}>
          {FIXED_PERM_ROWS.map((row, i) => (
            <View
              key={row.title}
              style={[styles.permRow, i < FIXED_PERM_ROWS.length - 1 && styles.rowDivider]}
            >
              <PermIcon kind={row.icon} />
              <View style={styles.permTexts}>
                <Text style={styles.permTitle}>{t(row.title)}</Text>
                <Text style={styles.permSub}>{t(row.sub)}</Text>
              </View>
              <Text style={styles.permStatusOn}>{t('privacy.permOn')}</Text>
            </View>
          ))}
          {/* 相册·相机行：右侧状态为 Pressable 按钮（DEC-4 就地提示口径 = 纯本地 UI 态） */}
          <View style={styles.permRow}>
            <PermIcon kind="photo" />
            <View style={styles.permTexts}>
              <Text style={styles.permTitle}>{t('privacy.permPhoto')}</Text>
              <Text style={styles.permSub}>{t('privacy.permPhotoSub')}</Text>
            </View>
            <Pressable
              style={styles.photoStatus}
              testID="me-privacy-photo-status"
              accessibilityLabel={t('privacy.permPhoto')}
              onPress={() => setPhotoOn(true)}
            >
              <Text style={[styles.statusBase, photoOn ? styles.statusOn : styles.statusOpen]}>
                {photoOn ? t('privacy.permOn') : t('privacy.permOpen')}
              </Text>
            </Pressable>
          </View>
        </View>
        <Text style={styles.micNote}>{t('privacy.micNote')}</Text>

        {/* 分区二：数据与隐私（单卡 4 行，高约 50；点击仅 UI 呈现——不导航不发请求） */}
        <Text style={styles.sectionTitle}>{t('privacy.sectionData')}</Text>
        <View style={styles.card}>
          {DATA_ROW_KEYS.map((key, i) => (
            <Pressable
              key={key}
              style={[styles.dataRow, i < DATA_ROW_KEYS.length - 1 && styles.rowDivider]}
              testID={`me-privacy-data-row-${i}`}
              onPress={() => undefined}
            >
              <Text style={[styles.dataTitle, key === 'privacy.revoke' && styles.dataTitleRevoke]}>
                {t(key)}
              </Text>
              <Text style={styles.chevron}>{'›'}</Text>
            </Pressable>
          ))}
        </View>
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  // 屏容器（底色 tokens.bg，内容 ScrollView；内容边距对齐原型 left/right 16）
  container: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: tokens.space.lg, paddingTop: tokens.space.xl, paddingBottom: tokens.space.xl },
  // 单卡容器（底色 card、描边 line、圆角 radius.lg=20 对齐原型）
  card: {
    borderRadius: tokens.radius.lg,
    backgroundColor: tokens.card,
    borderWidth: 1,
    borderColor: tokens.line,
    overflow: 'hidden',
    marginTop: tokens.space.sm,
  },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  sectionTitle: {
    color: tokens.subText,
    fontSize: 13,
    fontWeight: '500',
    paddingHorizontal: tokens.space.xs,
    marginTop: tokens.space.sm,
  },
  // App 权限行（高约 62；图标 + 标题/副文 + 状态文案，间距对齐原型 gap 12 / padding 0 14）
  permRow: {
    minHeight: 62,
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.md,
    paddingHorizontal: 14,
    paddingVertical: tokens.space.xs,
  },
  permTexts: { flex: 1, gap: 2 },
  permTitle: { color: tokens.text, fontSize: 15, fontWeight: '700' },
  permSub: { color: tokens.subText, fontSize: 12 },
  // 前 4 行恒「已开启」态（12px 600 tokens.ok）
  permStatusOn: { color: tokens.ok, fontSize: 12, fontWeight: '600' },
  // 相册·相机行状态按钮（扩大命中区；态色开=ok / 去开=accent）
  photoStatus: { paddingVertical: tokens.space.xs, paddingHorizontal: tokens.space.xs },
  statusBase: { fontSize: 12, fontWeight: '600' },
  statusOpen: { color: tokens.accent },
  statusOn: { color: tokens.ok },
  // 卡下注记（12px tokens.hint，行高对齐原型 1.6）
  micNote: {
    color: tokens.hint,
    fontSize: 12,
    lineHeight: 19,
    paddingHorizontal: tokens.space.xs,
    marginTop: tokens.space.xs,
  },
  // 数据与隐私行（高约 50；标题 14px，间距对齐原型 padding 0 16）
  dataRow: {
    minHeight: 50,
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    paddingVertical: tokens.space.xs,
  },
  dataTitle: { flex: 1, color: tokens.text, fontSize: 14 },
  dataTitleRevoke: { color: tokens.err },
  chevron: { color: tokens.subText, fontSize: 16, fontWeight: '600' },
});
