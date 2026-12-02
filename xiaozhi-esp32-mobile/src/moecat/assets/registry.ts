/**
 * 资源注册表（data-model.md §4）：登记/取用入口 + 缺项占位（AC-14）。
 * 机制文件零资源路径字面量（AC-15）；平台差异由注册表吸收（AC-16）。
 */
import type { ImageSourcePropType } from 'react-native';
import type { AssetEntry } from './types';

const entries = new Map<string, AssetEntry>();

/** 缺项占位资源（灰块由页面样式补底；占位不抛异常、不白屏，AC-14） */
const PLACEHOLDER: ImageSourcePropType = { uri: '' };

export function registerAsset(entry: AssetEntry): void {
  if (entries.has(entry.id)) {
    // 重复登记覆盖 + warn（IT-3 断言③：机制容忍，不抛异常）
    console.warn(`[moecat/assets] 资源重复登记（后值生效）: ${entry.id}`);
  }
  entries.set(entry.id, entry);
}

export function asset(id: string): ImageSourcePropType {
  const entry = entries.get(id);
  if (!entry) {
    // 未登记标识：返回占位 + 可观察记录，不抛异常（AC-14）
    console.warn(`[moecat/assets] 取未登记资源，返回占位: ${id}`);
    return PLACEHOLDER;
  }
  return entry.source;
}

/** 测试辅助：清空资源登记（仅测试装配使用） */
export function __resetAssetsForTest(): void {
  entries.clear();
}
