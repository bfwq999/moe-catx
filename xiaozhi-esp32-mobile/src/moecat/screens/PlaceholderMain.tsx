/**
 * 5 个主页面的占位实现（design.md §3 目录树 screens/PlaceholderMain.tsx）。
 * 真实内容归下游各屏需求交付；本条只保证主入口可达、占位不空白（AC-2）。
 * 屏名由框架统一外壳承接（20261110_moecat-header：Offline 属套外壳 21 屏之一，AC-50），
 * 占位正文不再重复呈现屏名、不自绘返回控件。
 */
import React from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';

export function PlaceholderMain(): React.ReactElement {
  return (
    <View style={styles.container}>
      <Text style={styles.hint}>主页面占位骨架（内容归对应 UI 需求）</Text>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { flex: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: tokens.bg, gap: tokens.space.sm },
  hint: { color: tokens.subText, fontSize: tokens.fontSize.caption },
});
