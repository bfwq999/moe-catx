/**
 * Top device status bar (owner 20261102_moecat-home, tasks.md T9 / ui.md section 3.5, F-1).
 * 2026-11-07 按原型重做：原型胶囊（Main.dc.html 顶部状态条）— 连接态文案 + 电池图形（描边壳 +
 * 渐变内芯）+ 电量百分比 + 竖分隔 + Wi-Fi 图标，一个胶囊承载（原型单节点，连接态徽标即该文案）。
 * Connection precedence (five values) unchanged: charging > online-unknown > unbound > online >
 * offline (F-1/F-2/CHK-1). Values via the HomeScreen single-point selector; visuals from
 * tokens.home.*, copy via useText, icons replicated as inline SVG (visuals.tsx).
 */
import React from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';
import { BatteryGraphic, WifiIcon } from './visuals';
import type { HomeDeviceView } from './HomeScreen';

/** Low battery threshold (CHK-5 finalized: 20). Single point, consumed by OfflineForm too. */
export const LOW_BATTERY_THRESHOLD = 20;

/** Badge precedence: charging > online-unknown > unbound > online > offline (F-1/F-2/CHK-1). */
function connectionBadgeKey(view: HomeDeviceView): MoeCatTextKey {
  if (view.charging) return 'home.status.charging';
  if (view.online === undefined) return 'home.status.disconnected';
  if (!view.bound) return 'home.status.unbound';
  return view.online ? 'home.status.online' : 'home.status.offline';
}

export function StatusBar({ view }: { view: HomeDeviceView }): React.ReactElement {
  const t = useText();
  const lowBattery = view.battery !== undefined && view.battery <= LOW_BATTERY_THRESHOLD;
  const batteryForm = view.charging ? 'charging' : lowBattery ? 'low' : 'normal';
  return (
    <View style={styles.pill} testID="home-status-bar">
      <Text
        style={[styles.statusText, view.charging && styles.statusTextCharging]}
        testID="home-connection-badge"
      >
        {t(connectionBadgeKey(view))}
      </Text>
      <View style={styles.batteryGroup}>
        <View testID={`home-battery-icon-${batteryForm}`}>
          <BatteryGraphic pct={view.battery} low={lowBattery} />
        </View>
        <Text
          style={styles.batteryText}
          accessibilityLabel={view.battery === undefined ? t('home.status.battery.unknown') : undefined}
        >
          {view.battery === undefined ? '--' : `${view.battery}%`}
        </Text>
      </View>
      <View style={styles.divider} />
      <View testID={`home-wifi-icon-${view.online === true ? 'on' : 'off'}`}>
        <WifiIcon on={view.online === true} color={tokens.home.titleText} />
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  pill: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.md - 2,
    height: 34,
    paddingHorizontal: tokens.space.md + 2,
    borderRadius: 17,
    backgroundColor: tokens.home.pillBg,
    borderColor: tokens.home.pillBorder,
    borderWidth: 1,
    alignSelf: 'flex-start',
  },
  statusText: { color: tokens.home.titleText, fontSize: tokens.home.font.sub, fontWeight: '500' },
  statusTextCharging: { color: tokens.ok },
  batteryGroup: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm - 2 },
  batteryText: { color: tokens.home.titleText, fontSize: tokens.home.font.sub, fontWeight: '500' },
  divider: { width: 1, height: 14, backgroundColor: tokens.home.pillDivider },
});
