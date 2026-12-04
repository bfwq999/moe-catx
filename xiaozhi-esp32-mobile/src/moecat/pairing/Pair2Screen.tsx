/**
 * Pair2 连接 Wi-Fi 屏（moecat-pairing，20261202_ble-provisioning · F-1 / AC-1/3；
 * 〔20261203_pair-align / AC-18〕按原型 Pair2.dc.html 全量对齐：Wi-Fi 发光图标盘 + 主/副标题 +
 * SSID 选择按钮形态（图标 + 值 + 2.4GHz 绿徽章 + 箭头，点按展开手填输入与设备扫描列表可选）+
 * 密码眼睛 SVG 显隐 + 完整双频告警条容器 + 渐变下一步；SSID 含 5G 关键词阻断提交（仅 2.4GHz 校验，U-1）。
 * 无「记住网络」选项（2026-12-02 用户裁定豁免不变）；凭据经 api.configure 加密下发（INV-3）。
 * 零色值/零文案字面量。
 */
import React, {useEffect, useState} from 'react';
import {Pressable, ScrollView, StyleSheet, Text, TextInput, View} from 'react-native';
import Svg, {Circle, Defs, LinearGradient, Path, Rect, Stop} from 'react-native-svg';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {configure, scanWifi} from './api';
import {StepIndicator} from './StepIndicator';

/** Wi-Fi 弧线图标（SVG 复刻原型发光圆盘） */
function WifiIcon({size = 22, color = tokens.accent}: {size?: number; color?: string}): React.ReactElement {
  return (
    <Svg width={size} height={size} viewBox="0 0 24 24">
      <Path d="M2 8.5a15 15 0 0 1 20 0M5 12a10.5 10.5 0 0 1 14 0M8.2 15.5a6 6 0 0 1 7.6 0" fill="none" stroke={color} strokeWidth={2} strokeLinecap="round" />
      <Circle cx={12} cy={19} r={1.6} fill={color} />
    </Svg>
  );
}

export function Pair2Screen(): React.ReactElement {
  const t = useText();
  const [ssid, setSsid] = useState('');
  const [password, setPassword] = useState('');
  const [secure, setSecure] = useState(true);
  const [busy, setBusy] = useState(false);
  const [ssidOpen, setSsidOpen] = useState(false);
  const [wifiList, setWifiList] = useState<string[]>([]);

  // 展开 SSID 选择区时拉设备侧扫描列表（无结果时仅手填，U-3）
  useEffect(() => {
    if (!ssidOpen) return;
    let alive = true;
    void scanWifi().then((list) => {
      if (alive) setWifiList(list);
    });
    return () => {
      alive = false;
    };
  }, [ssidOpen]);

  // 仅 2.4GHz 校验（AC-18 / U-1 启发式）：SSID 含 5G 关键词阻断提交
  const fiveG = /5\s*G/i.test(ssid);
  const valid = ssid.trim().length > 0 && password.length > 0 && !fiveG;

  const onNext = async () => {
    if (!valid || busy) return;
    setBusy(true);
    await configure(ssid.trim(), password);
    setBusy(false);
    navigateTo('Pair3');
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content} testID="pair2-screen">
      <StepIndicator step={2} />
      {/* Wi-Fi 图标发光圆盘 + 主/副标题（AC-18） */}
      <View style={styles.heroWrap}>
        <View style={styles.heroDisc}>
          <WifiIcon size={30} />
        </View>
      </View>
      <Text style={styles.title} testID="pair2-title">{t('pair.wifi.title')}</Text>
      <Text style={styles.subtitle}>{t('pair.wifi.subtitle')}</Text>
      {/* SSID 选择按钮形态（AC-18）：图标 + 值 + 2.4GHz 绿徽章 + 箭头，点按展开 */}
      <Pressable style={styles.ssidRow} onPress={() => setSsidOpen((v) => !v)} testID="pair2-ssid-row" accessibilityRole="button">
        <WifiIcon size={18} />
        <Text style={[styles.ssidValue, !ssid && styles.ssidPlaceholder]}>
          {ssid || t('pair.wifi.ssid')}
        </Text>
        <View style={styles.badge}>
          <Text style={styles.badgeText}>{t('pair.wifi.badge_24g')}</Text>
        </View>
        <Text style={styles.arrow}>{ssidOpen ? '▾' : '›'}</Text>
      </Pressable>
      {/* 展开区：手填输入 + 设备扫描 Wi-Fi 列表可选 */}
      {ssidOpen ? (
        <View style={styles.ssidPanel} testID="pair2-ssid-panel">
          <TextInput
            style={styles.input}
            value={ssid}
            onChangeText={setSsid}
            testID="pair2-ssid"
            placeholder={t('pair.wifi.ssid')}
            placeholderTextColor={tokens.hint}
          />
          {wifiList.map((w) => (
            <Pressable key={w} style={styles.wifiItem} onPress={() => {
              setSsid(w);
              setSsidOpen(false);
            }} testID={`pair2-wifi-${w}`}>
              <WifiIcon size={16} color={tokens.subText} />
              <Text style={styles.wifiItemText}>{w}</Text>
            </Pressable>
          ))}
        </View>
      ) : null}
      {/* 密码 + 眼睛 SVG 显隐（显隐不改写实际值） */}
      <View style={styles.pwdRow}>
        <TextInput
          style={styles.input}
          value={password}
          onChangeText={setPassword}
          secureTextEntry={secure}
          testID="pair2-pwd"
          placeholder={t('pair.wifi.password_placeholder')}
          placeholderTextColor={tokens.hint}
        />
        <Pressable onPress={() => setSecure((v) => !v)} accessibilityLabel={t('pair.wifi.eye')} testID="pair2-eye">
          <Svg width={20} height={20} viewBox="0 0 24 24">
            <Path d="M2 12s3.5-6 10-6 10 6 10 6-3.5 6-10 6-10-6-10-6z" fill="none" stroke={tokens.accent} strokeWidth={2} />
            <Circle cx={12} cy={12} r={2.6} fill={secure ? 'none' : tokens.accent} stroke={tokens.accent} strokeWidth={2} />
          </Svg>
        </Pressable>
      </View>
      {/* 完整双频告警条（AC-18：warn 底描边容器 + 含双频合一后半句完整文案） */}
      <View style={styles.bandBox} testID="pair2-band">
        <Text style={styles.bandText}>{t('pair.wifi.band_hint_full')}</Text>
      </View>
      {/* 渐变下一步（三色渐变复刻；5G SSID 或字段空时禁用） */}
      <Pressable style={[styles.btn, (!valid || busy) && styles.btnDisabled]} disabled={!valid || busy} onPress={onNext} testID="pair2-next">
        <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
          <Defs>
            <LinearGradient id="pair2-btn-grad" x1="0" y1="0" x2="1" y2="0">
              <Stop offset="0" stopColor={tokens.accent} />
              <Stop offset="1" stopColor={tokens.ok} />
            </LinearGradient>
          </Defs>
          <Rect x="0" y="0" width="100%" height="100%" fill="url(#pair2-btn-grad)" rx={20} />
        </Svg>
        <Text style={styles.btnText}>{t('pair.wifi.next')}</Text>
      </Pressable>
      {fiveG ? <Text style={styles.fiveGTip} testID="pair2-5g-tip">{t('pair.wifi.band_hint')}</Text> : null}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg},
  heroWrap: {alignItems: 'center', marginTop: tokens.space.md},
  heroDisc: {width: 72, height: 72, borderRadius: 36, backgroundColor: tokens.card, borderColor: tokens.accent, borderWidth: 1, alignItems: 'center', justifyContent: 'center'},
  title: {color: tokens.text, fontSize: tokens.fontSize.header, fontWeight: '700', textAlign: 'center', marginTop: tokens.space.md},
  subtitle: {color: tokens.subText, fontSize: tokens.fontSize.caption, textAlign: 'center', marginTop: tokens.space.xs, marginBottom: tokens.space.lg},
  ssidRow: {backgroundColor: tokens.card, borderRadius: tokens.radius.sm, padding: tokens.space.sm, flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm},
  ssidValue: {flex: 1, color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700'},
  ssidPlaceholder: {color: tokens.hint, fontWeight: '400'},
  badge: {backgroundColor: tokens.panel, borderRadius: tokens.radius.pill, paddingHorizontal: tokens.space.xs, paddingVertical: 2},
  badgeText: {color: tokens.ok, fontSize: tokens.fontSize.caption},
  arrow: {color: tokens.subText, fontSize: tokens.fontSize.body},
  ssidPanel: {backgroundColor: tokens.card, borderRadius: tokens.radius.sm, marginTop: tokens.space.xs, padding: tokens.space.sm, gap: tokens.space.xs},
  input: {backgroundColor: tokens.bg, borderRadius: tokens.radius.sm, color: tokens.text, padding: tokens.space.sm, borderWidth: 1, borderColor: tokens.line},
  wifiItem: {flexDirection: 'row', alignItems: 'center', gap: tokens.space.xs, paddingVertical: tokens.space.xs},
  wifiItemText: {color: tokens.text, fontSize: tokens.fontSize.caption},
  pwdRow: {marginTop: tokens.space.md, flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm},
  bandBox: {backgroundColor: tokens.panel, borderColor: tokens.warn, borderWidth: 1, borderRadius: tokens.radius.sm, padding: tokens.space.sm, marginTop: tokens.space.md},
  bandText: {color: tokens.warn, fontSize: tokens.fontSize.caption},
  btn: {borderRadius: tokens.radius.pill, padding: tokens.space.sm, alignItems: 'center', marginTop: tokens.space.lg, overflow: 'hidden'},
  btnDisabled: {backgroundColor: tokens.line},
  btnText: {color: tokens.bg, fontSize: tokens.fontSize.body, fontWeight: '700'},
  fiveGTip: {color: tokens.warn, fontSize: tokens.fontSize.caption, textAlign: 'center', marginTop: tokens.space.xs},
});
