/**
 * IP-8 / IT-8（MoeCatChannelIT）：零设备直连 + WS 推送帧单点解码 + 统一响应体 + 页面对通信零感知（7 组断言）。
 * 真实依赖：真实 comm.ts / frame.ts / registry.ts / MoeCatCommProvider / MoeCatStoreProvider / Navigator；
 * net 通道用 fetch 桩 + 内存假 socket；不引入任何设备端模拟物（扫描面覆盖整个 src/moecat/）。
 * 装配同构：注入均走真实通道入口（上行响应经封装解包、下行推送经 push 的消息回调）。
 */
import * as fs from 'fs';
import * as path from 'path';
import React, { useState } from 'react';
import { Button, Text, View } from 'react-native';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { MoeCatStoreProvider, useStore } from '../../src/moecat/store/MoeCatStoreProvider';
import { MoeCatCommProvider, useMoeCatComm } from '../../src/moecat/comm/MoeCatCommProvider';
import { createChannel } from '../../src/moecat/comm/channel';
import { createSimChannelWithHandle } from '../../src/moecat/comm/channel/sim';
import { installChannel } from '../../src/moecat/comm/comm';
import { registerEvent } from '../../src/moecat/comm/registry';
import { store, registerSlice } from '../../src/moecat/store/store';
import { resetAllRegistries, act, create } from '../helpers/it-utils';
import { assembleDevicesMirror } from '../helpers/test-utils';

const Stack = createNativeStackNavigator();

function Probe(): React.ReactElement {
  const comm = useMoeCatComm();
  const device = useStore<Record<string, unknown>>('device');
  const [result, setResult] = useState('idle');
  return (
    <View>
      <Button title="send" onPress={() => { void comm.request({ method: 'POST', path: '/probe' }).then((r) => setResult(`ok:${r.ok}:${String(r.code ?? '')}`)); }} />
      <Text>{result}</Text>
      <Text>{String(device.k ?? 'none')}</Text>
    </View>
  );
}

async function mountProbe(channel?: ReturnType<typeof createChannel>): Promise<any> {
  try {
    registerSlice({ id: 'device', initial: {}, owner: 'moecat-comm-装配' });
  } catch {
    // 已注册——容忍
  }
  let root: any;
  await act(async () => {
    root = create(
      <MoeCatStoreProvider>
        <MoeCatCommProvider channel={channel}>
          <NavigationContainer>
            <Stack.Navigator>
              <Stack.Screen name="Probe" component={Probe} />
            </Stack.Navigator>
          </NavigationContainer>
        </MoeCatCommProvider>
      </MoeCatStoreProvider>,
    );
    await new Promise((r) => setTimeout(r, 0));
  });
  return root;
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

describe('IP-8 MoeCatChannelIT', () => {
  test('IP-8① AC-34 静态扫描零设备直连（20261202_ble-provisioning 配网例外）：除 src/moecat/pairing/ 外无蓝牙/设备地址类符号与依赖', () => {
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        // 配网向导存续期是 INV-10 的唯一受控例外（spec.md INV-2），其余业务域恒守零直连
        if (entry.isDirectory() && entry.name !== 'pairing') files.push(...walk(full));
        else if (entry.isFile() && /\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    const pattern = /bluetooth|espnow|ble_|gatt|device_ip|device_addr/i;
    for (const file of walk('src/moecat')) {
      // locales 中 pair.* 文案属配网域（例外），剥离后再扫其余业务文案
      const src = file.includes('/locales/')
        ? fs.readFileSync(file, 'utf8').split('\n').filter((l) => !/^\s*'pair\./.test(l)).join('\n')
        : fs.readFileSync(file, 'utf8');
      expect(pattern.test(src)).toBe(false);
    }
    // package.json 允许 react-native-ble-plx（仅配网域使用），其余蓝牙/直连依赖仍禁
    const pkg = fs.readFileSync('package.json', 'utf8');
    const allowed = pkg.replace(/"react-native-ble-plx"\s*:\s*"[^"]+"/g, '');
    expect(/bluetooth|\bble\b|espnow|udp/i.test(allowed)).toBe(false);
  });

  test('IP-8② AC-34 上行目的地址单一：fetch 桩发出的 URL 均以服务端基址开头', async () => {
    const calls: string[] = [];
    (globalThis as any).fetch = jest.fn((url: any) => {
      calls.push(String(url));
      return Promise.resolve({ json: async () => ({ ok: true }) });
    });
    const net = createChannel('net', { http: { baseUrl: 'https://srv.test' } });
    const root = await mountProbe(net);
    const node = root.root.findAll((n: any) => typeof n.props?.onPress === 'function')[0];
    await act(async () => {
      node.props.onPress();
      await new Promise((r) => setTimeout(r, 140));
    });
    expect(calls.length).toBe(1);
    expect(calls[0].startsWith('https://srv.test')).toBe(true);
  });

  test('IP-8③ AC-34 写入入口唯一：全仓 store.write(device) 调用点只在通信层', () => {
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) files.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    const writers = walk('src/moecat').filter((f) => /write\(\s*DEVICE_SLICE_ID|write\(\s*['"]device/.test(fs.readFileSync(f, 'utf8')));
    expect(writers).toEqual(['src/moecat/comm/comm.ts']); // 唯一写入入口（通信层）
  });

  test('IP-8④ AC-35/AC-41 解码与解包各单点 + 注入经真实通道生效', async () => {
    // 静态：JSON.parse/stringify 在 comm 内只允许 frame.ts 与 channel/request.ts 两文件
    const commDir = 'src/moecat/comm';
    const jsonFiles = fs
      .readdirSync(commDir, { withFileTypes: true })
      .filter((e) => e.isFile() && /\.(ts|tsx)$/.test(e.name))
      .map((e) => path.join(commDir, e.name))
      .filter((f) => /JSON\.(parse|stringify)/.test(fs.readFileSync(f, 'utf8')));
    expect(jsonFiles).toEqual(['src/moecat/comm/frame.ts']);
    // 动态：推送经 push 回调 → 解码 → 登记 → 归属判定 → 分区；订阅通知恰 1 次
    const { channel, push } = createSimChannelWithHandle({});
    installChannel(channel);
    registerEvent({ name: 'state', owner: 'test' });
    // 20261111 归属过滤（AC-55）：state 帧样例补 deviceId 并与镜像 currentId 一致
    assembleDevicesMirror('d1');
    let notified = 0;
    const unsubscribe = require('../../src/moecat/comm/comm').getComm().subscribe(() => {
      notified += 1;
    });
    await mountProbe(channel);
    await act(async () => {
      push.inject(JSON.stringify({ t: 'evt', n: 'state', s: 1, d: { deviceId: 'd1', k: 1 } }));
    });
    expect(store.read('device')).toEqual({ deviceId: 'd1', k: 1 }); // 载荷随帧合入（含归属键）
    expect(notified).toBe(1);
    unsubscribe();
  });

  test('IP-8⑤ AC-22/AC-30 连续 2 条未登记帧 → ignoredFrames 2；再 1 条非 JSON → 3（逐帧计数）', async () => {
    const { channel, push } = createSimChannelWithHandle({});
    installChannel(channel);
    await mountProbe(channel);
    const counters = () => require('../../src/moecat/comm/comm').getComm().getCounters();
    await act(async () => {
      push.inject(JSON.stringify({ t: 'evt', n: 'a', s: 1 }));
      push.inject(JSON.stringify({ t: 'evt', n: 'b', s: 2 }));
    });
    expect(counters().ignoredFrames).toBe(2);
    await act(async () => {
      push.inject('not-json');
    });
    expect(counters().ignoredFrames).toBe(3);
  });

  test('IP-8⑥ AC-19/AC-35 页面不读通道内部（screens/ 与 nav/ 无 channel/push 字面量）', () => {
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) files.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    for (const dir of ['src/moecat/screens', 'src/moecat/nav']) {
      for (const file of walk(dir)) {
        // 机制句柄口径（同 quickstart S-3/S-7）：通道对象 / push 通道生命周期访问；
        // Array.prototype.push（如 parts.push(...)）不属机制字面量
        expect(/\bchannel\b|push\.(state|start|stop)/.test(fs.readFileSync(file, 'utf8'))).toBe(false);
      }
    }
  });

  test('IP-8⑦ AC-36/INV-11/SC-5 页面零帧/通道字面量（封装入口命中不算违规）', () => {
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) files.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    const framePattern = /t:\s*'evt'|\{t:|PushFrame|WireFrame/;
    const channelPattern = /\b(net|sim)\b|createChannel|push\.state|channel\.mode|new WebSocket|fetch\(/;
    for (const dir of ['src/moecat/screens', 'src/moecat/nav']) {
      for (const file of walk(dir)) {
        const source = fs.readFileSync(file, 'utf8');
        expect(framePattern.test(source)).toBe(false);
        expect(channelPattern.test(source)).toBe(false);
      }
    }
  });
});
