/**
 * Home shared visuals (owner 20261102_moecat-home, ui.md section 3; 2026-11-07 按原型重做追加).
 * Replicates the prototype's inline SVGs (Main.dc.html / Offline.dc.html) per the LoginScreen
 * precedent (复刻原型内联 SVG，真图资产交付后经资源登记表替换). All colors from tokens.home.*
 * (zero literals, AC-12); gradients carried by react-native-svg (DEC-2).
 */
import React from 'react';
import { StyleSheet } from 'react-native';
import Svg, { Circle, Defs, Ellipse, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import type { GradientValue } from '../theme/tokens';

/** Absolute-fill gradient backdrop for a rounded card (prototype 卡片渐变底). `testId` doubles as the gradient id — keep it unique per instance. */
export function CardGradient({
  colors,
  radius,
  horizontal = false,
  testId,
}: {
  colors: GradientValue;
  radius: number;
  horizontal?: boolean;
  testId: string;
}): React.ReactElement {
  const id = `home-grad-${testId}`;
  return (
    <Svg style={StyleSheet.absoluteFill} testID={testId}>
      <Defs>
        <LinearGradient id={id} x1="0" y1="0" x2={horizontal ? '1' : '0'} y2={horizontal ? '0' : '1'}>
          <Stop offset="0" stopColor={colors[0]} />
          <Stop offset="1" stopColor={colors[1]} />
        </LinearGradient>
      </Defs>
      <Rect x={0} y={0} width="100%" height="100%" rx={radius} fill={`url(#${id})`} />
    </Svg>
  );
}

/** 爪印（原型标题旁内联 SVG：ellipse + 4 圆，fill tokens.home.paw） */
export function PawIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill={tokens.home.paw}>
      <Ellipse cx={12} cy={16} rx={5} ry={4} />
      <Circle cx={5.5} cy={10} r={2.2} />
      <Circle cx={9.5} cy={6.5} r={2.2} />
      <Circle cx={14.5} cy={6.5} r={2.2} />
      <Circle cx={18.5} cy={10} r={2.2} />
    </Svg>
  );
}

/** 爱心（问候区 / 心情卡，fill 由调用方给 home 组取值键色） */
export function HeartIcon({ color, size = 18 }: { color: string; size?: number }): React.ReactElement {
  return (
    <Svg width={size} height={size} viewBox="0 0 24 24" fill={color}>
      <Path d="M12 20s-7.5-4.6-7.5-10A4.3 4.3 0 0 1 12 7.4 4.3 4.3 0 0 1 19.5 10c0 5.4-7.5 10-7.5 10z" />
    </Svg>
  );
}

/** 加号（添加设备入口，stroke 白） */
export function PlusIcon({ size = 18 }: { size?: number }): React.ReactElement {
  return (
    <Svg width={size} height={size} viewBox="0 0 24 24" fill="none">
      <Path d="M12 5v14M5 12h14" stroke={tokens.home.titleText} strokeWidth={2.2} strokeLinecap="round" />
    </Svg>
  );
}

/** 右箭头（添加设备大卡尾随箭头） */
export function ChevronIcon({ color }: { color: string }): React.ReactElement {
  return (
    <Svg width={18} height={18} viewBox="0 0 24 24" fill="none">
      <Path d="M9 5l7 7-7 7" stroke={color} strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" />
    </Svg>
  );
}

/** Wi-Fi 图标两态（点亮 / 断连弱化），stroke 由调用方给色 */
export function WifiIcon({ on, color, size = 18 }: { on: boolean; color: string; size?: number }): React.ReactElement {
  return (
    <Svg width={size} height={size} viewBox="0 0 24 24" fill="none">
      {on ? (
        <>
          <Path d="M2.5 9a15 15 0 0 1 19 0" stroke={color} strokeWidth={2.2} strokeLinecap="round" />
          <Path d="M6 12.6a10 10 0 0 1 12 0" stroke={color} strokeWidth={2.2} strokeLinecap="round" />
          <Path d="M9.4 16a5 5 0 0 1 5.2 0" stroke={color} strokeWidth={2.2} strokeLinecap="round" />
          <Circle cx={12} cy={19.4} r={1} fill={color} />
        </>
      ) : (
        <>
          <Path d="M2.5 9a15 15 0 0 1 6-3.3" stroke={color} strokeWidth={2} strokeLinecap="round" />
          <Path d="M13.5 5.6A15 15 0 0 1 21.5 9" stroke={color} strokeWidth={2} strokeLinecap="round" />
          <Path d="M6 12.6a10 10 0 0 1 4-1.8" stroke={color} strokeWidth={2} strokeLinecap="round" />
          <Path d="M15.5 11.3A10 10 0 0 1 18 12.6" stroke={color} strokeWidth={2} strokeLinecap="round" />
          <Path d="M9.4 16a5 5 0 0 1 5.2 0" stroke={color} strokeWidth={2} strokeLinecap="round" />
          <Circle cx={12} cy={19.4} r={1} fill={color} />
          <Path d="M3 3l18 18" stroke={color} strokeWidth={2} strokeLinecap="round" />
        </>
      )}
    </Svg>
  );
}

/** 电池图形（原型胶囊内 22×11：描边壳 + 渐变内芯按电量取宽；low 档换警示填充） */
export function BatteryGraphic({ pct, low }: { pct: number | undefined; low: boolean }): React.ReactElement {
  const fill = low ? tokens.home.lowBatteryFill : `url(#home-batt-fill)`;
  const innerWidth = pct === undefined ? 0 : Math.max(0, Math.min(100, pct) / 100) * 15;
  return (
    <Svg width={23} height={12} viewBox="0 0 24 12">
      <Defs>
        <LinearGradient id="home-batt-fill" x1="0" y1="0" x2="1" y2="0">
          <Stop offset="0" stopColor={tokens.home.batteryFill[0]} />
          <Stop offset="1" stopColor={tokens.home.batteryFill[1]} />
        </LinearGradient>
      </Defs>
      <Rect x={0.75} y={0.75} width={19.5} height={10.5} rx={3} stroke={tokens.home.batteryStroke} strokeWidth={1.5} fill="none" />
      <Rect x={21.4} y={3.5} width={1.6} height={5} rx={0.8} fill={tokens.home.batteryStroke} />
      {pct !== undefined && <Rect x={2.5} y={2.5} width={innerWidth} height={7} rx={1.2} fill={fill} />}
    </Svg>
  );
}

/** 低电量警示卡图标（原型 Offline.dc.html 橙色电池） */
export function LowBatteryIcon(): React.ReactElement {
  return (
    <Svg width={30} height={30} viewBox="0 0 24 24" fill="none">
      <Rect x={2.5} y={7} width={17} height={10} rx={2} stroke={tokens.home.lowIconStroke} strokeWidth={2} strokeLinecap="round" />
      <Path d="M21.5 10.5v3" stroke={tokens.home.lowIconStroke} strokeWidth={2} strokeLinecap="round" />
      <Rect x={5} y={9.5} width={3} height={5} rx={0.6} fill={tokens.home.lowBatteryFill} />
    </Svg>
  );
}

/** 设备管理入口图标（手机轮廓，20261107_moecat-device 首页卡；色取 home 组） */
export function DeviceIcon({ color, size = 22 }: { color: string; size?: number }): React.ReactElement {
  return (
    <Svg width={size} height={size} viewBox="0 0 24 24" fill="none">
      <Rect x={7} y={2.5} width={10} height={19} rx={2.5} stroke={color} strokeWidth={1.8} strokeLinejoin="round" />
      <Path d="M10.5 18.5h3" stroke={color} strokeWidth={1.8} strokeLinecap="round" />
    </Svg>
  );
}
