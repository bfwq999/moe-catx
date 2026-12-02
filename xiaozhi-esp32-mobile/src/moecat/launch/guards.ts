/**
 * 守卫注册表（**机制层零内置守卫**，AC-29；登录守卫归 20261103_moecat-auth、隐私同意守卫归 onboarding）。
 */
import type { LaunchGuard } from './types';

const guards = new Map<string, LaunchGuard>();

export function registerLaunchGuard(guard: LaunchGuard): void {
  if (guards.has(guard.id)) {
    throw new Error(`[moecat/launch] 守卫重复注册: ${guard.id}`);
  }
  guards.set(guard.id, guard);
}

/** 按 order 升序返回全部已注册守卫（AC-29） */
export function getRegisteredGuards(): LaunchGuard[] {
  return Array.from(guards.values()).sort((a, b) => a.order - b.order);
}

/** 测试辅助：清空守卫登记（仅测试装配使用） */
export function __resetGuardsForTest(): void {
  guards.clear();
}
