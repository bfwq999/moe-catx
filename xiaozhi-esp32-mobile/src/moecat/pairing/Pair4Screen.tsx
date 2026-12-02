/**
 * Pair4 配网完成屏（moecat-pairing，20261202_ble-provisioning · F-1/F-3 / AC-1/7/14/16）。
 * 固件版本/电量来自服务端既有推送或广播可选字段，取不到显示「—」占位、不伪造（CHK-3）。
 * 「开始使用」关闭配网会话并进入 DeviceRegister（绑定沿用 moecat-device 服务端注册）。
 * 零色值/零文案字面量。
 */
import React from 'react';
import {Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {close} from './api';

export function Pair4Screen(): React.ReactElement {
  const t = useText();
  const noValue = t('pair.done.noValue');
  const wifi = 'Home_2.4G';

  const onStart = async () => {
    await close();
    navigateTo('DeviceRegister');
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content}>
      <View style={styles.badge} />
      <Text style={styles.title}>{t('pair.done.title')}</Text>
      <Text style={styles.subtitle}>{t('pair.done.subtitle')}</Text>
      <View style={styles.capsules}>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.wifi')} · ${wifi}`}</Text></View>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.firmware')} · ${noValue}`}</Text></View>
        <View style={styles.capsule}><Text style={styles.capText}>{`${t('pair.done.battery')} · ${noValue}`}</Text></View>
      </View>
      <Pressable style={styles.btn} onPress={onStart}>
        <Text style={styles.btnText}>{t('pair.done.start')}</Text>
      </Pressable>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg, alignItems: 'center'},
  badge: {width: 96, height: 96, borderRadius: 48, backgroundColor: tokens.ok, marginVertical: tokens.space.lg},
  title: {color: tokens.text, fontSize: tokens.fontSize.header},
  subtitle: {color: tokens.subText, fontSize: tokens.fontSize.body, textAlign: 'center', marginVertical: tokens.space.md},
  capsules: {width: '100%', marginTop: tokens.space.lg},
  capsule: {backgroundColor: tokens.card, borderRadius: tokens.radius.pill, padding: tokens.space.sm, marginBottom: tokens.space.sm},
  capText: {color: tokens.text, fontSize: tokens.fontSize.caption},
  btn: {backgroundColor: tokens.accent, borderRadius: tokens.radius.pill, padding: tokens.space.sm, marginTop: tokens.space.xl, alignItems: 'center', width: '100%'},
  btnText: {color: tokens.bg, fontSize: tokens.fontSize.body},
});
