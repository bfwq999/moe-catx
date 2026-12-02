/**
 * 统一状态中心类型（data-model.md §2 / api.md API-2）。
 */
export type StoreRead = (sliceId: string) => unknown;

export type StoreMerge<T> = (prev: T, patch: Partial<T>) => T;

/** 持久化声明位（CHK-10② 定稿）：'async'/'custom' 为归属需求声明位，本组件不实现任何持久化后端 */
export type PersistDecl = 'none' | 'async' | 'custom';

export interface StoreSliceDef<T = unknown> {
  /** 分区标识；全局唯一，重复注册即报错（AC-28） */
  id: string;
  /** 初始值；未收到任何写入前读取即返回它 */
  initial: T;
  /** 合并规则；缺省 = 浅合并（逐字段覆盖，显式 undefined 视为「不带」，AC-20） */
  merge?: StoreMerge<T>;
  /** 持久化声明；缺省 'none'（CHK-10②） */
  persist?: PersistDecl;
  /** 注册方需求 ID（owner；写按 owner 归属，CHK-10③） */
  owner: string;
}

export interface MoeCatStore {
  /** 同步读当前值；未注册分区 → 抛领域错误并留记录；返回值为只读视图（CHK-10③） */
  read<T = unknown>(sliceId: string): T;
  /** 按 merge 合并；变化则通知该分区订阅方；未注册分区写被拒绝并留记录 */
  write<T = unknown>(sliceId: string, patch: Partial<T>): void;
  /** 订阅；立即回调一次当前值；返回退订函数 */
  subscribe(sliceId: string, listener: () => void): () => void;
}
