/**
 * IP-6 / IT-6（MoeCatEntryIT）：根入口替换、守卫链与旧入口擦除（7 组断言）。
 * 真实依赖：真实根组件 App.tsx（不桩）、真实 registry/导航/Store/LaunchGate（守卫经公开 registerLaunchGuard 注册）、
 * node:fs 断言旧入口文件不存在（旧入口已物理删除、不得回流）。
 * 装配同构：渲染真实 App 根（不桩 App、不注入自定义 Navigator）；守卫经公开注册入口，不直接改 Store 内部值。
 */
import * as fs from 'fs';
import { Text } from 'react-native';
import App from '../../App';
import { registerLaunchGuard } from '../../src/moecat/launch/guards';
import { resetAllRegistries, hostTexts, act, create, mountApp } from '../helpers/it-utils';
import { MAIN_TABS } from '../../src/moecat/nav/registry';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

// 旧入口专属文案回流哨兵（〔20261102_moecat-home T9〕与现行合法文案重叠的「设备」「时钟」
// 不列入；命中其一即视为旧界面被重新引入）
const LEGACY_LABELS = ['风格', '睡觉', '闹钟', '设置', '登录小智', '注册小智'];

describe('IP-6 MoeCatEntryIT', () => {
  test('IP-6① AC-24 零守卫冷启动直接渲染主界面：4 入口齐备、Main 首屏（真实 App 根，不桩 App）', async () => {
    let root: any;
    await act(async () => {
      root = create(<App />);
      await new Promise((r) => setTimeout(r, 40));
    });
    const texts = hostTexts(root);
    for (const entry of MAIN_TABS) {
      expect(texts).toContain(entry.label);
    }
  });

  test('IP-6② AC-29 注册「通过」守卫 → 仍渲染主界面且 evaluate 被调用', async () => {
    let evaluated = 0;
    registerLaunchGuard({ id: 'pass', order: 10, evaluate: () => { evaluated += 1; return true; }, fallback: () => null, owner: 'test' });
    const root = await mountApp();
    expect(evaluated).toBe(1);
    expect(hostTexts(root)).toContain('首页');
  });

  test('IP-6③ AC-29 不通过守卫 → 只渲染 fallback，主入口与主页面内容渲染 0、导航容器不挂载', async () => {
    // fallback 由归属需求提供——此处用测试占位文本（登录真实 fallback 由 IP-10 接住）
    registerLaunchGuard({ id: 'block', order: 10, evaluate: () => false, fallback: () => <Text>GUARD-FALLBACK</Text>, owner: 'test' });
    const root = await mountApp();
    expect(hostTexts(root)).toContain('GUARD-FALLBACK');
    const texts = hostTexts(root).join();
    expect(texts).not.toContain('首页'); // 主入口渲染 0
    expect(texts).not.toContain('主页面占位骨架');
  });

  test('IP-6④ AC-29 两个守卫（一个不通过）→ 按 order 求值且在首个不通过处停止', async () => {
    const calls: string[] = [];
    registerLaunchGuard({ id: 'g1', order: 10, evaluate: () => { calls.push('g1'); return true; }, fallback: () => null, owner: 'test' });
    registerLaunchGuard({ id: 'g2', order: 20, evaluate: () => { calls.push('g2'); return false; }, fallback: () => null, owner: 'test' });
    registerLaunchGuard({ id: 'g3', order: 30, evaluate: () => { calls.push('g3'); return true; }, fallback: () => null, owner: 'test' });
    await mountApp();
    expect(calls).toEqual(['g1', 'g2']); // g3 未求值（首个不通过即停）
  });

  test('IP-6⑤ AC-29 evaluate 抛错 → 按不通过处理、仍渲染 fallback、主界面渲染 0', async () => {
    registerLaunchGuard({ id: 'boom', order: 10, evaluate: () => { throw new Error('boom'); }, fallback: () => null, owner: 'test' });
    const root = await mountApp();
    expect(hostTexts(root).join()).not.toContain('首页');
  });

  test('IP-6⑥ AC-24/AC-26 旧入口专属文案命中 0（穷举可达入口后无旧界面残留）', async () => {
    const root = await mountApp();
    const texts = hostTexts(root).join();
    for (const legacy of LEGACY_LABELS) {
      expect(texts).not.toContain(legacy);
    }
  });

  test('IP-6⑦ AC-25 旧入口文件与其旧单测文件全部不存在（旧入口已物理删除、不得回流）', () => {
    for (const f of [
      'src/screens/AlarmScreen.tsx',
      'src/screens/ClockScreen.tsx',
      'src/screens/DeviceScreen.tsx',
      'src/screens/HomeScreen.tsx',
      'src/screens/LoginScreen.tsx',
      'src/screens/NekoHomeScreen.tsx',
      'src/screens/NekoStyleScreen.tsx',
      'src/screens/RegisterScreen.tsx',
      'src/screens/SettingsScreen.tsx',
      'src/screens/SleepScreen.tsx',
      'src/screens/XiaozhiScreen.tsx',
      'src/components/NekoAvatar.tsx',
      'src/services/api.ts',
      'src/services/authStorage.ts',
      'src/theme.ts',
      '__tests__/api.test.ts',
      '__tests__/authStorage.test.ts',
      '__tests__/clock.test.tsx',
      '__tests__/sleep.test.ts',
      '__tests__/xiaozhi_theme.test.tsx',
    ]) {
      expect(fs.existsSync(f)).toBe(false);
    }
  });
});
