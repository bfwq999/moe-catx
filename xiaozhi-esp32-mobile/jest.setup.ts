/**
 * 全局测试环境设置，由 jest.config.js 的 setupFilesAfterEnv 自动加载。
 * 统一 mock 跨模块依赖（如安全区上下文），避免每个测试文件重复 jest.mock。
 *
 * 〔20261102_moecat-shell 批次 2〕扩充 safe-area mock：@react-navigation v7 的
 * bottom-tabs/native-stack 依赖 SafeAreaConsumer / SafeAreaContext / initialWindowMetrics，
 * 缺项会在 BottomTabView 渲染时抛 "Cannot read properties of undefined (reading 'Consumer')"。
 */
jest.mock('react-native-safe-area-context', () => {
  const React = require('react');
  const insets = {top: 0, bottom: 0, left: 0, right: 0};
  const frame = {x: 0, y: 0, width: 0, height: 0};
  const SafeAreaContext = React.createContext(insets);
  const SafeAreaFrameContext = React.createContext(frame);
  const SafeAreaInsetsContext = React.createContext(insets);
  return {
    useSafeAreaInsets: () => insets,
    useSafeAreaFrame: () => frame,
    SafeAreaProvider: ({children}: any) => children,
    SafeAreaView: ({children}: any) => children,
    SafeAreaConsumer: ({children}: any) => (typeof children === 'function' ? children(insets) : children),
    SafeAreaFrameConsumer: ({children}: any) => (typeof children === 'function' ? children(frame) : children),
    SafeAreaContext,
    SafeAreaFrameContext,
    SafeAreaInsetsContext,
    initialWindowMetrics: {frame, insets},
  };
});
