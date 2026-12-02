/**
 * Pair3 连接中屏（moecat-pairing，20261202_ble-provisioning · F-1/F-2 / AC-1/5/6/11/12）。
 * 四阶段单向推进，仅 wifiOk 事实判成功（进 Pair4）；失败分类文案；取消二次确认 + 断开 BLE。
 * 零色值/零文案字面量。
 */
import React, {useEffect, useState} from 'react';
import {Modal, Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {cancel, status, __getStageEventForTest} from './api';
import type {FailureReason, ProvisionStageEvent} from './types';

const STAGES = ['pair.connect.stage1', 'pair.connect.stage2', 'pair.connect.stage3', 'pair.connect.stage4'] as const;
const FAIL_KEYS: Record<string, 'pair.connect.fail.authFail' | 'pair.connect.fail.noAp' | 'pair.connect.fail.timeout' | 'pair.connect.fail.deviceDisconnected' | 'pair.connect.fail.permissionDenied' | 'pair.connect.fail.noDevice' | 'pair.connect.fail.unknown'> = {
  authFail: 'pair.connect.fail.authFail',
  noAp: 'pair.connect.fail.noAp',
  timeout: 'pair.connect.fail.timeout',
  deviceDisconnected: 'pair.connect.fail.deviceDisconnected',
  permissionDenied: 'pair.connect.fail.permissionDenied',
  noDevice: 'pair.connect.fail.noDevice',
  unknown: 'pair.connect.fail.unknown',
};

export function Pair3Screen(): React.ReactElement {
  const t = useText();
  const [done, setDone] = useState(0);
  const [fail, setFail] = useState<FailureReason | null>(() => {
    const stub = __getStageEventForTest();
    return stub?.stage === 'wifiFail' ? (stub.detail as FailureReason) ?? 'unknown' : null;
  });
  const [confirmVisible, setConfirmVisible] = useState(false);

  useEffect(() => {
    const off = status((e: ProvisionStageEvent) => {
      if (e.stage === 'bleConnected') setDone((v) => Math.max(v, 1));
      if (e.stage === 'credentialSent') setDone((v) => Math.max(v, 2));
      if (e.stage === 'wifiConnecting') setDone((v) => Math.max(v, 3));
      if (e.stage === 'wifiOk') {
        setDone(4);
        navigateTo('Pair4');
      }
      if (e.stage === 'wifiFail') setFail((e.detail as FailureReason) ?? 'unknown');
    });
    return off;
  }, []);

  const onCancel = () => setConfirmVisible(true);
  const onCancelConfirm = async () => {
    setConfirmVisible(false);
    await cancel();
  };

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content}>
      <Text style={styles.title}>{t('pair.connect.title')}</Text>
      <View style={styles.ring}>
        <Text style={styles.ringText}>{done * 25}%</Text>
      </View>
      <Text style={styles.hint}>{t('pair.connect.hint')}</Text>
      {STAGES.map((key, i) => (
        <Text key={key} style={[styles.stage, i < done && styles.stageDone]}>
          {t(key)}
        </Text>
      ))}
      {fail && <Text style={styles.fail}>{t(FAIL_KEYS[fail] ?? 'pair.connect.fail.unknown')}</Text>}
      <Pressable style={styles.btn} onPress={onCancel}>
        <Text style={styles.btnText}>{t('pair.connect.cancel')}</Text>
      </Pressable>
      <Modal visible={confirmVisible} transparent animationType="fade">
        <View style={styles.modal}>
          <Text style={styles.modalText}>{t('pair.connect.cancel_confirm')}</Text>
          <Pressable onPress={onCancelConfirm}><Text style={styles.modalBtn}>{t('pair.connect.cancel')}</Text></Pressable>
        </View>
      </Modal>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg},
  title: {color: tokens.text, fontSize: tokens.fontSize.header},
  ring: {width: 96, height: 96, borderRadius: 48, backgroundColor: tokens.card, alignSelf: 'center', justifyContent: 'center', marginVertical: tokens.space.lg},
  ringText: {color: tokens.accent, fontSize: tokens.fontSize.title, textAlign: 'center'},
  hint: {color: tokens.hint, fontSize: tokens.fontSize.caption, textAlign: 'center'},
  stage: {color: tokens.subText, fontSize: tokens.fontSize.body, marginTop: tokens.space.sm},
  stageDone: {color: tokens.ok},
  fail: {color: tokens.err, fontSize: tokens.fontSize.body, marginTop: tokens.space.md},
  btn: {marginTop: tokens.space.lg, alignItems: 'center'},
  btnText: {color: tokens.warn, fontSize: tokens.fontSize.body},
  modal: {flex: 1, justifyContent: 'center', alignItems: 'center', backgroundColor: tokens.bg},
  modalText: {color: tokens.text, fontSize: tokens.fontSize.body},
  modalBtn: {color: tokens.accent, fontSize: tokens.fontSize.body, marginTop: tokens.space.lg},
});
