/**
 * 三段步骤进度条（moecat-pairing，20261203_pair-align · AC-17/AC-1）。
 * 原型 Pair1~3 顶栏步骤指示：当前步点亮、后续步暗态；步数只进不退由各屏传入 step 决定。
 * 零色值字面量（tokens）、零文案字面量（无文字，纯指示条）。
 */
import React from 'react';
import {StyleSheet, View} from 'react-native';
import {tokens} from '../theme/tokens';

export function StepIndicator({step, total = 3}: {step: number; total?: number}): React.ReactElement {
  return (
    <View style={styles.row} testID={`pair-steps-${step}`}>
      {Array.from({length: total}, (_, i) => (
        <View key={i} style={[styles.seg, i < step ? styles.segOn : styles.segOff]} />
      ))}
    </View>
  );
}

const styles = StyleSheet.create({
  row: {flexDirection: 'row', gap: tokens.space.xs, marginBottom: tokens.space.md},
  seg: {flex: 1, height: 4, borderRadius: tokens.radius.pill},
  segOn: {backgroundColor: tokens.accent},
  segOff: {backgroundColor: tokens.line},
});
