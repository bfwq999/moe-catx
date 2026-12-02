/**
 * React Native CLI 资源配置：字体目录注册（DEC-3 定稿：Fredoka 本地化）。
 * 本检出当前无 android//ios/ 原生工程目录——待原生工程生成（prebuild）后
 * 执行 `npx react-native-asset` 将 src/assets/fonts 链接进两端（AC-13 回落口径兜底：
 * 注册前 fontDisplay='Fredoka' 不命中即回落系统字体，界面完整渲染不崩溃）。
 */
module.exports = {
  project: {
    ios: {},
    android: {},
  },
  assets: ['./src/assets/fonts'],
};
