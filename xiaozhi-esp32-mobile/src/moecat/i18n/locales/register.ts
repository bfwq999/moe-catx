/**
 * 语种登记表（机制侧）：按语种组织取值表（data-model.md §8.2；DEC-12 按语种分文件）。
 * 语种文件在自己的模块内调用 registerLocale 自注册；**同名异值即冲突**（warn + 保留先值，CHK-16③）。
 * 登记的取值表经同步钩子桥接进 i18next（DEC-10：取值/插值复用第三方；钩子由 ../index.ts 装配时注入）。
 */
import i18next from 'i18next';

type TextTable = Record<string, string>;

const localeTables = new Map<string, TextTable>();
type LocaleSyncHook = (lang: string, table: TextTable) => void;
let syncHook: LocaleSyncHook | null = null;

/** 由 index.ts 装配时注入：把语种表桥接进 i18next（addResourceBundle） */
export function setLocaleSyncHook(hook: LocaleSyncHook | null): void {
  syncHook = hook;
}

export function registerLocale(lang: string, table: TextTable): void {
  const existing = localeTables.get(lang);
  if (!existing) {
    localeTables.set(lang, { ...table });
  } else {
    // 同语种重复登记：同键同值允许（跨屏共用文案），同名异值违规（CHK-16③）
    const merged: TextTable = { ...existing };
    for (const [key, value] of Object.entries(table)) {
      if (key in merged && merged[key] !== value) {
        console.warn(`[moecat/i18n] 文案键同名异值冲突（保留先值）: ${lang}/${key}`);
        continue;
      }
      merged[key] = value;
    }
    localeTables.set(lang, merged);
  }
  if (syncHook) {
    syncHook(lang, localeTables.get(lang) as TextTable);
  }
}

export function hasLocale(lang: string): boolean {
  return localeTables.has(lang);
}

/** 已登记的语种清单（动态枚举，供语言切换入口渲染；含 zh/en 至少两种） */
export function listLocales(): string[] {
  return Array.from(localeTables.keys());
}

export function localeValue(lang: string, key: string): string | undefined {
  return localeTables.get(lang)?.[key];
}

/** init 完成后把已登记语种全量同步进 i18next（补登记早于 init 的语种） */
export function syncAllLocalesToI18n(): void {
  for (const [lang, table] of localeTables) {
    i18next.addResourceBundle(lang, 'translation', table, true, true);
  }
}

/** 测试辅助：清空语种登记（仅测试使用） */
export function __resetLocalesForTest(): void {
  localeTables.clear();
}
