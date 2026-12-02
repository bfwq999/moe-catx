module.exports = {
  preset: '@react-native/jest-preset',
  // 全局测试环境：统一 mock 跨模块依赖（如安全区上下文）
  setupFilesAfterEnv: ['<rootDir>/jest.setup.ts'],
  // 每个用例前清空 mock 调用记录，避免用例间串扰
  clearMocks: true,
  // 共享测试工具集不是测试套件，排除其被当作用例执行
  testPathIgnorePatterns: ['/node_modules/', '/__tests__/helpers/'],
  // ESM 依赖白名单（@react-navigation 系只发 ESM；RN preset 默认白名单外补充）。
  // pnpm 兼容：真实路径含 node_modules/.pnpm/<pkg>@ver/…，`(\.pnpm/)?` 让负向断言越过该段
  // （2026-11-07 修复：「改为pnpm」迁移后 jest 不再转换白名单包，RN preset ESM setup 报错）。
  transformIgnorePatterns: [
    'node_modules/(?!(\\.pnpm/)?(react-native|@react-native|@react-navigation|react-native-screens|react-native-gesture-handler|react-native-svg|@react-native-async-storage))',
  ],
  // 覆盖率采集范围：仅统计业务源码，排除类型声明与纯索引文件
  collectCoverageFrom: [
    'src/**/*.{ts,tsx}',
    '!src/**/*.d.ts',
    '!src/**/index.{ts,tsx}',
  ],
  coverageDirectory: '<rootDir>/coverage',
  coverageReporters: ['text', 'html', 'lcov'],
  // 覆盖率下限（地板），防止回归；随单测补全逐步上调
  coverageThreshold: {
    global: {
      statements: 25,
      branches: 20,
      functions: 20,
      lines: 25,
    },
  },
};
