/**
 * MoeCatTabBar：4 主入口自绘底部导航（ui.md §1.2；AC-1/AC-5/INV-5）。
 * 视觉取值一律来自主题令牌（零色值字面量，AC-12）；图标与渐变经 react-native-svg（DEC-2 定稿）承载。
 * 可见性判定（ui.md §1.1）：聚焦栈根（index === 0）且该屏 kind==='main' 才渲染，否则 null（一处判定覆盖全部子页，AC-4）。
 */
import React from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';
import Svg, { Defs, LinearGradient, Path, Stop } from 'react-native-svg';
import { StackActions } from '@react-navigation/native';
import type { BottomTabBarProps } from '@react-navigation/bottom-tabs';
import { tokens } from '../theme/tokens';
import { MAIN_TABS, findScreen } from './registry';
import type { MoeCatScreenId } from './registry';

/** 4 个导航图标（26×26，viewBox 0 0 24 24，fill=none 描边式，ui.md §1.2；AI/睡眠/我的 path 为近似形状，⑥ UAT 对照原型校准） */
const ICON_PATHS: Record<string, string> = {
  home: 'M4 11l8-7 8 7v8.5a1.5 1.5 0 0 1-1.5 1.5H15v-6H9v6H5.5A1.5 1.5 0 0 1 4 19.5z',
  ai: 'M12 3a8 8 0 0 1 8 8 8 8 0 0 1-8 8H5.5a1.5 1.5 0 0 1-1.06-2.56L6 14.9A8 8 0 0 1 12 3z',
  sleep: 'M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11z',
  me: 'M12 12a4 4 0 1 0 0-8 4 4 0 0 0 0 8zm-7 8a7 7 0 0 1 14 0',
};

function TabIcon({ path, color, focused }: { path: string; color: string; focused: boolean }): React.ReactElement {
  return (
    <Svg width={26} height={26} viewBox="0 0 24 24" fill="none">
      <Path d={path} stroke={color} strokeWidth={focused ? 1.9 : 1.8} strokeLinecap="round" strokeLinejoin="round" />
    </Svg>
  );
}

export function MoeCatTabBar({ state, navigation }: BottomTabBarProps): React.ReactElement | null {
  // 可见性：聚焦栈根且该屏 kind==='main'（栈内子页进入即隐藏，AC-4）；栈态未挂载时（冷启动首帧）默认可见
  const focusedRoute = state.routes[state.index];
  const stackState = focusedRoute.state as { index?: number; routes?: Array<{ name: string }> } | undefined;
  if (stackState) {
    const stackIndex = stackState.index ?? 0;
    const focusedScreenName = stackState.routes?.[stackIndex]?.name;
    const focusedDef = focusedScreenName ? findScreen(focusedScreenName) : undefined;
    if (stackIndex !== 0 || focusedDef?.kind !== 'main') {
      return null;
    }
  }

  // AC-11：视觉取值在**渲染期**从令牌取值表读取（改取值即整屏变；模块加载期固化会使换值失效）
  const barStyle = {
    position: 'absolute' as const,
    left: 12,
    right: 12,
    bottom: 10,
    height: 76,
    borderRadius: 28,
    // 不透明实色（2026-11-07 用户纠偏「底部导航不要背景透明」）
    // 取导航专用 nav.bg 而非共享 panel，避免连带改其它 10+ 处分层容器
    backgroundColor: tokens.nav.bg,
    borderColor: tokens.line,
    borderWidth: 1,
    flexDirection: 'row' as const,
    alignItems: 'center' as const,
  };

  return (
    <View style={barStyle}>
      {MAIN_TABS.map((entry, index) => {
        const selected = state.index === index;
        const color = selected ? tokens.accent : tokens.subText;
        const routeKey = state.routes[index]?.key;
        return (
          <Pressable
            key={entry.tab}
            style={styles.item}
            accessibilityState={{ selected }}
            accessibilityLabel={`底部导航-${entry.label}`}
            onPress={() => {
              const event = navigation.emit({
                type: 'tabPress',
                target: routeKey,
                canPreventDefault: true,
              });
              if (!event.defaultPrevented) {
                if (selected) {
                  // 彻底隔离②：已聚焦的 Tab 再次点击 → 复位该 Tab 栈（如「我的」栈弹出 DeviceRegister 回到 Me 主屏），
                  // 不再残留注册页、也不触发进入首页式自动跳转。
                  // 实现修复（20261113 基线修复轮）：复位栈顶用 StackActions.popToTop（栈级动作）——
                  // @react-navigation/routers 7.6.5 的 CommonActions 无 popToTop 成员
                  // （CommonActions 仅 goBack/navigate/reset/setParams/replaceParams/preload），
                  // 旧写法在运行时抛 TypeError；POP_TO_TOP 由聚焦栈的 StackRouter 兜底消费。
                  navigation.dispatch(StackActions.popToTop());
                } else {
                  navigation.navigate(entry.tab);
                }
              }
            }}
          >
            <TabIcon path={ICON_PATHS[entry.tab]} color={color} focused={selected} />
            <Text style={[styles.label, { color }, selected && styles.labelSelected]}>{entry.label}</Text>
            {selected && (
              <View style={styles.indicatorTrack}>
                <Svg width={22} height={3} viewBox="0 0 22 3">
                  <Defs>
                    <LinearGradient id="gradientNav" x1="0" y1="0" x2="22" y2="0">
                      <Stop offset="0" stopColor={tokens.gradientNav[0]} />
                      <Stop offset="1" stopColor={tokens.gradientNav[1]} />
                    </LinearGradient>
                  </Defs>
                  <Path d="M0 1.5H22" stroke="url(#gradientNav)" strokeWidth={3} strokeLinecap="round" />
                </Svg>
              </View>
            )}
          </Pressable>
        );
      })}
    </View>
  );
}

const styles = StyleSheet.create({
  item: { flex: 1, alignItems: 'center', justifyContent: 'center', gap: 2 },
  label: { fontSize: 12, fontWeight: '500' },
  labelSelected: { fontWeight: '700' },
  indicatorTrack: { position: 'absolute', bottom: 10 },
});

export type { MoeCatScreenId };
