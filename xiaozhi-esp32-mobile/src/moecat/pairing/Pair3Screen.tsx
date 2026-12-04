/**
 * Pair3 连接中屏（moecat-pairing，20261202_ble-provisioning · F-1/F-2 / AC-1/5/6/11/12；
 * 〔20261203_pair-align / AC-19〕按原型 Pair3.dc.html 全量对齐：SVG 渐变进度环
 * （strokeDashoffset 随阶段百分比）+ 中央大百分比 + 阶段行编号徽章三态
 * （完成 = 渐变对勾 / 进行中 = 紫圈数字 + 「进行中…」/ 待做 = 暗圈数字）+
 * 失败红条 + 「返回 Pair2」重填入口（回链 AC-13 不复用旧连接）。
 * 四阶段单向推进、仅 wifiOk 事实判成功进 Pair4（AC-5/AC-6 语义不变）；取消二次确认 + 断开 BLE。
 * 零色值/零文案字面量。
 */
import React, {useEffect, useState} from 'react';
import {Modal, Pressable, ScrollView, StyleSheet, Text, View} from 'react-native';
import Svg, {Circle, Defs, LinearGradient, Path, Stop} from 'react-native-svg';
import {tokens} from '../theme/tokens';
import {useText} from '../i18n/index';
import {navigateTo} from '../nav/index';
import {cancel, status, __getStageEventForTest} from './api';
import {StepIndicator} from './StepIndicator';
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

const R = 52;
const CIRC = 2 * Math.PI * R;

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
  // AC-19：失败红条旁「返回 Pair2」重填（会话仍存续，重提交经 configure 走新连接，AC-13）
  const onBack = () => navigateTo('Pair2');

  const percent = done * 25;

  return (
    <ScrollView style={styles.root} contentContainerStyle={styles.content} testID="pair3-screen">
      <StepIndicator step={3} />
      {/* SVG 渐变进度环（AC-19）：dashoffset 随百分比 + 中央大百分比 */}
      <View style={styles.ringWrap} testID="pair3-ring">
        <Svg width={140} height={140} viewBox="0 0 140 140">
          <Defs>
            <LinearGradient id="pair3-ring-grad" x1="0" y1="0" x2="1" y2="1">
              <Stop offset="0" stopColor={tokens.accent} />
              <Stop offset="1" stopColor={tokens.ok} />
            </LinearGradient>
          </Defs>
          <Circle cx={70} cy={70} r={R} fill="none" stroke={tokens.panel} strokeWidth={10} />
          <Circle
            cx={70}
            cy={70}
            r={R}
            fill="none"
            stroke="url(#pair3-ring-grad)"
            strokeWidth={10}
            strokeLinecap="round"
            strokeDasharray={CIRC}
            strokeDashoffset={CIRC * (1 - percent / 100)}
            transform="rotate(-90 70 70)"
            testID="pair3-ring-arc"
          />
        </Svg>
        <View style={styles.ringCenter}>
          <Text style={styles.ringText}>{percent}%</Text>
        </View>
      </View>
      <Text style={styles.hint}>{t('pair.connect.hint')}</Text>
      {/* 四阶段行：编号徽章三态（完成渐变✓ / 进行中紫圈+进行中… / 待做暗圈数字）+ 阶段文本 */}
      {STAGES.map((key, i) => {
        const isDone = i < done;
        const isDoing = i === done && !fail;
        return (
          <View key={key} style={styles.stageRow} testID={`pair3-stage-${i + 1}`}>
            {isDone ? (
              <View style={styles.badgeDone}>
                <Svg width={12} height={12} viewBox="0 0 12 12">
                  <Path d="M2 6.5 L5 9 L10 3" fill="none" stroke={tokens.bg} strokeWidth={2} strokeLinecap="round" />
                </Svg>
              </View>
            ) : (
              <View style={[styles.badgeNum, isDoing ? styles.badgeDoing : styles.badgeTodo]}>
                <Text style={[styles.badgeNumText, isDoing ? styles.badgeNumDoing : styles.badgeNumTodo]}>{i + 1}</Text>
              </View>
            )}
            <Text style={[styles.stageText, isDone && styles.stageDone]}>{t(key)}</Text>
            {isDoing ? <Text style={styles.doingNote}>{t('pair.connect.stage_doing')}</Text> : null}
          </View>
        );
      })}
      {fail ? (
        <View style={styles.failBox} testID="pair3-fail">
          <Text style={styles.fail}>{t(FAIL_KEYS[fail] ?? 'pair.connect.fail.unknown')}</Text>
          <Pressable style={styles.backBtn} onPress={onBack} testID="pair3-back">
            <Text style={styles.backText}>{t('pair.connect.back')}</Text>
          </Pressable>
        </View>
      ) : null}
      <Pressable style={styles.btn} onPress={onCancel} testID="pair3-cancel">
        <Text style={styles.btnText}>{t('pair.connect.cancel')}</Text>
      </Pressable>
      <Modal visible={confirmVisible} transparent animationType="fade">
        <View style={styles.modal}>
          <View style={styles.modalCard}>
            <Text style={styles.modalText}>{t('pair.connect.cancel_confirm')}</Text>
            <Pressable onPress={onCancelConfirm} testID="pair3-cancel-ok">
              <Text style={styles.modalBtn}>{t('pair.connect.cancel')}</Text>
            </Pressable>
          </View>
        </View>
      </Modal>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  root: {flex: 1, backgroundColor: tokens.bg},
  content: {padding: tokens.space.lg},
  ringWrap: {alignSelf: 'center', marginVertical: tokens.space.lg, width: 140, height: 140},
  ringCenter: {...StyleSheet.absoluteFill, alignItems: 'center', justifyContent: 'center'},
  ringText: {color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '900'},
  hint: {color: tokens.hint, fontSize: tokens.fontSize.caption, textAlign: 'center', marginBottom: tokens.space.md},
  stageRow: {flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm, marginTop: tokens.space.sm},
  badgeDone: {width: 22, height: 22, borderRadius: 11, backgroundColor: tokens.ok, alignItems: 'center', justifyContent: 'center'},
  badgeNum: {width: 22, height: 22, borderRadius: 11, alignItems: 'center', justifyContent: 'center', borderWidth: 1.5},
  badgeDoing: {borderColor: tokens.accent, backgroundColor: tokens.card},
  badgeTodo: {borderColor: tokens.line, backgroundColor: tokens.panel},
  badgeNumText: {fontSize: tokens.fontSize.caption},
  badgeNumDoing: {color: tokens.accent, fontWeight: '700'},
  badgeNumTodo: {color: tokens.hint},
  stageText: {color: tokens.subText, fontSize: tokens.fontSize.body, flex: 1},
  stageDone: {color: tokens.ok},
  doingNote: {color: tokens.accent, fontSize: tokens.fontSize.caption},
  failBox: {backgroundColor: tokens.panel, borderColor: tokens.err, borderWidth: 1, borderRadius: tokens.radius.sm, padding: tokens.space.sm, marginTop: tokens.space.md, gap: tokens.space.xs},
  fail: {color: tokens.err, fontSize: tokens.fontSize.body},
  backBtn: {alignSelf: 'flex-start', paddingVertical: tokens.space.xs},
  backText: {color: tokens.accent, fontSize: tokens.fontSize.caption, fontWeight: '700'},
  btn: {marginTop: tokens.space.lg, alignItems: 'center', padding: tokens.space.sm},
  btnText: {color: tokens.warn, fontSize: tokens.fontSize.body},
  modal: {flex: 1, justifyContent: 'center', alignItems: 'center', backgroundColor: tokens.panel},
  modalCard: {backgroundColor: tokens.card, borderRadius: tokens.radius.md, padding: tokens.space.lg},
  modalText: {color: tokens.text, fontSize: tokens.fontSize.body},
  modalBtn: {color: tokens.accent, fontSize: tokens.fontSize.body, marginTop: tokens.space.lg},
});
