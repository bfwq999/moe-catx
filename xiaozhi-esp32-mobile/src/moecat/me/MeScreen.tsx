/**
 * 我的主屏（归属 20261102_moecat-me，F-1 / AC-1~AC-3；设备入口行 F-6 / AC-11、AC-12）。
 * 消费 moecat-app 机制（导航/状态中心/i18n/主题/资源）与 moecat-auth signOut 契约（DEC-5）、
 * moecat-device 分发 helper（20261107_device_manage）；零新增机制（INV-3）、零上行请求（INV-1，
 * 退出登录为本地会话契约）、零色值字面量（tokens）、零文案字面量（t()）。
 * 副标题绑定态（AC-1）：设备事实分区（device，通信层唯一写入口）为空 = 未绑定；
 * 非空时按「Moe-Cat <型号> · 固件 v<版本>」插值（me.subtitleBound）。
 * 编辑资料按钮 UI-only（DEC-3：无跳转、无写入）。
 */
import React, { useCallback, useSyncExternalStore } from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Path, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { asset } from '../assets/registry';
import { navigateTo } from '../nav/index';
import { navigateToDeviceManagement } from '../device/nav';
import { signOut } from '../auth/index';
import { useStoreApi } from '../store/MoeCatStoreProvider';
import type { MoeCatTextKey } from '../i18n/schema';

/** 设备事实分区只读快照（容忍未注册态，AC-31 精神；空分区 = 未绑定，AC-1） */
const EMPTY_DEVICE: Record<string, unknown> = {};

function useDeviceFacts(): Record<string, unknown> {
  const storeApi = useStoreApi();
  const subscribe = useCallback(
    (onStoreChange: () => void) => {
      try {
        return storeApi.subscribe('device', onStoreChange);
      } catch {
        return () => {};
      }
    },
    [storeApi],
  );
  const getSnapshot = useCallback(() => {
    try {
      return (storeApi.read('device') as Record<string, unknown>) ?? EMPTY_DEVICE;
    } catch {
      return EMPTY_DEVICE;
    }
  }, [storeApi]);
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

/** 分组行定义（图标 stroke 取语义令牌；F-6：设备行走 moecat-device 分发 helper，其余行走 navigateTo） */
interface GroupRow {
  icon: 'device' | 'lang' | 'timezone' | 'remind' | 'privacy' | 'help' | 'about';
  iconColor: string;
  titleKey: MoeCatTextKey;
  subKey?: MoeCatTextKey;
  testID: string;
  onPress: () => void;
}

/** 行内线条图标（28×28，复刻原型 Me.dc.html，stroke 全部取语义令牌） */
function RowIcon({ kind, color }: { kind: GroupRow['icon']; color: string }): React.ReactElement {
  const stroke = { stroke: color, strokeWidth: 1.8, fill: 'none', strokeLinecap: 'round' as const, strokeLinejoin: 'round' as const };
  return (
    <Svg width={28} height={28} viewBox="0 0 24 24">
      {kind === 'device' && (
        <>
          <Path d="M5 9V4.5L9 7.5h6l4-3V9a8 8 0 0 1 1 4c0 4-3.6 7-8 7s-8-3-8-7a8 8 0 0 1 1-4z" {...stroke} />
          <Path d="M8.5 13.2l1.2-.8 1.2.8M13.1 13.2l1.2-.8 1.2.8M10.5 16c.8.6 2.2.6 3 0" {...stroke} />
        </>
      )}
      {kind === 'lang' && (
        <>
          <Circle cx="12" cy="12" r="9" {...stroke} />
          <Path d="M3 12h18M12 3c2.5 2.6 3.8 5.6 3.8 9s-1.3 6.4-3.8 9c-2.5-2.6-3.8-5.6-3.8-9S9.5 5.6 12 3z" {...stroke} />
        </>
      )}
      {kind === 'remind' && <Path d="M6 9a6 6 0 0 1 12 0v4l1.6 3H4.4L6 13zM10 19a2 2 0 0 0 4 0" {...stroke} />}
      {kind === 'timezone' && (
        <>
          <Circle cx="12" cy="12" r="9" {...stroke} />
          <Path d="M12 7v5l3.2 2" {...stroke} />
        </>
      )}
      {kind === 'privacy' && <Path d="M12 3l7.5 3v5.5c0 4.5-3.2 8.2-7.5 9.5-4.3-1.3-7.5-5-7.5-9.5V6zM8.5 12l2.5 2.5 4.5-5" {...stroke} />}
      {kind === 'help' && (
        <>
          <Path d="M4 5h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1h-9l-5 4v-4H4a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1z" {...stroke} />
          <Circle cx="8.5" cy="11" r="0.9" fill={color} />
          <Circle cx="12" cy="11" r="0.9" fill={color} />
          <Circle cx="15.5" cy="11" r="0.9" fill={color} />
        </>
      )}
      {kind === 'about' && (
        <>
          <Circle cx="12" cy="12" r="9" {...stroke} />
          <Path d="M12 11v5.5" {...stroke} />
          <Circle cx="12" cy="7.8" r="0.7" fill={color} />
        </>
      )}
    </Svg>
  );
}

/** 分组卡（标题 + 行列表；行高 62、分隔线 tokens.line，箭头 tokens.subText） */
function GroupCard({ title, rows }: { title: string; rows: GroupRow[] }): React.ReactElement {
  const t = useText();
  return (
    <View>
      <Text style={styles.groupTitle}>{title}</Text>
      <View style={styles.groupCard}>
        {rows.map((row, index) => (
          <Pressable
            key={row.testID}
            style={[styles.row, index < rows.length - 1 && styles.rowDivider]}
            onPress={row.onPress}
            testID={row.testID}
            accessibilityLabel={row.testID}
          >
            <RowIcon kind={row.icon} color={row.iconColor} />
            <View style={styles.rowTexts}>
              <Text style={styles.rowTitle}>{t(row.titleKey)}</Text>
              {row.subKey ? <Text style={styles.rowSub}>{t(row.subKey)}</Text> : null}
            </View>
            <Text style={styles.rowArrow}>›</Text>
          </Pressable>
        ))}
      </View>
    </View>
  );
}

export function MeScreen(): React.ReactElement {
  const t = useText();
  const device = useDeviceFacts();
  const bound = Object.keys(device).length > 0;
  const subtitle = bound
    ? t('me.subtitleBound', { model: String(device.model ?? ''), ver: String(device.fw ?? '') })
    : t('me.subtitleUnbound');

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content} testID="me-screen">
      {/* 头像卡（AC-1：头像 + 标题 + 编辑入口 + 绑定态副标题） */}
      <View style={styles.profileCard}>
        <View style={styles.avatarWrap}>
          <Svg width={94} height={94} style={StyleSheet.absoluteFill}>
            <Defs>
              <LinearGradient id="meAvatarRing" x1="0" y1="0" x2="1" y2="1">
                <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
              </LinearGradient>
            </Defs>
            <Circle cx="47" cy="47" r="45.5" fill="none" stroke="url(#meAvatarRing)" strokeWidth={3} />
          </Svg>
          <Image source={asset('me.avatar')} style={styles.avatar} testID="me-avatar" />
          {/* 编辑资料入口（UI-only，DEC-3） */}
          <Pressable style={styles.editBadge} onPress={() => {}} testID="me-edit-btn" accessibilityLabel={t('me.edit')}>
            <Svg width={16} height={16} viewBox="0 0 24 24">
              <Path d="M4 20h16M14.5 4.5l3 3L8 17H5v-3z" stroke={tokens.accent} strokeWidth={1.9} fill="none" strokeLinecap="round" strokeLinejoin="round" />
            </Svg>
          </Pressable>
        </View>
        <View style={styles.profileTexts}>
          <View style={styles.titleRow}>
            <Text style={styles.title}>{t('me.title')}</Text>
            <Pressable style={styles.editButton} onPress={() => {}} testID="me-edit-btn-inline" accessibilityLabel={t('me.edit')}>
              <Svg width={20} height={20} viewBox="0 0 24 24">
                <Path d="M4 20h16M14.5 4.5l3 3L8 17H5v-3z" stroke={tokens.accent} strokeWidth={1.9} fill="none" strokeLinecap="round" strokeLinejoin="round" />
              </Svg>
            </Pressable>
          </View>
          <Text style={styles.subtitle}>{subtitle}</Text>
        </View>
      </View>

      {/* 分组一：设备与个性化（AC-2；设备行 F-6 → moecat-device 分发） */}
      <GroupCard
        title={t('me.groupDevice')}
        rows={[
          {
            icon: 'device',
            iconColor: tokens.accent,
            titleKey: 'device.entry',
            testID: 'me-device-entry',
            onPress: navigateToDeviceManagement,
          },
          { icon: 'lang', iconColor: tokens.accent, titleKey: 'lang.title', subKey: 'me.langSub', testID: 'me-row-lang', onPress: () => navigateTo('Lang') },
          { icon: 'timezone', iconColor: tokens.accent, titleKey: 'me.timezone', subKey: 'me.timezoneSub', testID: 'me-row-timezone', onPress: () => navigateTo('Timezone') }, // 20261114_device-timezone F-7/AC-13
          { icon: 'remind', iconColor: tokens.warn, titleKey: 'me.remind', subKey: 'me.remindSub', testID: 'me-row-remind', onPress: () => navigateTo('Remind') },
        ]}
      />

      {/* 分组二：账户与支持（AC-2） */}
      <GroupCard
        title={t('me.groupAccount')}
        rows={[
          { icon: 'privacy', iconColor: tokens.ok, titleKey: 'me.privacy', subKey: 'me.privacySub', testID: 'me-row-privacy', onPress: () => navigateTo('Privacy') },
          { icon: 'help', iconColor: tokens.accent, titleKey: 'help.title', subKey: 'me.helpSub', testID: 'me-row-help', onPress: () => navigateTo('Help') },
          { icon: 'about', iconColor: tokens.accent, titleKey: 'about.title', subKey: 'me.aboutSub', testID: 'me-row-about', onPress: () => navigateTo('About') },
        ]}
      />

      {/* 退出登录（AC-3：复用 moecat-auth signOut() 本地契约，零上行） */}
      <Pressable style={styles.signout} onPress={signOut} testID="me-signout" accessibilityLabel={t('me.signout')}>
        <Svg width={22} height={22} viewBox="0 0 24 24">
          <Path d="M10 4H5v16h5M14 8l4 4-4 4M18 12H9" stroke={tokens.err} strokeWidth={1.9} fill="none" strokeLinecap="round" strokeLinejoin="round" />
        </Svg>
        <Text style={styles.signoutText}>{t('me.signout')}</Text>
      </Pressable>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: 12, paddingTop: 60, paddingBottom: 96, gap: 16 },
  profileCard: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.card,
    paddingVertical: tokens.space.lg,
    paddingHorizontal: 18,
    flexDirection: 'row',
    alignItems: 'center',
    gap: 16,
  },
  avatarWrap: { width: 94, height: 94 },
  avatar: {
    position: 'absolute',
    left: 3,
    top: 3,
    width: 88,
    height: 88,
    borderRadius: 44,
    backgroundColor: tokens.panel,
  },
  editBadge: {
    position: 'absolute',
    right: -2,
    bottom: 2,
    width: 30,
    height: 30,
    borderRadius: 15,
    backgroundColor: tokens.panel,
    borderWidth: 2,
    borderColor: tokens.card,
    alignItems: 'center',
    justifyContent: 'center',
  },
  profileTexts: { flex: 1, gap: 6 },
  titleRow: { flexDirection: 'row', alignItems: 'center', gap: 8 },
  title: { color: tokens.text, fontSize: 22, fontWeight: '700', fontFamily: tokens.fontDisplay },
  subtitle: { color: tokens.subText, fontSize: 13 },
  editButton: { width: 32, height: 32, alignItems: 'center', justifyContent: 'center' },
  groupTitle: { color: tokens.subText, fontSize: 14, fontWeight: '500', marginHorizontal: 8, marginBottom: 8 },
  groupCard: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.card,
    overflow: 'hidden',
  },
  row: { minHeight: 62, flexDirection: 'row', alignItems: 'center', gap: 14, paddingHorizontal: 14 },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  rowTexts: { flex: 1, gap: 2 },
  rowTitle: { color: tokens.text, fontSize: 16, fontWeight: '700' },
  rowSub: { color: tokens.subText, fontSize: 12 },
  rowArrow: { color: tokens.subText, fontSize: 18 },
  signout: {
    minHeight: 50,
    borderRadius: tokens.radius.md,
    borderWidth: 1.5,
    borderColor: tokens.err,
    backgroundColor: tokens.panel,
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'center',
    gap: 10,
  },
  signoutText: { color: tokens.err, fontSize: 17, fontWeight: '700' },
});
