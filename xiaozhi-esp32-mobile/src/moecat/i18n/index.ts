/**
 * 多语言统一取用入口（api.md API-11 / data-model.md §8）。
 * DEC-10 定稿：取值与插值复用 `i18next`（**语言探测器与持久化后端显式禁用**——语言状态唯一真源在状态中心分区，
 * 语言只经 setLanguage() 写入，INV-12/AC-40）；DEC-11 定稿：固定默认语种 `zh`（机制层常量声明、装配可配置）。
 * 回落链：当前语言 → 默认语言 → 键名兜底，每级回落留可观察记录（AC-39）。
 * 语言支线与通信支线完全解耦：取值/切换不发请求、不发帧（INV-2/INV-10 不受影响）。
 */
import i18next from 'i18next';
import { useSyncExternalStore } from 'react';
import { store, registerSlice } from '../store/store';
import './locales'; // 触发语种登记链（当前为空登记处）
import { hasLocale, localeValue, setLocaleSyncHook, syncAllLocalesToI18n } from './locales/register';
import type { MoeCatTextKey } from './schema';

/** 语言分区（CHK-14 定稿：由首个需要它的归属需求装配时注册；机制层零内置分区，AC-28） */
export const LANGUAGE_SLICE_ID = 'language';
/** DEC-11 定稿：固定默认语种（回落链终点；非预置语种——该语种取值文件仍由归属需求提供） */
export const DEFAULT_LANGUAGE = 'zh';

let configured = false;
let i18nOwner = 'moecat-i18n-装配';

/** 装配入口：注册语言分区（幂等）+ 初始化 i18next（探测器/后端禁用、initImmediate 同步完成）。owner = 注册方需求 ID */
export function registerLanguageSlice(owner?: string): void {
  if (owner) i18nOwner = owner;
  try {
    store.read(LANGUAGE_SLICE_ID);
  } catch {
    try {
      registerSlice({
        id: LANGUAGE_SLICE_ID,
        initial: { lang: DEFAULT_LANGUAGE },
        owner: i18nOwner,
        // CHK-14③：本条不持久化；记住上次选择由归属需求在自己的分区声明上扩展（persist 声明位）
      });
    } catch {
      // 已注册——容忍（如测试先行注册）
    }
  }
  // 语种表桥接进 i18next（DEC-10 取值/插值复用；不引入任何 detector/backend 插件）——
  // **幂等**：每次装配都确保 hook 就位（reset 后恢复；registerLocale 均经此桥接入 i18next）
  setLocaleSyncHook((lang, table) => {
    i18next.addResourceBundle(lang, 'translation', table, true, true);
  });
  if (!configured) {
    configured = true;
    i18next.init({
      lng: DEFAULT_LANGUAGE,
      fallbackLng: DEFAULT_LANGUAGE,
      lowerCaseLng: true, // 语种标识全小写（BCP-47 规范化会把 it-en 折成 it-EN 导致 bundle miss——DEC-12 语种 id 为小写）
      resources: {},
      interpolation: { escapeValue: false },
      // 不引入 i18next-browser-languagedetector / 任何 backend：探测与持久化显式禁用（DEC-10）
    });
  }
  syncAllLocalesToI18n(); // 幂等补同步（含注册早于 init 的语种）
}

/** 分区缺失态的稳定快照（useSyncExternalStore 需要引用稳定，否则无限重渲染） */
const FALLBACK_LANGUAGE_STATE = { lang: DEFAULT_LANGUAGE };

function ensureRegistered(): void {
  if (!configured) {
    // 容错装配：未显式注册时按缺省 owner 装配（零预置语种状态仍可启动，AC-40/AC-31）
    registerLanguageSlice();
    return;
  }
  // 分区被复位（如测试 reset）而装配标志仍在——补注册分区（幂等容错）
  try {
    store.read(LANGUAGE_SLICE_ID);
  } catch {
    try {
      registerSlice({ id: LANGUAGE_SLICE_ID, initial: { lang: DEFAULT_LANGUAGE }, owner: i18nOwner });
    } catch {
      // 已由并发路径注册——容忍
    }
  }
}

function currentLanguage(): string {
  ensureRegistered();
  try {
    const state = store.read<{ lang: string }>(LANGUAGE_SLICE_ID);
    return state?.lang ?? DEFAULT_LANGUAGE;
  } catch {
    return DEFAULT_LANGUAGE;
  }
}

/** 当前语言（只读；唯一真源 = 状态中心语言分区，AC-40） */
export function getLanguage(): string {
  return currentLanguage();
}

/** 切换语言（唯一写入口；未登记语种 → 拒绝 + 回落默认语种 + 留记录，AC-40） */
export function setLanguage(lang: string): void {
  ensureRegistered();
  if (!hasLocale(lang)) {
    console.warn(`[moecat/i18n] 切换到未登记语种被拒绝，回落默认语种: ${lang}`);
    return;
  }
  store.write<{ lang: string }>(LANGUAGE_SLICE_ID, { lang });
  i18next.changeLanguage(lang);
}

/** 取文案：当前语言命中 → 返回；缺键回落默认语言；默认语言仍缺 → 键名兜底；每级回落留记录（AC-39） */
export function t(key: MoeCatTextKey, params?: Record<string, string | number>): string {
  ensureRegistered();
  const lang = currentLanguage();
  // 插值变量按 i18next 惯例展开进 t 选项；未提供的占位符保留原文（AC-39 插值口径）
  if (localeValue(lang, key as string) !== undefined) {
    return i18next.t(key as string, { lng: lang, ...params });
  }
  console.warn(`[moecat/i18n] 当前语言缺键，回落默认语言: ${lang}/${String(key)}`);
  if (localeValue(DEFAULT_LANGUAGE, key as string) !== undefined) {
    return i18next.t(key as string, { lng: DEFAULT_LANGUAGE, ...params });
  }
  console.warn(`[moecat/i18n] 默认语言仍缺键，键名兜底: ${String(key)}`);
  return String(key);
}

/** React 侧取用 hook：订阅语言分区，切换后所有引用同键元素同步重渲染（AC-38） */
export function useText(): (key: MoeCatTextKey, params?: Record<string, string | number>) => string {
  ensureRegistered();
  // 语言分区未注册（零装配态）时容错为默认语种——不抛错、不白屏（AC-40/AC-31 精神）
  useSyncExternalStore(
    (onStoreChange) => {
      try {
        return store.subscribe(LANGUAGE_SLICE_ID, onStoreChange);
      } catch {
        return () => {};
      }
    },
    () => {
      try {
        return store.read<{ lang: string }>(LANGUAGE_SLICE_ID);
      } catch {
        return FALLBACK_LANGUAGE_STATE; // 稳定引用——避免 useSyncExternalStore 无限重渲染
      }
    },
  );
  return t;
}

/** 测试辅助：复位 i18n 装配（仅测试使用） */
export function __resetI18nForTest(): void {
  configured = false;
  i18nOwner = 'moecat-i18n-装配';
  setLocaleSyncHook(null);
}

