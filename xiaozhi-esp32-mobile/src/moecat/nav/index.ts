/**
 * 导航辅助（api.md API-4）：navigateTo / goBack / Android 返回键口径（AC-33）。
 * 页面不得自造路由名——只经这里导航；导航单例引用由 MoeCatApp 装配时注入。
 */
import { BackHandler, Platform } from 'react-native';
import { findScreen, MAIN_TABS } from './registry';
import type { MoeCatScreenId } from './registry';

/** 最小导航接口（兼容 bottom-tabs 与 native-stack 的 navigate/goBack/canGoBack） */
export interface NavRefLike {
  navigate: (name: string, params?: Record<string, unknown>) => void;
  /** 同栈主页面状态交换用（如 Main ↔ Offline 离线分支；保持栈根 index=0，导航呈现不变，AC-4） */
  replace: (name: string, params?: Record<string, unknown>) => void;
  goBack: () => void;
  canGoBack: () => boolean;
  getCurrentRoute?: () => { name: string } | undefined;
  /** 导航状态树（AC-33 判「聚焦栈深度」用；容器级 canGoBack 会被 Tab 切换历史污染，不可用） */
  getState?: () => { index?: number; routes?: Array<{ name?: string; state?: { index?: number } }> } | undefined;
}

let navRef: NavRefLike | null = null;

/**
 * 跨主入口两步定向的定向压栈单定时器（AC-106 分帧退避；仅导航 dispatch 时序用途，
 * 非常驻机制——新一次跨主入口导航或装配切换/卸载都会取消未决定时器）。
 */
let crossTabPushTimer: ReturnType<typeof setTimeout> | null = null;

/** MoeCatApp 装配时注入导航引用（机制内部装配点，页面不触碰） */
export function __setNavRef(ref: NavRefLike | null): void {
  navRef = ref;
  // 装配切换/卸载时取消未决的跨主入口定向压栈（分帧退避定时器绑定原装配，
  // 防止陈旧 dispatch 落到新装配——卸载后原容器引用已置空，取消即源头消除误投）
  if (crossTabPushTimer !== null) {
    clearTimeout(crossTabPushTimer);
    crossTabPushTimer = null;
  }
}

/** 聚焦栈深度 > 0 = 当前在子页（AC-33 判据；bottom-tabs 状态树的嵌套 index） */
function isFocusedInSubPage(): boolean {
  const state = navRef?.getState?.();
  if (!state) return false;
  const focused = state.routes?.[state.index ?? 0];
  const nested = focused?.state;
  return !!nested && (nested.index ?? 0) > 0;
}

/** 当前聚焦的主入口栈名（bottom-tabs 状态树根层 index；无状态树时返回 undefined） */
function currentFocusedTab(): string | undefined {
  const state = navRef?.getState?.();
  return state?.routes?.[state.index ?? 0]?.name;
}

/** 初始主入口（装配挂载即聚焦；MAIN_TABS 首位，装配同步窗口内唯一已初始化的栈）。
 *  运行期惰性求值——nav/index ↔ registry ↔ 屏文件存在模块循环，模块求值期取 MAIN_TABS 会拿到未初始化绑定。 */
function initialTab(): string {
  return MAIN_TABS[0]?.tab ?? 'home';
}

/**
 * 目标主入口栈是否已初始化（AC-106 两步定向 vs 既有一步嵌套的分派判据）：
 * bottom-tabs 状态树中该 tab 路由的嵌套 state 存在 = 已初始化（曾聚焦或为聚焦栈）；
 * 容器状态树尚未就绪（装配后同步窗口，getState() 为 undefined）时只有初始主入口栈已初始化。
 */
function isTabStackInitialized(tab: string): boolean {
  const state = navRef?.getState?.();
  if (state) {
    const route = state.routes?.find((r) => r?.name === tab);
    return route?.state != null;
  }
  return tab === initialTab();
}

/** 页面导航：未登记 id 不导航、不渲染空页（开发日志 warn，api.md API-4） */
export function navigateTo(id: MoeCatScreenId, params?: Record<string, unknown>): void {
  const def = findScreen(id);
  if (!def) {
    console.warn(`[moecat/nav] 未登记屏 id，忽略导航: ${id}`);
    return;
  }
  if (!navRef) {
    console.warn('[moecat/nav] 导航容器未就绪，忽略导航');
    return;
  }
  // 跨主入口（AC-106，20261112_cross-tab-back）：按乙栈是否已初始化分派——
  // ① 乙栈已初始化（曾聚焦/为聚焦栈）：保持既有一步嵌套语法 navigate(tab, { screen: id })，
  //    同 tick 生效（历史口径，已访问过目标主入口则一切正常）；
  // ② 乙栈 lazy 未初始化（从未被访问，state 缺失）：一步嵌套语法会把目标屏设为该栈【栈根】
  //    （index=0 无历史），呈现正常但 isFocusedInSubPage() 判 false、返回恒无效（AC-106 缺陷，
  //    IT-17① 先红复现）——改两步定向：先 navigate(tab) 聚焦并初始化乙栈（至其根屏），
  //    再定向 navigate(id, params) 压子页。
  // 时序（D-CHA-13，IT-17 装配实测定夺）：容器级 dispatch 经 React 导航状态机，同 tick 连发
  // 第二步会读到旧聚焦态（既往最小复现），故两步定向的第二步退避分帧——待乙栈初始化后压栈。
  if (def.tab && def.tab !== currentFocusedTab()) {
    if (isTabStackInitialized(def.tab)) {
      navRef.navigate(def.tab, { screen: id, params });
    } else {
      if (crossTabPushTimer !== null) {
        clearTimeout(crossTabPushTimer);
        crossTabPushTimer = null;
      }
      const refAtSchedule = navRef; // 分帧回调绑定排程时的装配（卸载后容器引用置空，误投无操作）
      refAtSchedule.navigate(def.tab);
      crossTabPushTimer = setTimeout(() => {
        crossTabPushTimer = null;
        refAtSchedule.navigate(id, params);
      }, 0);
    }
  } else if (def.kind === 'main') {
    navRef.replace(id, params);
  } else {
    navRef.navigate(id, params);
  }
}

/**
 * 页面返回：栈内可弹则逐层弹（AC-6~AC-8）；栈空（根）再返回保持不变、不弹空、不退出主界面（AC-7）。
 */
export function goBack(): void {
  if (!navRef) return;
  if (isFocusedInSubPage()) {
    navRef.goBack();
  }
  // 栈根：保持不变（AC-7 判据）
}

/**
 * Android 系统返回键口径（AC-33，CHK-1 定稿）：
 * - 子页内返回 → 逐层返回（交给 native-stack 默认行为，不消费）
 * - 主页面（非首页）按返回 → 回首页主入口（消费事件、切 Tab）
 * - 已在首页主入口按返回 → 退出应用（不消费，交给系统默认退出）
 * 仅 Android 注册；其余平台不注册该行为。
 */
export function registerAndroidBackHandler(): () => void {
  if (Platform.OS !== 'android') {
    return () => {};
  }
  const handler = (): boolean => {
    if (!navRef) return false;
    if (isFocusedInSubPage()) {
      return false; // 子页：交给栈默认逐层返回（AC-6~AC-8）
    }
    const current = navRef.getCurrentRoute?.()?.name;
    if (current && current !== 'Main') {
      // 非首页主入口 → 回首页（AC-33；嵌套单次语法，同 tick 生效）
      navRef.navigate('home', { screen: 'Main' });
      return true;
    }
    return false; // 首页 → 交给系统退出应用（AC-33）
  };
  const subscription = BackHandler.addEventListener('hardwareBackPress', handler);
  return () => {
    subscription.remove();
  };
}
