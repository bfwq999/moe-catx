/**
 * 启动守卫类型（data-model.md §6 / api.md API-7）。
 */
import type { ReactNode } from 'react';
import type { StoreRead } from '../store/types';

export interface LaunchGuard {
  /** 守卫标识 */
  id: string;
  /** 求值顺序（升序；DEC-16 定稿：隐私同意 10 在前、登录 20 在后） */
  order: number;
  /** 只读状态中心；不得发网络、不得挂载主界面（AC-29） */
  evaluate: (read: StoreRead) => boolean;
  /** 未通过时渲染的内容（容器外渲染） */
  fallback: () => ReactNode;
  /** 注册方需求 ID */
  owner: string;
}
