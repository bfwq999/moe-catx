/**
 * Remind screen (owner 20261102_moecat-remind, tasks.md T16 + T23; UI-C1 / F-1).
 * First line imports './index' so the module load triggers assembleRemind() (partition
 * registration) before any hook reads the slice - same pattern as the sleep/ai screens.
 * Layout per DM-5: 46-high three-way switch bar, then exactly one content area mounted at
 * a time (AC-2/AC-3).
 * 头部承载（UI-CHA-03，2026-11-12 双返回缺陷修复回流）：注册项 header:'title-back' →
 * ScreenShell 渲染返回与标题，屏内不自绘页头/返回（此前屏内自绘与外壳叠加导致双返回）。
 * Four-state matrix (AC-6): loading = text-free skeleton; error = passthrough message +
 * retry; empty states live inside the tabs; offline shows the remind.offline line and
 * disables all controls with zero uplink (CHK-8); unauthorized switches to the read-only
 * visual state (module contract appendix E). Back button = shell goBack() to Me (AC-1).
 * Refresh runs on every focus (AC-28 re-entry sync; also covers the editor sub-screen's
 * save/delete returning via goBack - hop #5).
 * 编辑入口（UI-CHA-02）：行点击/添加经 navigateTo('RemindEditor', {kind, id?}) 跳转编辑
 * 子屏，编辑页读导航 params 回填（TC-CHA-03：目标不经 props 直喂）。
 */
import './index';
import React, { useCallback, useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Defs, LinearGradient, Rect, Stop } from 'react-native-svg';
import { useFocusEffect } from '@react-navigation/native';
import { useText } from '../i18n/index';
import { tokens } from '../theme/tokens';
import { navigateTo } from '../nav/index';
import { fetchRemindList } from './api';
import { applyBootstrap, markRemindError, markRemindLoading, useRemindSlice } from './state';
import type { AlarmItem, ReminderItem } from './types';
import { AlarmTab } from './AlarmTab';
import { CustomReminderTab } from './CustomReminderTab';
import { PomodoroTab } from './PomodoroTab';

const L = tokens.remind.layout;

type TabKey = 'alarm' | 'pomo' | 'custom';

const TABS: ReadonlyArray<{ key: TabKey; labelKey: 'remind.tab.alarm' | 'remind.tab.pomo' | 'remind.tab.custom' }> = [
  { key: 'alarm', labelKey: 'remind.tab.alarm' },
  { key: 'pomo', labelKey: 'remind.tab.pomo' },
  { key: 'custom', labelKey: 'remind.tab.custom' },
];

export function RemindScreen(): React.ReactElement {
  const t = useText();
  const state = useRemindSlice();
  const [tab, setTab] = useState<TabKey>('alarm');

  // Fetch on every focus (AC-28: re-entering re-syncs from the server, the source of truth;
  // the editor sub-screen's save/delete return also lands here via the focus refresh).
  const refresh = useCallback(() => {
    markRemindLoading();
    fetchRemindList().then((response) => {
      if (response.ok && applyBootstrap(response.data)) {
        return;
      }
      if (!response.ok) {
        markRemindError(response.code, response.message); // passthrough code + message (AC-30)
        return;
      }
      markRemindError(undefined, undefined); // ok but malformed payload: fallback error text
    });
  }, []);

  useFocusEffect(
    useCallback(() => {
      refresh();
    }, [refresh]),
  );

  const readOnly = state.readOnly;
  const offline = !state.deviceOnline;
  const controlsDisabled = readOnly || offline;

  // 编辑子屏跳转（UI-CHA-02：navigateTo 携 params 逐跳；编辑页读 params 回填）
  const openAlarmEditor = useCallback((alarm: AlarmItem) => {
    navigateTo('RemindEditor', { kind: 'alarm', id: alarm.id });
  }, []);
  const openAlarmCreator = useCallback(() => {
    navigateTo('RemindEditor', { kind: 'alarm' });
  }, []);
  const openReminderEditor = useCallback((reminder: ReminderItem) => {
    navigateTo('RemindEditor', { kind: 'reminder', id: reminder.id });
  }, []);
  const openReminderCreator = useCallback(() => {
    navigateTo('RemindEditor', { kind: 'reminder' });
  }, []);

  return (
    <View style={styles.screen}>
      <View
        style={styles.tabBar}
        accessibilityLabel={t('remind.tab.a11y')}
        testID="remind-tab-bar"
        accessibilityRole="tablist"
      >
        {TABS.map((entry) => {
          const selected = tab === entry.key;
          return (
            <Pressable
              key={entry.key}
              onPress={() => setTab(entry.key)}
              testID={`remind-tab-${entry.key}`}
              accessibilityRole="tab"
              accessibilityState={{ selected }}
              style={styles.tabItem}
            >
              {selected ? (
                <Svg width="100%" height={L.tabHeight} style={StyleSheet.absoluteFill}>
                  <Defs>
                    <LinearGradient id={`remindTabGradient-${entry.key}`} x1="0" y1="0" x2="1" y2="0">
                      <Stop offset="0" stopColor={tokens.remind.tabActiveGradient[0]} />
                      <Stop offset="1" stopColor={tokens.remind.tabActiveGradient[1]} />
                    </LinearGradient>
                  </Defs>
                  <Rect x={0} y={0} width="100%" height={L.tabHeight} fill={`url(#remindTabGradient-${entry.key})`} />
                </Svg>
              ) : null}
              <Text style={[styles.tabText, selected ? styles.tabTextSelected : styles.tabTextIdle]}>
                {t(entry.labelKey)}
              </Text>
            </Pressable>
          );
        })}
      </View>

      <ScrollView
        style={styles.content}
        contentContainerStyle={styles.contentInner}
        testID="remind-content"
        keyboardShouldPersistTaps="handled"
      >
        {state.status === 'error' ? (
          <View style={styles.errorBlock} testID="remind-error">
            <Text style={styles.errorText} testID="remind-error-text">
              {state.errorMessage ?? t('remind.error.generic')}
            </Text>
            <Pressable
              style={styles.retryButton}
              onPress={refresh}
              testID="remind-retry"
              accessibilityRole="button"
              accessibilityLabel={t('remind.retry')}
            >
              <Text style={styles.retryText}>{t('remind.retry')}</Text>
            </Pressable>
          </View>
        ) : state.status === 'loading' ? (
          <View style={styles.skeleton} testID="remind-skeleton">
            <View style={styles.skeletonCard} />
            <View style={styles.skeletonCard} />
          </View>
        ) : (
          <>
            {offline ? (
              <Text style={styles.offlineHint} testID="remind-offline-hint">
                {t('remind.offline')}
              </Text>
            ) : null}
            <View style={controlsDisabled ? styles.disabledWrap : undefined}>
              {tab === 'alarm' ? (
                <AlarmTab onEdit={openAlarmEditor} onAdd={openAlarmCreator} />
              ) : tab === 'pomo' ? (
                <PomodoroTab />
              ) : (
                <CustomReminderTab onEdit={openReminderEditor} onAdd={openReminderCreator} />
              )}
            </View>
          </>
        )}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  tabBar: {
    height: L.tabHeight,
    marginTop: 8,
    marginHorizontal: L.inset,
    borderRadius: L.tabHeight / 2,
    borderWidth: 1,
    borderColor: tokens.remind.tabBorder,
    backgroundColor: tokens.remind.tabBar,
    flexDirection: 'row',
    overflow: 'hidden',
  },
  tabItem: { flex: 1, alignItems: 'center', justifyContent: 'center' },
  tabText: { fontSize: tokens.fontSize.body, fontWeight: '600' },
  tabTextSelected: { color: tokens.text },
  tabTextIdle: { color: tokens.subText },
  content: { flex: 1 },
  contentInner: { paddingTop: 16, paddingBottom: 100, gap: 12 },
  skeleton: { paddingHorizontal: L.inset, gap: 12 },
  skeletonCard: {
    height: L.alarmRow,
    borderRadius: L.cardRadius,
    backgroundColor: tokens.remind.cardGradient,
    opacity: 0.5,
  },
  errorBlock: { paddingHorizontal: L.inset, gap: 12, alignItems: 'flex-start' },
  errorText: { color: tokens.err, fontSize: tokens.fontSize.body },
  retryButton: {
    borderRadius: 18,
    borderWidth: 1,
    borderColor: tokens.remind.addBorder,
    paddingVertical: 8,
    paddingHorizontal: 18,
  },
  retryText: { color: tokens.remind.addText, fontSize: tokens.fontSize.body, fontWeight: '600' },
  offlineHint: { color: tokens.warn, fontSize: tokens.fontSize.caption, marginHorizontal: L.inset },
  disabledWrap: { opacity: 0.55 },
});
