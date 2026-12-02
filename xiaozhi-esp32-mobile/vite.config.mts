/**
 * Vite 配置：让同一套 React Native 代码也能在浏览器运行（react-native-web）。
 * iOS / Android 仍走原生 RN CLI（npm run ios / npm run android），不受影响。
 *
 * 使用 .mts（ESM）加载：vite-plugin-react-native-web@3.2.0 的 package.json 标记了
 * "type": "module" 却以 .js 后缀发布 CJS 产物，CJS 方式加载会报
 * "exports is not defined"。以 ESM 加载会命中其 ESM 构建，规避该打包缺陷。
 */
import { defineConfig } from 'vite';
import reactNativeWeb from 'vite-plugin-react-native-web';

export default defineConfig({
  plugins: [reactNativeWeb()],
  define: {
    'process.env.NODE_ENV': JSON.stringify(process.env.NODE_ENV || 'development'),
    __DEV__: JSON.stringify((process.env.NODE_ENV || 'development') !== 'production'),
    // 浏览器里没有 Node 的 global，RN 生态部分代码依赖它
    global: 'globalThis',
  },
  server: {
    port: 8081,
    host: true,
    // 开发态代理：前端以相对路径 /api 调用，由 Vite 转发到后端 HTTP 服务，
    // 既避开浏览器跨域，又无需在真机/模拟器之外额外配置后端地址。
    // 后端地址可通过环境变量 VITE_PROXY_TARGET 覆盖（默认 127.0.0.1:8003——
    // 显式 IPv4：Node 下 localhost 可能解析到 ::1，WSL2 内易出现代理挂起/超时）。
    proxy: {
      '/api': {
        target: process.env.VITE_PROXY_TARGET || 'http://127.0.0.1:8003',
        changeOrigin: true,
        // 把 /api/xiaozhi/... 还原为后端真实路径 /xiaozhi/...
        rewrite: (path) => path.replace(/^\/api/, ''),
        // 下行 app WS（/api/xiaozhi/app/ws）需同走该代理的 upgrade 转发
        ws: true,
        // 后端已自带 CORS 头，代理转发时去掉，避免重复/冲突
        headers: {
          'access-control-allow-origin': '',
        },
      },
    },
  },
  resolve: {
    // 优先使用 .web 变体（若以后为某平台写专属实现）
    extensions: [
      '.web.tsx',
      '.web.ts',
      '.web.jsx',
      '.web.js',
      '.tsx',
      '.ts',
      '.jsx',
      '.js',
      '.json',
    ],
  },
});
