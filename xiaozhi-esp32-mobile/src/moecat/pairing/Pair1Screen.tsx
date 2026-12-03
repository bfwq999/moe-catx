/**
 * Pair1 搜索设备屏（moecat-pairing，20261202_ble-provisioning · F-1 / AC-1/2/9/10；
 * 〔20261203_pair-align / AC-17〕按原型 Pair1.dc.html 全量对齐：三态状态标题 + 副文案 +
 * 「发现 N 台设备」分区标题 + 描边重新搜索小按钮（扫描期禁用防重）+ help 按钮 +
 * Animated 双环脉冲 + SVG 设备图 + 设备卡（友好名 / rssi→信号强·弱 / 未绑定 / 独立渐变「连接」按钮）。
 * 协议按标准（内部 Xiaozhi-Blufi 过滤、界面 Moe-Cat X 友好名，CHK-4 豁免不变）。
 * 零色值字面量（tokens）、零文案字面量（useText）、上行只经 pairing/api.ts。
 */
import React, {useEffect, useRef, useState} from 'react';
import {Animated, Easing, Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import Svg, {Circle, Path} from 'react-native-svg';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {connect, scan} from './api';
import {StepIndicator} from './StepIndicator';
import type {BleDeviceItem} from './types';

/** rssi → 信号强/弱映射（-60 以上视为强，U-2 启发式口径） */
function signalKey(rssi: number): 'pair.search.signal_strong' | 'pair.search.signal_weak' {
  return rssi >= -60 ? 'pair.search.signal_strong' : 'pair.search.signal_weak';
}

/** 双环脉冲动画（原型搜索态视觉复刻） */
function PulseRings(): React.ReactElement {
  const a1 = useRef(new Animated.Value(0)).current;
  const a2 = useRef(new Animated.Value(0)).current;
  useEffect(() => {
    const mk = (v: Animated.Value, delay: number) =>
      Animated.loop(
        Animated.sequence([
          Animated.delay(delay),
          Animated.timing(v, {toValue: 1, duration: 1600, easing: Easing.out(Easing.ease), useNativeDriver: false}),
        ]),
      );
    const s1 = mk(a1, 0);
    const s2 = mk(a2, 800);
    s1.start();
    s2.start();
    return () => {
      s1.stop();
      s2.stop();
    };
  }, [a1, a2]);
  const ring = (v: Animated.Value) => ({
    opacity: v.interpolate({inputRange: [0, 1], outputRange: [0.6, 0]}),
    transform: [{scale: v.interpolate({inputRange: [0, 1], outputRange: [1, 2.2]})}],
  });
  return (
    <View style={styles.pulseWrap} testID="pair1-pulse">
      <Animated.View style={[styles.ring, ring(a1)]} />
      <Animated.View style={[styles.ring, ring(a2)]} />
      {/* 中央设备图（SVG 复刻：设备圆盘 + 蓝牙符号） */}
      <Svg width={72} height={72} viewBox="0 0 72 72">
        <Circle cx={36} cy={36} r={34} fill={tokens.card} stroke={tokens.accent} strokeWidth={2} />
        <Path d="M30 24 L46 38 L38 44 L38 28 L46 34 L30 48" fill="none" stroke={tokens.accent} strokeWidth={3} strokeLinecap="round" strokeLinejoin="round" />
      </Svg>
    </View>
  );
}

export function Pair1Screen(): React.ReactElement {
  const t = useText();
  const [devices, setDevices] = useState<BleDeviceItem[]>([]);
  const [scanning, setScanning] = useState(true);
  const [connecting, setConnecting] = useState(false);

  useEffect(() => {
    let alive = true;
    (async () => {
      const found = await scan();
      if (alive) {
        setDevices(found);
        setScanning(false);
      }
    })();
    return () => {
      alive = false;
    };
  }, []);

  // AC-17：扫描期间「重新搜索」禁用防重（先清空旧结果再扫）
  const onRescan = async () => {
    if (scanning) return;
    setScanning(true);
    setDevices([]);
    setDevices(await scan());
    setScanning(false);
  };

  const onConnect = async (id: string) => {
    if (connecting) return; // 重复点按只产生一次连接（AC-2）
    setConnecting(true);
    try {
      await connect(id);
      navigateTo('Pair2');
    } finally {
      setConnecting(false);
    }
  };

  // 状态标题三态（AC-17）：扫描中 / 发现设备 / 空结果
  const statusText = scanning ? t('pair.search.scanning') : devices.length > 0 ? t('pair.search.found_title') : t('pair.search.empty');

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content} testID="pair1-screen">
      <StepIndicator step={1} />
      <PulseRings />
      <Text style={styles.status} testID="pair1-status">{statusText}</Text>
      <Text style={styles.subtitle}>{t('pair.search.subtitle')}</Text>
      {/* 「重新搜索」常驻（AC-17 found 态 + AC-9 空态可点；扫描期禁用防重） */}
      <View style={styles.foundRow}>
        {devices.length > 0 ? (
          <Text style={styles.foundHeader}>{t('pair.search.found_header', {count: devices.length})}</Text>
        ) : (
          <View />
        )}
        <Pressable
          style={[styles.rescanBtn, scanning && styles.rescanDisabled]}
          onPress={onRescan}
          disabled={scanning}
          testID="pair1-rescan"
        >
          <Text style={styles.rescanText}>{t('pair.search.rescan')}</Text>
        </Pressable>
      </View>
      {devices.length > 0 ? (
        <>
          {devices.map((d) => (
            <View key={d.id} style={styles.card}>
              <Svg width={40} height={40} viewBox="0 0 40 40">
                <Circle cx={20} cy={20} r={19} fill={tokens.panel} />
                <Path d="M16 13 L26 21 L21 25 L21 15 L26 19 L16 27" fill="none" stroke={tokens.accent} strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" />
              </Svg>
              <View style={styles.cardMeta}>
                <Text style={styles.cardName}>{d.name}</Text>
                <Text style={styles.cardSub}>
                  {`${t('pair.search.card_bluetooth')} · ${t(signalKey(d.rssi))} · ${d.bound ? '' : t('pair.search.not_bound')}`}
                </Text>
              </View>
              {/* 独立渐变「连接」按钮（整卡不可点，AC-17） */}
              <Pressable
                style={[styles.connectBtn, connecting && styles.rescanDisabled]}
                onPress={() => {
                  void onConnect(d.id);
                }}
                disabled={connecting}
                testID="pair1-connect"
                accessibilityRole="button"
              >
                <Text style={styles.connectText}>{t('pair.search.connect')}</Text>
              </Pressable>
            </View>
          ))}
        </>
      ) : null}
      {/* 底部 help 文字按钮（键已登记、AC-17 要求实际渲染） */}
      <Pressable style={styles.help} testID="pair1-help">
        <Text style={styles.helpText}>{t('pair.search.help')}</Text>
      </Pressable>
      <View style={styles.hints}>
        <Text style={styles.hint}>{t('pair.search.hint1')}</Text>
        <Text style={styles.hint}>{t('pair.search.hint2')}</Text>
        <Text style={styles.hint}>{t('pair.search.hint3')}</Text>
      </View>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg},
  pulseWrap: {alignItems: 'center', justifyContent: 'center', marginVertical: tokens.space.lg, width: 160, height: 160, alignSelf: 'center'},
  ring: {position: 'absolute', width: 120, height: 120, borderRadius: 60, borderWidth: 2, borderColor: tokens.accent},
  status: {color: tokens.text, fontSize: tokens.fontSize.header, fontWeight: '700', textAlign: 'center'},
  subtitle: {color: tokens.subText, fontSize: tokens.fontSize.caption, textAlign: 'center', marginTop: tokens.space.xs},
  foundRow: {flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', marginTop: tokens.space.lg},
  foundHeader: {color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700'},
  rescanBtn: {borderColor: tokens.line, borderWidth: 1, borderRadius: tokens.radius.sm, paddingVertical: tokens.space.xs, paddingHorizontal: tokens.space.sm},
  rescanDisabled: {opacity: 0.4},
  rescanText: {color: tokens.accent, fontSize: tokens.fontSize.caption},
  card: {backgroundColor: tokens.card, borderRadius: tokens.radius.md, padding: tokens.space.md, marginTop: tokens.space.sm, flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm},
  cardMeta: {flex: 1},
  cardName: {color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700'},
  cardSub: {color: tokens.subText, fontSize: tokens.fontSize.caption, marginTop: 2},
  connectBtn: {backgroundColor: tokens.accent, borderRadius: tokens.radius.pill, paddingVertical: tokens.space.xs, paddingHorizontal: tokens.space.md},
  connectText: {color: tokens.bg, fontSize: tokens.fontSize.caption, fontWeight: '700'},
  help: {marginTop: tokens.space.lg, alignItems: 'center', padding: tokens.space.sm},
  helpText: {color: tokens.accent, fontSize: tokens.fontSize.caption},
  hints: {marginTop: tokens.space.md},
  hint: {color: tokens.hint, fontSize: tokens.fontSize.caption, marginTop: tokens.space.xs, textAlign: 'center'},
});
