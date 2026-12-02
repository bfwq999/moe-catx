/**
 * 白噪音卡（owner 20261102_moecat-sleep，tasks.md T8 / ui.md UI-C4 / F-4）。
 * 两项（雨声/壁炉，档位 id 即真实场景 id `rain`/`fireplace`，20261117_sleep-converge-real 收敛）：
 * 封面图经资源注册表取用（缺项占位不白屏，AC-10）+ 名称经文案键取得；
 * 选中态恰一项（分区 noise 单值驱动，AC-12）；点击回调交屏装配层处理。
 */
import React from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Path } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { asset } from '../assets/registry';
import { useText } from '../i18n/index';
import { SLEEP_NOISE_IDS, type SleepNoiseId } from './state';

/** 固定 chip 宽度（mobile-ui.md §6.1：每个宽度不随容器变化，两卡同值） */
const CHIP_WIDTH = 84;

/** 选中态样式（同组内其它卡口径：亮底 + 主紫描边 + 外发光；宽度固定不随容器变化） */
function chipStyle(selected: boolean) {
  return selected
    ? {
        ...styles.chipBase,
        width: CHIP_WIDTH,
        backgroundColor: tokens.card,
        borderColor: tokens.accent,
        shadowColor: tokens.accent,
        shadowOpacity: 0.55,
        shadowRadius: 8,
        shadowOffset: { width: 0, height: 0 },
        elevation: 3,
      }
    : {
        ...styles.chipBase,
        width: CHIP_WIDTH,
        backgroundColor: tokens.panel,
        borderColor: tokens.line,
        shadowOpacity: 0,
        elevation: 0,
      };
}

/** 卡片标题行声波图标（矢量图形） */
function WaveIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Path d="M4 10v4M8 7v10M12 4v16M16 7v10M20 10v4" stroke={tokens.accent} strokeWidth={2} strokeLinecap="round" />
    </Svg>
  );
}

export interface SleepNoiseCardProps {
  /** 当前选中噪音（分区 noise 单值驱动） */
  noise: SleepNoiseId;
  /** 点噪音回调（屏装配层：分区写入 + 语义请求） */
  onPick: (noise: SleepNoiseId) => void;
}

export function SleepNoiseCard({ noise, onPick }: SleepNoiseCardProps): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.card} testID="sleep-noise-card">
      <View style={styles.titleRow}>
        <WaveIcon />
        <Text style={styles.titleText}>{t('sleep.noise.title')}</Text>
      </View>
      <ScrollView
        horizontal
        showsHorizontalScrollIndicator={false}
        contentContainerStyle={styles.row}
        testID="sleep-noise-row"
      >
        {SLEEP_NOISE_IDS.map((id) => (
          <Pressable
            key={id}
            testID={`sleep-noise-opt-${id}`}
            accessibilityState={{ selected: noise === id }}
            style={chipStyle(noise === id)}
            onPress={() => onPick(id)}
          >
            <Image
              testID={`sleep-noise-cover-${id}`}
              source={asset(`sleep.noise.${id}`)}
              style={styles.cover}
              resizeMode="contain"
            />
            <Text style={styles.noiseName}>{t(`sleep.noise.${id}`)}</Text>
          </Pressable>
        ))}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    borderRadius: tokens.radius.lg,
    borderWidth: 1,
    borderColor: tokens.line,
    backgroundColor: tokens.panel,
    paddingVertical: tokens.space.md,
    paddingHorizontal: tokens.space.md,
    gap: tokens.space.md,
  },
  titleRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  titleText: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  row: {
    flexDirection: 'row',
    gap: tokens.space.sm,
    paddingRight: tokens.space.sm,
  },
  chipBase: {
    width: CHIP_WIDTH,
    height: 72,
    borderRadius: tokens.radius.md,
    borderWidth: 2,
    alignItems: 'center',
    justifyContent: 'center',
    gap: 3,
    paddingHorizontal: 2,
  },
  cover: {
    width: 54,
    height: 40,
    borderRadius: tokens.radius.sm,
  },
  noiseName: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '600' },
});
