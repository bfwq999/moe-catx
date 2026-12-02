/**
 * 首页入口卡（owner 20261102_moecat-home，tasks.md T9 / ui.md §3.8，F-5）。
 * 2026-11-07（20261107_home-device-entry）：移除底部「设备管理」入口卡，设备入口上移为
 * HomeScreen 顶部右上设备快捷入口（见 F-2/F-11）。
 * 2026-11-07 第 2 轮纠偏（ui.md §3.4.1 / SPEC-CHA-02）：恢复未绑定虚线添加卡 AddDeviceCard
 * （原型 Main.dc.html noDevice 分支，top:404 卡槽、与心情卡互斥），点击经 moecat-device
 * 分发 → DeviceRegister，零请求纯导航（AC-6）。
 * 保留两张 192px 入口卡（表情主题包 → ExprPacks / 时钟表盘 → Watch）。所有入口为纯导航、
 * 零网络请求（CHK-8/AC-18）；文案经 useText、预览图经 asset() 取用。
 */
import React from 'react';
import { Image, Pressable, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { asset } from '../assets/registry';
import { useText } from '../i18n/index';
import { navigateTo } from '../nav/index';
import { navigateToDeviceManagement } from '../device/nav';
import { CardGradient, ChevronIcon, PlusIcon } from './visuals';

export function EntryCards(): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.column}>
      <View style={styles.row}>
        <Pressable
          style={styles.entryCard}
          accessibilityLabel="home-entry-expr"
          testID="home-entry-expr"
          onPress={() => navigateTo('ExprPacks')} // 20261106_dh-expr-pack-ui：入口改向主题包列表页
        >
          <CardGradient colors={tokens.home.entryGradient} radius={22} testId="home-entry-expr-bg" />
          <Image source={asset('home.entry.expr.preview')} style={styles.entryImage} />
          <Text style={styles.entryTitle}>{t('home.entry.expr')}</Text>
          <Text style={styles.entrySub}>{t('home.entry.expr.sub')}</Text>
        </Pressable>
        <Pressable
          style={styles.entryCard}
          accessibilityLabel="home-entry-watch"
          testID="home-entry-watch"
          onPress={() => navigateTo('Watch')}
        >
          <CardGradient colors={tokens.home.entryGradient} radius={22} testId="home-entry-watch-bg" />
          <Image source={asset('home.entry.watch.preview')} style={styles.entryImage} />
          <Text style={styles.entryTitle}>{t('home.entry.watch')}</Text>
          <Text style={styles.entrySub}>{t('home.entry.watch.sub')}</Text>
        </Pressable>
      </View>
    </View>
  );
}

/**
 * 未绑定虚线添加卡（F-2 / ui.md §3.8，2026-11-07 恢复原型 noDevice 分支）：
 * 404 卡槽呈现（与心情卡互斥；卡槽二分判据单点在 HomeScreen——台账空才挂载本卡，
 * 2026-11-08 起判据源与心情卡同为 devices 台账，本组件不再内部二次判）。
 * 点击经 navigateToDeviceManagement() 分发（空台账 → DeviceRegister），零请求纯导航。
 */
export function AddDeviceCard(): React.ReactElement {
  const t = useText();
  return (
    <Pressable
      style={styles.addCard}
      accessibilityLabel="home-add-device"
      testID="home-add-device"
      accessibilityRole="button"
      onPress={() => navigateToDeviceManagement()}
    >
      <CardGradient colors={tokens.home.addCardGradient} radius={22} horizontal testId="home-add-device-bg" />
      <View style={styles.addIconCircle}>
        <CardGradient colors={tokens.home.addIconGradient} radius={22} horizontal testId="home-add-device-icon-bg" />
        <PlusIcon size={22} />
      </View>
      <View style={styles.addTextColumn}>
        <Text style={styles.addTitle}>{t('home.bound.add.title')}</Text>
        <Text style={styles.addHint}>{t('home.bound.add.hint')}</Text>
      </View>
      <ChevronIcon color={tokens.home.addCardSub} />
    </Pressable>
  );
}

const styles = StyleSheet.create({
  column: { gap: tokens.space.md },
  row: { flexDirection: 'row', gap: tokens.space.md - 2 },
  entryCard: {
    flex: 1,
    height: 192,
    borderRadius: 22,
    borderWidth: 1,
    borderColor: tokens.home.cardBorder,
    alignItems: 'center',
    paddingTop: tokens.space.md,
    paddingBottom: tokens.space.md + 4,
    paddingHorizontal: tokens.space.md + 4,
    overflow: 'hidden',
  },
  entryImage: { width: '100%', height: 108, resizeMode: 'contain', borderRadius: tokens.radius.md + 2 },
  entryTitle: {
    color: tokens.home.titleText,
    fontSize: tokens.home.font.entryTitle,
    fontWeight: '700',
    marginTop: tokens.space.xs,
  },
  entrySub: { color: tokens.home.cardHint, fontSize: tokens.home.font.sub },
  addCard: {
    height: 76,
    borderRadius: 22,
    borderWidth: 1.5,
    borderColor: tokens.home.addCardBorder,
    borderStyle: 'dashed',
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.md,
    paddingHorizontal: tokens.space.md + 4,
    overflow: 'hidden',
  },
  addIconCircle: {
    width: 44,
    height: 44,
    borderRadius: 22,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
  },
  addTextColumn: { flex: 1, gap: 2 },
  addTitle: { color: tokens.home.titleText, fontSize: tokens.home.font.moodLabel, fontWeight: '700' },
  addHint: { color: tokens.home.addCardSub, fontSize: tokens.home.font.small },
});
