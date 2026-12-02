/**
 * moecat-auth 类型（moecat-auth data-model.md §2；会话分区形状归 moecat-app data-model §9.1——本组件只消费）。
 */
import type { MoeCatTextKey } from '../i18n/schema';

/** 会话分区值（形状单源 = moecat-app data-model §9.1，含第 13 轮新增的 token 字段；此处仅类型引用） */
export interface MoeCatSession {
  signedIn: boolean;
  /** 服务端签发的 JWT（moecat-app API-13：登录后凭据协议；signOut 清为 null） */
  token: string | null;
  phoneMasked?: string;
  signedInAt?: number;
  registered: boolean;
}

/** 登录校验/鉴权结果（六类失败：前四类本地固定顺序判定，后两类来自服务端失败分支——moecat-auth data-model §2） */
export type AuthResult =
  | { ok: true }
  | { ok: false; reason: 'empty' | 'agreed' | 'phone' | 'code' | 'server' | 'network' };

/** 失败原因 → 文案键（界面就地提示；i18n-entries 登记清单） */
export function authErrorTextKey(reason: Exclude<AuthResult, { ok: true }>['reason']): MoeCatTextKey {
  return `auth.error.${reason}` as MoeCatTextKey;
}
