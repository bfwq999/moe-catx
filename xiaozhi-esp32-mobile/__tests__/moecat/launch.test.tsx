/**
 * 启动守卫链单测（AC-24 / AC-29；DEC-15 订阅重求值）。
 * 真渲染 LaunchGate（守卫经公开 registerLaunchGuard 注册，与生产路径一致）；渲染统一包 act。
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { Text } from 'react-native';
import { LaunchGate } from '../../src/moecat/launch/LaunchGate';
import { registerLaunchGuard, __resetGuardsForTest } from '../../src/moecat/launch/guards';
import { registerSlice, store, __resetStoreForTest } from '../../src/moecat/store/store';

function renderGate(ui: React.ReactElement): any {
  let root: any;
  act(() => {
    root = create(ui);
  });
  return root;
}

const textsOf = (root: any): string[] =>
  root.root.findAll((n: any) => typeof n.props?.children === 'string').map((n: any) => n.props.children);

beforeEach(() => {
  __resetGuardsForTest();
  __resetStoreForTest();
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-24：零守卫直进主界面
describe('AC-24 零守卫直进', () => {
  test('AC-24 零守卫注册时直接渲染 children', () => {
    const root = renderGate(
      <LaunchGate>
        <Text>main</Text>
      </LaunchGate>,
    );
    expect(textsOf(root)).toContain('main');
  });
});

// AC-29：按 order 求值；未通过只渲染 fallback；抛错按未通过
describe('AC-29 守卫链机制', () => {
  test('AC-29 守卫未通过时只渲染 fallback、children 不渲染', () => {
    registerSlice({ id: 'g1', initial: { ok: false }, owner: 'test' });
    registerLaunchGuard({
      id: 'test-guard',
      order: 10,
      evaluate: (read) => (read('g1') as { ok: boolean }).ok,
      fallback: () => <Text>fallback-ui</Text>,
      owner: 'test',
    });
    const root = renderGate(
      <LaunchGate>
        <Text>main</Text>
      </LaunchGate>,
    );
    const texts = textsOf(root);
    expect(texts).toContain('fallback-ui');
    expect(texts).not.toContain('main');
  });

  test('AC-29 按 order 升序求值且首个未通过即停', () => {
    registerSlice({ id: 'g2', initial: { a: false, b: false }, owner: 'test' });
    const calls: string[] = [];
    registerLaunchGuard({
      id: 'first',
      order: 10,
      evaluate: () => {
        calls.push('first');
        return false;
      },
      fallback: () => <Text>first-fallback</Text>,
      owner: 'test',
    });
    registerLaunchGuard({
      id: 'second',
      order: 20,
      evaluate: () => {
        calls.push('second');
        return true;
      },
      fallback: () => <Text>second-fallback</Text>,
      owner: 'test',
    });
    renderGate(
      <LaunchGate>
        <Text>main</Text>
      </LaunchGate>,
    );
    expect(calls).toEqual(['first']);
  });

  test('AC-29 evaluate 抛错按未通过处理并留记录', () => {
    registerLaunchGuard({
      id: 'throwing',
      order: 10,
      evaluate: () => {
        throw new Error('boom');
      },
      fallback: () => <Text>safe-fallback</Text>,
      owner: 'test',
    });
    const root = renderGate(
      <LaunchGate>
        <Text>main</Text>
      </LaunchGate>,
    );
    expect(textsOf(root)).toContain('safe-fallback');
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('求值抛错'), expect.anything());
  });

  test('AC-29/DEC-15 分区写入后按 order 重新求值（登录成功即挂主界面的机制基础）', async () => {
    registerSlice({ id: 'gate', initial: { pass: false }, owner: 'test' });
    registerLaunchGuard({
      id: 'gate-guard',
      order: 10,
      evaluate: (read) => (read('gate') as { pass: boolean }).pass,
      fallback: () => <Text>blocked</Text>,
      owner: 'test',
    });
    const root = renderGate(
      <LaunchGate>
        <Text>main</Text>
      </LaunchGate>,
    );
    expect(textsOf(root)).toContain('blocked');
    // 分区写入（走公开 write 入口，与生产一致）；异步 act 冲刷微任务通知 → 订阅回调 → 重求值
    await act(async () => {
      store.write('gate', { pass: true });
    });
    const texts = textsOf(root);
    expect(texts).toContain('main');
    expect(texts).not.toContain('blocked');
  });
});
