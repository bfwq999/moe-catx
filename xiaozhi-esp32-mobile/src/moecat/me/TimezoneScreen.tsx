/**
 * 时区设置屏（归属 20261114_device-timezone，F-7 / AC-13、AC-14）。
 * 原型口径（xiaozhi-esp32-mobile-ui.md §1.7）：单列预设列表（12 项常见 UTC 偏移）+ 环点选中态 +
 * 满宽保存按钮；顶部栏由框架统一外壳承接（屏内不自绘标题/返回）。
 * 保存经 moecat-me 域单点 helper `saveTimezone`（内部走统一请求封装 comm.request，
 * INV-1 首次破例 DEC-6；页面零 comm.request 直调）；成功回写本地 `timezone` 分区缓存 +
 * 屏内状态提示（框架无 toast 机制，状态提示行承载 toast 职责，DM-CHA-02）；失败提示错误且分区零写入。
 * 零色值字面量（tokens）、零文案字面量（t()）。
 */
import React, { useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';
import { getTimezoneOffset, saveTimezone, TIMEZONE_PRESETS } from './timezone';

/** 保存反馈状态（toast 职责的屏内承载，DM-CHA-02） */
interface SaveFeedback {
  kind: 'ok' | 'fail';
  text: string;
}

export function TimezoneScreen(): React.ReactElement {
  const t = useText();
  const savedOffset = getTimezoneOffset();
  const [selected, setSelected] = useState<number>(savedOffset);
  const [feedback, setFeedback] = useState<SaveFeedback | null>(null);
  const [saving, setSaving] = useState(false);

  const presetLabel = (id: string): string => t(`tz.preset.${id}` as MoeCatTextKey);

  const handleSave = async (): Promise<void> => {
    setSaving(true);
    setFeedback(null);
    try {
      const resp = await saveTimezone(selected);
      if (resp.ok) {
        // 成功：分区缓存已由 helper 回写（AC-14）；屏内成功提示
        setFeedback({ kind: 'ok', text: t('tz.saveOk') });
      } else {
        // 失败（如未绑定设备 NO_DEVICE）：分区零写入（helper 保证），屏内错误提示
        const detail = resp.message ? ` · ${resp.message}` : '';
        setFeedback({ kind: 'fail', text: `${t('tz.saveFail')}${detail}` });
      }
    } finally {
      setSaving(false);
    }
  };

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content} testID="me-timezone-screen">
      {/* 顶部栏由框架统一外壳承接（20261110_moecat-header：屏内不自绘标题栏/返回控件） */}

      {/* 时区预设列表（AC-13：列出已登记预设、当前已选环点/勾标记；点击置本地选中态） */}
      <View style={styles.card}>
        {TIMEZONE_PRESETS.map((preset, index) => {
          const active = preset.offset === selected;
          return (
            <Pressable
              key={preset.id}
              style={[styles.presetRow, index < TIMEZONE_PRESETS.length - 1 && styles.rowDivider, active && styles.presetRowActive]}
              onPress={() => {
                setSelected(preset.offset);
                setFeedback(null);
              }}
              testID={`me-tz-row-${preset.id}`}
              accessibilityLabel={presetLabel(preset.id)}
              accessibilityState={{ selected: active }}
            >
              <Text style={styles.presetLabel}>{presetLabel(preset.id)}</Text>
              <View style={[styles.ring, active && styles.ringActive]} testID={`me-tz-ring-${preset.id}`}>
                {active ? <View style={styles.ringDot} /> : null}
              </View>
            </Pressable>
          );
        })}
      </View>

      {/* 保存按钮（AC-14：满宽 pill、gradientPrimary；点击经域单点 saveTimezone 上送服务端） */}
      <Pressable
        style={[styles.saveButton, saving && styles.saveButtonDisabled]}
        onPress={() => {
          void handleSave();
        }}
        disabled={saving}
        testID="me-tz-save"
        accessibilityLabel={t('tz.save')}
      >
        <Text style={styles.saveText}>{t('tz.save')}</Text>
      </Pressable>

      {/* 保存反馈（toast 职责承载，DM-CHA-02：成功/失败二态；无反馈时不占位） */}
      {feedback ? (
        <Text style={[styles.feedback, feedback.kind === 'ok' ? styles.feedbackOk : styles.feedbackFail]} testID="me-tz-feedback">
          {feedback.text}
        </Text>
      ) : null}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: 16, paddingTop: 56, paddingBottom: 32, gap: 12 },
  card: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.card,
    overflow: 'hidden',
  },
  presetRow: { minHeight: 56, flexDirection: 'row', alignItems: 'center', gap: 14, paddingHorizontal: 16 },
  presetRowActive: { backgroundColor: tokens.panel },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  presetLabel: { flex: 1, color: tokens.text, fontSize: 15, fontWeight: '500' },
  ring: {
    width: 24,
    height: 24,
    borderRadius: 12,
    borderWidth: 2,
    borderColor: tokens.subText,
    alignItems: 'center',
    justifyContent: 'center',
  },
  ringActive: { borderColor: tokens.accent },
  ringDot: { width: 10, height: 10, borderRadius: 5, backgroundColor: tokens.accent },
  saveButton: {
    minHeight: 52,
    borderRadius: tokens.radius.pill,
    backgroundColor: tokens.gradientPrimary[0],
    alignItems: 'center',
    justifyContent: 'center',
    paddingHorizontal: 24,
  },
  saveButtonDisabled: { opacity: 0.7 },
  saveText: { color: tokens.text, fontSize: 16, fontWeight: '700' },
  feedback: { fontSize: 13, lineHeight: 19, marginHorizontal: 4 },
  feedbackOk: { color: tokens.ok },
  feedbackFail: { color: tokens.warn },
});
