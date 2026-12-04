/**
 * 设备详情屏（moecat-device，20261107_device_manage · F-3/F-4 / AC-6~AC-11；
 * 20261117_device-switch-page 改版：「切换设备」挪页面右上角小按钮 → 跳转设备切换页
 * （F-7），「编辑设备」改跳转编辑设备页（F-8）——原切换选择器弹层与编辑弹层均移除。
 * 〔20261119_inline-edit 改版（F-CHA-05 / F-9）〕「编辑设备」按钮废止、F-8 编辑页注销；
 * 「角色」行由独立卡挪进信息卡、紧随唤醒词行（AC-32）。
 * 〔20261121_ai-settings-relocate（CHK-9 按推荐裁定）〕编辑入口统一迁至 AI 页签：
 * **仅名称行行尾保留一枚行级编辑图标**（AC-7 改写）——点击输入弹层（trim 非空校验）→
 * `updateDevice` 仅携 name，修改立即保存（AC-33）；**唤醒词 / 角色行无编辑入口**
 * （保留只读展示）——设置归 AI 页签（moecat-ai F-11/F-12），原唤醒词清单弹层与
 * 角色选择跳转随编辑图标删除（AC-34/AC-35 废止）。
 * 单项保存成功后 `syncDevicesFromServer` 刷新镜像即显新值；失败就地提示、镜像不变；
 * 取消路径零请求。
 * 进入/聚焦时 `syncDevicesFromServer` 刷新镜像（AC-6），**只渲染 isDefault 项的信息卡**、
 * 不渲染常驻设备列表（设备列表归 F-7 切换页）；「解绑设备」二次确认弹层 → `unbindDevice`
 * （AC-9，解绑唯一设备按 F-1 回注册屏）；「硬件规格卡」只读消费机制层 `device` 实时状态
 * 分区 model/board/version/mac（AC-11，无字段显示未知态；本组件对该分区写入数为 0）。
 * 空态兜底注册按钮保留（2026-11-14 报告：防 F-1 一次性守卫后空态无入口被卡）。
 * 零色值字面量（tokens）、零文案字面量（t()）、上行只经 device/api.ts（INV-1）。
 * 〔20261202_device-info-align（F-10 / AC-42~AC-48）〕按原型 DeviceInfo 补齐四块展示：
 * 设备卡（头像 asset 登记 + 名称 + 在线徽标 + 电量进度条/百分比 + 充电状态文本——仅状态词、
 * 无容量，CHK-5 用户纠偏）；OTA 卡（当前版本/说明/提示，无升级按钮——App 侧无版本查询 /
 * 触发接口，CHK-3）；信息卡七行（名称/蓝牙名称/Wi-Fi 网络/设备型号/固件版本/设备 ID/
 * 开发者模式→DevMode 占位屏），后接既有唤醒词/角色/状态行（AC-47 零回退）；
 * 蓝牙名称/Wi-Fi 网络无数据源 → 未知态、不写死演示值（CHK-2）；无恢复出厂按钮（AC-46）。
 */
import React, { useCallback, useEffect, useRef, useState } from 'react';
import { Image, Modal, Pressable, ScrollView, StyleSheet, Text, TextInput, View } from 'react-native';
import { useFocusEffect } from '@react-navigation/native';
import Svg, { Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { useStore } from '../store/MoeCatStoreProvider';
import { navigateTo } from '../nav/index';
import { asset } from '../assets/registry';
import {
  factoryResetDevice,
  getDeviceFirmware,
  triggerDeviceUpgrade,
  unbindDevice,
  updateDevice,
  type DeviceFirmwareInfo,
} from './api';
import { getDefaultDevice, syncDevicesFromServer, useDevices } from './store';
// 20261115_xiaozhi-role 旁路登记：信息卡「角色」行（当前角色 id 读 service 真相
// defaultDevice.roleId + role 清单取角色名；单向依赖 role 域）；
// 〔20261121〕角色编辑入口迁 AI 页签，本屏仅保留只读展示（navigateToRoleSelect 已无调用）
import { listRoles } from '../screens/role/api';

/** 机制层 `device` 实时状态分区里的硬件字段（CHK-5：随连接上报、WS 推送写入；本组件只读） */
interface HardwareFields {
  model?: unknown;
  board?: unknown;
  version?: unknown;
  mac?: unknown;
  // 20261202_device-info-align（F-10/AC-42）：设备卡实时状态字段（同分区既有字段，只读）
  online?: unknown;
  battery?: unknown;
  charging?: unknown;
  // 20261202 第二轮：ota 推送帧落点（机制层写入，页面只读）
  upgrade?: {
    kind?: unknown;
    status?: unknown;
    stage?: unknown;
    progress?: unknown;
    reason?: unknown;
    ts?: unknown;
  };
}

function hardwareText(value: unknown): string | null {
  return typeof value === 'string' && value.length > 0 ? value : null;
}

/** 电量钳制（AC-42）：仅接受 0-100 数值，其余（含字符串/NaN/越界）→ null 未知态 */
function clampBattery(value: unknown): number | null {
  if (typeof value !== 'number' || Number.isNaN(value) || value < 0 || value > 100) return null;
  return value;
}

/** 行级编辑图标（F-9 / AC-32）：SVG 铅笔形，取色 accent；命中区由外层 Pressable 扩展 */
function EditIcon(): React.ReactElement {
  return (
    <Svg width={16} height={16} viewBox="0 0 24 24">
      <Path
        d="M3 17.25V21h3.75L17.81 9.94l-3.75-3.75L3 17.25zM20.71 7.04a1 1 0 0 0 0-1.41l-2.34-2.34a1 1 0 0 0-1.41 0l-1.83 1.83 3.75 3.75 1.83-1.83z"
        fill={tokens.accent}
      />
    </Svg>
  );
}

export function DeviceDetailScreen(): React.ReactElement {
  const t = useText();
  const { list } = useDevices();
  // 当前设备：优先默认设备；台账有设备但无默认（旧缓存未刷新 / 解绑默认后服务端顺延失败等异常态）
  // 回退列表首项——与首页「list.find(currentId) ?? list[0]」口径对齐，保证「无设备」样式只在台账
  // 真为空时出现（2026-11-14 用户报告：首页列得出 qemu、详情却显示「暂无设备」的判据不一致）
  const defaultDevice = getDefaultDevice() ?? list[0] ?? null;
  const hardware = useStore<HardwareFields>('device');
  const [refreshFailed, setRefreshFailed] = useState(false);
  // 首次刷新未完成前的加载门（本地 UI 态；镜像分区不再携带 loaded 标识——2026-11-08 用户裁定，
  // 真相同步为每次挂载主动拉取，加载/空态判定由此本地门承担）
  const [loading, setLoading] = useState(true);
  const [unbindVisible, setUnbindVisible] = useState(false);
  const [busy, setBusy] = useState(false);
  /** 空镜像回注册屏的一次性守卫（防同一次空态重复压栈） */
  const dispatchedEmpty = useRef(false);
  // 〔20261202 第二轮〕维护交互本地态：版本比对 / 升级进行态 / 就地反馈 / 恢复出厂确认
  const [firmware, setFirmware] = useState<DeviceFirmwareInfo | null>(null);
  const [upgrading, setUpgrading] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);
  const [resetVisible, setResetVisible] = useState(false);
  const [resetBusy, setResetBusy] = useState(false);
  const upgradeDeadline = useRef<number | null>(null);

  // 版本比对查询（S-4.1）：聚焦与设备切换时拉取；失败走未知态，不阻断其余展示
  useEffect(() => {
    const id = defaultDevice?.id;
    if (!id) {
      setFirmware(null);
      return;
    }
    let cancelled = false;
    void getDeviceFirmware(id).then((result) => {
      if (!cancelled && result.ok && result.data) setFirmware(result.data);
      else if (!cancelled) setFirmware(null);
    });
    return () => {
      cancelled = true;
    };
  }, [defaultDevice?.id]);

  // 升级终态经机制层 `ota` 推送帧写入 device 分区 upgrade 字段组（CHK-1 推送口径）
  useEffect(() => {
    const status = typeof hardware.upgrade?.status === 'string' ? hardware.upgrade.status : null;
    if (!upgrading || status === null) return;
    if (status === 'success' || status === 'failed') {
      setUpgrading(false);
      upgradeDeadline.current = null;
      setNotice(t(status === 'success' ? 'device.detail.ota.success' : 'device.detail.ota.fail'));
      if (status === 'success' && defaultDevice) {
        void getDeviceFirmware(defaultDevice.id).then((result) => {
          if (result.ok && result.data) setFirmware(result.data);
        });
      }
    }
  }, [hardware.upgrade?.status, upgrading, t, defaultDevice]);

  // 10 分钟兜底（7a CHK-A4）：无终态推送时解除进行态并提示状态未知
  useEffect(() => {
    if (!upgrading) return;
    const timer = setInterval(() => {
      if (upgradeDeadline.current !== null && Date.now() >= upgradeDeadline.current) {
        upgradeDeadline.current = null;
        setUpgrading(false);
        setNotice(t('device.detail.ota.fail'));
      }
    }, 1000);
    return () => clearInterval(timer);
  }, [upgrading, t]);

  const onConfirmUpgrade = async (): Promise<void> => {
    if (!defaultDevice || upgrading) return;
    setNotice(null);
    const result = await triggerDeviceUpgrade(defaultDevice.id);
    if (!result.ok) {
      setNotice(result.message ?? t('device.detail.ota.fail'));
      return;
    }
    upgradeDeadline.current = Date.now() + 10 * 60 * 1000;
    setUpgrading(true);
  };

  const onConfirmReset = async (): Promise<void> => {
    if (!defaultDevice || resetBusy) return;
    setResetBusy(true);
    try {
      const result = await factoryResetDevice(defaultDevice.id);
      setResetVisible(false);
      setNotice(result.ok ? t('device.detail.factory_reset_issued') : result.message ?? t('device.detail.edit.fail'));
    } finally {
      setResetBusy(false);
    }
  };

  const refresh = useCallback(async (): Promise<void> => {
    const ok = await syncDevicesFromServer();
    setRefreshFailed(!ok);
    setLoading(false);
  }, []);

  // AC-6：进入屏实时刷新镜像（真相在服务端）。useFocusEffect——从「角色选择 /
  // 注册」等子屏 goBack 返回时本屏保持挂载、不会重挂，useEffect([]) 只在首次挂载跑一次 →
  // 返回后拉不到新真相；每次聚焦重拉（与 HomeScreen/AIScreen 同口径）保证返回即同步
  useFocusEffect(
    useCallback(() => {
      void refresh();
    }, [refresh]),
  );

  // F-1：刷新完成后台账为空 → 按入口分发口径回注册屏（AC-9 解绑唯一设备同径；一次性守卫防重复压栈；
  // loading 门保证挂载期首拉未落地时不误判空台账）
  useEffect(() => {
    if (!loading && list.length === 0 && !dispatchedEmpty.current) {
      dispatchedEmpty.current = true;
      navigateTo('DeviceRegister');
    }
  }, [loading, list.length]);

  const onConfirmUnbind = async (): Promise<void> => {
    if (busy || !defaultDevice) return;
    setBusy(true);
    try {
      // AC-9：二次确认后 unbind → 成功后刷新镜像（解绑默认设备按服务端顺延结果重定默认）；
      // 解绑唯一设备时 list 为空 → 上方 effect 按 F-1 回注册屏
      const result = await unbindDevice(defaultDevice.id);
      if (result.ok) {
        setUnbindVisible(false);
        await refresh();
      }
    } finally {
      setBusy(false);
    }
  };

  const model = hardwareText(hardware.model);
  const version = hardwareText(hardware.version);

  // —— 20261202_device-info-align（F-10 / AC-42）：设备卡实时状态字段（分区只读）——
  const battery = clampBattery(hardware.battery);
  const charging = typeof hardware.charging === 'boolean' ? hardware.charging : null;
  const online = typeof hardware.online === 'boolean' ? hardware.online : null;

  // 20261115_xiaozhi-role 旁路登记：信息卡「角色」行的当前角色名。
  // 数据源 = 服务端真相 defaultDevice.roleId（device/list 返回、聚焦时重拉），
  // 清单仅作 id→name 映射，无绑定即显示「未设置」态。
  const currentRoleId = defaultDevice?.roleId ?? null;
  const [roleNames, setRoleNames] = useState<Record<number, string>>({});
  useEffect(() => {
    let cancelled = false;
    void listRoles().then((result) => {
      if (cancelled || !result.ok || !result.data) return;
      const names: Record<number, string> = {};
      for (const role of result.data.roles) names[role.id] = role.name;
      setRoleNames(names);
    });
    return () => {
      cancelled = true;
    };
  }, []);
  const currentRoleName = currentRoleId !== null ? (roleNames[currentRoleId] ?? null) : null;

  // —— F-9 名称行级编辑（AC-33）：输入弹层回显当前名 → 确认即 updateDevice 仅携 name ——
  const [nameModalVisible, setNameModalVisible] = useState(false);
  const [editName, setEditName] = useState('');
  const [nameError, setNameError] = useState<string | null>(null);
  const [nameBusy, setNameBusy] = useState(false);

  const onOpenNameEdit = (): void => {
    if (!defaultDevice) return;
    setEditName(defaultDevice.name); // 回显当前名称
    setNameError(null);
    setNameModalVisible(true);
  };

  // 保存链：trim 非空校验（空值零请求就地提示）→ updateDevice 仅携 name → 成功关弹层 + 刷新镜像
  const onConfirmName = async (): Promise<void> => {
    if (!defaultDevice || nameBusy) return;
    const name = editName.trim();
    if (!name) {
      setNameError(t('device.detail.edit.name_empty'));
      return;
    }
    setNameBusy(true);
    setNameError(null);
    try {
      const result = await updateDevice(defaultDevice.id, { name });
      if (!result.ok) {
        setNameError(result.message ?? t('device.detail.edit.fail'));
        return;
      }
      setNameModalVisible(false);
      await refresh();
    } finally {
      setNameBusy(false);
    }
  };

  // 〔20261121〕F-9 收窄为仅名称行级编辑：唤醒词/角色行无编辑入口（设置归 AI 页签，
  // moecat-ai F-11/F-12），原唤醒词清单弹层与角色选择跳转随编辑图标删除（AC-34/AC-35 废止）。

  return (
    <ScrollView contentContainerStyle={styles.screen} testID="device-detail-screen">
      {/* 顶部栏由框架统一外壳承接（20261110_moecat-header，AC-50） */}
      {loading ? (
        <Text style={styles.centerText} testID="device-detail-loading">
          {t('device.detail.loading')}
        </Text>
      ) : defaultDevice ? (
        <>
          {/* 右上角「切换设备」小按钮（20261117_device-switch-page，AC-10）：内容区右上自绘、
              不扩 ScreenShell 头部（DEC-12）；点击跳转设备切换页，详情屏零切换调用 */}
          <View style={styles.topRow}>
            <Pressable
              style={styles.switchButton}
              onPress={() => navigateTo('DeviceSwitch')}
              testID="device-detail-switch"
              accessibilityLabel="device-detail-switch"
            >
              <Text style={styles.switchText}>{t('device.detail.switch')}</Text>
            </Pressable>
          </View>
          {refreshFailed ? (
            <Text style={styles.failText} testID="device-detail-refresh-fail">
              {t('device.detail.refresh_fail')}
            </Text>
          ) : null}
          {/* 设备卡（20261202_device-info-align F-10 / AC-42）：头像 + 名称 + 在线徽标 +
              电量进度条/百分比 + 充电状态文本——仅状态词、无容量（CHK-5 用户纠偏）；
              三字段取机制层 `device` 分区只读，缺省走未知态 */}
          <View style={styles.card} testID="device-detail-card">
            <View style={styles.heroRow}>
              <Image
                source={asset('device.info.avatar')}
                style={styles.avatar}
                testID="device-detail-avatar"
              />
              <View style={styles.heroMeta}>
                <Text style={styles.heroName}>{defaultDevice.name}</Text>
                <Text
                  style={[styles.badge, online === true ? styles.badgeOnline : styles.badgeOffline]}
                  testID="device-detail-online"
                >
                  {online === true
                    ? t('device.status.online')
                    : online === false
                      ? t('device.status.offline')
                      : t('device.detail.unknown')}
                </Text>
              </View>
            </View>
            <View style={styles.batteryRow}>
              <View
                style={styles.barTrack}
                testID="device-detail-battery-bar"
                accessibilityValue={{ min: 0, max: 100, now: battery ?? 0 }}
              >
                <View style={[styles.barFill, { width: `${battery ?? 0}%` }]} />
              </View>
              <Text style={styles.batteryText} testID="device-detail-battery-text">
                {battery !== null ? `${battery}%` : t('device.detail.battery.unknown')}
              </Text>
              <Text style={styles.chargeText} testID="device-detail-charging">
                {charging === true
                  ? t('device.detail.charging')
                  : charging === false
                    ? t('device.detail.not_charging')
                    : t('device.detail.unknown')}
              </Text>
            </View>
          </View>
          {/* OTA 卡（20261202 第二轮 AC-45）：版本比对 + 立即升级按钮（服务端 S-4 契约；
              进行态与终态经机制层 ota 推送帧驱动，10 分钟兜底） */}
          <View style={styles.card} testID="device-detail-ota">
            <View style={styles.otaTitleRow}>
              <Svg width={18} height={18} viewBox="0 0 24 24" testID="device-detail-ota-icon">
                <Path d="M12 3v12m0 0l-4-4m4 4l4-4M5 19h14" stroke={tokens.accent} strokeWidth={2} fill="none" />
              </Svg>
              <Text style={styles.cardTitle} testID="device-detail-ota-title">
                {firmware?.has_update && firmware.latest_version
                  ? t('device.detail.ota.new_version', { version: firmware.latest_version })
                  : version !== null
                    ? t('device.detail.ota.current_version', { version })
                    : t('device.detail.unknown')}
              </Text>
            </View>
            <Text style={styles.unknownText}>{t('device.detail.ota.desc')}</Text>
            <Text style={styles.unknownText}>{t('device.detail.ota.notice')}</Text>
            {notice !== null ? (
              <Text style={styles.failText} testID="device-detail-notice">{notice}</Text>
            ) : null}
            <Pressable
              style={[styles.otaUpgradeButton, (!firmware?.has_update || upgrading) && styles.buttonDisabled]}
              onPress={() => { void onConfirmUpgrade(); }}
              disabled={!firmware?.has_update || upgrading}
              testID="device-detail-ota-upgrade"
              accessibilityRole="button"
            >
              <Text style={styles.otaUpgradeText}>
                {upgrading ? t('device.detail.ota.upgrading') : t('device.detail.ota.upgrade')}
              </Text>
            </Pressable>
          </View>
          {/* 当前设备信息卡：七行行序 名称 / 蓝牙名称 / Wi-Fi 网络 / 设备型号 / 固件版本 /
              设备 ID / 开发者模式（AC-44），后接既有唤醒词 / 角色 / 状态行（AC-47 零回退）；
              名称行行尾编辑图标（AC-32 恰一枚） */}
          <View style={styles.card} testID="device-detail-current">
            <View testID="device-detail-info-card">
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.name')}</Text>
              <View style={styles.infoValueWrap}>
                <Text style={styles.infoValue}>{defaultDevice.name}</Text>
                <Pressable
                  style={styles.editIcon}
                  onPress={onOpenNameEdit}
                  testID="device-detail-edit-name"
                  accessibilityRole="button"
                  accessibilityLabel={t('device.detail.edit.icon')}
                >
                  <EditIcon />
                </Pressable>
              </View>
            </View>
            {/* Wi-Fi 网络行（20261202 第二轮）：无数据源走未知态 +「更换」占位样式，点击零请求提示 */}
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.info.wifi')}</Text>
              <Pressable
                style={styles.infoValueWrap}
                onPress={() => { setNotice(t('device.detail.wifi.change_todo')); }}
                testID="device-detail-wifi-change"
                accessibilityRole="button"
              >
                <Text style={styles.infoValue}>{t('device.detail.unknown')}</Text>
                <Text style={styles.infoValue}>{t('device.detail.wifi.change_todo')}</Text>
              </Pressable>
            </View>
            {/* 设备型号 / 固件版本行（AC-44）：取分区硬件字段，缺省未知态 */}
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.model')}</Text>
              <Text style={styles.infoValue} testID="device-detail-info-model">
                {model ?? t('device.detail.unknown')}
              </Text>
            </View>
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.firmware')}</Text>
              <Text style={styles.infoValue} testID="device-detail-info-firmware">
                {version ?? t('device.detail.unknown')}
              </Text>
            </View>
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.id')}</Text>
              <Text style={styles.infoValue}>{defaultDevice.id}</Text>
            </View>
            {/* 开发者模式行（AC-44）：跳 DevMode 屏（机制既有占位屏，零新增屏） */}
            <Pressable
              style={styles.infoRow}
              onPress={() => navigateTo('DevMode')}
              testID="device-detail-devmode"
              accessibilityRole="button"
            >
              <Text style={styles.infoLabel}>{t('device.detail.devmode')}</Text>
              <Text style={[styles.infoValue, styles.roleValueUnset]}>{'›'}</Text>
            </Pressable>
            </View>
          </View>
          {/* 次要分组（20261202 第二轮）：唤醒词 / 角色 / 状态——既有功能保留位，只读展示 */}
          <View style={styles.card} testID="device-detail-secondary">
            {/* 唤醒词行（20261118_wakenet-switch AC-31）：展示所选唤醒词文本——服务端 list
                恒回显 wake_word/wake_word_text；未设置/缺省回退展示默认词文本「你好小智」；
                20261121 起行尾无编辑图标（设置归 AI 页签，CHK-9 裁定） */}
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.wake_word')}</Text>
              <Text style={styles.infoValue} testID="device-detail-wake-word">
                {defaultDevice.wakeWordText ?? t('device.register.wake_word.default')}
              </Text>
            </View>
            {/* 角色行（20261119_inline-edit AC-32：由独立卡挪进信息卡、紧随唤醒词行；
                20261121 起行尾无编辑图标——设置归 AI 页签，仅只读展示） */}
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('role.entry.label')}</Text>
              <Text
                style={[styles.infoValue, currentRoleName === null && styles.roleValueUnset]}
                testID="device-detail-role-value"
              >
                {currentRoleName ?? (currentRoleId !== null ? t('role.entry.set') : t('role.entry.unset'))}
              </Text>
            </View>
            <View style={styles.infoRow}>
              <Text style={styles.infoLabel}>{t('device.detail.status')}</Text>
              <Text
                style={[
                  styles.infoValue,
                  defaultDevice.status === 'online' ? styles.statusOnline : styles.statusOffline,
                ]}
                testID="device-detail-status"
              >
                {t(defaultDevice.status === 'online' ? 'device.status.online' : 'device.status.offline')}
              </Text>
            </View>
          </View>
          {/* 原「硬件规格」卡随 20261202 第二轮 F-4 废止（原型无此卡，渲染树节点数 0）；
              型号 / 固件版本已并入上方信息卡对应行，MCU / MAC 行随卡删除 */}

          {/* 〔20261119_inline-edit〕「编辑设备」按钮废止（AC-7 断言节点数 0）——编辑职责由三行
              行级编辑图标承接；「注册新设备」常驻入口 2026-11-18 裁定移除（空态兜底保留） */}
          {/* 20261202 第二轮：底部并列「恢复出厂设置」+「解绑设备」（原型口径） */}
          <View style={styles.footerButtons}>
            <Pressable
              style={[styles.unbindButton, styles.footerButton]}
              onPress={() => setResetVisible(true)}
              testID="device-detail-factory-reset"
              accessibilityRole="button"
            >
              <Text style={styles.unbindText}>{t('device.detail.factory_reset')}</Text>
            </Pressable>
            <Pressable
              style={[styles.unbindButton, styles.footerButton]}
              onPress={() => setUnbindVisible(true)}
              testID="device-detail-unbind"
              accessibilityLabel="device-detail-unbind"
            >
              <Text style={styles.unbindText}>{t('device.detail.unbind')}</Text>
            </Pressable>
          </View>
        </>
      ) : (
        <View style={styles.emptyWrap} testID="device-detail-empty">
          <Text style={styles.centerText}>{t('device.detail.empty')}</Text>
          {/* 空态注册入口（2026-11-14 用户报告）：F-1 自动跳转仅首进触发一次（dispatchedEmpty
              一次性守卫），从注册屏返回后空态无任何入口、用户被卡在纯文案页——补常驻注册按钮 */}
          <Pressable
            style={styles.addButton}
            onPress={() => navigateTo('DeviceRegister')}
            testID="device-detail-empty-register"
            accessibilityLabel="device-detail-empty-register"
          >
            <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
              <Defs>
                <LinearGradient id="device-detail-empty-grad" x1="0" y1="0" x2="1" y2="0">
                  <Stop offset="0" stopColor={tokens.gradientPrimary[0]} />
                  <Stop offset="1" stopColor={tokens.gradientPrimary[1]} />
                </LinearGradient>
              </Defs>
              <Rect x="0" y="0" width="100%" height="100%" fill="url(#device-detail-empty-grad)" />
            </Svg>
            <Text style={styles.addText}>{t('device.detail.add')}</Text>
          </Pressable>
        </View>
      )}

      {/* 解绑二次确认（临时弹层，AC-9） */}
      <Modal
        visible={unbindVisible}
        transparent
        animationType="fade"
        onRequestClose={() => setUnbindVisible(false)}
      >
        <View style={styles.modalMask}>
          <View style={styles.modalCard} testID="device-detail-unbind-confirm">
            <Text style={styles.modalTitle}>{t('device.detail.unbind_confirm')}</Text>
            <View style={styles.modalActions}>
              <Pressable
                style={[styles.modalButton, styles.modalCancel]}
                onPress={() => setUnbindVisible(false)}
                testID="device-detail-unbind-cancel"
              >
                <Text style={styles.modalCancelText}>{t('device.detail.cancel')}</Text>
              </Pressable>
              <Pressable
                style={[styles.modalButton, styles.modalDanger]}
                onPress={onConfirmUnbind}
                disabled={busy}
                testID="device-detail-unbind-ok"
              >
                <Text style={styles.modalDangerText}>{t('device.detail.confirm')}</Text>
              </Pressable>
            </View>
          </View>
        </View>
      </Modal>

      {/* 20261202 第二轮 F-12 / AC-55：恢复出厂二次确认（正文明示清空配置并重启进配网） */}
      <Modal
        visible={resetVisible}
        transparent
        animationType="fade"
        onRequestClose={() => setResetVisible(false)}
      >
        <View style={styles.modalMask}>
          <View style={styles.modalCard} testID="device-detail-reset-modal">
            <Text style={styles.modalTitle}>{t('device.detail.factory_reset_title')}</Text>
            <Text style={styles.unknownText} testID="device-detail-reset-message">
              {t('device.detail.factory_reset_message')}
            </Text>
            <View style={styles.modalActions}>
              <Pressable
                style={[styles.modalButton, styles.modalCancel]}
                onPress={() => setResetVisible(false)}
                testID="device-detail-reset-cancel"
              >
                <Text style={styles.modalCancelText}>{t('device.detail.cancel')}</Text>
              </Pressable>
              <Pressable
                style={[styles.modalButton, styles.modalDanger, resetBusy && styles.buttonDisabled]}
                onPress={() => { void onConfirmReset(); }}
                disabled={resetBusy}
                testID="device-detail-reset-ok"
              >
                <Text style={styles.modalDangerText}>{t('device.detail.factory_reset_ok')}</Text>
              </Pressable>
            </View>
          </View>
        </View>
      </Modal>

      {/* F-9 名称行级编辑弹层（AC-33）：回显当前名 → 确认即 updateDevice 仅携 name */}
      <Modal
        visible={nameModalVisible}
        transparent
        animationType="fade"
        onRequestClose={() => setNameModalVisible(false)}
      >
        <View style={styles.modalMask}>
          <View style={styles.modalCard} testID="device-detail-name-modal">
            <Text style={styles.modalTitle}>{t('device.detail.edit.name_title')}</Text>
            <TextInput
              style={styles.modalInput}
              value={editName}
              onChangeText={setEditName}
              placeholder={t('device.detail.edit.name_title')}
              placeholderTextColor={tokens.hint}
              testID="device-detail-name-input"
              accessibilityLabel="device-detail-name-input"
            />
            {nameError ? (
              <Text style={styles.modalError} testID="device-detail-name-error">
                {nameError}
              </Text>
            ) : null}
            <View style={styles.modalActions}>
              <Pressable
                style={[styles.modalButton, styles.modalCancel]}
                onPress={() => setNameModalVisible(false)}
                testID="device-detail-name-cancel"
              >
                <Text style={styles.modalCancelText}>{t('device.detail.cancel')}</Text>
              </Pressable>
              <Pressable
                style={[styles.modalButton, styles.modalDanger, nameBusy && styles.buttonDisabled]}
                onPress={() => {
                  void onConfirmName();
                }}
                disabled={nameBusy}
                testID="device-detail-name-ok"
              >
                <Text style={styles.modalDangerText}>{t('device.detail.confirm')}</Text>
              </Pressable>
            </View>
          </View>
        </View>
      </Modal>

      {/* 〔20261121〕F-9 唤醒词行级编辑弹层删除（AC-34 废止）：设置归 AI 页签 */}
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
  // 右上角切换入口行：内容区右上对齐（AC-10）
  topRow: { flexDirection: 'row', justifyContent: 'flex-end' },
  switchButton: {
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    alignItems: 'center',
  },
  switchText: { color: tokens.accent, fontSize: tokens.fontSize.caption, fontWeight: '700' },
  card: {
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.lg,
    padding: tokens.space.lg,
    gap: tokens.space.sm,
  },
  cardTitle: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  infoRow: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: tokens.space.md,
  },
  infoLabel: { color: tokens.subText, fontSize: tokens.fontSize.body },
  infoValue: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  // 行尾编辑图标容器（20261119_inline-edit）：值与图标水平排布、图标命中区扩展
  infoValueWrap: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  editIcon: { padding: tokens.space.xs },
  roleValueUnset: { color: tokens.hint, fontWeight: '400' }, // 角色未设置态（原独立卡 hint 口径随迁）
  centerText: {
    color: tokens.subText,
    fontSize: tokens.fontSize.body,
    textAlign: 'center',
    marginTop: tokens.space.xl,
  },
  emptyWrap: { gap: tokens.space.lg },
  failText: { color: tokens.err, fontSize: tokens.fontSize.caption, textAlign: 'center' },
  unknownText: { color: tokens.subText, fontSize: tokens.fontSize.body },
  addButton: {
    borderRadius: tokens.radius.pill,
    paddingVertical: tokens.space.md,
    alignItems: 'center',
    overflow: 'hidden',
  },
  addText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  unbindButton: {
    backgroundColor: tokens.panel,
    borderColor: tokens.err,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.md,
    alignItems: 'center',
  },
  unbindText: { color: tokens.err, fontSize: tokens.fontSize.body, fontWeight: '700' },
  // 20261202 第二轮：OTA 卡标题行 / 立即升级按钮 / 底部并列按钮（零色值字面量）
  otaTitleRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  otaUpgradeButton: {
    backgroundColor: tokens.accent,
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.md,
    alignItems: 'center',
    marginTop: tokens.space.sm,
  },
  otaUpgradeText: { color: tokens.text, fontSize: tokens.fontSize.body, fontWeight: '700' },
  footerButtons: { flexDirection: 'row', gap: tokens.space.md },
  footerButton: { flex: 1 },
  statusOnline: { color: tokens.ok },
  statusOffline: { color: tokens.hint },
  // —— 20261202_device-info-align 设备卡 / OTA 卡样式（零色值字面量，全取 tokens）——
  heroRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.md },
  avatar: { width: 56, height: 56, borderRadius: 28, backgroundColor: tokens.panel },
  heroMeta: { flex: 1, gap: tokens.space.xs },
  heroName: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  badge: { alignSelf: 'flex-start', borderRadius: tokens.radius.pill, paddingHorizontal: tokens.space.sm, paddingVertical: 2, fontSize: tokens.fontSize.caption, overflow: 'hidden' },
  badgeOnline: { color: tokens.ok, backgroundColor: tokens.panel },
  badgeOffline: { color: tokens.hint, backgroundColor: tokens.panel },
  batteryRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  barTrack: {
    flex: 1,
    height: 8,
    borderRadius: tokens.radius.pill,
    backgroundColor: tokens.panel,
    overflow: 'hidden',
  },
  barFill: { height: '100%', borderRadius: tokens.radius.pill, backgroundColor: tokens.ok },
  batteryText: { color: tokens.text, fontSize: tokens.fontSize.caption, fontWeight: '700' },
  chargeText: { color: tokens.subText, fontSize: tokens.fontSize.caption },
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
  modalInput: {
    color: tokens.text,
    fontSize: tokens.fontSize.body,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    paddingHorizontal: tokens.space.md,
    paddingVertical: tokens.space.sm,
  },
  modalError: { color: tokens.err, fontSize: tokens.fontSize.caption },
  modalActions: { flexDirection: 'row', justifyContent: 'flex-end', gap: tokens.space.sm },
  modalButton: {
    borderRadius: tokens.radius.md,
    paddingVertical: tokens.space.sm,
    paddingHorizontal: tokens.space.lg,
    alignItems: 'center',
  },
  modalCancel: {
    borderColor: tokens.line,
    borderWidth: 1,
  },
  modalCancelText: { color: tokens.subText, fontSize: tokens.fontSize.body },
  modalDanger: { backgroundColor: tokens.panel },
  modalDangerText: { color: tokens.err, fontSize: tokens.fontSize.body, fontWeight: '700' },
  buttonDisabled: { opacity: 0.5 },
});
