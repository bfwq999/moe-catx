/**
 * 设备台账生产装配链回归（2026-11-07）。
 * 固化事实：`import './device/assemble'` 必须在模块加载期完成 devices 分区注册并读盘回填——
 * 否则真机上分区永不注册，首页「未绑定设备」判据（getDevices 回退空台账）恒为真，
 * 退化为「每次进首页都被弹到设备注册屏」，且设备注册写入被 store 静默拒绝（moecat-home AC-6 前置依赖）。
 * 行为断言：isolateModules 内 require 装配模块后，store 能直接读到 devices 分区；缺自调用即抛错。
 */
import * as fs from 'fs';

jest.mock('@react-native-async-storage/async-storage', () => ({
  getItem: jest.fn(() => Promise.resolve(null)),
  setItem: jest.fn(() => Promise.resolve()),
  removeItem: jest.fn(() => Promise.resolve()),
}));

describe('device 装配链', () => {
  test('AC-6 前置依赖：device/assemble 模块加载期即注册 devices 分区（缺自调用则读分区抛错）', async () => {
    expect(() =>
      jest.isolateModules(() => {
        // isolateModules 要求同步加载隔离模块实例，此处必须用 require（动态 import 会脱离隔离注册表）
        // eslint-disable-next-line @typescript-eslint/no-var-requires
        const { store } = require('../../store/store') as typeof import('../../store/store');
        require('../assemble'); // 触发模块级 assembleDevices()
        expect(store.read('devices')).toEqual({ list: [], currentId: null });
      }),
    ).not.toThrow();
    await Promise.resolve(); // 冲刷读盘回填 / 落盘订阅的微任务
  });

  test('AC-6 前置依赖：生产入口 src/moecat/index.ts 引入 device/assemble（链连接不得断开）', () => {
    const indexSource = fs.readFileSync('src/moecat/index.ts', 'utf8');
    expect(indexSource).toContain("import './device/assemble'");
  });
});
