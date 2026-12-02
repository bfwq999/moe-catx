/**
 * 设备注册屏（moecat-device，20261107_device_manage · F-2 / AC-2~AC-5；
 * 20261108_device-rebind · F-5 / AC-15/AC-16 跨账号重绑确认）。
 * 〔20261121_ai-settings-relocate 改写（CHK-9 联动裁定）〕表单精简为**仅两个必填输入框**
 * （名称 / ID）+ 注册按钮——原「唤醒词选择行」（20261118_wakenet-switch）与「角色选择行」
 * （20261117_device-switch-page）删除，角色/唤醒词设置入口统一迁至 AI 页签（moecat-ai
 * F-11/F-12）；bind 提交不再携带 wake_word、成功流不再追加角色绑定调用，调用序列简化为
 * bind → set-default（AC-4）。原角色草稿随迁链（空串键起点 / prevIdRef / useFocusEffect
 * 回显）随角色行删除。
 * 非空校验（AC-3，trim 后判定、零网络）→ `bindDevice` 成功**追加** `setDefaultDevice`
 * （DEC-8，AC-4）→ 服务端真相刷新镜像（isDefault 重排）→ **返回来源屏**（DEC-13 /
 * AC-20：注册前台账为空 → 设备详情屏，否则 goBack）；bind 失败就地提示服务端 message、
 * 不追加 set-default、镜像不变（AC-5）。跨账号占用（code=DEVICE_BOUND_BY_OTHER）→ 弹
 * 临时重绑确认框（AC-15）；确认携 force:true 重发 bind 并走同一成功流（AC-16），取消零
 * 请求停留注册屏。
 * 零色值字面量（tokens）、零文案字面量（t()）、上行只经 device/api.ts（INV-1）。
 */
import React, { useRef, useState } from 'react';
import { Modal, Pressable, ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import Svg, { Defs, LinearGradient, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { goBack, navigateTo } from '../nav/index';
import { bindDevice, setDefaultDevice } from './api';
import type { DeviceApiResult } from './api';
import type { DeviceRecord } from './store';
import { getDevices, syncDevicesFromServer } from './store';

/** 跨账号占用机器码（服务端 S-1 抢绑语义；机制层统一响应体 code 原样透传） */
const REBIND_CODE = 'DEVICE_BOUND_BY_OTHER';

export function DeviceRegisterScreen(): React.ReactElement {
  const t = useText();
  const [name, setName] = useState('');
  const [deviceId, setDeviceId] = useState('');
  const [error, setError] = useState<string | null>(null);
  const [submitting, setSubmitting] = useState(false);
  const [rebindVisible, setRebindVisible] = useState(false);
  const [rebindBusy, setRebindBusy] = useState(false);
  /** 提交前快照「注册前台账是否为空」（AC-20 首次注册跳详情判据） */
  const firstRegisterRef = useRef(false);

  /** bind 成功后的既有成功流（首次绑定与确认重绑共用，DEC-8 / AC-4）；
   *  20261121（AC-20 / DEC-13）：调用序列简化为 bind → set-default → 刷新镜像 →
   *  返回来源屏；注册前台账为空（首次注册）→ 设备详情屏。 */
  const onBindSuccess = async (record: DeviceRecord): Promise<void> => {
    await setDefaultDevice(record.id);
    // 镜像按服务端真相刷新（isDefault 重排）；刷新失败不阻断跳转——来源屏聚焦会再刷
    await syncDevicesFromServer();
    if (firstRegisterRef.current) {
      navigateTo('DeviceDetail'); // 首次注册 → 详情屏（AC-20）
    } else {
      goBack(); // 返回来源屏（从切换页进 → 回切换页；从详情页进 → 回详情页）
    }
  };

  /** 统一处理 bind 结果：跨账号占用弹确认框，其余失败就地提示，成功走成功流 */
  const handleBindResult = async (result: DeviceApiResult<DeviceRecord>): Promise<void> => {
    if (!result.ok || !result.data) {
      if (result.code === REBIND_CODE) {
        setError(null);
        setRebindVisible(true); // AC-15：不追加 set-default、镜像不变
        return;
      }
      setError(t('device.register.fail', { msg: result.message ?? '' })); // AC-5
      return;
    }
    await onBindSuccess(result.data);
  };

  const onSubmit = async (): Promise<void> => {
    if (submitting || rebindVisible || rebindBusy) return;
    // AC-3：任一字段 trim 后为空 → 不调接口、就地提示
    if (!name.trim() || !deviceId.trim()) {
      setError(t('device.register.empty'));
      return;
    }
    setSubmitting(true);
    setError(null);
    firstRegisterRef.current = getDevices().list.length === 0; // AC-20 首次注册快照
    try {
      await handleBindResult(await bindDevice(deviceId.trim(), name.trim()));
    } finally {
      setSubmitting(false);
    }
  };

  /** AC-16 确认：关弹层 → 携 force:true 重发 bind → 成功走既有成功流 */
  const onConfirmRebind = async (): Promise<void> => {
    if (rebindBusy) return;
    setRebindVisible(false);
    setRebindBusy(true);
    setError(null);
    try {
      await handleBindResult(await bindDevice(deviceId.trim(), name.trim(), true));
    } finally {
      setRebindBusy(false);
    }
  };

  /** AC-16 取消：关弹层、停留注册屏、零请求 */
  const onCancelRebind = (): void => {
    setRebindVisible(false);
  };

  const busy = submitting || rebindVisible || rebindBusy;

  return (
    <ScrollView contentContainerStyle={styles.screen} keyboardShouldPersistTaps="handled">
      {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50） */}
      <View style={styles.form}>
        <Text style={styles.label}>{t('device.register.name')}</Text>
        <TextInput
          style={styles.input}
          value={name}
          onChangeText={setName}
          placeholder={t('device.register.name_placeholder')}
          placeholderTextColor={tokens.hint}
          testID="device-register-name"
          accessibilityLabel="device-register-name"
        />
        <Text style={styles.label}>{t('device.register.id')}</Text>
        <TextInput
          style={styles.input}
          value={deviceId}
          onChangeText={setDeviceId}
          placeholder={t('device.register.id_placeholder')}
          placeholderTextColor={tokens.hint}
          autoCapitalize="none"
          autoCorrect={false}
          testID="device-register-id"
          accessibilityLabel="device-register-id"
        />
        {error ? (
          <Text style={styles.error} testID="device-register-error">
            {error}
          </Text>
        ) : null}
        <Pressable
          style={[styles.submit, busy && styles.submitDisabled]}
          onPress={onSubmit}
          disabled={busy}
          testID="device-register-submit"
          accessibilityLabel="device-register-submit"
        >
          <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
            <Defs>
              <LinearGradient id="device-register-submit-grad" x1="0" y1="0" x2="1" y2="0">
                <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
              </LinearGradient>
            </Defs>
            <Rect x="0" y="0" width="100%" height="100%" fill="url(#device-register-submit-grad)" />
          </Svg>
          <Text style={styles.submitText}>{t('device.register.submit')}</Text>
        </Pressable>
      </View>

      {/* AC-15/AC-16：跨账号重绑确认弹层（临时态，不新增分区、不持久化选中态） */}
      {rebindVisible ? (
        <Modal
          visible
          transparent
          animationType="fade"
          onRequestClose={onCancelRebind}
        >
          <View style={styles.modalMask}>
            <View style={styles.modalCard} testID="device-register-rebind-confirm">
              <Text style={styles.modalTitle} testID="device-register-rebind-title">
                {t('device.register.rebind_title')}
              </Text>
              <Text style={styles.modalMessage} testID="device-register-rebind-message">
                {t('device.register.rebind_message')}
              </Text>
              <View style={styles.modalActions}>
                <Pressable
                  style={[styles.modalButton, styles.modalCancel]}
                  onPress={onCancelRebind}
                  testID="device-register-rebind-cancel"
                  accessibilityLabel="device-register-rebind-cancel"
                >
                  <Text style={styles.modalCancelText}>{t('device.register.rebind_cancel')}</Text>
                </Pressable>
                <Pressable
                  style={[styles.modalButton, styles.modalConfirm]}
                  onPress={onConfirmRebind}
                  disabled={rebindBusy}
                  testID="device-register-rebind-ok"
                  accessibilityLabel="device-register-rebind-ok"
                >
                  <Text style={styles.modalConfirmText}>{t('device.register.rebind_ok')}</Text>
                </Pressable>
              </View>
            </View>
          </View>
        </Modal>
      ) : null}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: {
    flex: 1,
    backgroundColor: tokens.bg,
    paddingHorizontal: tokens.space.lg,
    paddingTop: tokens.space.xl,
    gap: tokens.space.lg,
  },
  form: {
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.lg,
    padding: tokens.space.lg,
    gap: tokens.space.sm,
  },
  label: { color: tokens.text, fontSize: tokens.fontSize.body },
  input: {
    backgroundColor: tokens.panel,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.md,
    paddingHorizontal: tokens.space.md,
    color: tokens.text,
    fontSize: tokens.fontSize.body,
  },
  error: { color: tokens.err, fontSize: tokens.fontSize.caption },
  submit: {
    marginTop: tokens.space.md,
    borderRadius: tokens.radius.pill,
    paddingVertical: tokens.space.md,
    alignItems: 'center',
    overflow: 'hidden',
  },
  submitDisabled: { opacity: 0.6 },
  submitText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  modalMask: {
    flex: 1,
    backgroundColor: tokens.panel,
    alignItems: 'center',
    justifyContent: 'center',
    padding: tokens.space.lg,
  },
  modalCard: {
    width: '100%',
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.lg,
    padding: tokens.space.lg,
    gap: tokens.space.md,
  },
  modalTitle: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  modalMessage: { color: tokens.subText, fontSize: tokens.fontSize.body },
  modalActions: { flexDirection: 'row', justifyContent: 'flex-end', gap: tokens.space.sm },
  modalButton: {
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    alignItems: 'center',
  },
  modalCancel: { borderColor: tokens.line, borderWidth: 1 },
  modalCancelText: { color: tokens.subText, fontSize: tokens.fontSize.body },
  modalConfirm: { backgroundColor: tokens.panel },
  modalConfirmText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
});
