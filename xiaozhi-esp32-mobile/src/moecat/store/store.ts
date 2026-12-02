/**
 * 统一状态中心实现（data-model.md §2）。
 * 分区注册表 + 读/写/订阅 + 合并通知 + 持久化边界；机制层零内置分区（AC-28）。
 */
import type { MoeCatStore, StoreSliceDef } from './types';

interface SliceState {
  def: StoreSliceDef;
  value: unknown;
  listeners: Set<() => void>;
}

const slices = new Map<string, SliceState>();
/** 同 tick 待通知集合（微任务批量 flush，只通知一次，AC-27） */
const pendingNotify = new Set<SliceState>();
let flushScheduled = false;

function warnDev(message: string): void {
  // 开发日志：不落盘、不外发（api.md C-3）
  console.warn(`[moecat/store] ${message}`);
}

function defaultMerge(prev: unknown, patch: Record<string, unknown>): unknown {
  if (prev === null || typeof prev !== 'object' || Array.isArray(prev)) {
    return patch;
  }
  const next: Record<string, unknown> = { ...(prev as Record<string, unknown>) };
  for (const key of Object.keys(patch)) {
    // 显式 undefined 视为「不带」（data-model §2.3.1）
    if (patch[key] !== undefined) {
      next[key] = patch[key];
    }
  }
  return next;
}

function flushNotifications(): void {
  flushScheduled = false;
  const batch = Array.from(pendingNotify);
  pendingNotify.clear();
  for (const slice of batch) {
    for (const listener of slice.listeners) {
      listener();
    }
  }
}

function scheduleNotify(slice: SliceState): void {
  pendingNotify.add(slice);
  if (!flushScheduled) {
    flushScheduled = true;
    // 同 tick 内多次 write 按序应用，微任务里只通知一次（AC-27）
    Promise.resolve().then(flushNotifications);
  }
}

export function registerSlice<T>(def: StoreSliceDef<T>): void {
  if (slices.has(def.id)) {
    // 重复注册 fail fast（AC-28 / §4.2）
    throw new Error(`[moecat/store] 分区重复注册: ${def.id}`);
  }
  if (def.persist && def.persist !== 'none') {
    // CHK-10②：'async'/'custom' 为声明位，本组件不实现任何持久化后端
    warnDev(`分区 ${def.id} 声明 persist='${def.persist}'，适配器由归属需求提供；本组件未实现，按 'none' 运行`);
  }
  slices.set(def.id, { def: def as StoreSliceDef, value: def.initial, listeners: new Set() });
}

function getSlice(sliceId: string): SliceState {
  const slice = slices.get(sliceId);
  if (!slice) {
    // 未注册读：领域错误 + 可观察记录（不静默返回 undefined，AC-28）
    warnDev(`读未注册分区: ${sliceId}`);
    throw new Error(`[moecat/store] 未注册分区: ${sliceId}`);
  }
  return slice;
}

export const store: MoeCatStore = {
  read<T = unknown>(sliceId: string): T {
    return getSlice(sliceId).value as T;
  },
  write<T = unknown>(sliceId: string, patch: Partial<T>): void {
    const slice = slices.get(sliceId);
    if (!slice) {
      // 未注册写：拒绝并留记录（CHK-10③ / §4.2）
      warnDev(`写未注册分区被拒绝: ${sliceId}`);
      return;
    }
    const merge = slice.def.merge ?? defaultMerge;
    const next = merge(slice.value, patch as Partial<unknown>);
    if (next === slice.value) {
      return;
    }
    slice.value = next;
    scheduleNotify(slice);
  },
  subscribe(sliceId: string, listener: () => void): () => void {
    const slice = getSlice(sliceId);
    // 订阅时立即回调一次当前值（api.md API-2）
    listener();
    slice.listeners.add(listener);
    return () => {
      slice.listeners.delete(listener);
    };
  },
};

/** 测试与装配辅助：清空全部分区（仅测试装配使用，生产不调用） */
export function __resetStoreForTest(): void {
  slices.clear();
  pendingNotify.clear();
  flushScheduled = false;
}

/** 测试辅助：等待同 tick 合并通知 flush（AC-27 断言用） */
export function __flushStoreForTest(): Promise<void> {
  return Promise.resolve().then();
}
