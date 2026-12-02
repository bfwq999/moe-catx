/**
 * 集成测试共享装配工具（__tests__/helpers/ 不计入测试套件）。
 * 装配同构铁律：一律真渲染生产装配链（Store → LaunchGate → Comm → NavigationContainer），
 * 不得桩掉关键容器、不得由测试直喂 store.write 模拟链路中间态（integration-test.md 各 IT 装配同构声明）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { MoeCatApp } from '../../src/moecat/nav/MoeCatApp';
import { __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetCommForTest, installChannel } from '../../src/moecat/comm/comm';
import { __resetEventsForTest } from '../../src/moecat/comm/registry';
import { __resetGuardsForTest } from '../../src/moecat/launch/guards';
import { __resetAssetsForTest } from '../../src/moecat/assets/registry';
import { registerSimResponder, createSimChannelWithHandle, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';

const mountedTrees: any[] = [];

/** 冷启动装配（零守卫默认）：真渲染 MoeCatApp 全链；act 内消化 bottom-tabs 过渡定时器（32ms）防泄漏 */
export async function mountApp(): Promise<any> {
  let root: any;
  await act(async () => {
    root = create(<MoeCatApp />);
    // bottom-tabs 切换动画结束回调使用 32ms setTimeout——在 act 内等过一个周期，
    // 把 setLastUpdate 包进 act，避免测试拆除后触发未包裹更新
    await new Promise((resolve) => setTimeout(resolve, 40));
  });
  mountedTrees.push(root);
  return root;
}

/** afterEach 调用：卸载全部装配树（清除未决定时器/订阅，防跨测试泄漏与 teardown 报错） */
export function unmountAllTrees(): void {
  for (const tree of mountedTrees.splice(0)) {
    try {
      act(() => {
        tree.unmount();
      });
    } catch {
      // 已卸载——忽略
    }
  }
}

/** sim 装配 + 注入句柄（须在 mountApp 之前安装，经真实装配入口 installChannel） */
export function installSimChannel(): SimPushHandle {
  const { channel, push } = createSimChannelWithHandle({});
  installChannel(channel as CommChannel);
  return push;
}

export function resetAllRegistries(): void {
  __resetStoreForTest();
  __resetCommForTest();
  __resetEventsForTest();
  __resetGuardsForTest();
  __resetAssetsForTest();
  registerSimResponder(null);
}

/** 收集宿主树全部字符串文本 */
export function hostTexts(root: any): string[] {
  const texts: string[] = [];
  const walk = (n: any): void => {
    if (!n) return;
    if (Array.isArray(n)) return n.forEach(walk);
    const kids = n.children || [];
    const s = kids.filter((c: any) => typeof c === 'string').join('');
    if (s) texts.push(s);
    kids.forEach(walk);
  };
  walk(root.toJSON ? root.toJSON() : root);
  return texts;
}

export { act, create };
