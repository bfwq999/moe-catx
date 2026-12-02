/**
 * 设备切换页（moecat-device，20261117_device-switch-page · F-7 / AC-22~AC-25，IP-7 / IT-6）。
 * 详情屏右上角「切换设备」进入的独立页面（取代原临时选择器弹层）：聚焦 `syncDevicesFromServer`
 * 刷新镜像 → **平铺全部绑定设备**（含当前默认设备，不排除任何一台），每行名称 / ID / 在线状态
 * + **开关**（单选语义：默认项恒开且禁用；拨动非默认项 → `setDefaultDevice` → 成功刷新镜像
 * `isDefault` 重排，失败开关回弹 + 就地提示，AC-23/AC-25）；页首「注册新设备」→
 * `navigateTo('DeviceRegister')`（AC-24）。切换成功后的服务端补推帧承接归 F-6（AC-17/18）。
 * 零色值字面量（tokens）、零文案字面量（t()）、上行只经 device/api.ts（INV-1）。
 */
import React, { useCallback, useRef, useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Switch, Text, View } from 'react-native';
import { useFocusEffect } from '@react-navigation/native';
import Svg, { Defs, LinearGradient, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { navigateTo } from '../nav/index';
import { setDefaultDevice } from './api';
import { confirmDefaultDeviceLocally, syncDevicesFromServer, useDevices } from './store';

export function DeviceSwitchScreen(): React.ReactElement {
  const t = useText();
  const { list } = useDevices();
  const [refreshFailed, setRefreshFailed] = useState(false);
  // 首次刷新未完成前的加载门（屏内本地 UI 态，与详情屏同口径）
  const [loading, setLoading] = useState(true);
  const [busy, setBusy] = useState(false);
  /** 开关切换失败就地提示（AC-25：开关回弹由镜像不变保证——value 受控于镜像 isDefault） */
  const [failMessage, setFailMessage] = useState<string | null>(null);
  /** 聚焦回调里读取最新 busy（避免把每次新闭包放进依赖触发重跑） */
  const busyRef = useRef(false);
  busyRef.current = busy;

  const refresh = useCallback(async (): Promise<boolean> => {
    const ok = await syncDevicesFromServer();
    setRefreshFailed(!ok);
    setLoading(false);
    return ok;
  }, []);

  // 进入 / 返回本页（注册成功 goBack 回来源屏）即重拉服务端真相，列表与开关态即时同步
  useFocusEffect(
    useCallback(() => {
      if (!busyRef.current) {
        setFailMessage(null);
        void refresh();
      }
    }, [refresh]),
  );

  // AC-23：拨动非默认设备开关 → 恰一次 set-default → 成功刷新镜像（isDefault 重排、
  // 开关状态随镜像刷新）；AC-25：失败镜像不变（开关受控回弹）+ 就地提示
  const onToggleDevice = async (deviceId: string): Promise<void> => {
    if (busy) return;
    setBusy(true);
    setFailMessage(null);
    try {
      const result = await setDefaultDevice(deviceId);
      if (result.ok) {
        await refresh();
        // set-default 成功即服务端已提交切换；refresh 的 GET list 可能失败或被 comm 的
        // 120ms 同键合并窗口吃成旧列表，使镜像 currentId 卡在旧设备 → 复位/回放链不触发、
        // 旧设备 online=false 残留致首页仍弹离线。据此成功结果本地兜底确认默认设备
        // （幂等：currentId 已是目标时空操作），确保归属复位 + 在线快照回放一定发生。
        confirmDefaultDeviceLocally(deviceId);
      } else {
        setFailMessage(t('device.switch.fail', { msg: result.message ?? '' }));
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <ScrollView contentContainerStyle={styles.screen} testID="device-switch-screen">
      {loading ? (
        <Text style={styles.centerText} testID="device-switch-loading">
          {t('device.detail.loading')}
        </Text>
      ) : (
        <>
          {refreshFailed ? (
            <Text style={styles.failText} testID="device-switch-refresh-fail">
              {t('device.detail.refresh_fail')}
            </Text>
          ) : null}
          {/* 页首「注册新设备」（AC-24）：2026-11-18 用户反馈改列表上方靠右小按钮（不再满宽），
              复用 device.detail.add 键 */}
          <View style={styles.registerRow}>
            <Pressable
              style={styles.addButton}
              onPress={() => navigateTo('DeviceRegister')}
              testID="device-switch-register"
              accessibilityLabel="device-switch-register"
            >
              <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
                <Defs>
                  <LinearGradient id="device-switch-add-grad" x1="0" y1="0" x2="1" y2="0">
                    <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                    <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
                  </LinearGradient>
                </Defs>
                <Rect x="0" y="0" width="100%" height="100%" fill="url(#device-switch-add-grad)" />
              </Svg>
              <Text style={styles.addText}>{t('device.detail.add')}</Text>
            </Pressable>
          </View>
          {/* AC-22：平铺全部设备（含默认项）——每行名称 / ID / 在线状态 + 开关 */}
          {list.map((device) => (
            <View key={device.id} style={styles.item} testID={`device-switch-item-${device.id}`}>
              <View style={styles.itemBody}>
                <Text style={styles.itemName}>{device.name}</Text>
                <Text style={styles.itemId}>{device.id}</Text>
                <Text
                  style={[
                    styles.itemStatus,
                    device.status === 'online' ? styles.statusOnline : styles.statusOffline,
                  ]}
                >
                  {t(device.status === 'online' ? 'device.status.online' : 'device.status.offline')}
                </Text>
              </View>
              {/* 单选语义开关：默认项恒开且禁用（防「无默认设备」脏态）；非默认项可拨动切换。
                  2026-11-18 用户反馈：开/关轨道同色难辨 → 开=accent 高亮、关=hint 弱化 */}
              <Switch
                value={device.isDefault}
                disabled={device.isDefault || busy}
                trackColor={{ false: tokens.hint, true: tokens.accent }}
                onValueChange={() => {
                  void onToggleDevice(device.id);
                }}
                testID={`device-switch-toggle-${device.id}`}
                accessibilityLabel={`device-switch-toggle-${device.id}`}
              />
            </View>
          ))}
          {failMessage ? (
            <Text style={styles.failText} testID="device-switch-fail">
              {failMessage}
            </Text>
          ) : null}
        </>
      )}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: {
    flex: 1,
    backgroundColor: tokens.bg,
    paddingHorizontal: tokens.space.lg,
    paddingTop: tokens.space.xl,
    gap: tokens.space.md,
    paddingBottom: tokens.space.xl,
  },
  centerText: {
    color: tokens.subText,
    fontSize: tokens.fontSize.body,
    textAlign: 'center',
    marginTop: tokens.space.xl,
  },
  failText: { color: tokens.err, fontSize: tokens.fontSize.caption, textAlign: 'center' },
  // 「注册新设备」靠右小按钮行（2026-11-18 用户反馈：不再满宽，内容自适应 + 小字号）
  registerRow: { flexDirection: 'row', justifyContent: 'flex-end' },
  addButton: {
    borderRadius: tokens.radius.pill,
    paddingVertical: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    alignItems: 'center',
    overflow: 'hidden',
  },
  addText: { color: tokens.text, fontSize: tokens.fontSize.caption, fontWeight: '700' },
  item: {
    flexDirection: 'row',
    alignItems: 'center',
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    backgroundColor: tokens.card,
    padding: tokens.space.md,
    gap: tokens.space.md,
  },
  itemBody: { flex: 1, gap: tokens.space.xs },
  itemName: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  itemId: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  itemStatus: { fontSize: tokens.fontSize.caption },
  statusOnline: { color: tokens.ok },
  statusOffline: { color: tokens.hint },
});
