/**
 * Event bar (owner 20261102_moecat-home, tasks.md T9 / ui.md section 3.9, F-6).
 * 2026-11-07 用户拍板按原型改单条状态条（Main.dc.html 底部 48px 事件条）：绿色发光圆点 + 最新
 * 一条事件文案 + 时间（HH:MM, CHK-4）；空态文案保留。Feed data comes from home/events.ts
 * (DEC-3, newest first) and stays untouched — only the presentation changed (capacity 5 still
 * enforced by the writer module).
 */
import React from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';
import type { HomeEventItem } from './slices';

/** Local timestamp -> HH:MM (locale-independent, deterministic for tests). */
function formatTime(at: number): string {
  const d = new Date(at);
  const hh = String(d.getHours()).padStart(2, '0');
  const mm = String(d.getMinutes()).padStart(2, '0');
  return `${hh}:${mm}`;
}

export function EventBar({ events }: { events: readonly HomeEventItem[] }): React.ReactElement {
  const t = useText();
  const latest = events[0];
  return (
    <View style={styles.bar} testID="home-event-bar">
      {latest ? (
        <View style={styles.row} testID={`home-event-item-${latest.id}`}>
          <View style={styles.dot} />
          <Text style={styles.itemText} numberOfLines={1}>
            {t(latest.textKey as MoeCatTextKey, latest.params)}
          </Text>
          <Text style={styles.itemTime}>{formatTime(latest.at)}</Text>
        </View>
      ) : (
        <Text style={styles.empty} testID="home-event-empty">
          {t('home.event.empty')}
        </Text>
      )}
    </View>
  );
}

const styles = StyleSheet.create({
  bar: {
    height: 48,
    borderRadius: 16,
    backgroundColor: tokens.home.eventBg,
    borderColor: tokens.home.eventBorder,
    borderWidth: 1,
    paddingHorizontal: tokens.space.md + 4,
    justifyContent: 'center',
  },
  row: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.md - 2 },
  dot: {
    width: 8,
    height: 8,
    borderRadius: 4,
    backgroundColor: tokens.home.eventDot,
    shadowColor: tokens.home.eventGlow,
    shadowRadius: 8,
    shadowOpacity: 1,
    elevation: 2,
  },
  itemText: { color: tokens.home.eventText, fontSize: tokens.home.font.sub, flex: 1 },
  itemTime: { color: tokens.home.eventTime, fontSize: tokens.home.font.small },
  empty: { color: tokens.home.eventTime, fontSize: tokens.home.font.small, textAlign: 'center' },
});
