/**
 * Pair2 连接 Wi-Fi 屏（moecat-pairing，20261202_ble-provisioning · F-1 / AC-1/3）。
 * 无「记住网络」选项（2026-12-02 用户裁定）；密码显隐不改写实际值；凭据经 api.configure 加密下发。
 * 零色值/零文案字面量。
 */
import React, {useState} from 'react';
import {Pressable, ScrollView, StyleSheet, Text, TextInput, View} from 'react-native';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {configure} from './api';

export function Pair2Screen(): React.ReactElement {
  const t = useText();
  const [ssid, setSsid] = useState('');
  const [password, setPassword] = useState('');
  const [secure, setSecure] = useState(true);
  const [busy, setBusy] = useState(false);

  const valid = ssid.trim().length > 0 && password.length > 0;

  const onNext = async () => {
    if (!valid || busy) return;
    setBusy(true);
    await configure(ssid, password);
    setBusy(false);
    navigateTo('Pair3');
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content}>
      <Text style={styles.title}>{t('pair.wifi.title')}</Text>
      <View style={styles.row}>
        <Text style={styles.label}>{t('pair.wifi.ssid')}</Text>
        <TextInput style={styles.input} value={ssid} onChangeText={setSsid} testID="pair2-ssid" />
      </View>
      <View style={styles.row}>
        <Text style={styles.label}>{t('pair.wifi.password')}</Text>
        <TextInput style={styles.input} value={password} onChangeText={setPassword} secureTextEntry={secure} testID="pair2-pwd" placeholder={t('pair.wifi.password_placeholder')} placeholderTextColor={tokens.hint} />
        <Pressable onPress={() => setSecure((v) => !v)} accessibilityLabel={t('pair.wifi.eye')}>
          <Text style={styles.eye}>{t('pair.wifi.eye')}</Text>
        </Pressable>
      </View>
      <Text style={styles.hint}>{t('pair.wifi.band_hint')}</Text>
      <Pressable style={[styles.btn, !valid && styles.btnDisabled]} disabled={!valid || busy} onPress={onNext}>
        <Text style={styles.btnText}>{t('pair.wifi.next')}</Text>
      </Pressable>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg},
  title: {color: tokens.text, fontSize: tokens.fontSize.header, marginBottom: tokens.space.lg},
  row: {marginBottom: tokens.space.md},
  label: {color: tokens.subText, fontSize: tokens.fontSize.caption, marginBottom: tokens.space.xs},
  input: {backgroundColor: tokens.card, borderRadius: tokens.radius.sm, color: tokens.text, padding: tokens.space.sm},
  eye: {color: tokens.accent, fontSize: tokens.fontSize.caption, marginTop: tokens.space.xs},
  hint: {color: tokens.warn, fontSize: tokens.fontSize.caption, marginVertical: tokens.space.md},
  btn: {backgroundColor: tokens.accent, borderRadius: tokens.radius.pill, padding: tokens.space.sm, alignItems: 'center'},
  btnDisabled: {backgroundColor: tokens.line},
  btnText: {color: tokens.bg, fontSize: tokens.fontSize.body},
});
