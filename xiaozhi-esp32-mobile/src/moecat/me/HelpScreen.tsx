/**
 * 帮助与反馈屏（归属 20261102_moecat-me；spec F-4 / AC-7）。
 * 视觉真源 = 原型 Help.dc.html（规格见 specs/specs/moecat-me/specify/xiaozhi-esp32-mobile-ui.md §1.4）。
 * 强制口径：常见问题手风琴 5 条单卡（单开互斥——同原型 s.open 单值，初始 q1 展开；再点已开条收起）；
 * 意见反馈提交 UI-only（DEC-4）：不发上行请求、不真实上传、零分区写、零定时器，
 * 提交 = 本地 sent 态（按钮文案 help.fbSubmit → help.fbSent + 显示注记 help.fbNote；
 * 同原型 if(s.text)——描述为空时点击不做任何事；改描述重置 sent 态，同原型 onText）。
 * 截图上载按钮为纯 UI 占位（点击无操作，DEC-3 同口径）。
 * 零文案字面量（全部走 t()，AC-37）、零色值字面量（全部走 tokens，AC-12）。
 */
import React, { useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';

/** 常见问题 5 条（问题/答案键冻结于 data-model.md §2.4；渲染顺序 = q1..q5） */
const FAQ_ITEMS: Array<{ q: MoeCatTextKey; a: MoeCatTextKey }> = [
  { q: 'help.q1', a: 'help.a1' },
  { q: 'help.q2', a: 'help.a2' },
  { q: 'help.q3', a: 'help.a3' },
  { q: 'help.q4', a: 'help.a4' },
  { q: 'help.q5', a: 'help.a5' },
];

/** 截图上载入口 20×20 线条图标（复刻原型 Help.dc.html：相框 + 光点 + 山形折线；色取 accent） */
function UploadIcon(): React.ReactElement {
  return (
    <Svg width={20} height={20} viewBox="0 0 24 24" fill="none">
      <Rect x={3} y={5} width={18} height={14} rx={2} stroke={tokens.accent} strokeWidth={2} />
      <Circle cx={9} cy={10} r={1.6} stroke={tokens.accent} strokeWidth={2} />
      <Path
        d="M21 16l-5-5-8 8"
        stroke={tokens.accent}
        strokeWidth={2}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </Svg>
  );
}

export function HelpScreen(): React.ReactElement {
  const t = useText();
  // 手风琴单开互斥：open = 当前展开条的问题键（'' = 全收起）；初始 q1 展开同原型
  const [open, setOpen] = useState<string>('help.q1');
  // 反馈表单本地态（UI-only）：desc 驱动提交判空；sent = 提交后就地提示态
  const [desc, setDesc] = useState('');
  const [sent, setSent] = useState(false);

  /** 描述输入：同原型 onText——改文本重置 sent（回到「提交」待发态） */
  const onDescChange = (v: string): void => {
    setDesc(v);
    setSent(false);
  };

  /** 提交（UI-only，DEC-4）：不发上行、不真实上传；同原型 if(s.text)——空描述点击不做任何事 */
  const onSubmit = (): void => {
    if (desc) {
      setSent(true);
    }
  };

  return (
    <View style={styles.container}>
      <ScrollView contentContainerStyle={styles.content}>
        {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50） */}

        {/* 分区一：常见问题（单卡 5 条手风琴；行高约 50，展开态显示答案，单开互斥） */}
        <Text style={styles.sectionTitle}>{t('help.sectionFaq')}</Text>
        <View style={styles.card}>
          {FAQ_ITEMS.map((item, i) => {
            const isOpen = open === item.q;
            return (
              <View key={item.q} style={[styles.faqItem, i < FAQ_ITEMS.length - 1 && styles.rowDivider]}>
                <Pressable
                  style={styles.faqRow}
                  onPress={() => setOpen(isOpen ? '' : item.q)}
                  testID={`me-help-q${i + 1}`}
                  accessibilityLabel={t(item.q)}
                  accessibilityState={{ expanded: isOpen }}
                >
                  <Text style={styles.faqQuestion}>{t(item.q)}</Text>
                  {/* +/− 展开标记（ASCII 符号，非文案） */}
                  <Text style={styles.faqMark}>{isOpen ? '-' : '+'}</Text>
                </Pressable>
                {isOpen ? (
                  <View style={styles.faqAnswerWrap}>
                    <Text style={styles.faqAnswer}>{t(item.a)}</Text>
                  </View>
                ) : null}
              </View>
            );
          })}
        </View>

        {/* 分区二：意见反馈（UI-only 表单：描述文本域 + 截图占位 + 联系方式 + 提交就地提示） */}
        <Text style={styles.sectionTitle}>{t('help.sectionFeedback')}</Text>
        <View style={styles.fbCard}>
          <TextInput
            style={styles.fbDesc}
            placeholder={t('help.fbDescPlaceholder')}
            placeholderTextColor={tokens.hint}
            multiline
            textAlignVertical="top"
            value={desc}
            onChangeText={onDescChange}
            testID="me-help-fb-desc"
            accessibilityLabel={t('help.fbDesc')}
          />
          <View style={styles.fbMidRow}>
            {/* 截图上载入口：纯 UI 占位（点击无操作，不调起相册/相机、不真实上传） */}
            <Pressable
              style={styles.fbUpload}
              onPress={() => undefined}
              testID="me-help-fb-upload"
              accessibilityLabel={t('help.fbUpload')}
            >
              <UploadIcon />
            </Pressable>
            {/* 联系方式（选填）：同原型不挂状态，仅占位呈现 */}
            <TextInput
              style={styles.fbContact}
              placeholder={t('help.fbContact')}
              placeholderTextColor={tokens.hint}
              testID="me-help-fb-contact"
              accessibilityLabel={t('help.fbContact')}
            />
          </View>
          {/* 提交按钮：满宽 48 / pill 圆角 / gradientPrimary 渐变底（SVG 线性渐变，LoginScreen 同款先例） */}
          <Pressable
            style={styles.fbSubmit}
            onPress={onSubmit}
            testID="me-help-fb-submit"
            accessibilityLabel={sent ? t('help.fbSent') : t('help.fbSubmit')}
          >
            <Svg style={styles.fill} pointerEvents="none" viewBox="0 0 342 48" preserveAspectRatio="none">
              <Defs>
                <LinearGradient id="helpSubmitGrad" x1="0" y1="0" x2="1" y2="0">
                  <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                  <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
                </LinearGradient>
              </Defs>
              <Rect x={0} y={0} width={342} height={48} rx={24} fill="url(#helpSubmitGrad)" />
            </Svg>
            <Text style={styles.fbSubmitText}>{sent ? t('help.fbSent') : t('help.fbSubmit')}</Text>
          </Pressable>
        </View>
        {/* 就地注记：仅提交后显示（12px hint） */}
        {sent ? <Text style={styles.fbNote}>{t('help.fbNote')}</Text> : null}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  // 屏容器（底色 tokens.bg，内容 ScrollView；内容边距对齐原型 left/right 16）
  container: { flex: 1, backgroundColor: tokens.bg },
  content: { paddingHorizontal: tokens.space.lg, paddingTop: tokens.space.xl, paddingBottom: tokens.space.xl },
  // 分区标题（小字 tokens.subText，对齐原型 padding 0 6）
  sectionTitle: {
    color: tokens.subText,
    fontSize: 13,
    fontWeight: '500',
    paddingHorizontal: tokens.space.xs,
    marginTop: tokens.space.sm,
  },
  // FAQ 单卡容器（底色 card、描边 line、圆角 radius.lg=20 对齐原型）
  card: {
    borderRadius: tokens.radius.lg,
    backgroundColor: tokens.card,
    borderWidth: 1,
    borderColor: tokens.line,
    overflow: 'hidden',
    marginTop: tokens.space.sm,
  },
  rowDivider: { borderBottomWidth: 1, borderBottomColor: tokens.line },
  // FAQ 条目（问题行高约 50；间距对齐原型 padding 0 16）
  faqItem: { overflow: 'hidden' },
  faqRow: {
    minHeight: 50,
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    paddingVertical: tokens.space.xs,
  },
  faqQuestion: { flex: 1, color: tokens.text, fontSize: 14, fontWeight: '600' },
  // 右侧 +/− 展开标记（16px tokens.subText）
  faqMark: { color: tokens.subText, fontSize: 16, fontWeight: '600' },
  // 展开态答案（13px tokens.subText，行高对齐原型 1.6；下留白对齐原型 14）
  faqAnswerWrap: { paddingHorizontal: tokens.space.lg, paddingBottom: 14 },
  faqAnswer: { color: tokens.subText, fontSize: 13, lineHeight: 21 },
  // 反馈卡（圆角 20 / padding 12 / 纵向 gap 10 对齐原型）
  fbCard: {
    borderRadius: tokens.radius.lg,
    backgroundColor: tokens.card,
    borderWidth: 1,
    borderColor: tokens.line,
    padding: tokens.space.md,
    gap: 10,
    marginTop: tokens.space.sm,
  },
  // 描述文本域（高约 78 / 圆角 md / 底色 bg / 描边 line；字号 14 对齐原型）
  fbDesc: {
    height: 78,
    borderRadius: tokens.radius.md,
    backgroundColor: tokens.bg,
    borderWidth: 1,
    borderColor: tokens.line,
    paddingHorizontal: tokens.space.md,
    paddingVertical: 10,
    fontSize: 14,
    color: tokens.text,
  },
  // 中排：截图按钮 + 联系方式（gap 8 对齐原型）
  fbMidRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  // 截图上载占位按钮（44×44 / 圆角 md / accent 虚线描边）
  fbUpload: {
    width: 44,
    height: 44,
    borderRadius: tokens.radius.md,
    borderWidth: 1,
    borderStyle: 'dashed',
    borderColor: tokens.accent,
    alignItems: 'center',
    justifyContent: 'center',
  },
  // 联系方式（选填）单行输入（高 44，同文本域底色描边）
  fbContact: {
    flex: 1,
    height: 44,
    borderRadius: tokens.radius.md,
    backgroundColor: tokens.bg,
    borderWidth: 1,
    borderColor: tokens.line,
    paddingHorizontal: tokens.space.md,
    fontSize: 14,
    color: tokens.text,
  },
  // 提交按钮（48 高 / pill 圆角；渐变底铺满裁剪，文字居中）
  fbSubmit: {
    height: 48,
    borderRadius: tokens.radius.pill,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
  },
  // 渐变底铺满层（LoginScreen 渐变按钮同款手法）
  fill: { position: 'absolute', top: 0, left: 0, right: 0, bottom: 0 },
  fbSubmitText: { color: tokens.text, fontSize: 16, fontWeight: '700' },
  // 就地注记（12px tokens.hint，行高对齐原型 1.6）
  fbNote: {
    color: tokens.hint,
    fontSize: 12,
    lineHeight: 19,
    paddingHorizontal: tokens.space.xs,
    marginTop: tokens.space.xs,
  },
});
