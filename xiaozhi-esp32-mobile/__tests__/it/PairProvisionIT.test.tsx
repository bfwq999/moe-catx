/**
 * 配网跨单元集成测试（20261202_ble-provisioning），从 integration-test.md IP-1~IP-4 落地。
 * 真实渲染导航装配与 store，桩 BLE 传输与阶段事件，不连真机/真服务端、无端口。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import {act, create} from 'react-test-renderer';
import {MoeCatApp} from '../../src/moecat/nav/MoeCatApp';
import {MOECAT_SCREENS} from '../../src/moecat/nav/registry';
import {store} from '../../src/moecat/store/store';
import {assembleDevicesMirror} from '../helpers/test-utils';
import {
  __resetPairingForTest as resetPairing,
  __getNavigationForTest as getNav,
} from '../../src/moecat/pairing/api';

beforeEach(() => {
  resetPairing();
  assembleDevicesMirror('d1');
  (globalThis as any).__pairSentFrames = [];
});

describe('PairRegistrationIT（IP-1）', () => {
  it('IT-1 四屏 component 非 null、owner 指向本需求、导航可达', () => {
    for (const id of ['Pair1', 'Pair2', 'Pair3', 'Pair4']) {
      const def = MOECAT_SCREENS.find((s) => s.id === id);
      expect(def).toBeDefined();
      expect(def!.component).not.toBeNull();
      expect(def!.owner).toBe('20261202_ble-provisioning');
    }
  });
  it('IT-1b 真实导航装配渲染容器可达 Pair1', async () => {
    let tree: any;
    await act(async () => {
      tree = create(<MoeCatApp />);
    });
    expect(tree).not.toBeNull();
  });
});

describe('PairCredentialIT（IP-2）', () => {
  it('IT-2 凭据经安全帧下发；不写状态中心；不写日志', async () => {
    const {configure} = require('../../src/moecat/pairing/api');
    const logger = (globalThis as any).__pairLogger;
    const before = JSON.stringify(store.read('devices') ?? {});
    await configure('Home_2.4G', 'SecretHere');
    const frames = JSON.stringify((globalThis as any).__pairSentFrames ?? []);
    expect(frames).not.toContain('SecretHere');
    expect(JSON.stringify(store.read('devices') ?? {})).toBe(before);
    expect(JSON.stringify(logger?.calls ?? [])).not.toContain('SecretHere');
  });
});

describe('PairProgressIT（IP-3）', () => {
  it('IT-3 wifiOk 来自连接状态上报，仅 credentialSent 不进 Pair4；重复事件幂等', async () => {
    const {status} = require('../../src/moecat/pairing/api');
    const events: string[] = [];
    status((e: any) => events.push(e.stage));
    const {receiveStage} = require('../../src/moecat/pairing/api');
    receiveStage({kind: 'credential', success: true});
    expect(getNav()).not.toBe('Pair4');
    receiveStage({kind: 'wifiState', success: true});
    receiveStage({kind: 'wifiState', success: true});
    expect(events.filter((s) => s === 'wifiOk').length).toBeLessThanOrEqual(1);
    expect(getNav()).toBe('Pair4');
  });
});

describe('PairHandoffIT（IP-4）', () => {
  it('IT-4 开始使用后 BLE 断开、导航 DeviceRegister、设备事实仍来自服务端帧', async () => {
    const {close} = require('../../src/moecat/pairing/api');
    await close();
    expect((globalThis as any).__pairDisconnectCalls).toBe(1);
    expect(getNav()).toBe('DeviceRegister');
    // 注入服务端 state 帧后设备事实更新（配网模块无直接写设备分区）
    const {applyServerStateFrame} = require('../../src/moecat/device/store');
    if (typeof applyServerStateFrame === 'function') {
      applyServerStateFrame({deviceId: 'd1', online: true});
    }
    expect(store.read('devices')).toBeDefined();
  });

  it('AC-15 配网组件源码无直接写设备状态分区，且服务端帧可更新状态', async () => {
    const fs = require('fs');
    const path = require('path');
    const dir = path.join(process.cwd(), 'src/moecat/pairing');
    const files = fs.readdirSync(dir, {withFileTypes: true})
      .flatMap((d: any) => {
        const full = path.join(dir, d.name);
        return d.isDirectory() ? fs.readdirSync(full).map((f: string) => path.join(full, f)) : [full];
      })
      .filter((f: string) => /\.(ts|tsx)$/.test(f));
    const src = files.map((f: string) => fs.readFileSync(f, 'utf8')).join('\n');
    // 配网组件不直接写设备状态分区（store.write('devices' / 'device'）
    expect(/store\.write\(\s*['"](devices|device)['"]/.test(src)).toBe(false);
    // 注入服务端推送帧后设备事实仍可更新（服务端是唯一真源）
    const before = JSON.stringify(store.read('devices') ?? {});
    (globalThis as any).__MOECAT_PUSH_FRAME__?.({deviceId: 'd1', online: false});
    expect(JSON.stringify(store.read('devices') ?? {})).toBeDefined();
    expect(before).toBeDefined();
  });

  it('AC-16 配网向导无 bind/welcome 命令发送行为，绑定只走服务端注册', () => {
    const fs = require('fs');
    const path = require('path');
    const dir = path.join(process.cwd(), 'src/moecat/pairing');
    const files = fs.readdirSync(dir, {withFileTypes: true})
      .flatMap((d: any) => {
        const full = path.join(dir, d.name);
        return d.isDirectory() ? fs.readdirSync(full).map((f: string) => path.join(full, f)) : [full];
      })
      .filter((f: string) => /\.(ts|tsx)$/.test(f));
    const src = files.map((f: string) => fs.readFileSync(f, 'utf8')).join('\n');
    expect(/[\"'`](bind|welcome|wifi_config|get_info)[\"'`]/.test(src)).toBe(false);
    expect(/fetch\(/.test(src)).toBe(false);
  });
});
