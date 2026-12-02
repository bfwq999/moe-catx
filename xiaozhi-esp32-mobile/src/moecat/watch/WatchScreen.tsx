/**
 * Watch 屏（时钟表盘）—— moecat 体系内「时钟表盘」的唯一入口（AC-23）。
 * 20261113_watch-prototype-align 按原型 Watch.dc.html 逐元素对齐重写（API-CHA-03，
 * 推翻 20261112 DEC-3「对齐基准=冻结契约」；对齐基准=原型，内容清单驱动不硬编码款式）：
 *   · 预览圆盘（通用样式，AC-30/DEC-5）：直径 190、主题色 6px 描边 + 外发光 + 渐变底，
 *     内显实时时间/日期/星期（统一样式、不分款式、不随选中包切换）；
 *   · 两行开关卡片化（AC-31/DEC-4）：渐变卡片容器 + 标题 + 副标题（随开关态切换文案）+
 *     自绘 52×32 渐变开关（弃 RN Switch）；「按星期自动切换」绑定选中包类型并可点切换模式
 *     （开 → week 网格，关 → normal 网格；选包语义不变）；「24 小时制」仅 App 预览层（AC-29）；
 *   · 包列表 4 列网格（清单驱动，AC-32/CHK-4/CHK-5）：week 选中 → 7 张星期卡（统一样式、
 *     不区分今天）；normal 选中（或常态）→ 动态遍历服务端全部 normal 包（卡数 == 清单数、
 *     不硬编码 2/3/4，每卡封面缩略 + 包名，选中态描边 + 发光）；is_default「当前」角标保留；
 *   · 「应用到小泡泡」按钮三色渐变（AC-33）：applyClockPackage(id) → task_id → getClockProgress
 *     1s 间隔轮询，按钮内进度条+百分比；连续 120s 无字节进展判超时 → 顶部 inline banner；
 *     成功/失败终态复位轮询与按钮态（AC-28，链路零变更）。
 * 上行统一经 src/moecat/comm 封装（自动带 Bearer token；服务端按 token 解析默认设备）；
 * 文案键登记在本屏 i18n-entries.ts（唯一真源），色值/尺寸一律取 tokens.watch，页面零文案/色值字面量（S-1/S-8）。
 */
import React, { useEffect, useRef, useState } from 'react';
import { ActivityIndicator, Image, Pressable, ScrollView, StyleSheet, Text, View, useWindowDimensions } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, RadialGradient, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatTextKey } from '../i18n/schema';
import { getServerBaseUrl } from '../comm/serverConfig';
import {
  applyClockPackage,
  getClockProgress,
  getDeviceClockConfig,
  listClockPackages,
  setDeviceUse24h,
  type ClockPackage,
} from './api';

/** 进度轮询间隔：1s（AC-28） */
const POLL_INTERVAL_MS = 1000;
/** 兜底超时阈值：连续 120s 无字节进展判超时（AC-28） */
const POLL_TIMEOUT_MS = 120000;
/** 无总量（progress=-1）时的进度条占位百分比（AC-28） */
const PROGRESS_PLACEHOLDER_PCT = 40;
const MB = 1024 * 1024;

/** getDay()（0=周日）→ 星期文案键 */
const WEEKDAY_KEY_BY_DAY: Record<number, MoeCatTextKey> = {
  0: 'watch.weekday.sun',
  1: 'watch.weekday.mon',
  2: 'watch.weekday.tue',
  3: 'watch.weekday.wed',
  4: 'watch.weekday.thu',
  5: 'watch.weekday.fri',
  6: 'watch.weekday.sat',
};

/** 星期序号（1=周一 … 7=周日）→ 星期文案键（星期网格 7 卡固定生成，AC-32） */
const WEEKDAY_KEY_BY_NO: Record<number, MoeCatTextKey> = {
  1: 'watch.weekday.mon',
  2: 'watch.weekday.tue',
  3: 'watch.weekday.wed',
  4: 'watch.weekday.thu',
  5: 'watch.weekday.fri',
  6: 'watch.weekday.sat',
  7: 'watch.weekday.sun',
};

/** 按钮内进度呈现：pct=进度条宽度百分比、label=文案（百分比或 received/1MB） */
interface ProgressView {
  pct: number;
  label: string;
}

/** 轮询状态机内部态（ref 承载，卸载清理） */
interface PollState {
  timer: ReturnType<typeof setTimeout> | null;
  /** 上一次轮询的已下载字节（null=尚未采样） */
  lastBytes: number | null;
  /** 字节最后一次变化的时间戳（超时判定基准） */
  lastChangeAt: number;
  /** 终态/卸载后置真：已排定的回调直接返回 */
  stopped: boolean;
}

/** 两位补零 */
function pad2(n: number): string {
  return n < 10 ? `0${n}` : String(n);
}

/** 包封面绝对 URL（服务端 cover 为包内相对路径，按包 id 拼 asset 路由；data-model.md §5.5「包封面用包 id」） */
function clockCoverUrl(pkg: ClockPackage): string | null {
  if (!pkg.cover) return null;
  return `${getServerBaseUrl()}/xiaozhi/clock/asset/${pkg.id}/${pkg.cover}`;
}

/** week 包某天的主题封面 URL（按 items[weekday].theme_id + cover 拼 asset 路由；缺失回退包级封面） */
function weekdayCoverUrl(pkg: ClockPackage | null, weekday: number): string | null {
  const day = pkg?.items?.find((it) => it.weekday === weekday);
  if (day?.cover) {
    return `${getServerBaseUrl()}/xiaozhi/clock/asset/${day.theme_id}/${day.cover}`;
  }
  return pkg ? clockCoverUrl(pkg) : null;
}

/** 自绘 52×32 两态开关（AC-31/DEC-4，弃 RN Switch；沿 remind/RemindSwitch 先例） */
function WatchToggle(props: {
  on: boolean;
  onToggle: () => void;
  accessibilityLabel: string;
  testID: string;
}): React.ReactElement {
  const { on, onToggle, accessibilityLabel, testID } = props;
  const L = tokens.watch.layout;
  return (
    <Pressable
      onPress={onToggle}
      accessibilityRole="switch"
      accessibilityLabel={accessibilityLabel}
      accessibilityState={{ checked: on }}
      testID={testID}
      hitSlop={6}
      style={styles.toggleTrack}
    >
      {on ? (
        <Svg width={L.switchWidth} height={L.switchHeight} style={StyleSheet.absoluteFill}>
          <Defs>
            <LinearGradient id="watchToggleOnGradient" x1="0" y1="0" x2="1" y2="0">
              <Stop offset="0" stopColor={tokens.watch.switchOn[0]} />
              <Stop offset="1" stopColor={tokens.watch.switchOn[1]} />
            </LinearGradient>
          </Defs>
          <Rect x={0} y={0} width={L.switchWidth} height={L.switchHeight} rx={L.switchHeight / 2} fill="url(#watchToggleOnGradient)" />
        </Svg>
      ) : null}
      <View style={[styles.toggleKnob, on ? styles.toggleKnobOn : styles.toggleKnobOff]} />
    </Pressable>
  );
}

export function WatchScreen(): React.ReactElement {
  const t = useText();
  const { width: screenW } = useWindowDimensions();
  const [loading, setLoading] = useState(true);
  const [loadFailed, setLoadFailed] = useState(false);
  const [packages, setPackages] = useState<ClockPackage[]>([]);
  /** 当前选中包（默认取置顶项：server 已把 is_default 置顶） */
  const [selectedId, setSelectedId] = useState<string | null>(null);
  /** 24 小时制开关（仅 App 预览层呈现，AC-29；默认 24h） */
  const [use24h, setUse24h] = useState(true);
  /** 下发进行中（按钮禁用 + 进度呈现，AC-28） */
  const [pushing, setPushing] = useState(false);
  /** 按钮内进度（轮询中更新；终态清空） */
  const [progress, setProgress] = useState<ProgressView | null>(null);
  /** 顶部 inline banner（成功/失败/超时统一，不弹窗，AC-28） */
  const [banner, setBanner] = useState<{ kind: 'success' | 'error'; text: string } | null>(null);
  /** 本地时间（预览区呈现，AC-25/AC-29） */
  const [now, setNow] = useState(() => new Date());
  /** 进度轮询状态机（卸载/终态清理） */
  const pollRef = useRef<PollState | null>(null);

  useEffect(() => {
    void load();
    // 预览时间随分钟刷新（30s 粒度足够呈现 mm 级变化）
    const timer = setInterval(() => setNow(new Date()), 30000);
    return () => {
      clearInterval(timer);
      // 卸载清理：终止轮询状态机（AC-28 终态复位的一部分）
      const poll = pollRef.current;
      if (poll?.timer) clearTimeout(poll.timer);
      if (poll) poll.stopped = true;
      pollRef.current = null;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  /**
   * 拉取主题包清单 + 设备端表盘配置（20261126_clock-device-config）：
   * 并行取 list 与 device-config，选中态以设备真源（package_id）优先——设备不可达
   * 时降级服务端 is_default 置顶项；24h 制式以设备上报为准（null 保持本地缺省）。
   * silent=true 时不整屏进加载态（应用后原地刷新），且失败不再切整页错误态
   * （缺陷修复：原实现 loadFailed 吞整页致「应用到小泡泡」按钮消失），只挂 banner。
   */
  async function load(silent = false): Promise<void> {
    if (!silent) {
      setLoading(true);
    }
    setLoadFailed(false);
    try {
      const [listRes, cfgRes] = await Promise.all([
        listClockPackages(),
        getDeviceClockConfig().catch(() => null),
      ]);
      if (listRes.ok && listRes.data) {
        // legacy 形状兼容：items 键（客户端 fixture 形状）/ data 键（服务端 handle_list 原始体）并存
        const raw = listRes.data as { items?: ClockPackage[]; data?: ClockPackage[] };
        const items = raw.items ?? raw.data ?? [];
        // 客户端兜底排序：is_default 置顶（server 已排，双保险）
        const sorted = [...items].sort(
          (a, b) => (b.is_default === true ? 1 : 0) - (a.is_default === true ? 1 : 0),
        );
        setPackages(sorted);
        setSelectedId((prev) => {
          // 设备真源优先：设备上报的当前包 id 命中清单时恢复它（覆盖置顶项缺省）
          const cfg = cfgRes?.ok ? cfgRes.data : null;
          const devPkg = cfg?.package_id ?? '';
          if (devPkg && sorted.some((p) => p.id === devPkg)) {
            return devPkg;
          }
          return prev && sorted.some((p) => p.id === prev) ? prev : (sorted[0]?.id ?? null);
        });
        // 24h 制式：设备真源优先（mirror 降级时 use_24h=null，保持本地缺省 24h）
        const cfg = cfgRes?.ok ? cfgRes.data : null;
        if (cfg?.use_24h !== null && cfg?.use_24h !== undefined) {
          setUse24h(cfg.use_24h);
        }
      } else if (silent) {
        // 原地刷新失败：不切整页错误态（保住按钮与列表），banner 提示
        setBanner({ kind: 'error', text: listRes.message ?? listRes.code ?? t('watch.banner.failed') });
      } else {
        setLoadFailed(true);
      }
    } catch {
      if (!silent) {
        setLoadFailed(true);
      } else {
        setBanner({ kind: 'error', text: t('watch.banner.failed') });
      }
    } finally {
      setLoading(false);
    }
  }

  /** 切换 24 小时制（20261126_clock-device-config）：先写设备端真源再呈现，失败回滚并 banner 提示 */
  async function toggleUse24h(next: boolean): Promise<void> {
    const prev = use24h;
    setUse24h(next);   // 乐观更新（预览即时响应）
    const res = await setDeviceUse24h(next);
    if (!res.ok) {
      setUse24h(prev);   // 设备未落盘：回滚乐观态（真源不变不得假显示）
      setBanner({ kind: 'error', text: res.message ?? res.code ?? t('watch.banner.failed') });
    }
  }

  /** 终止轮询状态机（终态/卸载共用） */
  function stopPolling(): void {
    const poll = pollRef.current;
    if (poll?.timer) clearTimeout(poll.timer);
    if (poll) poll.stopped = true;
    pollRef.current = null;
  }

  /** 排定下一次 1s 轮询（AC-28 间隔） */
  function scheduleNextPoll(taskId: string): void {
    const poll = pollRef.current;
    if (!poll || poll.stopped) return;
    poll.timer = setTimeout(() => {
      void pollOnce(taskId);
    }, POLL_INTERVAL_MS);
  }

  /** 单次轮询：更新按钮内进度 / 终态复位 / 120s 无字节进展判超时（AC-28） */
  async function pollOnce(taskId: string): Promise<void> {
    const poll = pollRef.current;
    if (!poll || poll.stopped) return;
    const res = await getClockProgress(taskId);
    if (pollRef.current === null || pollRef.current.stopped) return;
    if (!res.ok || !res.data?.task) {
      stopPolling();
      setPushing(false);
      setProgress(null);
      setBanner({ kind: 'error', text: res.message ?? res.code ?? t('watch.banner.failed') });
      return;
    }
    const task = res.data.task;
    if (task.status === 'completed') {
      // 成功终态：复位轮询与按钮态 + 成功 banner + 原地刷新清单（is_default 随绑定回写变化）
      stopPolling();
      setPushing(false);
      setProgress(null);
      setBanner({ kind: 'success', text: t('watch.banner.success') });
      void load(true);
      return;
    }
    if (task.status === 'failed') {
      stopPolling();
      setPushing(false);
      setProgress(null);
      setBanner({ kind: 'error', text: task.detail ?? res.message ?? t('watch.banner.failed') });
      return;
    }
    // 进行中：更新按钮内进度（progress>=0 百分比；-1 无总量 → 40% 占位 + received/1MB，AC-28）
    setProgress(describeProgress(task, t));
    // 超时判定：连续 120s 无任何字节进展（received 不变）
    if (poll.lastBytes === null || task.received !== poll.lastBytes) {
      poll.lastBytes = task.received;
      poll.lastChangeAt = Date.now();
    } else if (Date.now() - poll.lastChangeAt >= POLL_TIMEOUT_MS) {
      stopPolling();
      setPushing(false);
      setProgress(null);
      setBanner({ kind: 'error', text: t('watch.error.progress_timeout') });
      return;
    }
    scheduleNextPoll(taskId);
  }

  /** 应用当前选中包到默认设备（「应用到小泡泡」，AC-28） */
  async function apply(id: string): Promise<void> {
    if (pushing) return;
    setSelectedId(id); // 应用的包即选中包（联动星期开关与网格模式）
    setBanner(null);
    setProgress(null);
    setPushing(true);
    const res = await applyClockPackage(id);
    if (!res.ok) {
      // 失败：banner 展示服务端 message/code，复位按钮态
      setPushing(false);
      setBanner({ kind: 'error', text: res.message ?? res.code ?? t('watch.banner.failed') });
      return;
    }
    // 异步语义：task_id 非空 → 启动 1s 间隔轮询（pushing 保持至终态）
    const taskId = (res.data as { task_id?: string } | undefined)?.task_id;
    if (taskId) {
      pollRef.current = { timer: null, lastBytes: null, lastChangeAt: Date.now(), stopped: false };
      scheduleNextPoll(taskId);
      return;
    }
    // 同步语义：无 task_id 视为已完成（mobile-api §1.2）
    setPushing(false);
    setBanner({ kind: 'success', text: t('watch.banner.success') });
    void load(true);
  }

  /** 选中包对象 */
  const selectedPack: ClockPackage | null = packages.find((p) => p.id === selectedId) ?? null;
  /** week 模式 = 选中 week 包（开关开启指示，AC-25；模式与选中包类型唯一绑定） */
  const isWeekSelected = selectedPack?.package_type === 'week';
  /** normal 模式网格的包：动态遍历服务端全部 normal 包（清单驱动、数量不预设，AC-32/CHK-5） */
  const normalPackages = packages.filter((p) => p.package_type === 'normal');

  /** 「按星期自动切换」自绘开关点按：开 → 选中第一个 week 包；关 → 选中第一个 normal 包（选包语义不变，AC-32） */
  function toggleWeekMode(on: boolean): void {
    if (on) {
      const weekPack = packages.find((p) => p.package_type === 'week');
      if (weekPack) setSelectedId(weekPack.id);
      return;
    }
    const normalPack = normalPackages[0];
    if (normalPack) setSelectedId(normalPack.id);
  }

  /** 预览文本（本地时间；24h↔12h 由开关只切格式，AC-29） */
  const timeText = formatTimeText(now, use24h, t);
  const dateText = t('watch.date', { m: now.getMonth() + 1, d: now.getDate() });
  const weekdayText = t(WEEKDAY_KEY_BY_DAY[now.getDay()] ?? 'watch.weekday.mon');

  /** 网格 4 列卡宽（inset/gap 取间距令牌，卡宽随屏宽自适应） */
  const inset = tokens.space.md;
  const gap = tokens.space.sm;
  const cardW = Math.floor((screenW - inset * 2 - gap * (tokens.watch.layout.gridColumns - 1)) / tokens.watch.layout.gridColumns);

  if (loading) {
    return (
      <ScrollView style={[styles.screen, { backgroundColor: tokens.bg }]} testID="watch-screen">
        <ActivityIndicator testID="watch-loading" style={styles.loading} color={tokens.accent} />
      </ScrollView>
    );
  }
  if (loadFailed) {
    return (
      <ScrollView style={[styles.screen, { backgroundColor: tokens.bg }]} testID="watch-screen">
        <Text style={styles.error} testID="watch-error">
          {t('watch.error.load')}
        </Text>
        {/* 20261126_clock-device-config 缺陷修复：失败分支保留重试入口，不再吞整页 */}
        <Pressable
          testID="watch-retry-btn"
          onPress={() => void load()}
          style={[styles.retryBtn, { backgroundColor: tokens.accent }]}
          accessibilityLabel={t('watch.error.retry')}
        >
          <Text style={[styles.retryText, { color: tokens.bg }]}>{t('watch.error.retry')}</Text>
        </Pressable>
      </ScrollView>
    );
  }

  return (
    <ScrollView style={[styles.screen, { backgroundColor: tokens.bg }]} testID="watch-screen">
      {/* 顶部 inline banner：成功/失败/超时统一（不弹窗，AC-28） */}
      {banner ? (
        <View
          testID="watch-banner"
          style={[styles.banner, { backgroundColor: banner.kind === 'success' ? tokens.ok : tokens.err }]}
        >
          <Text style={styles.bannerText}>{banner.text}</Text>
        </View>
      ) : null}

      {/* 预览圆盘：通用样式（直径 190 / 主题色 6px 描边 / 外发光 / 渐变底），内显实时时间/日期/星期（AC-30/DEC-5，不分款式） */}
      <View style={[styles.dialWrap, { shadowColor: tokens.watch.dialGlow }]} testID="watch-preview-dial">
        <Svg width={tokens.watch.layout.dialSize} height={tokens.watch.layout.dialSize}>
          <Defs>
            <RadialGradient id="watchDialBg" cx="50%" cy="35%" rx="50%" ry="50%">
              <Stop offset="0" stopColor={tokens.watch.dialBg[0]} />
              <Stop offset="1" stopColor={tokens.watch.dialBg[1]} />
            </RadialGradient>
          </Defs>
          <Circle
            cx={tokens.watch.layout.dialSize / 2}
            cy={tokens.watch.layout.dialSize / 2}
            r={(tokens.watch.layout.dialSize - tokens.watch.layout.dialBorder) / 2}
            fill="url(#watchDialBg)"
            stroke={tokens.accent}
            strokeWidth={tokens.watch.layout.dialBorder}
          />
        </Svg>
        <View style={styles.dialTextWrap} pointerEvents="none">
          <Text style={[styles.dialTime, { color: tokens.text }]} testID="watch-dial-time">
            {timeText}
          </Text>
          <Text style={[styles.dialDate, { color: tokens.subText }]} testID="watch-dial-date">
            {dateText}
          </Text>
          <Text style={[styles.dialWeekday, { color: tokens.subText }]} testID="watch-dial-weekday">
            {weekdayText}
          </Text>
        </View>
      </View>

      {/* 「按星期自动切换」开关卡片（AC-31/DEC-4）：标题 + 副标题随态切换 + 自绘渐变开关；开关绑定选中包类型，可点切换模式 */}
      <View
        style={[styles.switchCard, { backgroundColor: tokens.watch.switchCardBg, borderColor: tokens.watch.switchCardBorder }]}
        testID="watch-switch-row-auto"
      >
        <View style={styles.switchCardText}>
          <Text style={[styles.switchTitle, { color: tokens.watch.switchTitle }]}>{t('watch.auto.week')}</Text>
          <Text
            style={[styles.switchSub, { color: isWeekSelected ? tokens.watch.switchSubOn : tokens.watch.switchSubOff }]}
            testID="watch-switch-sub-auto"
          >
            {t(isWeekSelected ? 'watch.auto.on' : 'watch.auto.off')}
          </Text>
        </View>
        <WatchToggle
          on={isWeekSelected}
          onToggle={() => toggleWeekMode(!isWeekSelected)}
          accessibilityLabel={t('watch.auto.week')}
          testID="watch-switch-thumb-auto"
        />
      </View>

      {/* 「24 小时制」开关卡片（AC-29 仅 App 预览层；副标题固定提示文案，AC-31） */}
      <View
        style={[styles.switchCard, { backgroundColor: tokens.watch.switchCardBg, borderColor: tokens.watch.switchCardBorder }]}
        testID="watch-switch-row-24h"
      >
        <View style={styles.switchCardText}>
          <Text style={[styles.switchTitle, { color: tokens.watch.switchTitle }]}>{t('watch.hour24')}</Text>
          <Text
            style={[styles.switchSub, { color: use24h ? tokens.watch.switchSubOn : tokens.watch.switchSubOff }]}
            testID="watch-switch-sub-24h"
          >
            {t('watch.hour24.hint')}
          </Text>
        </View>
        <WatchToggle
          on={use24h}
          onToggle={() => void toggleUse24h(!use24h)}
          accessibilityLabel={t('watch.hour24')}
          testID="watch-switch-thumb-24h"
        />
      </View>

      {/* 包列表 4 列网格（清单驱动，AC-32/CHK-4/CHK-5）：week 选中 → 7 张星期卡；normal 选中（或常态）→ N 张包卡 */}
      {isWeekSelected ? (
        <View style={[styles.grid, { marginHorizontal: inset, gap }]} testID="watch-week-grid">
          {[1, 2, 3, 4, 5, 6, 7].map((weekday) => (
            <View
              key={weekday}
              style={[
                styles.weekCard,
                { width: cardW, backgroundColor: tokens.watch.weekCardBg, borderColor: tokens.watch.weekCardBorder },
              ]}
              testID={`watch-week-card-${weekday}`}
            >
              <WeekCardCover url={weekdayCoverUrl(selectedPack, weekday)} />
              <Text style={[styles.weekCardName, { color: tokens.text }]} numberOfLines={1}>
                {t(WEEKDAY_KEY_BY_NO[weekday] ?? 'watch.weekday.mon')}
              </Text>
            </View>
          ))}
        </View>
      ) : normalPackages.length === 0 ? (
        <Text style={[styles.empty, { color: tokens.subText, marginHorizontal: inset }]} testID="watch-empty">
          {t('watch.empty')}
        </Text>
      ) : (
        <View style={[styles.grid, { marginHorizontal: inset, gap }]} testID="watch-normal-grid">
          {normalPackages.map((p) => {
            const selected = p.id === selectedId;
            return (
              <Pressable
                key={p.id}
                testID={`watch-pkg-card-${p.id}`}
                onPress={() => setSelectedId(p.id)}
                style={[
                  styles.pkgCard,
                  {
                    width: cardW,
                    backgroundColor: selected ? tokens.watch.pkgCardSelectedBg : tokens.watch.pkgCardBg,
                    borderColor: selected ? tokens.watch.pkgCardSelectedBorder : tokens.watch.pkgCardBorder,
                    shadowColor: selected ? tokens.watch.pkgCardSelectedGlow : 'transparent',
                  },
                  selected ? styles.pkgCardSelected : null,
                ]}
              >
                <PkgCardCover url={clockCoverUrl(p)} />
                <Text style={[styles.pkgCardName, { color: tokens.text }]} numberOfLines={1}>
                  {p.name}
                </Text>
                {p.is_default === true ? (
                  <View style={[styles.badgeCurrent, { backgroundColor: tokens.accent }]} testID="watch-badge-current">
                    <Text style={styles.badgeCurrentText}>{t('watch.badge.current')}</Text>
                  </View>
                ) : null}
                {selected ? (
                  <Text style={[styles.check, { color: tokens.accent }]} testID="watch-check">
                    {t('watch.check')}
                  </Text>
                ) : null}
              </Pressable>
            );
          })}
        </View>
      )}

      {/* 「应用到小泡泡」按钮：三色渐变 + 圆角 28 + 高 56 + 阴影（AC-33）；pushing 期间禁用 + 按钮内进度（AC-28） */}
      <Pressable
        testID="watch-apply-btn"
        onPress={() => {
          if (selectedId) void apply(selectedId);
        }}
        disabled={pushing || selectedId === null}
        style={[
          styles.applyBtn,
          {
            height: tokens.watch.applyHeight,
            borderRadius: tokens.watch.applyRadius,
            marginHorizontal: inset,
            shadowColor: tokens.watch.applyShadow,
          },
          pushing ? styles.applyBtnDisabled : null,
        ]}
        accessibilityLabel={t('watch.apply.device')}
      >
        {pushing && progress ? (
          <View style={styles.progressWrap} testID="watch-progress">
            <View style={styles.progressTrack}>
              <View
                style={[styles.progressFill, { backgroundColor: tokens.bg, width: `${progress.pct}%` }]}
                testID="watch-progress-bar"
              />
            </View>
            <Text style={[styles.progressText, { color: tokens.bg }]}>{progress.label}</Text>
          </View>
        ) : pushing ? (
          <ActivityIndicator color={tokens.bg} size="small" />
        ) : (
          <>
            <Svg width={screenW - inset * 2} height={tokens.watch.applyHeight} style={StyleSheet.absoluteFill}>
              <Defs>
                <LinearGradient id="watchApplyGradient" x1="0" y1="0" x2="1" y2="0">
                  <Stop offset="0" stopColor={tokens.watch.applyGradient[0]} />
                  <Stop offset="0.6" stopColor={tokens.watch.applyGradient[1]} />
                  <Stop offset="1" stopColor={tokens.watch.applyGradient[2]} />
                </LinearGradient>
              </Defs>
              <Rect
                x={0}
                y={0}
                width={screenW - inset * 2}
                height={tokens.watch.applyHeight}
                rx={tokens.watch.applyRadius}
                fill="url(#watchApplyGradient)"
              />
            </Svg>
            <Text style={[styles.applyText, { color: tokens.bg }]}>{t('watch.apply.device')}</Text>
          </>
        )}
      </Pressable>
    </ScrollView>
  );
}

/** 星期卡封面缩略（week 包 cover，七张卡同源统一样式；缺失时占位圆） */
function WeekCardCover({ url }: { url: string | null }): React.ReactElement {
  if (url) {
    return <Image source={{ uri: url }} style={styles.cardCover} resizeMode="cover" />;
  }
  return <View style={[styles.cardCover, styles.cardCoverPlaceholder]} />;
}

/** normal 包卡封面缩略（包 cover 按包 id 拼 asset 路由；缺失时占位圆） */
function PkgCardCover({ url }: { url: string | null }): React.ReactElement {
  if (url) {
    return <Image source={{ uri: url }} style={styles.cardCover} resizeMode="cover" />;
  }
  return <View style={[styles.cardCover, styles.cardCoverPlaceholder]} />;
}

/** 预览时间文本：24h → HH:mm；12h → 上午/下午 + h:mm（AC-29） */
function formatTimeText(
  d: Date,
  use24h: boolean,
  t: (key: MoeCatTextKey, params?: Record<string, string | number>) => string,
): string {
  const h24 = d.getHours();
  if (use24h) {
    return `${pad2(h24)}:${pad2(d.getMinutes())}`;
  }
  const isAm = h24 < 12;
  const h12 = h24 % 12 === 0 ? 12 : h24 % 12;
  return `${t(isAm ? 'watch.time.am' : 'watch.time.pm')} ${h12}:${pad2(d.getMinutes())}`;
}

/** 按钮内进度呈现（AC-28）：progress>=0 百分比；-1 无总量 → 40% 占位 + received/1MB */
function describeProgress(
  task: ClockProgressTaskShape,
  t: (key: MoeCatTextKey, params?: Record<string, string | number>) => string,
): ProgressView {
  if (task.progress >= 0) {
    const pct = Math.min(100, Math.max(0, task.progress));
    return { pct, label: `${task.progress}%` };
  }
  const mb = (task.received / MB).toFixed(1);
  return { pct: PROGRESS_PLACEHOLDER_PCT, label: t('watch.progress.mb1', { r: mb }) };
}

/** describeProgress 只消费 progress/received 两个字段（结构化最小形状，避免整类型耦合） */
interface ClockProgressTaskShape {
  progress: number;
  received: number;
}

const styles = StyleSheet.create({
  screen: { flex: 1 },
  loading: { marginTop: 48 },
  error: { marginTop: 32, textAlign: 'center', color: tokens.err },
  banner: { margin: 16, padding: 12, borderRadius: 12 },
  bannerText: { color: tokens.bg, fontSize: 13, fontWeight: '600' },
  // 预览圆盘（通用样式，AC-30）：外发光 + 居中
  dialWrap: {
    alignItems: 'center',
    marginTop: 16,
    shadowOpacity: 0.9,
    shadowRadius: 18,
    shadowOffset: { width: 0, height: 0 },
  },
  dialTextWrap: { position: 'absolute', alignItems: 'center', justifyContent: 'center', height: '100%', width: '100%' },
  dialTime: { fontSize: 40, fontWeight: '700' },
  dialDate: { fontSize: 15, marginTop: 4 },
  dialWeekday: { fontSize: 13, marginTop: 2 },
  // 两行开关卡片（AC-31/DEC-4）
  switchCard: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    marginHorizontal: 16,
    marginTop: 16,
    paddingHorizontal: 14,
    paddingVertical: 12,
    borderRadius: tokens.watch.switchCardRadius,
    borderWidth: 1,
  },
  switchCardText: { flex: 1, gap: 4 },
  switchTitle: { fontSize: 15, fontWeight: '600' },
  switchSub: { fontSize: 12 },
  toggleTrack: {
    width: tokens.watch.layout.switchWidth,
    height: tokens.watch.layout.switchHeight,
    borderRadius: tokens.watch.layout.switchHeight / 2,
    backgroundColor: tokens.watch.switchOff,
    justifyContent: 'center',
  },
  toggleKnob: {
    width: tokens.watch.layout.switchHeight - 6,
    height: tokens.watch.layout.switchHeight - 6,
    borderRadius: (tokens.watch.layout.switchHeight - 6) / 2,
    backgroundColor: tokens.watch.switchKnob,
    position: 'absolute',
    top: 3,
  },
  toggleKnobOn: { left: tokens.watch.layout.switchWidth - tokens.watch.layout.switchHeight + 3 },
  toggleKnobOff: { left: 3 },
  // 包列表 4 列网格（清单驱动，AC-32）
  grid: { flexDirection: 'row', flexWrap: 'wrap', marginTop: 16, rowGap: tokens.space.sm },
  weekCard: {
    borderWidth: 1,
    borderRadius: 14,
    paddingVertical: 10,
    alignItems: 'center',
    gap: 6,
  },
  pkgCard: {
    borderWidth: 1,
    borderRadius: 14,
    paddingVertical: 10,
    paddingHorizontal: 6,
    alignItems: 'center',
    gap: 6,
    shadowOpacity: 0.8,
    shadowRadius: 8,
    shadowOffset: { width: 0, height: 0 },
  },
  pkgCardSelected: { elevation: 4 },
  cardCover: { width: tokens.watch.layout.pkgThumb, height: tokens.watch.layout.pkgThumb, borderRadius: tokens.watch.layout.pkgThumb / 2 },
  cardCoverPlaceholder: { backgroundColor: tokens.line },
  weekCardName: { fontSize: 12 },
  pkgCardName: { fontSize: 12, fontWeight: '600' },
  badgeCurrent: { position: 'absolute', top: 4, left: 6, paddingHorizontal: 6, paddingVertical: 1, borderRadius: 8 },
  badgeCurrentText: { color: tokens.bg, fontSize: 10, fontWeight: '700' },
  check: { position: 'absolute', top: 4, right: 6, fontSize: 14, fontWeight: '700' },
  empty: { fontSize: 13, marginTop: 20 },
  // 清单加载失败的重试按钮（20261126_clock-device-config：失败分支不再吞整页）
  retryBtn: {
    marginTop: 20,
    marginHorizontal: tokens.space.md,
    paddingVertical: 12,
    borderRadius: tokens.radius.md,
    alignItems: 'center',
  },
  retryText: { fontSize: 15, fontWeight: '600' },
  // 应用按钮（AC-33 三色渐变）
  applyBtn: {
    marginTop: 20,
    marginBottom: 24,
    alignItems: 'center',
    justifyContent: 'center',
    overflow: 'hidden',
    shadowOpacity: 0.7,
    shadowRadius: 12,
    shadowOffset: { width: 0, height: 4 },
  },
  applyBtnDisabled: { opacity: 0.7 },
  applyText: { fontSize: 16, fontWeight: '700' },
  progressWrap: { flexDirection: 'row', alignItems: 'center', alignSelf: 'stretch', paddingHorizontal: 12 },
  progressTrack: { flex: 1, height: 8, borderRadius: 4, backgroundColor: tokens.bg, opacity: 0.35, overflow: 'hidden' },
  progressFill: { height: 8, borderRadius: 4 },
  progressText: { fontSize: 13, fontWeight: '700', marginLeft: 10 },
});
