/**
 * 框架层统一头部外壳（owner 20261110_moecat-header；ui.md §1.3.1 / §8 MC-2，AC-50~AC-54）。
 * 由 MoeCatApp 的 makeTabStack() 仅对注册项 header !== 'none' 的屏统一包装（DEC-19）；
 * header === 'none' 的 5 屏完全不经过本外壳、不生成任何外壳节点（CHK-26/27 用户裁定）。
 * 头部标题只经 t()/useText() 按 titleKey 取得（零文案字面量，AC-51）；返回唯一入口
 * goBack()（仅 title-back 屏呈现返回按钮）；Android 硬件返回仍由 registerAndroidBackHandler()
 * 独立处理（AC-33 零变更）。外壳统一取一次安全区上边距（MC-2）。
 */
import React from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import Svg, { Path } from 'react-native-svg';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { goBack } from './index';
import type { ComponentType } from 'react';
import type { MoeCatScreenDef } from './registry';

/** 统一外壳：头部（标题 + 可选返回）+ 内容区；navigation/route props 由包装层原样透传给屏组件 */
export function ScreenShell({
  def,
  children,
}: {
  def: MoeCatScreenDef;
  children: React.ReactNode;
}): React.ReactElement {
  const t = useText();
  const insets = useSafeAreaInsets();
  return (
    <View style={styles.shell} testID="nav-shell">
      <View style={[styles.header, { paddingTop: insets.top }]} testID="nav-shell-header">
        {def.header === 'title-back' ? (
          <Pressable
            style={styles.back}
            onPress={goBack}
            testID="nav-shell-back"
            hitSlop={8}
            accessibilityRole="button"
            accessibilityLabel={t('nav.back.a11y')}
          >
            <Svg width={tokens.backBtn.icon} height={tokens.backBtn.icon} viewBox="0 0 24 24" fill="none">
              <Path d="M15 5l-7 7 7 7" stroke={tokens.text} strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" />
            </Svg>
          </Pressable>
        ) : null}
        {def.titleKey ? <Text style={styles.title}>{t(def.titleKey)}</Text> : null}
      </View>
      <View style={styles.content}>{children}</View>
    </View>
  );
}

/** 导航装配处统一包装：仅 header !== 'none' 的屏被包（判定只看注册项显式声明，DEC-20） */
export function withScreenShell(
  def: MoeCatScreenDef,
  Screen: ComponentType<any>,
): ComponentType<any> {
  const Wrapped = (props: any): React.ReactElement => (
    <ScreenShell def={def}>
      <Screen {...props} />
    </ScreenShell>
  );
  Wrapped.displayName = `ScreenShell(${def.id})`;
  return Wrapped;
}

const styles = StyleSheet.create({
  shell: { flex: 1, backgroundColor: tokens.bg },
  header: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.md,
    paddingHorizontal: tokens.space.lg,
    paddingBottom: tokens.space.sm,
  },
  back: {
    width: tokens.backBtn.size,
    height: tokens.backBtn.size,
    borderRadius: tokens.backBtn.radius,
    backgroundColor: tokens.backBtn.bg,
    borderWidth: 1,
    borderColor: tokens.backBtn.border,
    alignItems: 'center',
    justifyContent: 'center',
  },
  title: { color: tokens.text, fontSize: tokens.fontSize.header, fontWeight: '700' },
  content: { flex: 1 },
});
