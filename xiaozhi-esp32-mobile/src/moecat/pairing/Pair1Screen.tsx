/**
 * Pair1 搜索设备屏（moecat-pairing，20261202_ble-provisioning · F-1 / AC-1/2/9/10）。
 * 界面按原型（脉冲动画/设备卡/重新搜索/步骤说明），协议按标准（内部 Xiaozhi-Blufi 过滤、界面 Moe-Cat X）。
 * 零色值字面量（tokens）、零文案字面量（useText）、上行只经 pairing/api.ts。
 */
import React, {useEffect, useState} from 'react';
import {Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {connect, scan} from './api';
import type {BleDeviceItem} from './types';

export function Pair1Screen(): React.ReactElement {
  const t = useText();
  const [devices, setDevices] = useState<BleDeviceItem[]>([]);
  const [scanning, setScanning] = useState(true);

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

  const onRescan = async () => {
    setScanning(true);
    setDevices(await scan());
    setScanning(false);
  };

  const onConnect = async (id: string) => {
    await connect(id);
    navigateTo('Pair2');
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content}>
      <View style={styles.pulse} testID="pair1-pulse" />
      <Text style={styles.status}>{scanning ? t('pair.search.scanning') : t('pair.search.title')}</Text>
      { devices.length === 0 ? (
        <Text style={styles.empty}>{t('pair.search.empty')}</Text>
      ) : (
        devices.map((d) => (
          <Pressable key={d.id} style={styles.card} onPress={() => onConnect(d.id)}>
            <Text style={styles.cardName}>{d.name}</Text>
            <Text style={styles.cardSub}>{t('pair.search.found')}</Text>
          </Pressable>
        ))
      )}
      <Pressable style={styles.btn} onPress={onRescan}>
        <Text style={styles.btnText}>{t('pair.search.rescan')}</Text>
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
  pulse: {width: 80, height: 80, borderRadius: 40, backgroundColor: tokens.accent, alignSelf: 'center', marginVertical: tokens.space.lg},
  status: {color: tokens.text, fontSize: tokens.fontSize.body, textAlign: 'center'},
  empty: {color: tokens.hint, fontSize: tokens.fontSize.caption, textAlign: 'center', marginTop: tokens.space.md},
  card: {backgroundColor: tokens.card, borderRadius: tokens.radius.md, padding: tokens.space.md, marginTop: tokens.space.sm},
  cardName: {color: tokens.text, fontSize: tokens.fontSize.body},
  cardSub: {color: tokens.subText, fontSize: tokens.fontSize.caption},
  btn: {backgroundColor: tokens.accent, borderRadius: tokens.radius.pill, padding: tokens.space.sm, marginTop: tokens.space.md, alignItems: 'center'},
  btnText: {color: tokens.bg, fontSize: tokens.fontSize.body},
  hints: {marginTop: tokens.space.lg},
  hint: {color: tokens.hint, fontSize: tokens.fontSize.caption, marginTop: tokens.space.xs},
});
