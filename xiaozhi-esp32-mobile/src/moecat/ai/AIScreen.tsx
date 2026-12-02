/**
 * AI 设置屏（owner 20261102_moecat-ai；视觉真源 = 原型 AI.dc.html）。
 * UI-CHA-08（2026-11-07 用户验收拍板「按推荐全量对齐」）：头图 390×330 通栏 + 底部 90 渐隐，
 * 内容自头图底部上叠 12、左右各 12（不再叠加安全区下推），卡片间距 10；
 * 离线/未绑定态删页内状态文案，只以整卡降透明度 + disabled 的纯视觉只读呈现。
 * 〔20261121_ai-settings-relocate 改写〕结构：设备头图 + 三组滑块卡（音量 / 亮度 / 氛围灯）
 * + 语言卡（2 张，F-4：方言卡 7 图 + 骨架端点 + 非中文提示卡整体替换——原 zhMode 分叉与
 * 提示卡/「切换语言」入口删除，语言不再分叉于 App 界面语言）+ 角色卡（F-11：点击进角色
 * 选择屏 detail 即选即绑，作用于当前默认设备）+ 唤醒词卡（F-12：清单弹层 + 选中即
 * updateDevice 仅携 wakeWord）。
 * 屏无可见标题（原型以头图开场，ai.title 经容器 accessibilityLabel 承载，AC-25）。
 * 进屏/回屏（每次聚焦）useFocusEffect 触发聚合取值（F-8/AC-18/AC-21「进入页面就主动请求设备数值」，
 * 页面零定时器零轮询）+ 语言清单拉取（T49：GET /xiaozhi/ai/languages，端上零硬编码）；
 * 控件事件处理器 = 常规事件：夹紧 → 语义请求（comm.request POST 对应端点）→ ok 回填 / 失败轻提示 + 只读（AC-3）。
 * 语言设置链路：屏层清单校验（isValidLanguageId，非清单值零请求 AC-12）→ 服务端转
 * device.set_language 写设备 NVS → 确认值回填选中态（AC-10/AC-11）；语言值真源在设备端
 * （服务端零存储），本组件只负责选择与下发。
 * 状态容忍读分区（页面零直写，INV-3）；
 * 设置失败的页内轻提示置于卡片组之后，不挤占原型卡片位置；
 * 文案全经 t()（语言卡显示名/图标例外：服务端清单 {name,icon} 直驱，零端上硬编码）、
 * 色值全经 tokens；本模块导入即触发域装配（注册点②，幂等）。
 */
import './index';
import React, { useCallback, useState, useSyncExternalStore } from 'react';
import { Image, Modal, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { useFocusEffect } from '@react-navigation/native';
import { useText } from '../i18n/index';
import { useStoreApi } from '../store/MoeCatStoreProvider';
import { tokens } from '../theme/tokens';
import { navigateTo } from '../nav/index';
import { asset } from '../assets/registry';
import { getDefaultDevice, syncDevicesFromServer, useDevices } from '../device/store';
import { getWakeWords, updateDevice, type WakeWordOption } from '../device/api';
import { navigateToRoleSelect } from '../screens/role/nav';
import { listRoles, type RoleRecord } from '../screens/role/api';
import {
  applySettingResponse,
  fetchAiSettings,
  fetchLanguages,
  getLanguageOptions,
  isValidLanguageId,
  markAiUnreachable,
  requestAiBrightness,
  requestAiLanguage,
  requestAiRgb,
  requestAiVolume,
  type LanguageOption,
} from './events';
import { AI_SLICE_ID, AI_SETTINGS_INITIAL, type AiSettingsState } from './state';
import { SettingSlider } from './controls/SettingSlider';
import { LanguageCards } from './controls/LanguageCards';

/** 原型几何 / 字号（取值以 theme/values.ts 为唯一出处） */
const L = tokens.ai.layout;
const F = tokens.ai.font;

/** 取值边界（F-1~F-2：v 0–100；氛围灯单滑块同为 0–100，屏层夹紧后上行，AC-6） */
const VOLUME_RANGE = { min: 0, max: 100 } as const;

/** 氛围灯单滑块 0–100 ↔ 三通道 0–255 等比映射系数（原型单滑块口径 × 设备三通道契约） */
const RGB_SCALE = 255 / 100;

function clampInt(v: number, range: { min: number; max: number }): number {
  if (!Number.isFinite(v)) {
    return range.min;
  }
  return Math.min(range.max, Math.max(range.min, Math.round(v)));
}

/** 氛围灯三通道均值反算单滑块显示值（0–100；undefined 透传未知态） */
function ambientFromRgb(rgb: { r: number; g: number; b: number } | undefined): number | undefined {
  if (!rgb) {
    return undefined;
  }
  return Math.round((rgb.r + rgb.g + rgb.b) / 3 / RGB_SCALE);
}

/** 分区缺失态的稳定快照（useSyncExternalStore 引用稳定要求；机制层零注册启动不白屏） */
const FALLBACK_AI: AiSettingsState = AI_SETTINGS_INITIAL;

/** 容忍分区读：未注册装配态回落初始值（机制 AC-31 精神，同 sleep 屏先例） */
function useTolerantAiSlice(): AiSettingsState {
  const storeApi = useStoreApi();
  const subscribe = useCallback(
    (onStoreChange: () => void) => {
      try {
        return storeApi.subscribe(AI_SLICE_ID, onStoreChange);
      } catch {
        return () => {};
      }
    },
    [storeApi],
  );
  const getSnapshot = useCallback(() => {
    try {
      return (storeApi.read<AiSettingsState>(AI_SLICE_ID) as AiSettingsState) ?? FALLBACK_AI;
    } catch {
      return FALLBACK_AI;
    }
  }, [storeApi]);
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

/** 语言清单容忍读（进屏拉取缓存；null = 未取到，卡组零选项渲染不白屏） */
function useLanguageOptions(): LanguageOption[] {
  const [options, setOptions] = useState<LanguageOption[]>([]);
  useFocusEffect(
    useCallback(() => {
      void fetchLanguages().then(() => {
        setOptions(getLanguageOptions() ?? []);
      });
    }, []),
  );
  return options;
}

// —— 卡头图标（原型内联 SVG 复刻，24×24 stroke 1.7，色值全令牌） ——

function SpeakerIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Path d="M4 9.5v5h3.5L12 18.5v-13L7.5 9.5z" stroke={tokens.ai.iconStroke} strokeWidth={1.7} strokeLinecap="round" strokeLinejoin="round" />
      <Path d="M15.5 9a4 4 0 0 1 0 6" stroke={tokens.ai.iconStroke} strokeWidth={1.7} strokeLinecap="round" />
      <Path d="M18 6.5a7.5 7.5 0 0 1 0 11" stroke={tokens.ai.iconStroke} strokeWidth={1.7} strokeLinecap="round" />
    </Svg>
  );
}

function SunIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Circle cx="12" cy="12" r="4" stroke={tokens.ai.iconStroke} strokeWidth={1.7} />
      <Path
        d="M12 2.5v2.5M12 19v2.5M2.5 12H5M19 12h2.5M5.3 5.3l1.8 1.8M16.9 16.9l1.8 1.8M5.3 18.7l1.8-1.8M16.9 7.1l1.8-1.8"
        stroke={tokens.ai.iconStroke}
        strokeWidth={1.7}
        strokeLinecap="round"
      />
    </Svg>
  );
}

function BulbIcon(): React.ReactElement {
  return (
    <Svg width={24} height={24} viewBox="0 0 24 24" fill="none">
      <Path d="M9 18h6M10 21h4" stroke={tokens.ai.iconStroke} strokeWidth={1.7} strokeLinecap="round" strokeLinejoin="round" />
      <Path
        d="M12 3a6 6 0 0 0-3.6 10.8c.6.5 1 1.2 1 2V16h5.2v-.2c0-.8.4-1.5 1-2A6 6 0 0 0 12 3z"
        stroke={tokens.ai.iconStroke}
        strokeWidth={1.7}
        strokeLinejoin="round"
      />
    </Svg>
  );
}

/** 顶部设备头图（原型 390×330 等比 + 底部 90 渐隐；纯展示零交互） */
function AiHero(): React.ReactElement {
  return (
    <View style={styles.heroWrap} testID="ai-hero">
      <Image source={asset('ai.hero')} style={styles.heroImage} resizeMode="cover" />
      <Svg style={styles.heroFade} width="100%" height={L.heroFade}>
        <Defs>
          <LinearGradient id="aiHeroFade" x1="0" y1="0" x2="0" y2="1">
            <Stop offset="0" stopColor={tokens.bg} stopOpacity={0} />
            <Stop offset="1" stopColor={tokens.bg} stopOpacity={1} />
          </LinearGradient>
        </Defs>
        <Rect x="0" y="0" width="100%" height="100%" fill="url(#aiHeroFade)" />
      </Svg>
    </View>
  );
}

/** 行卡（角色 / 唤醒词卡骨架：卡头标题 + 副标题 + 行值，原方言卡头同款渐变卡底） */
function EntryRowCard(props: {
  title: string;
  subtitle: string;
  children: React.ReactNode;
  disabled: boolean;
  testID: string;
  onPress: () => void;
}): React.ReactElement {
  return (
    <View
      style={[styles.entryCard, props.disabled && styles.cardDisabled]}
      testID={props.testID}
      accessibilityState={{ disabled: props.disabled }}
      pointerEvents={props.disabled ? 'none' : 'auto'}
    >
      <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
        <Defs>
          <LinearGradient id={`grad-${props.testID}`} x1="0" y1="0" x2="0" y2="1">
            <Stop offset="0" stopColor={tokens.ai.cardGradient[0]} />
            <Stop offset="1" stopColor={tokens.ai.cardGradient[1]} />
          </LinearGradient>
        </Defs>
        <Rect x="0" y="0" width="100%" height="100%" rx={L.cardRadius} fill={`url(#grad-${props.testID})`} />
      </Svg>
      <View style={styles.entryHeader}>
        <Text style={styles.entryTitle}>{props.title}</Text>
        <Text style={styles.entrySubtitle}>{props.subtitle}</Text>
      </View>
      <Pressable onPress={props.onPress} style={styles.entryValueRow}>
        {props.children}
      </Pressable>
    </View>
  );
}

export function AIScreen(): React.ReactElement {
  const t = useText();
  const ai = useTolerantAiSlice();
  const devices = useDevices();
  const languageOptions = useLanguageOptions();
  const [tip, setTip] = useState<string | null>(null);
  // 唤醒词卡（F-12）：清单弹层状态 + 卡片回显值（服务端镜像 wakeWordText，缺省回退默认词文案）
  const [wakePickerVisible, setWakePickerVisible] = useState(false);
  const [wakeWords, setWakeWords] = useState<WakeWordOption[]>([]);
  const [wakeBusy, setWakeBusy] = useState(false);
  // 角色卡行值（20261122 改版）：id→角色记录映射（名称 + 描述），不再显示 #编号
  const [roleRecords, setRoleRecords] = useState<Record<number, RoleRecord>>({});
  const offline = !ai.reachable; // 未知设备可达性前不放开编辑；只读以纯视觉呈现，零状态文案
  const defaultDevice = devices.currentId !== undefined ? getDefaultDevice() : null;

  // 进屏/回屏聚合取值（AC-18/AC-21/AC-23「进入页面就主动请求设备数值」；失败态由 fetchAiSettings 转只读）。
  // 2026-11-09 缺陷驱动补测（IP-5⑦）：AI 是底部 Tab 主入口、首次挂载后常驻不重挂——useEffect([])
  // 只在首次挂载跑一次，设备恢复后切走再切回不重取，失败态将永久只读；useFocusEffect 每次
  // 聚焦重取，「重进屏」按真实 Tab 语义（切回即进屏）兑现 AC-23 恢复路径。
  useFocusEffect(
    useCallback(() => {
      fetchAiSettings();
    }, []),
  );

  const onVolumeChange = useCallback((v: number) => {
    requestAiVolume(clampInt(v, VOLUME_RANGE)).then((response) => {
      if (response.ok) {
        applySettingResponse('volume', response.data);
      } else {
        setTip(response.message ?? null); // 页内轻提示（失败态响应体 message，AC-3）
        markAiUnreachable();
      }
    });
  }, []);

  const onBrightnessChange = useCallback((v: number) => {
    requestAiBrightness(clampInt(v, VOLUME_RANGE)).then((response) => {
      if (response.ok) {
        applySettingResponse('brightness', response.data);
      } else {
        setTip(response.message ?? null);
        markAiUnreachable();
      }
    });
  }, []);

  // 氛围灯单滑块（原型口径）：v 0–100 → r=g=b=round(v×2.55) 一次 rgb 三通道请求（AC-7 单请求）
  const onAmbientChange = useCallback((v: number) => {
    const channel = Math.round(clampInt(v, VOLUME_RANGE) * RGB_SCALE);
    requestAiRgb({ r: channel, g: channel, b: channel }).then((response) => {
      if (response.ok) {
        applySettingResponse('rgb', response.data);
      } else {
        setTip(response.message ?? null);
        markAiUnreachable();
      }
    });
  }, []);

  // 语言设置（F-4，20261121）：清单校验（非清单值零请求 AC-12）→ 服务端转 device.set_language
  // → 确认值回填选中态（AC-11）
  const onLanguageSelect = useCallback((value: string) => {
    if (!isValidLanguageId(value)) {
      return;
    }
    requestAiLanguage(value).then((response) => {
      if (response.ok) {
        applySettingResponse('language', response.data); // 确认值回填驱动选中态（AC-11）
      } else {
        setTip(response.message ?? null);
        markAiUnreachable();
      }
    });
  }, []);

  // 角色卡（F-11，CHK-7）：沿用 detail 即选即绑模式零新增——进角色选择屏选中即绑定并刷新镜像后返回
  // 〔20261122〕origin='ai'：跨主入口进入（RoleSelect 归 me 栈），绑定成功后切回 AI 主入口
  const onOpenRoleSelect = useCallback(() => {
    if (!defaultDevice) return;
    navigateToRoleSelect(defaultDevice.id, 'detail', 'ai');
  }, [defaultDevice]);

  // 角色清单重取（进屏/回屏）：绑定后返回本屏即显新值；取失败静默（行值回退「已设置」态）
  useFocusEffect(
    useCallback(() => {
      let cancelled = false;
      void listRoles().then((result) => {
        if (cancelled || !result.ok || !result.data) return;
        const records: Record<number, RoleRecord> = {};
        for (const role of result.data.roles) records[role.id] = role;
        setRoleRecords(records);
      });
      return () => {
        cancelled = true;
      };
    }, []),
  );

  // 角色卡行值派生：服务端镜像 roleId → 角色记录；清单未含该 id 时回退「已设置」态（零 #编号）
  const currentRoleId = defaultDevice?.roleId ?? null;
  const currentRole = currentRoleId !== null ? roleRecords[currentRoleId] : undefined;

  // 唤醒词卡（F-12，CHK-8）：弹层打开即取服务端清单（端上零硬编码词表）
  const onOpenWakePicker = useCallback(() => {
    if (!defaultDevice) return;
    setWakePickerVisible(true);
    void getWakeWords().then((result) => {
      if (result.ok && result.data && result.data.length > 0) setWakeWords(result.data);
    });
  }, [defaultDevice]);

  // 唤醒词选中：updateDevice 仅携 wakeWord（服务端「缺省不改」语义保证名称不动）→ 刷新镜像回显
  const onPickWakeWord = useCallback(
    async (model_: string): Promise<void> => {
      if (!defaultDevice || wakeBusy) return;
      setWakeBusy(true);
      try {
        const result = await updateDevice(defaultDevice.id, { wakeWord: model_ });
        if (!result.ok) {
          setTip(result.message ?? null);
          return;
        }
        setWakePickerVisible(false);
        await syncDevicesFromServer();
      } finally {
        setWakeBusy(false);
      }
    },
    [defaultDevice, wakeBusy],
  );

  // 未绑定默认设备 → 三卡只读（同音量离线口径：纯视觉降透明度，零状态文案）
  const noDevice = defaultDevice === null;

  return (
    <View style={styles.container} accessibilityLabel={t('ai.title')}>
      <ScrollView contentContainerStyle={styles.content}>
        <AiHero />
        <View style={styles.body}>
          <SettingSlider
            icon={<SpeakerIcon />}
            title={t('ai.volume')}
            subtitle={t('ai.volume.sub')}
            value={ai.volume}
            minimum={VOLUME_RANGE.min}
            maximum={VOLUME_RANGE.max}
            step={1}
            disabled={offline}
            unknownText={t('ai.unknown')}
            testID="ai-slider-volume"
            onChange={onVolumeChange}
          />

          <SettingSlider
            icon={<SunIcon />}
            title={t('ai.brightness')}
            subtitle={t('ai.brightness.sub')}
            value={ai.brightness}
            minimum={VOLUME_RANGE.min}
            maximum={VOLUME_RANGE.max}
            step={1}
            disabled={offline}
            unknownText={t('ai.unknown')}
            testID="ai-slider-brightness"
            onChange={onBrightnessChange}
          />

          <SettingSlider
            icon={<BulbIcon />}
            title={t('ai.rgb')}
            subtitle={t('ai.rgb.sub')}
            value={ambientFromRgb(ai.rgb)}
            minimum={VOLUME_RANGE.min}
            maximum={VOLUME_RANGE.max}
            step={1}
            disabled={offline}
            unknownText={t('ai.unknown')}
            testID="ai-slider-rgb"
            onChange={onAmbientChange}
          />

          <LanguageCards
            options={languageOptions}
            language={ai.language}
            disabled={offline}
            onSelect={onLanguageSelect}
          />

          {/* 角色卡（F-11）：展示当前角色名（服务端镜像 roleId → role 屏内显示名由选择屏承载） */}
          <EntryRowCard
            title={t('ai.role')}
            subtitle={t('ai.role.sub')}
            disabled={offline || noDevice}
            testID="ai-role-entry"
            onPress={onOpenRoleSelect}
          >
            <View>
              <Text
                style={styles.entryValue}
                testID="ai-role-value"
                accessibilityLabel={defaultDevice ? `role:${defaultDevice.roleId ?? ''}` : 'role:none'}
              >
                {currentRole
                  ? currentRole.name
                  : currentRoleId !== null
                    ? t('role.entry.set')
                    : t('role.entry.unset')}
              </Text>
              {currentRole?.persona_note ? (
                <Text style={styles.roleNote} numberOfLines={2} testID="ai-role-note">
                  {currentRole.persona_note}
                </Text>
              ) : null}
            </View>
          </EntryRowCard>

          {/* 唤醒词卡（F-12）：展示当前唤醒词文本（服务端镜像 wakeWordText，缺省回退默认词文案） */}
          <EntryRowCard
            title={t('ai.wake')}
            subtitle={t('ai.wake.sub')}
            disabled={offline || noDevice}
            testID="ai-wake-entry"
            onPress={onOpenWakePicker}
          >
            <Text style={styles.entryValue} testID="ai-wake-value">
              {defaultDevice?.wakeWordText ?? t('device.register.wake_word.default')}
            </Text>
          </EntryRowCard>

          {/* 失败态轻提示置于卡片组之后：不挤占原型卡片叠放位置（未绑定设备时零提示） */}
          {tip ? (
            <Text style={styles.tip} testID="ai-tip">
              {tip}
            </Text>
          ) : null}
        </View>
      </ScrollView>

      {/* F-12 唤醒词选择弹层（CHK-8：复用详情屏弹层形态——服务端清单平铺、当前项 accent、
          关闭（取消/遮罩）零请求；选中即 updateDevice 仅携 wakeWord） */}
      <Modal
        visible={wakePickerVisible}
        transparent
        animationType="fade"
        onRequestClose={() => setWakePickerVisible(false)}
      >
        <Pressable
          style={styles.wakeMask}
          onPress={() => setWakePickerVisible(false)}
          testID="ai-wake-modal-mask"
        >
          <View style={styles.wakeCard} testID="ai-wake-modal">
            <Text style={styles.wakeTitle}>{t('ai.wake')}</Text>
            {wakeWords.map((w) => (
              <Pressable
                key={w.model}
                style={styles.wakeItem}
                onPress={() => {
                  void onPickWakeWord(w.model);
                }}
                disabled={wakeBusy}
                testID={`ai-wake-option-${w.model}`}
              >
                <Text
                  style={[
                    styles.wakeItemText,
                    w.model === defaultDevice?.wakeWord ? styles.wakeItemTextActive : null,
                  ]}
                >
                  {w.text}
                </Text>
              </Pressable>
            ))}
          </View>
        </Pressable>
      </Modal>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { flex: 1, backgroundColor: tokens.bg },
  content: {
    paddingBottom: 100, // 让出底部悬浮 Tab 条（sleep 屏同款）
  },
  heroWrap: {
    width: '100%',
    aspectRatio: L.heroAspect,
  },
  heroImage: { position: 'absolute', top: 0, left: 0, width: '100%', height: '100%' },
  heroFade: {
    position: 'absolute',
    left: 0,
    right: 0,
    bottom: 0,
    height: L.heroFade,
  },
  body: {
    paddingHorizontal: L.contentInset,
    marginTop: -L.contentOverlap, // 原型 318 vs 头图 330：内容上叠 12
    gap: L.cardGap,
  },
  tip: { color: tokens.warn, fontSize: tokens.fontSize.label },
  cardDisabled: { opacity: L.readonlyOpacity },
  entryCard: {
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.ai.cardBorder,
    backgroundColor: tokens.ai.dialectCardBg,
    paddingVertical: L.dialectCardPadV,
    paddingHorizontal: L.dialectCardPadX,
    gap: L.dialectCardGap,
  },
  entryHeader: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: tokens.space.sm,
  },
  entryTitle: { color: tokens.text, fontSize: F.dialectHeader, fontWeight: '700' },
  entrySubtitle: {
    color: tokens.subText,
    fontSize: F.dialectSub,
    flex: 1,
  },
  entryValueRow: {
    minHeight: 40,
    justifyContent: 'center',
  },
  entryValue: { color: tokens.text, fontSize: F.dialectItem, fontWeight: '600' },
  // 角色卡描述行（20261122 改版）：随名称同步显示角色描述，弱色小字、最多两行
  roleNote: {
    color: tokens.subText,
    fontSize: F.dialectSub,
    marginTop: tokens.space.xs,
  },
  wakeMask: {
    flex: 1,
    backgroundColor: tokens.ai.cnOnlyBg,
    alignItems: 'center',
    justifyContent: 'center',
    padding: tokens.space.lg,
  },
  wakeCard: {
    width: '100%',
    backgroundColor: tokens.card,
    borderColor: tokens.ai.cardBorder,
    borderWidth: 1,
    borderRadius: L.cardRadius,
    padding: tokens.space.lg,
    gap: tokens.space.sm,
  },
  wakeTitle: { color: tokens.text, fontSize: F.cnOnlyTitle, fontWeight: '700' },
  wakeItem: {
    paddingVertical: tokens.space.sm,
    paddingHorizontal: tokens.space.md,
    borderRadius: tokens.radius.md,
  },
  wakeItemText: { color: tokens.subText, fontSize: tokens.fontSize.body },
  wakeItemTextActive: { color: tokens.accent, fontWeight: '700' },
});
