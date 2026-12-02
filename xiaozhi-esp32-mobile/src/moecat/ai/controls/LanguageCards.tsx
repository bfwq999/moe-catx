/**
 * 语言设置卡（20261121_ai-settings-relocate T49；视觉真源 = 原方言卡同构）。
 * 2 张语言卡（中文 / 英文）：name/icon 来自服务端语言清单（GET /xiaozhi/ai/languages，
 * {id,name,icon} 三字段），端上零硬编码词表——图标经资源登记表 asset(icon) 解析、
 * 显示名直接渲染清单 name（服务端静态定义，非 i18n 键）。
 * 选中态只由 props.language（应答回显值）驱动——点选不本地高亮（AC-11）；
 * 卡组横向滚动、卡片固定宽高（languageItemWidth×dialectItemHeight），不随屏宽均分；
 * 非清单值不产生渲染项（清单外 id 不渲染，屏层校验后请求）。
 * 零网络调用零分区写；只读态整卡降透明度（零状态文案）。
 */
import React from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { useText } from '../../i18n/index';
import { tokens } from '../../theme/tokens';
import { asset } from '../../assets/registry';
import type { LanguageOption } from '../events';

/** 原型几何 / 字号（取值以 theme/values.ts 为唯一出处） */
const L = tokens.ai.layout;
const F = tokens.ai.font;

export interface LanguageCardsProps {
  /** 服务端语言清单（{id,name,icon}；null/空 = 清单未取到，卡组零选项渲染） */
  options: LanguageOption[];
  /** 当前选中语言（回显值驱动；undefined = 未知态无选中卡） */
  language: string | undefined;
  disabled?: boolean;
  /** 点选回调（屏层经 isValidLanguageId 校验清单值后发设置请求，AC-12） */
  onSelect: (language: string) => void;
}

/** 卡头对话气泡图标（原方言卡同款内联 SVG 复刻，stroke 1.8、24×24，色值全令牌） */
function ChatIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Path
        d="M4 5h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1h-9l-5 4v-4H4a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1z"
        stroke={tokens.accent}
        strokeWidth={1.8}
        strokeLinejoin="round"
      />
      <Circle cx="8.5" cy="11" r="0.9" fill={tokens.accent} />
      <Circle cx="12" cy="11" r="0.9" fill={tokens.accent} />
      <Circle cx="15.5" cy="11" r="0.9" fill={tokens.accent} />
    </Svg>
  );
}

/** 卡头说明图标（装饰，原型无动作绑定；accessibilityHidden） */
function InfoIcon(): React.ReactElement {
  return (
    <Svg width={20} height={20} viewBox="0 0 24 24" fill="none">
      <Circle cx="12" cy="12" r="9" stroke={tokens.ai.infoIcon} strokeWidth={1.8} />
      <Path d="M12 11v5" stroke={tokens.ai.infoIcon} strokeWidth={1.8} strokeLinecap="round" />
      <Circle cx="12" cy="7.8" r="0.6" fill={tokens.ai.infoIcon} />
    </Svg>
  );
}

export function LanguageCards({ options, language, disabled = false, onSelect }: LanguageCardsProps): React.ReactElement {
  const t = useText();
  return (
    <View
      style={[styles.card, disabled && styles.cardDisabled]}
      testID="ai-language-cards"
      accessibilityState={{ disabled }}
      pointerEvents={disabled ? 'none' : 'auto'}
    >
      {/* 卡底纵向渐变（原型与三组设置卡同款）；显式 width/height：web 端 svg 不随 absoluteFill 拉伸 */}
      <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
        <Defs>
          <LinearGradient id="ai-language-card" x1="0" y1="0" x2="0" y2="1">
            <Stop offset="0" stopColor={tokens.ai.cardGradient[0]} />
            <Stop offset="1" stopColor={tokens.ai.cardGradient[1]} />
          </LinearGradient>
        </Defs>
        <Rect x="0" y="0" width="100%" height="100%" rx={L.cardRadius} fill="url(#ai-language-card)" />
      </Svg>
      <View style={styles.header}>
        <ChatIcon />
        <Text style={styles.headerTitle}>{t('ai.language')}</Text>
        <Text style={styles.headerSubtitle}>{t('ai.language.sub')}</Text>
        <View style={styles.infoWrap} pointerEvents="none" accessibilityElementsHidden importantForAccessibility="no-hide-descendants">
          <InfoIcon />
        </View>
      </View>
      {/* 卡组横向滚动：卡片固定宽高靠左排列，不随屏宽均分；语言增多时横向滑动可达、不被压缩 */}
      <ScrollView horizontal showsHorizontalScrollIndicator={false} contentContainerStyle={styles.grid}>
        {options.map((option) => {
          const selected = language === option.id;
          return (
            <Pressable
              key={option.id}
              testID={`ai-language-${option.id}`}
              style={[styles.cardItem, selected && styles.cardItemSelected]}
              accessibilityState={{ selected, disabled }}
              accessibilityLabel={option.name}
              disabled={disabled}
              onPress={() => onSelect(option.id)}
            >
              {/* 图标经资源登记表解析（icon = 清单下发的 asset id；缺项占位不白屏） */}
              <Image source={asset(option.icon)} style={styles.cardImage} resizeMode="contain" />
              <Text style={styles.cardText}>{option.name}</Text>
            </Pressable>
          );
        })}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  card: {
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.ai.cardBorder,
    backgroundColor: tokens.ai.dialectCardBg,
    paddingVertical: L.dialectCardPadV,
    paddingHorizontal: L.dialectCardPadX,
    gap: L.dialectCardGap,
  },
  cardDisabled: { opacity: L.readonlyOpacity },
  header: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.sm,
  },
  headerTitle: { color: tokens.text, fontSize: F.dialectHeader, fontWeight: '700' },
  headerSubtitle: {
    color: tokens.subText,
    fontSize: F.dialectSub,
    flex: 1,
  },
  infoWrap: { width: 20, height: 20, alignItems: 'center', justifyContent: 'center' },
  grid: {
    flexDirection: 'row',
    gap: L.dialectGridGap,
  },
  cardItem: {
    width: L.languageItemWidth,
    height: L.dialectItemHeight,
    borderRadius: L.dialectItemRadius,
    borderWidth: 1.5,
    borderColor: tokens.ai.dialectCardBorder,
    backgroundColor: tokens.ai.dialectCardBg,
    alignItems: 'center',
    justifyContent: 'center',
    gap: tokens.space.xs,
    paddingVertical: 6,
  },
  cardItemSelected: {
    borderColor: tokens.accent,
    backgroundColor: tokens.ai.dialectSelectedBg,
    shadowColor: tokens.ai.dialectSelectedGlow,
    shadowOpacity: 0.55,
    shadowRadius: 7,
    shadowOffset: { width: 0, height: 0 },
    elevation: 3,
  },
  cardImage: {
    width: L.dialectImageW,
    height: L.dialectImageH,
    borderRadius: tokens.radius.sm - 2,
  },
  cardText: {
    color: tokens.text,
    fontSize: F.dialectItem,
    fontWeight: '600',
  },
});
