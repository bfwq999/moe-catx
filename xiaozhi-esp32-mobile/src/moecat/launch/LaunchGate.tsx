/**
 * LaunchGate：启动守卫链（api.md API-7）。
 * 按 order 升序逐个求值；全部通过才渲染 children（导航容器）；首个未通过即渲染其 fallback（AC-29）。
 * DEC-15 定稿：订阅每个守卫 evaluate 读过的分区，这些分区写入后按 order 重新求值（不新增对外接口、不改 AC-29 判据）。
 */
import React, { useCallback, useEffect, useRef, useState } from 'react';
import { getRegisteredGuards } from './guards';
import type { LaunchGuard } from './types';
import { store } from '../store/store';

interface GateState {
  /** 全部通过 = null；未通过 = 该守卫 */
  blockedBy: LaunchGuard | null;
  /** 求值代数（重求值时递增，驱动 fallback 重新渲染） */
  epoch: number;
}

export const LaunchGate: React.ComponentType<{ children: React.ReactNode }> = ({ children }) => {
  // 求值 + 收集 evaluate 读过的分区（DEC-15：订阅重求值）
  const evaluateAll = useCallback((): { blockedBy: LaunchGuard | null; readSlices: Set<string> } => {
    const readSlices = new Set<string>();
    const read = (sliceId: string): unknown => {
      readSlices.add(sliceId);
      return store.read(sliceId);
    };
    for (const guard of getRegisteredGuards()) {
      let passed = false;
      try {
        passed = guard.evaluate(read) === true;
      } catch (error) {
        // 求值抛错按未通过处理并留记录（AC-29 / §4.2）
        console.warn(`[moecat/launch] 守卫 ${guard.id} 求值抛错，按未通过处理:`, error);
        passed = false;
      }
      if (!passed) {
        return { blockedBy: guard, readSlices };
      }
    }
    return { blockedBy: null, readSlices };
  }, []);

  // 首次求值在**渲染期同步完成**（spec F-6：守卫求值同步完成，不留白屏、主界面不闪现）；依赖分区集合随求值记录
  const firstEval = useRef<{ blockedBy: LaunchGuard | null; readSlices: Set<string> } | null>(null);
  if (!firstEval.current) {
    firstEval.current = evaluateAll();
  }
  const [state, setState] = useState<GateState>(() => ({ blockedBy: firstEval.current?.blockedBy ?? null, epoch: 1 }));

  useEffect(() => {
    let active = true;
    const unsubs: Array<() => void> = [];
    const subscribed = new Set<string>();
    const subscribeRun = (sliceId: string) => {
      subscribed.add(sliceId);
      // store.subscribe 会立即回调一次——跳过该次，避免无谓重求值
      let first = true;
      unsubs.push(
        store.subscribe(sliceId, () => {
          if (first) {
            first = false;
            return;
          }
          run();
        }),
      );
    };
    const run = () => {
      if (!active) return;
      const { blockedBy, readSlices } = evaluateAll();
      // 重求值出现的新依赖分区补订（DEC-15）
      for (const sliceId of readSlices) {
        if (!subscribed.has(sliceId)) subscribeRun(sliceId);
      }
      setState((prev) => ({ blockedBy, epoch: prev.epoch + 1 }));
    };
    // 订阅首次求值读过的分区；分区写入 → 按 order 重求值（DEC-15）
    for (const sliceId of firstEval.current?.readSlices ?? []) {
      if (!subscribed.has(sliceId)) subscribeRun(sliceId);
    }
    return () => {
      active = false;
      for (const unsub of unsubs) unsub();
    };
  }, [evaluateAll]);

  if (state.blockedBy) {
    // 未通过：只渲染该守卫的界面，主界面（children）不挂载（AC-29）
    // 每次渲染重新调用 fallback（epoch 递增的重求值会驱动守卫界面重渲染）
    let fallbackNode: React.ReactNode = null;
    try {
      fallbackNode = state.blockedBy.fallback();
    } catch (error) {
      console.warn(`[moecat/launch] 守卫 ${state.blockedBy.id} fallback 渲染抛错:`, error);
    }
    return <>{fallbackNode}</>;
  }
  // 全部通过（或零守卫）：挂载 children（AC-24/AC-29）
  return <>{children}</>;
};
