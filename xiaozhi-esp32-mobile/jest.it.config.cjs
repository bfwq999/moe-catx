/**
 * MoeCatRealServerIT 专用 jest 配置：@jest-environment node。
 * 用 Node 运行时自带的真实 WebSocket / fetch 直连真实服务端（自绘桩无法覆盖 IP-11）。
 * 复用工程 babel 配置做 TS 转译，不加载 RN 的 jsdom setup（本 IT 不渲染 React）。
 */
module.exports = {
  rootDir: __dirname,
  testMatch: ['<rootDir>/__tests__/it/MoeCatRealServerIT.test.tsx'],
  testEnvironment: 'node',
  transform: {
    '^.+\\.(js|jsx|ts|tsx)$': 'babel-jest',
  },
  moduleFileExtensions: ['ts', 'tsx', 'js', 'jsx', 'json', 'node'],
  transformIgnorePatterns: [
    '/node_modules/(?!(@react-native|react-native|@react-navigation|@react-native-community|@rneui)/)',
  ],
};
