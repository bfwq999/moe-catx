module.exports = {
  root: true,
  extends: '@react-native',
  overrides: [
    {
      // 三端同构的应用源码（会和 Web 一起走 Vite/ESM）：禁止 CommonJS require 导入，
      // 否则浏览器环境会复现 `ReferenceError: require is not defined`
      // （2026-11-06 登录屏白屏根因：auth/index.ts 曾用 require 懒加载 LoginScreen）。
      // 根目录的 metro.config.js / babel.config.js / vite.config.* 等 Node 脚本不在 src/ 内，不受影响。
      files: ['src/**/*.ts', 'src/**/*.tsx'],
      rules: {
        '@typescript-eslint/no-var-requires': 'error',
      },
    },
  ],
};
