/**
 * Interact hint (owner 20261102_moecat-home, tasks.md T9 / mobile-api.md section 2.3, F-4).
 * 2026-11-07 按原型重做：原型 chip 样式（Main.dc.html hero 区右侧互动提示胶囊，右对齐）。
 * 仍是 PURE <Text> that guides the user to tap the TERMINAL DEVICE (not the app): zero event
 * props, zero pressable ancestors, zero requests, no failure/debounce concepts (AC-13/AC-14,
 * 2026-11-05 第 2 轮纠偏定稿 + 2026-11-07 拍板确认仅做样式对齐).
 */
import React from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';

export function InteractHint(): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.row}>
      <View style={styles.chip}>
        {/* testID 挂在纯 Text 节点上：AC-13「pure Text node」契约与样式分离（chip 为外层 View） */}
        <Text style={styles.text} testID="home-interact-hint">
          {t('home.hint.interact')}
        </Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  row: { flexDirection: 'row', justifyContent: 'flex-end' },
  chip: {
    height: 32,
    borderRadius: 16,
    backgroundColor: tokens.home.chipBg,
    borderColor: tokens.home.chipBorder,
    borderWidth: 1,
    paddingHorizontal: tokens.space.md + 2,
    alignItems: 'center',
    justifyContent: 'center',
  },
  text: { color: tokens.home.titleText, fontSize: tokens.home.font.small, fontWeight: '500' },
});
