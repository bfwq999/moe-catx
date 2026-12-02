/**
 * MoeCatStoreProvider：统一状态中心的 React 绑定（api.md API-2）。
 * Provider 不创建第二份状态——分区注册表是模块级单例，Provider 只提供 context 与 hook。
 */
import React, { createContext, useContext, useMemo, useSyncExternalStore } from 'react';
import { store } from './store';
import type { MoeCatStore } from './types';

const StoreContext = createContext<MoeCatStore>(store);

export const MoeCatStoreProvider: React.ComponentType<{ children: React.ReactNode }> = ({ children }) => {
  const value = useMemo(() => store, []);
  return <StoreContext.Provider value={value}>{children}</StoreContext.Provider>;
};

export function useStoreApi(): MoeCatStore {
  return useContext(StoreContext);
}

/** React 侧读取 hook：任一相关键变化触发重渲染（api.md API-2 useStore） */
export function useStore<T>(sliceId: string, selector?: (v: T) => unknown): T {
  const storeApi = useStoreApi();
  // getSnapshot 返回分区当前值（合并后为新引用，useSyncExternalStore 据此触发渲染）
  const value = useSyncExternalStore(
    (onStoreChange) => storeApi.subscribe(sliceId, onStoreChange),
    () => storeApi.read<T>(sliceId),
  );
  return (selector ? (selector(value) as T) : value) as T;
}
