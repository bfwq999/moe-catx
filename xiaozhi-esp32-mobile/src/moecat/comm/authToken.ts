/**
 * 登录后凭据协议——取 token 入口（moecat-app API-13，第 13 轮定义）。
 * 本文件是协议的**实现落点**（登录/注册/鉴权的实现归 moecat-auth，见其 tasks T-9）：
 * 只读统一状态中心 `session` 分区的 `token` 字段（moecat-app data-model §9.1/§9.5），不生成、不校验、不缓存。
 * 未登录 / 已退出 / `session` 分区未注册（零守卫装配态）→ 返回 `null`，不注入、不抛错。
 */
import { store } from '../store/store';

export function getAuthToken(): string | null {
  try {
    const session = store.read<{ token?: string | null }>('session');
    const token = (session as { token?: unknown } | null | undefined)?.token;
    return typeof token === 'string' && token.length > 0 ? token : null;
  } catch {
    // session 分区未注册：未登录装配态——凭据协议口径为「不注入且不得抛错」
    return null;
  }
}
