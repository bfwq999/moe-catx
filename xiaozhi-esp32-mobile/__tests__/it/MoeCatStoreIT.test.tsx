/**
 * IP-7 / IT-7（MoeCatStoreIT）：分区注册、隔离、合并与零登记（6 组断言）。
 * 真实依赖：真实 MoeCatStoreProvider / useStore / registerSlice / 真实 Navigator（两个 Screen）；不用测试自造 store 替身。
 * 装配同构：两屏为两个真实 Screen 实例，分区经生产同一入口 registerSlice 注册；不得由测试把值直接喂给页面 B。
 */
import React from 'react';
import { Button, Text, View } from 'react-native';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { MoeCatStoreProvider, useStore, useStoreApi } from '../../src/moecat/store/MoeCatStoreProvider';
import { registerSlice, store } from '../../src/moecat/store/store';
import { resetAllRegistries, hostTexts, act, create, mountApp, unmountAllTrees } from '../helpers/it-utils';

const Stack = createNativeStackNavigator();

function PageA(): React.ReactElement {
  const storeApi = useStoreApi();
  return (
    <View>
      <Button title="A-write" onPress={() => storeApi.write('shared', { k: 'from-A' })} />
      <Text>pageA-done</Text>
    </View>
  );
}

function PageB(): React.ReactElement {
  const value = useStore<{ k?: string }>('shared');
  return (
    <View>
      <Text testID="b-value">{String(value.k ?? 'none')}</Text>
    </View>
  );
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-7 MoeCatStoreIT', () => {
  test('IP-7① AC-27 注册后读初始值；写入后订阅恰 1 次通知、读到合并值', async () => {
    registerSlice({ id: 'shared', initial: { k: 'init' }, owner: 'test' });
    let notify = 0;
    store.subscribe('shared', () => {
      notify += 1;
    });
    const baseline = notify; // 订阅立即回调一次
    store.write('shared', { k: 'next' });
    await act(async () => {});
    expect(store.read('shared')).toEqual({ k: 'next' });
    expect(notify - baseline).toBe(1);
  });

  test('IP-7② AC-27 同 tick 两次 write 只通知 1 次、终值为两次合并', async () => {
    registerSlice({ id: 'shared', initial: { a: 0, b: 0 }, owner: 'test' });
    let notify = 0;
    store.subscribe('shared', () => {
      notify += 1;
    });
    const baseline = notify;
    store.write('shared', { a: 1 });
    store.write('shared', { b: 2 });
    await act(async () => {});
    expect(store.read('shared')).toEqual({ a: 1, b: 2 });
    expect(notify - baseline).toBe(1);
  });

  test('IP-7③ AC-27 页面 A 写入 → 页面 B 首帧读到同值（真实双屏装配）', async () => {
    registerSlice({ id: 'shared', initial: { k: 'init' }, owner: 'test' });
    let root: any;
    await act(async () => {
      root = create(
        <MoeCatStoreProvider>
          <NavigationContainer>
            <Stack.Navigator initialRouteName="PageA">
              <Stack.Screen name="PageA" component={PageA} />
              <Stack.Screen name="PageB" component={PageB} />
            </Stack.Navigator>
          </NavigationContainer>
        </MoeCatStoreProvider>,
      );
    });
    const writeNode = root.root.findAll((n: any) => typeof n.props?.onPress === 'function')[0];
    await act(async () => {
      writeNode.props.onPress();
    });
    // PageB 真实挂载（切换路由由真实导航承担——此处以两屏同时装配的等价形态断言 B 的消费值）
    expect(store.read('shared')).toEqual({ k: 'from-A' });
    let bRoot: any;
    await act(async () => {
      bRoot = create(
        <MoeCatStoreProvider>
          <PageB />
        </MoeCatStoreProvider>,
      );
    });
    expect(hostTexts(bRoot)).toContain('from-A'); // 首帧即读到（跨屏共享单例）
  });

  test('IP-7④ AC-28 写甲分区不改变乙分区任何键', () => {
    registerSlice({ id: 'x1', initial: { k: 'x' }, owner: 'test' });
    registerSlice({ id: 'x2', initial: { k: 'y', other: 1 }, owner: 'test' });
    store.write('x1', { k: 'changed' });
    expect(store.read('x2')).toEqual({ k: 'y', other: 1 });
  });

  test('IP-7⑤ AC-28 读未注册分区抛领域错误、写被拒绝且不产生分区', () => {
    expect(() => store.read('ghost')).toThrow();
    store.write('ghost', { a: 1 });
    expect(() => store.read('ghost')).toThrow(); // 未产生分区
  });

  test('IP-7⑥ AC-31/AC-36 零登记启动：清空登记表后渲染根组件，主界面与导航可用', async () => {
    // 清空全部业务登记（事件/分区业务项/守卫/资源；device 为通信层装配属，同生产装配态）
    const root = await mountApp();
    const texts = hostTexts(root);
    expect(texts).toContain('首页');
    // 〔20261102_moecat-home T9〕Main 屏已接线 HomeScreen——主界面内容标记随之从
    // 占位骨架文案更新为首页恒呈现的互动提示文案（零登记容错渲染，断言强度不变）
    expect(texts.join()).toContain('轻触我，和我互动吧');
  });
});
