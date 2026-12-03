/**
 * Pair4 配网完成屏（moecat-pairing，20261202_ble-provisioning · F-1/F-3 / AC-1/7/14/16；
 * 〔20261203_pair-align / AC-20〕按原型 Pair4.dc.html 全量对齐：设备图 + 绿色对勾角标（SVG 复刻）+
 * 三枚信息胶囊横排 + Wi-Fi 名取配网会话真实 SSID（api.currentSsid，DM-CHA-03）零硬编码。
 * 固件版本/电量取不到显示「—」占位（CHK-3 豁免不变）；「开始使用」关闭配网会话并进入
 * DeviceRegister（绑定沿用 moecat-device 服务端注册，AC-14 豁免不变）。
 * 零色值/零文案字面量。
 */
import React from 'react';
import {Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import Svg, {Circle, Path, Rect} from 'react-native-svg';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {close, currentSsid} from './api';

export function Pair4Screen(): React.ReactElement {
  const t = useText();
  const noValue = t('pair.done.noValue');
  const wifi = currentSsid() ?? noValue; // AC-20：会话真实 SSID，未提交时回落「—」占位

  const onStart = async () => {
    await close();
    navigateTo('DeviceRegister');
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content} testID="pair4-screen">
      {/* 设备图 + 绿色对勾角标（AC-20，SVG 复刻原型成功图） */}
      <View style={styles.heroWrap}>
        <Svg width={120} height={120} viewBox="0 0 120 120">
          <Rect x={28} y={18} width={64} height={84} rx={14} fill={tokens.card} stroke={tokens.line} strokeWidth={2} />
          <Circle cx={60} cy={42} r={12} fill={tokens.panel} />
          <Path d="M56 36 L66 44 L61 48 L61 38 L66 42 L56 50" fill="none" stroke={tokens.accent} strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" />
          <Rect x={44} y={62} width={32} height={6} rx={3} fill={tokens.panel} />
          <Rect x={44} y={74} width={22} height={6} rx={3} fill={tokens.panel} />
        </Svg>
        <View style={styles.checkBadge}>
          <Svg width={18} height={18} viewBox="0 0 18 18">
            <Path d="M4 9.5 L8 13 L14 5" fill="none" stroke={tokens.bg} strokeWidth={2.5} strokeLinecap="round" />
          </Svg>
        </View>
      </View>
      <Text style={styles.title}>{t('pair.done.title')}</Text>
      <Text style={styles.subtitle}>{t('pair.done.subtitle')}</Text>
      {/* 三枚信息胶囊横排（AC-20） */}
      <View style={styles.capsules}>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.wifi')} · ${wifi}`}</Text></View>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.firmware')} · ${noValue}`}</Text></View>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.battery')} · ${noValue}`}</Text></View>
      </View>
      <Pressable style={styles.btn} onPress={onStart} testID="pair4-start">
        <Text style={styles.btnText}>{t('pair.done.start')}</Text>
      </Pressable>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg, alignItems: 'center'},
  heroWrap: {marginVertical: tokens.space.lg},
  checkBadge: {
    position: 'absolute',
    right: 6,
    bottom: 6,
    width: 28,
    height: 28,
    borderRadius: 14,
    backgroundColor: tokens.ok,
    alignItems: 'center',
    justifyContent: 'center',
    borderWidth: 2,
    borderColor: tokens.bg,
  },
  title: {color: tokens.text, fontSize: tokens.fontSize.header, fontWeight: '900'},
  subtitle: {color: tokens.subText, fontSize: tokens.fontSize.body, textAlign: 'center', marginVertical: tokens.space.md},
  capsules: {width: '100%', flexDirection: 'row', flexWrap: 'wrap', justifyContent: 'center', gap: tokens.space.xs, marginTop: tokens.space.lg},
  capsule: {backgroundColor: tokens.card, borderRadius: tokens.radius.pill, paddingVertical: tokens.space.xs, paddingHorizontal: tokens.space.sm},
  capText: {color: tokens.text, fontSize: tokens.fontSize.caption},
  btn: {backgroundColor: tokens.accent, borderRadius: tokens.radius.pill, padding: tokens.space.sm, marginTop: tokens.space.xl, alignItems: 'center', width: '100%'},
  btnText: {color: tokens.bg, fontSize: tokens.fontSize.body, fontWeight: '700'},
});
