/**
 * 小智移动端 — React Native 入口（Moe-Cat 外壳，20261102_moecat-shell 根入口替换）。
 *
 * 〔第 12 轮定稿后〕应用根入口为 MoeCatApp（Store → LaunchGate → Comm → 导航容器）：
 * - 旧小智界面已物理删除（2026-11-14 用户裁定：旧屏、旧组件、旧服务封装、主题兼容层及其旧单测全部移除），
 *   应用仅存 Moe-Cat 外壳（AC-24/AC-26），旧入口不得回流（AC-25/INV-7）。
 * - 主界面是否挂载由可注册的启动守卫链决定（零守卫直进主界面，AC-24；登录守卫归 20261103_moecat-auth）。
 * - 通信装配：模块装配期安装 net 通道（HTTP 上行 → 服务端 :8003，下行 app WS → /xiaozhi/app/ws）；
 *   Provider 挂载保留该通道不覆盖。
 * - 状态栏前景浅色，背景取自主题唯一取值表（AC-11；不写色值字面量——经 tokens.bg 键）。
 */
import { StatusBar, StyleSheet } from 'react-native';
import { SafeAreaProvider } from 'react-native-safe-area-context';
import { MoeCatApp, themeValues, createChannel, installChannel, store } from './src/moecat/index';
import type { ChannelOptions } from './src/moecat/comm/types';
import { getServerBaseUrl } from './src/moecat/comm/serverConfig';
import { getAuthToken } from './src/moecat/comm/authToken';
import { assembleSessionPersistence } from './src/moecat/auth/index';
import { assembleTimezonePersistence } from './src/moecat/me/timezone';
// 装配登记：moecat-auth 在模块装配期注册 session 分区与登录守卫（20261103_moecat-auth）
import './src/moecat/auth';

// 会话本地持久化装配（2026-11-07 用户裁定：token 落本地、重启恢复登录态）——写穿 + 水合。
assembleSessionPersistence();
// 时区设置本地持久化装配（20261114_device-timezone：timezone 分区 persist 'async' 适配器）。
assembleTimezonePersistence();

/**
 * 由 HTTP 基址推导 app WS 地址（server-api.md §3 的 /xiaozhi/app/ws）。
 * Web 走 Vite 的 /api 代理（同源 ws/wss），原生端由真实 HTTP 基址换 scheme。
 */
export function resolveAppWsUrl(): string {
  const base = getServerBaseUrl();
  if (base.startsWith('/')) {
    const loc = (globalThis as Record<string, unknown>).location as
      | { host?: string; protocol?: string }
      | undefined;
    if (!loc || typeof loc.host !== 'string' || loc.host.length === 0) {
      return '';
    }
    const scheme = loc.protocol === 'https:' ? 'wss' : 'ws';
    return `${scheme}://${loc.host}${base}/xiaozhi/app/ws`;
  }
  return base.replace(/^http/, 'ws') + '/xiaozhi/app/ws';
}

/** 生产 net 装配选项：真实 HTTP 基址 + 下行 app WS + 真实登录态（INV-8 / AC-1 / AC-5）。 */
export function buildNetChannelOptions(): ChannelOptions {
  const authToken = getAuthToken();
  return {
    http: { baseUrl: getServerBaseUrl() },
    ws: {
      url: resolveAppWsUrl(),
      ...(authToken ? { authToken } : {}),
    },
  };
}

function installNetChannel(): void {
  installChannel(createChannel('net', buildNetChannelOptions()));
}

installNetChannel();

// 登录 / 退出 / 会话水合后首帧认证必须用最新真实 JWT：token 变化才重装配下行 WS，
// 避免打断既有连接；HTTP 侧的 Bearer 头由统一请求封装每次现取，不依赖此处快照。
let installedAuthToken = getAuthToken();
store.subscribe('session', () => {
  const token = getAuthToken();
  if (token === installedAuthToken) {
    return;
  }
  installedAuthToken = token;
  installNetChannel();
});

const styles = StyleSheet.create({
  provider: { flex: 1 },
});

function App(): React.JSX.Element {
  return (
    <SafeAreaProvider style={styles.provider}>
      <StatusBar barStyle="light-content" backgroundColor={themeValues.bg} />
      <MoeCatApp />
    </SafeAreaProvider>
  );
}

export default App;
