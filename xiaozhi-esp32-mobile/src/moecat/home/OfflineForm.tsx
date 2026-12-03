/**
 * Offline form (owner 20261102_moecat-home, tasks.md T11 / ui.md UI-P2, F-8).
 * 2026-11-07 按原型重做（Offline.dc.html）：离线卡（Wi-Fi 断连圆标 + 标题 + 「可以先检查这几项」
 * 面板）+ 按钮行「重新配网」（描边，→Pair2）与「重新连接」（渐变实心，2026-12-01 改为真实重连：
 * 点击经 home/reconnect.ts helper 刷新台账 + 重连 app WS，以服务端快照到达 / 8s 兜底结束 busy，
 * 真离线如实保持离线；原 2.5s 演示态已废止）；低电量（≤20 且非充电，
 * CHK-5/AC-27）时上方渲染原型橙色警示卡。原型「最后在线」行无数据源不做；「省电模式」卡为固件
 * 侧静态演示内容不做（INV-4）。In-page form branch of the Main screen (CHK-6); read-only values
 * arrive via the HomeScreen single-point selector (INV-1); form switching writes nothing.
 */
import React, { useEffect, useRef, useState } from 'react';
import { startDeviceReconnect, type ReconnectHandle } from './reconnect';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { navigateTo } from '../nav/index';
import { LOW_BATTERY_THRESHOLD } from './StatusBar';
import { CardGradient, LowBatteryIcon, WifiIcon } from './visuals';
import type { HomeDeviceView } from './HomeScreen';

const CHECK_ITEM_KEYS = ['home.offline.check.item1', 'home.offline.check.item2', 'home.offline.check.item3'] as const;

export function OfflineForm({ view }: { view: HomeDeviceView }): React.ReactElement {
  const t = useText();
  const [reconnecting, setReconnecting] = useState(false);
  const handleRef = useRef<ReconnectHandle | null>(null);
  // 卸载清理重连订阅与兜底定时器（不泄漏）
  useEffect(
    () => () => {
      handleRef.current?.dispose();
      handleRef.current = null;
    },
    [],
  );
  const lowBattery = view.battery !== undefined && view.battery <= LOW_BATTERY_THRESHOLD && !view.charging;

  const onReconnect = (): void => {
    if (reconnecting) return; // busy 期间不重触发（AC-47）
    setReconnecting(true);
    handleRef.current = startDeviceReconnect(() => {
      handleRef.current?.dispose();
      handleRef.current = null;
      setReconnecting(false);
    });
  };

  return (
    <View style={styles.container} testID="home-offline-form">
      {lowBattery && (
        <View style={styles.lowCard} testID="home-low-battery-bar">
          <CardGradient colors={tokens.home.lowCardGradient} radius={22} testId="home-low-battery-bg" />
          <View style={styles.lowIconCircle}>
            <LowBatteryIcon />
          </View>
          <View style={styles.lowTextGroup}>
            <View style={styles.lowTitleRow}>
              <Text style={styles.lowTitle}>{t('home.battery.low')}</Text>
              {view.battery !== undefined && (
                <Text style={styles.lowValue}>{`${view.battery}%`}</Text>
              )}
            </View>
            <Text style={styles.lowDesc}>{t('home.battery.low.desc')}</Text>
          </View>
        </View>
      )}
      <View style={styles.offlineCard}>
        <CardGradient colors={tokens.home.offlineCardGradient} radius={24} testId="home-offline-card-bg" />
        <View style={styles.offlineHead}>
          <View style={styles.offlineIconCircle}>
            <WifiIcon on={false} color={tokens.home.offlineIconStroke} size={28} />
          </View>
          <Text style={styles.offlineTitle} testID="home-offline-title">
            {t('home.offline.title')}
          </Text>
        </View>
        <View style={styles.checkPanel}>
          <Text style={styles.checkTitle}>{t('home.offline.check.title')}</Text>
          {CHECK_ITEM_KEYS.map((key, index) => (
            <View key={key} style={styles.checkRow}>
              <Text style={styles.checkNumber}>{index + 1}</Text>
              <Text style={styles.checkText}>{t(key)}</Text>
            </View>
          ))}
        </View>
        <View style={styles.buttonRow}>
          <Pressable
            style={styles.repairBtn}
            accessibilityLabel="home-offline-repair"
            testID="home-offline-repair"
            onPress={() => navigateTo('Pair1')}
          >
            <Text style={styles.repairText}>{t('home.offline.repair')}</Text>
          </Pressable>
          <Pressable
            style={[styles.reconnectBtn, reconnecting && styles.reconnectBtnBusy]}
            accessibilityLabel="home-offline-reconnect"
            testID="home-offline-reconnect"
            disabled={reconnecting}
            onPress={onReconnect}
          >
            <CardGradient colors={tokens.home.reconnectGradient} radius={25} horizontal testId="home-reconnect-bg" />
            <Text style={styles.reconnectText}>
              {reconnecting ? t('home.offline.reconnecting') : t('home.offline.reconnect')}
            </Text>
          </Pressable>
        </View>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { gap: tokens.space.md + 2, paddingTop: tokens.space.xl - 4 },
  lowCard: {
    borderRadius: 22,
    borderWidth: 1,
    borderColor: tokens.home.lowCardBorder,
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.md + 2,
    paddingVertical: tokens.space.md + 4,
    paddingHorizontal: tokens.space.md + 6,
    overflow: 'hidden',
  },
  lowIconCircle: {
    width: 52,
    height: 52,
    borderRadius: 26,
    backgroundColor: tokens.home.lowIconBg,
    alignItems: 'center',
    justifyContent: 'center',
  },
  lowTextGroup: { flex: 1, gap: tokens.space.xs },
  lowTitleRow: { flexDirection: 'row', alignItems: 'baseline', gap: tokens.space.sm },
  lowTitle: { color: tokens.home.titleText, fontSize: tokens.fontSize.title, fontWeight: '700' },
  lowValue: { color: tokens.home.lowValueText, fontSize: tokens.home.font.offlineTitle, fontWeight: '700', fontFamily: tokens.fontDisplay },
  lowDesc: { color: tokens.home.lowDescText, fontSize: tokens.fontSize.body - 1, lineHeight: 21 },
  offlineCard: {
    borderRadius: 24,
    borderWidth: 1,
    borderColor: tokens.home.cardBorder,
    gap: tokens.space.md + 2,
    paddingVertical: tokens.space.lg + 4,
    paddingHorizontal: tokens.space.md + 6,
    overflow: 'hidden',
  },
  offlineHead: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.md + 2 },
  offlineIconCircle: {
    width: 52,
    height: 52,
    borderRadius: 26,
    backgroundColor: tokens.home.offlineIconBg,
    alignItems: 'center',
    justifyContent: 'center',
  },
  offlineTitle: { color: tokens.home.titleText, fontSize: tokens.home.font.offlineTitle, fontWeight: '700' },
  checkPanel: {
    borderRadius: 16,
    backgroundColor: tokens.home.checkPanelBg,
    paddingVertical: tokens.space.md,
    paddingHorizontal: tokens.space.md + 2,
    gap: tokens.space.md - 2,
  },
  checkTitle: { color: tokens.home.checkTitle, fontSize: tokens.home.font.sub, fontWeight: '700' },
  checkRow: { flexDirection: 'row', gap: tokens.space.md - 2 },
  checkNumber: { color: tokens.home.checkNumber, fontSize: tokens.home.font.sub },
  checkText: { color: tokens.home.checkText, fontSize: tokens.home.font.sub, flex: 1 },
  buttonRow: { flexDirection: 'row', gap: tokens.space.md - 2 },
  repairBtn: {
    flex: 1,
    height: 50,
    borderRadius: 25,
    borderWidth: 1.5,
    borderColor: tokens.home.repairBtnBorder,
    alignItems: 'center',
    justifyContent: 'center',
  },
  repairText: { color: tokens.home.repairBtnText, fontSize: tokens.home.font.cardTitle, fontWeight: '600' },
  reconnectBtn: {
    flex: 1,
    height: 50,
    borderRadius: 25,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
  },
  reconnectBtnBusy: { opacity: 0.6 },
  reconnectText: { color: tokens.home.titleText, fontSize: tokens.home.font.cardTitle, fontWeight: '700' },
});
