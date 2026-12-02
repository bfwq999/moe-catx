/**
 * 服务端地址装配（INV-8：真实端点由装配注入；本模块是装配侧取值单点）。
 * web：'/api' 相对路径，由 Vite 开发态代理（vite.config.mts /api → :8003 并 strip 前缀）
 *      转发到后端，避开浏览器跨域；生产 web 部署沿用同源反代约定。
 * native：需要绝对地址（localhost 仅 iOS 模拟器可用；真机须填电脑局域网 IP，
 *      经 globalThis 覆盖口注入）——默认值 + globalThis 覆盖口，
 *      零新增依赖（不引入环境变量机制，覆盖在入口装配处完成）。
 */
import { Platform } from 'react-native';

/** native 缺省地址（iOS 模拟器 / 同机调试；真机用覆盖口改局域网 IP） */
const DEFAULT_NATIVE_BASE_URL = 'http://localhost:8003';

/** 覆盖口键名（App 装配或调试工具在渲染前设置：globalThis.__MOECAT_API_BASE_URL__） */
const OVERRIDE_KEY = '__MOECAT_API_BASE_URL__';

/** 服务端 HTTP 基址（统一请求封装 buildUrl 的 baseUrl 入参） */
export function getServerBaseUrl(): string {
  if (Platform.OS === 'web') {
    return '/api';
  }
  const override = (globalThis as Record<string, unknown>)[OVERRIDE_KEY];
  return typeof override === 'string' && override.length > 0 ? override : DEFAULT_NATIVE_BASE_URL;
}
