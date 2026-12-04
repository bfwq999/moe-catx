/**
 * Home screen for the Main tab (owner 20261102_moecat-home, tasks.md T9 / ui.md UI-P1, F-1~F-7).
 * 2026-11-07 按原型重做（Main.dc.html）：绝对定位 hero 图（420 高，底部 120 渐隐）打底 +
 * 品牌区（Moe-Cat X 字标 + 爪印 + 状态胶囊）与右上设备快捷入口（台账空 → 「添加设备」、
 * 非空 → 当前设备名称，点击经 navigateToDeviceManagement 分发，无自动跳转）+ 互动提示 chip +
 * 问候区 + 404 卡槽（台账二分：空 → 虚线添加卡 / 非空 → 心情卡含未知态，互斥）+ 双入口卡 + 单条事件条；
 * 离线形态（F-8/CHK-6）换灰阶 hero + OfflineForm。
 * 2026-11-07 第 2 轮纠偏（ui.md §3.4.1 纵向节奏）：各区间距按原型绝对坐标还原——
 * 右上入口 right:16/top:52、互动提示 top:108、问候区 top:236、卡槽 top:404、入口卡 top:492、
 * 事件条 top:696（y0 = 安全区顶 + 页边距近似原型 top:56；像素级校准归 ⑥ 用户验收）。
 * Single-point selector: unknown-field detection (key presence in the device
 * partition value) and the presentation-layer [0,100] clamping live ONLY here (AC-4/AC-12,
 * data-model.md section 3). Device facts are read-only from partitions (INV-1); zero color/copy
 * literals (INV-3/INV-4).
 */
import React, { useCallback, useSyncExternalStore } from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { useFocusEffect } from '@react-navigation/native';
import Svg, { Defs, LinearGradient, Rect, Stop, Text as SvgText } from 'react-native-svg';
import { useStoreApi } from '../store/MoeCatStoreProvider';
import { tokens } from '../theme/tokens';
import { asset } from '../assets/registry';
import { useText } from '../i18n/index';
import { navigateToDeviceManagement } from '../device/nav';
import { navigateTo } from '../nav/index';
import { syncDevicesFromServer } from '../device/store';
import type { DevicesState } from '../device/store';
import { StatusBar } from './StatusBar';
import { MoodCard } from './MoodCard';
import { InteractHint } from './InteractHint';
import { EntryCards, AddDeviceCard } from './EntryCards';
import { EventBar } from './EventBar';
import { OfflineForm } from './OfflineForm';
import { HeartIcon, PawIcon, PlusIcon } from './visuals';
import type { HomeEventItem, HomeSliceState } from './slices';

/** Presentation view of the device partition fields (unknown = field key never received). */
export interface HomeDeviceView {
  /** undefined = unknown (never received); false/true = known value. */
  online: boolean | undefined;
  /** Clamped to [0,100]; undefined = unknown. */
  battery: number | undefined;
  /** Missing field treated as not charging (data-model.md section 3). */
  charging: boolean;
  /** Clamped to [0,100]; undefined = unknown. */
  mood: number | undefined;
  /** Missing field treated as unbound (better to over-prompt, F-2). */
  bound: boolean;
}

/** Stable fallbacks for the tolerant partition reads (reference identity matters for useSyncExternalStore). */
const EMPTY_DEVICE: Record<string, unknown> = {};
const EMPTY_HOME: HomeSliceState = { events: [] };
const EMPTY_DEVICES: DevicesState = { list: [], currentId: null };

/** One-time clamp record (same field+value warns once, AC-12). */
let lastClampWarning: { field: string; value: number } | null = null;

/**
 * 原型内容区 y0（ui.md §3.4.1：品牌区 top:56）。设备 insets.top ≈ 44 → insets + 页边距 ≈ 56；
 * web 预览 insets.top = 0 时整页会上浮 44px（各区相对 hero 图整体偏高，心情卡挤进猫图），
 * 取下限 56 使 web 预览与原型绝对坐标 1:1（2026-11-08 用户验收「心情数据那块要再下移一点」）。
 */
const HOME_CONTENT_Y0 = 56;

/** Presentation-layer clamp to [0,100]; non-numeric values count as unknown (undefined). */
function clampPercent(field: 'battery' | 'mood', raw: unknown): number | undefined {
  if (typeof raw !== 'number' || !Number.isFinite(raw)) {
    return undefined;
  }
  if (raw >= 0 && raw <= 100) {
    return raw;
  }
  if (!lastClampWarning || lastClampWarning.field !== field || lastClampWarning.value !== raw) {
    lastClampWarning = { field, value: raw };
    console.warn(`[moecat/home] out-of-range ${field} clamped to [0,100]: ${raw}`);
  }
  return raw < 0 ? 0 : 100;
}

/** Single-point selector: field known-ness via Object.keys of the partition value + clamping. */
export function selectDeviceView(raw: Record<string, unknown> | undefined): HomeDeviceView {
  const known = raw ? Object.keys(raw) : [];
  const has = (key: string): boolean => known.includes(key);
  return {
    online: has('online') ? raw?.online === true : undefined,
    battery: has('battery') ? clampPercent('battery', raw?.battery) : undefined,
    charging: has('charging') ? raw?.charging === true : false,
    mood: has('mood') ? clampPercent('mood', raw?.mood) : undefined,
    bound: raw?.bound === true,
  };
}

/**
 * Tolerant partition read: zero-registration startup (mechanism AC-31) must not crash the
 * screen — an unregistered partition reads as the stable fallback (PlaceholderScreen precedent).
 */
function useTolerantSlice<T>(sliceId: string, fallback: T): T {
  const storeApi = useStoreApi();
  const subscribe = useCallback(
    (onStoreChange: () => void) => {
      try {
        return storeApi.subscribe(sliceId, onStoreChange);
      } catch {
        return () => {};
      }
    },
    [storeApi, sliceId],
  );
  const getSnapshot = useCallback(() => {
    try {
      return (storeApi.read<T>(sliceId) as T) ?? fallback;
    } catch {
      return fallback;
    }
  }, [storeApi, sliceId, fallback]);
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

/** 品牌字标：Moe-Cat + 渐变 X + 爪印（原型顶部左侧 Fredoka 34）。 */
function BrandTitle(): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.brandRow}>
      <Text style={styles.brandText}>{t('home.brand.title')}</Text>
      <Svg width={30} height={40}>
        <Defs>
          <LinearGradient id="home-brand-x" x1="0" y1="0" x2="1" y2="1">
            <Stop offset="0" stopColor={tokens.home.titleXGradient[0]} />
            <Stop offset="0.55" stopColor={tokens.home.titleXGradient[1]} />
            <Stop offset="1" stopColor={tokens.home.titleXGradient[2]} />
          </LinearGradient>
        </Defs>
        <SvgText fill="url(#home-brand-x)" fontSize={tokens.home.font.brand} fontFamily={tokens.fontDisplay} fontWeight="700" x={15} y={32} textAnchor="middle">
          {t('home.brand.x')}
        </SvgText>
      </Svg>
      <PawIcon />
    </View>
  );
}

/** 问候区：小泡泡 + 爱心 / 今天也在你身边 / 渐隐下划线（原型 236px 处文案块）。 */
function GreetingBlock(): React.ReactElement {
  const t = useText();
  return (
    <View style={styles.greeting}>
      <View style={styles.greetingNameRow}>
        <Text style={styles.greetingName}>{t('home.greeting.name')}</Text>
        <HeartIcon color={tokens.home.heart} />
      </View>
      <Text style={styles.greetingSub}>{t('home.greeting.sub')}</Text>
      <Svg width={150} height={2}>
        <Defs>
          <LinearGradient id="home-greeting-line" x1="0" y1="0" x2="1" y2="0">
            <Stop offset="0" stopColor={tokens.home.underline[0]} />
            <Stop offset="1" stopColor={tokens.home.underline[1]} />
          </LinearGradient>
        </Defs>
        <Rect width={150} height={2} rx={1} fill="url(#home-greeting-line)" />
      </Svg>
    </View>
  );
}

/**
 * 顶部设备快捷入口（20261107_home-device-entry，F-2/F-11）：品牌区同行右上角
 * （原型 right:16 / top:52，高 40 圆角 20，+ 图标 + 文案）。台账空 → 「添加设备」文案；
 * 非空 → 当前设备名称。点击统一经 moecat-device 的分发 helper 进入注册屏 / 详情屏
 * （分发前先拉服务端真相，2026-11-08 用户裁定）、无自动跳转（AC-6~AC-8 / AC-36~AC-37）。
 */
function DeviceQuickEntry(): React.ReactElement {
  const t = useText();
  const devices = useTolerantSlice<DevicesState>('devices', EMPTY_DEVICES);
  const list = Array.isArray(devices?.list) ? devices.list : [];
  const current = list.find((d) => d.id === devices?.currentId) ?? list[0];
  const label = current ? current.name : t('device.add');
  return (
    <Pressable
      style={styles.deviceEntry}
      onPress={() => {
        // 〔20261203_pair-align / AC-22〕台账空（「添加设备」态）→ Pair1 配网向导；
        // 有设备 → 保持既有 moecat-device 分发语义（注册/详情，AC-36~37 不回退）
        if (current) navigateToDeviceManagement();
        else navigateTo('Pair1');
      }}
      testID="home-device-entry"
      accessibilityLabel="home-device-entry"
      accessibilityRole="button"
    >
      <PlusIcon />
      <Text style={styles.deviceEntryText} numberOfLines={1}>
        {label}
      </Text>
    </Pressable>
  );
}

export function HomeScreen(): React.ReactElement {
  const insets = useSafeAreaInsets();
  const deviceRaw = useTolerantSlice<Record<string, unknown>>('device', EMPTY_DEVICE);
  const home = useTolerantSlice<HomeSliceState>('home', EMPTY_HOME);
  const devices = useTolerantSlice<DevicesState>('devices', EMPTY_DEVICES);
  // 2026-11-08 用户裁定：首页**每次聚焦**主动拉取设备台账刷新镜像（真相在服务端，不做
  // loaded 门控）。首页是 Tab 主入口、首次挂载后常驻不重挂——useEffect([]) 只在首次挂载跑
  // 一次，首次拉取失败（无网/无 token）或拉取时机早于解绑，镜像/离线缓存的旧设备将永久
  // 残留（2026-11-14 用户报告"没有设备了首页仍显示旧设备"）；useFocusEffect 每次聚焦重拉
  // （与 AIScreen/RemindScreen 同口径），「切回首页」按真实 Tab 语义重新同步服务端真相。
  // 拉取失败不篡改镜像（保持现状/离线缓存口径，moecat-device AC-12），
  // 拉取期间界面照常呈现（入口/卡槽按当前镜像渲染，拉完经分区订阅自动重渲染）
  useFocusEffect(
    useCallback(() => {
      void syncDevicesFromServer();
    }, []),
  );
  const view = selectDeviceView(deviceRaw);
  const events: HomeEventItem[] = Array.isArray(home?.events) ? home.events : [];
  // 404 卡槽二分判据（ui.md §3.6，原型 noDevice/hasDevice sc-if 同构）：台账单点判定——
  // 台账空 → 虚线添加卡；台账非空 → 心情卡（mood 未收到呈未知态「--」）。不再读 device.bound
  // （2026-11-08 用户验收纠偏：bound 与台账双判据在台账非空、bound 未上报象限两不命中，槽位塌陷）。
  const hasDevice = Array.isArray(devices?.list) && devices.list.length > 0;
  // Offline form branch: only a KNOWN online=false switches; unknown (missing) never does (CHK-6/F-8).
  // The status bar stays mounted in both forms (AC-27 battery warning form); the feed data in the
  // home partition survives form switches because the partition is a component-level singleton (AC-28).
  const offline = view.online === false;

  return (
    <View style={styles.container}>
      {/* hero 图（原型顶部 420 通栏，离线换灰阶暗化资产）+ 底部 120 渐隐，固定打底 */}
      <Image
        source={asset(offline ? 'home.offline.illustration' : 'home.hero')}
        style={[styles.hero, offline && styles.heroOffline]}
        resizeMode="cover"
        testID="home-hero"
      />
      <View style={styles.heroFade}>
        <Svg width="100%" height="100%">
          <Defs>
            <LinearGradient id="home-hero-fade" x1="0" y1="0" x2="0" y2="1">
              <Stop offset="0" stopColor={tokens.home.heroFade[0]} />
              <Stop offset="1" stopColor={tokens.home.heroFade[1]} />
            </LinearGradient>
          </Defs>
          <Rect width="100%" height="100%" fill="url(#home-hero-fade)" />
        </Svg>
      </View>
      <ScrollView
        contentContainerStyle={[styles.content, { paddingTop: Math.max(insets.top + tokens.space.md, HOME_CONTENT_Y0) }]}
        showsVerticalScrollIndicator={false}
      >
        <View style={styles.headerRow}>
          <View style={styles.brandColumn}>
            <BrandTitle />
            <StatusBar view={view} />
          </View>
          {/* 右上列：设备快捷入口（原型 top:52，两种形态常驻，AC-27 口径）；互动提示仅常规形态（原行为，原型 top:108，列内 gap 16 恰落位） */}
          <View style={styles.topRightColumn}>
            <DeviceQuickEntry />
            {!offline && <InteractHint />}
          </View>
        </View>
        {offline ? (
          <OfflineForm view={view} />
        ) : (
          <View style={styles.zones}>
            <GreetingBlock />
            {/* 404 卡槽（原型 top:404）：台账空 → 虚线添加卡；台账非空 → 心情卡（ui.md §3.6 卡槽二分） */}
            <View style={styles.slot}>
              {hasDevice ? <MoodCard view={view} /> : <AddDeviceCard />}
            </View>
            <View style={styles.entryCards}>
              <EntryCards />
            </View>
            <View style={styles.eventBar}>
              <EventBar events={events} />
            </View>
          </View>
        )}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { flex: 1, backgroundColor: tokens.home.bg },
  hero: {
    position: 'absolute',
    left: 0,
    right: 0,
    top: 0,
    height: 420,
  },
  heroOffline: { height: 400 },
  heroFade: { position: 'absolute', left: 0, right: 0, top: 300, height: 120 },
  content: {
    paddingHorizontal: tokens.space.md,
    paddingBottom: 100, // keep the floating tab bar from covering the event bar
  },
  headerRow: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'flex-start',
    paddingHorizontal: tokens.space.md - 2,
  },
  brandColumn: { gap: tokens.space.md - 2 },
  topRightColumn: { alignItems: 'flex-end', gap: tokens.space.md }, // 入口底≈原型 92，+16 → 提示顶≈108
  deviceEntry: {
    height: 40,
    maxWidth: 260,
    paddingHorizontal: tokens.space.md + 2,
    borderRadius: 20,
    backgroundColor: tokens.home.pillBg,
    borderColor: tokens.home.pillBorder,
    borderWidth: 1,
    justifyContent: 'center',
    alignItems: 'center',
    flexDirection: 'row',
    gap: tokens.space.sm - 4,
    alignSelf: 'flex-start',
  },
  deviceEntryText: { color: tokens.home.titleText, fontSize: tokens.home.font.sub, fontWeight: '600' },
  brandRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm - 2 },
  brandText: {
    color: tokens.home.titleText,
    fontSize: tokens.home.font.brand,
    fontWeight: '700',
    fontFamily: tokens.fontDisplay,
    letterSpacing: -0.3,
  },
  zones: { paddingBottom: tokens.space.sm },
  greeting: { gap: tokens.space.xs, marginTop: 92 }, // 原型 top:236 − headerRow 底(≈144)
  slot: { marginTop: 104 }, // 原型 404 卡槽 top:404 − 问候区底(≈300)
  entryCards: { marginTop: tokens.space.md }, // 原型 top:492 − 卡槽底(480) = 12
  eventBar: { marginTop: tokens.space.md }, // 原型 top:696 − 入口卡底(684) = 12
  greetingNameRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  greetingName: {
    color: tokens.home.titleText,
    fontSize: tokens.home.font.greetingName,
    fontWeight: '700',
  },
  greetingSub: {
    color: tokens.home.titleText,
    fontSize: tokens.home.font.greetingSub,
    fontWeight: '700',
  },
});
