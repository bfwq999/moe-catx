/**
 * moecat-auth 登录会话模块（登录/注册/鉴权的移动端实现，归属 20261103_moecat-auth）。
 * 协议边界（moecat-app 第 13 轮，INV-3）：状态存放位置（session 分区形状）、取 token 入口（API-13）、
 * request 注入协议由 moecat-app **只定义**；本组件在登录成功后按该写入口写会话**恰好一次**（AC-6）。
 * INV-1 登录态唯一真源 = session 分区（不复用旧 authStorage 两键）；INV-2 token 只来自服务端响应。
 */
import { createElement } from 'react';
import AsyncStorage from '@react-native-async-storage/async-storage';
import { store, registerSlice } from '../store/store';
import { registerLaunchGuard } from '../launch/guards';
import { comm } from '../comm/comm';
import { useStore } from '../store/MoeCatStoreProvider';
import type { MoeCatSession, AuthResult } from './types';
import { LoginScreen } from './LoginScreen';

/** 会话分区初始值（形状 = moecat-app data-model §9.1） */
const SESSION_INITIAL: MoeCatSession = { signedIn: false, token: null, registered: false };

/** 会话本地持久化键（2026-11-07 用户裁定：登录态跨启动生效，推翻冻结 DEC-14 persist:'none'） */
const SESSION_STORAGE_KEY = 'moecat.session';

/** 注册 session 分区与登录守卫（幂等；模块装配期调用一次） */
export function registerAuth(): void {
  try {
    registerSlice({ id: 'session', initial: SESSION_INITIAL, owner: '20261103_moecat-auth' });
  } catch {
    // 已注册（如测试先行/热重载）——容忍
  }
  try {
    registerLaunchGuard({
      id: 'auth',
      order: 20,
      evaluate: (read) => Boolean((read('session') as MoeCatSession).signedIn),
      // ESM 下浏览器无 CommonJS require（Vite/Web 白屏根因），改用静态 import；
      // auth ↔ LoginScreen 循环依赖在 ESM live binding 下安全：双方仅在函数体/渲染期访问对方，
      // 模块加载完成时绑定已就绪（守卫链在容器外渲染登录屏，AC-8）。
      fallback: () => createElement(LoginScreen),
      owner: '20261103_moecat-auth',
    });
  } catch {
    // 已注册——容忍
  }
}

/** 手机号规范化：去空格/连字符分隔符（校验按去分隔符后 11 位数字判定） */
export function normalizePhone(phone: string): string {
  return phone.replace(/[\s-]/g, '');
}

/** 脱敏手机号（仅展示，不存号码原文） */
export function maskPhone(phone: string): string {
  return phone.length === 11 ? `${phone.slice(0, 3)}****${phone.slice(7)}` : phone;
}

/**
 * 发送验证码：本地校验手机号后调用服务端预留接口 POST /xiaozhi/user/sms
 * （2026-11-07 用户裁定：接口预留先行，本期零短信通道——服务端受理但不下发，AC-3 部分不做口径不变）。
 * 成功由界面启动 60s 倒计时；失败（服务端业务失败 / 超时网络）就地提示，不启动倒计时。
 */
export async function sendCode(phone: string): Promise<AuthResult> {
  const normalized = normalizePhone(phone);
  if (!normalized) {
    return { ok: false, reason: 'empty' };
  }
  if (!/^1\d{10}$/.test(normalized)) {
    return { ok: false, reason: 'phone' };
  }
  try {
    const res = await comm.request({
      method: 'POST',
      path: '/xiaozhi/user/sms',
      body: { phone: normalized },
    });
    if (!res.ok) {
      return { ok: false, reason: 'server' };
    }
    return { ok: true };
  } catch {
    return { ok: false, reason: 'network' };
  }
}

/**
 * 登录（登录即注册）：本地校验按 `empty → agreed → phone → code` 固定顺序（首个命中即返回，零网络）；
 * 通过后经统一请求封装向服务端发起**恰好一次**鉴权请求（真实鉴权，moecat-auth AC-4/AC-5）；
 * 成功按 moecat-app 写入口写会话分区一次（AC-6）；失败（服务端业务失败 / 超时网络）不写任何会话字段（AC-4）。
 */
export async function signIn(input: { phone: string; code: string; agreed: boolean }): Promise<AuthResult> {
  const phone = normalizePhone(input.phone);
  // 本地四类校验（固定顺序，服务端鉴权请求数为 0——AC-2）
  if (!input.phone.trim() || !input.code.trim()) return { ok: false, reason: 'empty' };
  if (!input.agreed) return { ok: false, reason: 'agreed' };
  if (!/^1\d{10}$/.test(phone)) return { ok: false, reason: 'phone' };
  if (!/^\d{6}$/.test(input.code)) return { ok: false, reason: 'code' };
  try {
    // 服务端鉴权：POST /xiaozhi/user/login（手机号 + 验证码；服务端登录即注册并签发 JWT——统一响应体 data.token 与 registered 注册事实）
    const res = await comm.request<{ token?: unknown; registered?: unknown }>({
      method: 'POST',
      path: '/xiaozhi/user/login',
      body: { phone, code: input.code },
    });
    const token = res.data?.token;
    if (!res.ok || typeof token !== 'string' || token.length === 0) {
      // 凭证非法 / 账号禁用 / 服务端异常 / 超时网络（失败态响应体）→ 不写会话、就地提示（AC-4）
      return { ok: false, reason: 'server' };
    }
    // 写会话恰好一次（唯一写入口；页面/守卫/第三方入口只读——AC-6/INV-1）
    store.write('session', {
      signedIn: true,
      token,
      phoneMasked: maskPhone(phone),
      signedInAt: Date.now(),
      registered: res.data?.registered === true,
    });
    return { ok: true };
  } catch {
    // 防御分支：统一请求封装永不 reject（失败以失败态响应体表达）——此处兜底归网络类
    return { ok: false, reason: 'network' };
  }
}

/**
 * 退出登录：清 token 与登录标志（守卫再次拦截回登录界面；其后 request 不再携带凭据——AC-11）。
 * 下行通道的停/建由 App 装配层的 session 订阅单点驱动，此处不重复驱动，避免与订阅通知竞态。
 */
export function signOut(): void {
  store.write('session', { signedIn: false, token: null });
}

/** 登录态只读投影（页面/守卫只读，唯一真源在 session 分区） */
export function useAuth(): MoeCatSession {
  return useStore<MoeCatSession>('session');
}

/** 会话分区可水合判定：形状合法且已登录（token 为非空字符串）才恢复登录态 */
function isRestorableSession(value: unknown): value is MoeCatSession {
  if (value === null || typeof value !== 'object') return false;
  const candidate = value as Partial<MoeCatSession>;
  return (
    candidate.signedIn === true &&
    typeof candidate.token === 'string' &&
    candidate.token.length > 0
  );
}

/**
 * 会话本地持久化装配（写穿 + 水合，2026-11-07 用户裁定）：
 * - 写穿：session 分区每次写入即落 AsyncStorage（登录/退出双态都落，重启后状态如实恢复）；
 * - 水合：装配期读取存档，恢复已登录会话写回分区 → 守卫订阅重求值放行进主界面（无需重新登录）。
 * 只由生产装配（App.tsx 模块装配期）调用——registerAuth 保持纯注册（测试装配零异步水合竞态）。
 */
export function assembleSessionPersistence(): void {
  // 写穿：订阅即回调一次当前值（跳过首拍，避免装配期空写）
  let first = true;
  store.subscribe('session', () => {
    if (first) {
      first = false;
      return;
    }
    void AsyncStorage.setItem(SESSION_STORAGE_KEY, JSON.stringify(store.read('session')));
  });
  // 水合：存档有效且已登录才恢复真实会话；无存档/已退出/存档损坏 → 保持未登录（AC-8/AC-11：
  // 未登录主界面不可达、退出后守卫拦截；INV-2 token 只来自服务端——禁止伪登录兜底）
  void (async () => {
    try {
      const raw = await AsyncStorage.getItem(SESSION_STORAGE_KEY);
      if (!raw) return;
      const parsed: unknown = JSON.parse(raw);
      if (isRestorableSession(parsed)) {
        store.write('session', {
          signedIn: true,
          token: parsed.token,
          phoneMasked: parsed.phoneMasked,
          signedInAt: parsed.signedInAt,
          registered: parsed.registered === true,
        });
        // 通道与登录态对齐由 App 装配层的 session 订阅单点驱动：此处若同步建连，
        // 会在订阅通知（微任务）重装配通道时把尚在 CONNECTING 的 socket 关掉，
        // 浏览器报 "WebSocket is closed before the connection is established"（AC-32/AC-46 回归）。
      }
    } catch {
      // 存档损坏/不可解析 → 忽略，按未登录处理
    }
  })();
}

// 模块装配期注册（幂等）：session 分区 + 登录守卫 order:20（隐私同意 order:10 在前——DEC-16）
registerAuth();
