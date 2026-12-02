/**
 * 语言设置屏（归属 20261102_moecat-me，F-2 / AC-4、AC-5）。
 * 机制层语言切换入口升级为完整视觉（原型 Lang.dc.html；DEC-1 收敛 zh/en 两行）：
 * 切换只经 setLanguage 唯一写入口（F-8，零分区直写）；「小泡泡同步使用该语言」为
 * UI-only 本地态开关（DEC-2：不持久化、不发请求、不发帧）；方言注记提示 AI 页口径。
 * 零色值字面量（tokens）、零文案字面量（t()）。
 */
import React, { useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText, getLanguage, setLanguage } from '../i18n/index';
import { listLocales } from '../i18n/locales/register';
import type { MoeCatTextKey } from '../i18n/schema';

/** 语种行元数据（徽标字形从既有键派生或取 ASCII，不新增文案字面量） */
const LOCALE_META: Record<string, { titleKey: MoeCatTextKey; subKey: MoeCatTextKey; badge: (zhSub: string) => string }> = {
  zh: { titleKey: 'lang.zh', subKey: 'lang.zhSub', badge: (zhSub) => zhSub.slice(0, 1) },
  en: { titleKey: 'lang.en', subKey: 'lang.enSub', badge: () => 'EN' },
};

/** 当前语种的展示名（lang.zh/lang.en；未登记语种回落语种码） */
const LOCALE_LABEL_KEYS: Record<string, MoeCatTextKey> = {
  zh: 'lang.zh',
  en: 'lang.en',
};

export function LangScreen(): React.ReactElement {
  const t = useText();
  const current = getLanguage();
  const locales = listLocales().filter((code) => LOCALE_META[code]);
  const [syncOn, setSyncOn] = useState(false); // UI-only 本地态（DEC-2）

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content} testID="me-lang-screen">
      {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50：屏内不自绘标题栏/返回控件） */}

      {/* 语种单选卡（AC-4：列出已登记语种、当前语种环点选中、点击经 setLanguage 切换） */}
      <Text style={styles.sectionTitle}>{t('lang.sectionApp')}</Text>
      <View style={styles.card}>
        <Text style={styles.currentRow}>
          {t('lang.current')}: {LOCALE_LABEL_KEYS[current] ? t(LOCALE_LABEL_KEYS[current]) : current}
        </Text>
        {locales.map((code, index) => {
          const meta = LOCALE_META[code];
          const active = code === current;
          return (
            <Pressable
              key={code}
              style={[styles.localeRow, index < locales.length - 1 && styles.rowDivider, active && styles.localeRowActive]}
              onPress={() => setLanguage(code)}
              testID={`me-lang-row-${code}`}
              accessibilityLabel={t(meta.titleKey)}
              accessibilityState={{ selected: active }}
            >
              <View style={styles.badge}>
                <Text style={styles.badgeText}>{meta.badge(t(meta.subKey))}</Text>
              </View>
              <View style={styles.localeTexts}>
                <Text style={styles.localeTitle}>{t(meta.titleKey)}</Text>
                <Text style={styles.localeSub}>{t(meta.subKey)}</Text>
              </View>
              <View style={[styles.ring, active && styles.ringActive]} testID={`me-lang-ring-${code}`}>
                {active ? <View style={styles.ringDot} /> : null}
              </View>
            </Pressable>
          );
        })}
      </View>

      {/* 同步开关卡（AC-5：UI-only 本地态，DEC-2） */}
      <View style={styles.syncCard}>
        <View style={styles.syncTexts}>
          <Text style={styles.syncTitle}>{t('lang.syncTitle')}</Text>
          <Text style={styles.syncHint}>{t('lang.syncHint')}</Text>
        </View>
        <Pressable
          style={[styles.switchTrack, syncOn ? styles.switchOn : styles.switchOff]}
          onPress={() => setSyncOn((v) => !v)}
          testID="me-lang-sync-switch"
          accessibilityLabel={t('lang.syncTitle')}
          accessibilityState={{ checked: syncOn }}
        >
          <View style={[styles.switchThumb, syncOn ? styles.thumbOn : styles.thumbOff]} />
        </Pressable>
      </View>

      {/* 方言注记 */}
      <Text style={styles.note}>{t('lang.dialectNote')}</Text>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: 16, paddingTop: 56, paddingBottom: 32, gap: 8 },
  sectionTitle: { color: tokens.subText, fontSize: 13, fontWeight: '500', marginHorizontal: 6 },
  card: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.card,
    overflow: 'hidden',
  },
  currentRow: { color: tokens.subText, fontSize: 12, paddingHorizontal: 16, paddingTop: 12 },
  localeRow: { minHeight: 64, flexDirection: 'row', alignItems: 'center', gap: 14, paddingHorizontal: 16 },
  localeRowActive: { backgroundColor: tokens.panel },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  badge: {
    width: 40,
    height: 40,
    borderRadius: 20,
    backgroundColor: tokens.panel,
    alignItems: 'center',
    justifyContent: 'center',
  },
  badgeText: { color: tokens.accent, fontSize: 15, fontWeight: '700' },
  localeTexts: { flex: 1, gap: 2 },
  localeTitle: { color: tokens.text, fontSize: 16, fontWeight: '700' },
  localeSub: { color: tokens.subText, fontSize: 12 },
  ring: {
    width: 24,
    height: 24,
    borderRadius: 12,
    borderWidth: 2,
    borderColor: tokens.line,
    alignItems: 'center',
    justifyContent: 'center',
  },
  ringActive: { borderColor: tokens.accent },
  ringDot: { width: 10, height: 10, borderRadius: 5, backgroundColor: tokens.accent },
  syncCard: {
    minHeight: 76,
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.card,
    flexDirection: 'row',
    alignItems: 'center',
    gap: 12,
    paddingHorizontal: 16,
    paddingVertical: 12,
  },
  syncTexts: { flex: 1, gap: 3 },
  syncTitle: { color: tokens.text, fontSize: 15, fontWeight: '700' },
  syncHint: { color: tokens.subText, fontSize: 12, lineHeight: 18 },
  switchTrack: {
    width: 52,
    height: 32,
    borderRadius: 16,
    alignItems: 'center',
    justifyContent: 'center',
  },
  switchOn: { backgroundColor: tokens.accent },
  switchOff: { backgroundColor: tokens.panel, borderWidth: 1, borderColor: tokens.line },
  switchThumb: { width: 26, height: 26, borderRadius: 13, position: 'absolute', top: 3 },
  thumbOn: { right: 3, backgroundColor: tokens.text },
  thumbOff: { left: 3, backgroundColor: tokens.subText },
  note: { color: tokens.hint, fontSize: 12, lineHeight: 19, marginHorizontal: 4, marginTop: 4 },
});
