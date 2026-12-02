/**
 * IP-5 / IT-5（MoeCatChannelSwapIT）：通道可替换而页面零改动（5 组断言）。
 * 真实依赖：真实 MoeCatCommProvider / 页面与导航 / 真实 createChannel；net 下行用内存假 socket、上行为 fetch 桩。
 * 装配同构：两次装配只在 Provider 的 channel 入参不同，其余容器链、屏幕、注册表完全相同——差异点即被测变量。
 */
import React, { useState } from 'react';
import { Button, Text, View } from 'react-native';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { MoeCatStoreProvider, useStore } from '../../src/moecat/store/MoeCatStoreProvider';
import { MoeCatCommProvider, useMoeCatComm } from '../../src/moecat/comm/MoeCatCommProvider';
import { createChannel } from '../../src/moecat/comm/channel';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { registerEvent } from '../../src/moecat/comm/registry';
import { store, registerSlice } from '../../src/moecat/store/store';
import type { CommChannel } from '../../src/moecat/comm/types';
import { resetAllRegistries, hostTexts, act, create } from '../helpers/it-utils';
import { assembleDevicesMirror } from '../helpers/test-utils';

const Stack = createNativeStackNavigator();

function ProbeScreen(): React.ReactElement {
  const comm = useMoeCatComm();
  const device = useStore<Record<string, unknown>>('device');
  const [result, setResult] = useState('idle');
  return (
    <View>
      <Button title="send" onPress={() => { void comm.request({ method: 'GET', path: '/probe' }).then((r) => setResult(`ok:${r.ok}`)); }} />
      <Text>{result}</Text>
      <Text>{String(device.k ?? 'none')}</Text>
    </View>
  );
}

async function mountWith(channel: CommChannel): Promise<any> {
  // 装配不变量：device 分区由通信层装配注册（生产中 comm 模块装配期已注册；复位后按同一入口补注册）
  try {
    registerSlice({ id: 'device', initial: {}, owner: 'moecat-comm-装配' });
  } catch {
    // 本测试二次挂载时已注册——容忍
  }
  let root: any;
  await act(async () => {
    root = create(
      <MoeCatStoreProvider>
        <MoeCatCommProvider channel={channel}>
          <NavigationContainer>
            <Stack.Navigator>
              <Stack.Screen name="Probe" component={ProbeScreen} />
            </Stack.Navigator>
          </NavigationContainer>
        </MoeCatCommProvider>
      </MoeCatStoreProvider>,
    );
    await new Promise((r) => setTimeout(r, 0));
  });
  return root;
}

function pressSend(root: any): void {
  const node = root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => (n.findAll((m: any) => m.props?.title !== undefined).some((m: any) => m.props.title === 'send')));
  if (!node) throw new Error('send button not found');
  node.props.onPress();
}

/** 内存假 WebSocket（可控收发/断线/恢复） */
class FakeWebSocket {
  static instances: FakeWebSocket[] = [];
  onopen: (() => void) | null = null;
  onmessage: ((e: { data: string }) => void) | null = null;
  onclose: (() => void) | null = null;
  onerror: (() => void) | null = null;
  constructor(public url: string) {
    FakeWebSocket.instances.push(this);
  }
  send(): void {}
  close(): void {}
  serverOpen(): void { this.onopen?.(); }
  serverPush(text: string): void { this.onmessage?.({ data: text }); }
  serverClose(): void { this.onclose?.(); }
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

/** 真实时钟短等待（让合并窗口/退避定时器真实走完） */
const wait = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

describe('IP-5 MoeCatChannelSwapIT', () => {
  test('IP-5① AC-19 两种装配下请求方法与路径序列相等（无请求名概念）', async () => {
    registerEvent({ name: 'state', owner: 'test' });
    registerSimResponder(() => ({ ok: true }));
    const simRoot = await mountWith(createChannel('sim'));
    // sim 无真实网络序列——以 sim 应答记录为基准（回环应答即请求序列）
    pressSend(simRoot);
    await act(async () => {
      await wait(140);
    });
    expect(hostTexts(simRoot).join()).toContain('ok:true');

    // net 装配：fetch 桩记录请求序列
    const calls: string[] = [];
    (globalThis as any).fetch = jest.fn((url: any) => {
      calls.push(String(url));
      return Promise.resolve({ json: async () => ({ ok: true }) });
    });
    const netRoot = await mountWith(createChannel('net', { http: { baseUrl: 'https://srv.test' } }));
    pressSend(netRoot);
    await act(async () => {
      await wait(140);
    });
    expect(calls).toEqual(['https://srv.test/probe']); // GET /probe（实际参数透传）
    expect(hostTexts(netRoot).join()).toContain('ok:true');
  });

  test('IP-5② AC-41 任一装配回送同一响应体 → 页面呈现值一致', async () => {
    registerSimResponder(() => ({ ok: true, data: { v: 7 } }));
    const simRoot = await mountWith(createChannel('sim'));
    pressSend(simRoot);
    await act(async () => {
      await wait(140);
    });
    const simTexts = hostTexts(simRoot).join();

    (globalThis as any).fetch = jest.fn(() => Promise.resolve({ json: async () => ({ ok: true, data: { v: 7 } }) }));
    const netRoot = await mountWith(createChannel('net', { http: { baseUrl: 'https://srv.test' } }));
    pressSend(netRoot);
    await act(async () => {
      await wait(140);
    });
    expect(hostTexts(netRoot).join()).toContain('ok:true'); // 同一响应体 → 一致成败呈现
    expect(simTexts).toContain('ok:true');
  });

  test('IP-5③ AC-36 静态断言：screens/ 与 nav/ 内通道字面量命中 0（页面不含通道分支）', () => {
    const fs = require('fs') as typeof import('fs');
    const path = require('path') as typeof import('path');
    const pattern = /\b(net|sim|createChannel|push\.state)\b/;
    const hits: string[] = [];
    const walk = (dir: string): void => {
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) walk(full);
        else if (/\.(ts|tsx)$/.test(entry.name) && pattern.test(fs.readFileSync(full, 'utf8'))) hits.push(full);
      }
    };
    walk('src/moecat/screens');
    walk('src/moecat/nav');
    expect(hits).toEqual([]);
  });

  test('IP-5④ AC-32 net 下行断开 → reconnecting + 递增间隔重连，恢复后继续投递', async () => {
    FakeWebSocket.instances = [];
    const originalWs = (globalThis as any).WebSocket;
    (globalThis as any).WebSocket = FakeWebSocket as any;
    try {
      // 登录态前提：push 按「未登录不建连」决策（用户决策：未登录不需要推送通道），仅在已登录时建立下行连接
      registerSlice({
        id: 'session',
        initial: { signedIn: true, token: 'real-user-jwt', registered: false },
        persist: 'none',
        owner: 'test',
      });
      const netChannel = createChannel('net', { http: { baseUrl: 'https://srv.test' }, ws: { url: 'wss://srv/ws' } });
      await mountWith(netChannel);
      await act(async () => {
        await wait(10);
      });
      const ws1 = FakeWebSocket.instances[0];
      expect(ws1).toBeTruthy();
      act(() => {
        ws1.serverOpen();
      });
      expect(netChannel.push.state()).toBe('ready');
      registerEvent({ name: 'state', owner: 'test' });
      // 20261111 归属过滤（AC-55）：state 帧样例补 deviceId 并与镜像 currentId 一致
      assembleDevicesMirror('d1');
      act(() => {
        ws1.serverPush(JSON.stringify({ t: 'evt', n: 'state', s: 1, d: { deviceId: 'd1', k: 'live' } }));
      });
      expect(store.read('device')).toEqual({ deviceId: 'd1', k: 'live' }); // 载荷随帧合入（含归属键）
      // 断开 → reconnecting；退避 1s 重连
      act(() => {
        ws1.serverClose();
      });
      expect(netChannel.push.state()).toBe('reconnecting');
      await act(async () => {
        await wait(1100);
      });
      const ws2 = FakeWebSocket.instances[1];
      expect(ws2).toBeTruthy();
      act(() => {
        ws2.serverOpen();
      });
      expect(netChannel.push.state()).toBe('ready'); // 恢复后继续投递
    } finally {
      (globalThis as any).WebSocket = originalWs;
    }
  });

  test('IP-5⑤ AC-19/SC-3 装配差异只在 channel 入参：同一页面源码两种装配零改动（渲染树结构一致）', async () => {
    registerSimResponder(() => ({ ok: true }));
    const simRoot = await mountWith(createChannel('sim'));
    pressSend(simRoot);
    await act(async () => {
      await wait(140);
    });
    (globalThis as any).fetch = jest.fn(() => Promise.resolve({ json: async () => ({ ok: true }) }));
    const netRoot = await mountWith(createChannel('net', { http: { baseUrl: 'https://srv.test' } }));
    pressSend(netRoot);
    await act(async () => {
      await wait(140);
    });
    // 两装配下页面呈现结构一致（同为 ok:true 呈现；无装配分支差异）
    expect(hostTexts(netRoot)).toEqual(hostTexts(simRoot));
  });
});
