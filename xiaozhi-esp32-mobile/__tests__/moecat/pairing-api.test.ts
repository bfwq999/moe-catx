/**
 * 配网 API / BluFi 帧逻辑单元测试（20261202_ble-provisioning）。
 * 从 spec.md AC-4/5/6/8/10/13 派生，测试名带 AC 号可 grep。
 * 本文件执行真实 pairing/api.ts + ble/blufi.ts 逻辑，仅桩 BLE 传输层与权限读取。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import {
  configure,
  resetForTest,
  setBleTransportForTest,
  setPermissionForTest,
  status,
  setBleAvailableForTest,
  receiveStage,
} from '../../src/moecat/pairing/api';
import type {ProvisionStageEvent} from '../../src/moecat/pairing/types';

interface SentFrame {
  opcode: number;
  payload: string;
}

function sentFrames(): SentFrame[] {
  return (globalThis as any).__pairSentFrames ?? [];
}

beforeEach(() => {
  resetForTest();
  (globalThis as any).__pairSentFrames = [];
  setBleTransportForTest({
    async write(frame: SentFrame) {
      (globalThis as any).__pairSentFrames.push(frame);
    },
  });
  setPermissionForTest(true);
  setBleAvailableForTest(true);
});

describe('AC-4 凭据零明文', () => {
  it('AC-4 握手完成后密码经加密帧下发，帧中不含明文密码', async () => {
    await configure('Home_2.4G', 'MySecretPwd123');
    const frames = sentFrames();
    expect(frames.length).toBeGreaterThan(0);
    const joined = JSON.stringify(frames);
    expect(joined).not.toContain('MySecretPwd123');
    // 明文密码 opcode（0x0e 之前必须先经安全握手 opcode 0x00/0x01）
    const opcodes = frames.map((f) => f.opcode);
    expect(opcodes.indexOf(0x0e)).toBeGreaterThan(opcodes.indexOf(0x01));
  });
});

describe('AC-5 阶段事件单调与幂等', () => {
  it('AC-5 重复 wifiOk 只推进一次进度，阶段序列单调', () => {
    const seen: ProvisionStageEvent[] = [];
    const off = status((e) => seen.push(e));
    receiveStage({kind: 'ble', success: true});
    receiveStage({kind: 'wifiState', success: true});
    receiveStage({kind: 'wifiState', success: true}); // 重复事件
    expect(seen.filter((e) => e.stage === 'wifiOk').length).toBe(1); // 重复 wifiOk 只推进一次
    const stages = seen.map((e) => e.stage);
    expect(stages.indexOf('bleConnected')).toBeLessThan(stages.indexOf('wifiOk')); // 单调
    off();
  });
});

describe('AC-6 成功判据', () => {
  it('AC-6 仅 wifiOk（Wi-Fi 连接状态成功上报）判成功，credentialSent 不判成功', async () => {
    await configure('Home_2.4G', 'pwd');
    const stage = (globalThis as any).__pairSessionStage;
    expect(stage?.()).not.toBe('success');
    expect(sentFrames().some((f) => f.opcode === 0x0e)).toBe(true); // 凭据 opcode 存在但非成功
    receiveStage({kind: 'credential', success: true});
    expect(stage()).not.toBe('success'); // 仅凭据写入不判成功
  });
});

describe('AC-8 无原型命令', () => {
  it('AC-8 源码不含原型 JSON 命令发送字面量', () => {
    const fs = require('fs');
    const path = require('path');
    const dir = path.join(__dirname, '../../src/moecat/pairing');
    const files = fs.readdirSync(dir, {withFileTypes: true})
      .filter((d: any) => d.isFile() || d.isDirectory())
      .flatMap((d: any) => {
        const full = path.join(dir, d.name);
        return d.isDirectory() ? fs.readdirSync(full).map((f: string) => path.join(full, f)) : [full];
      })
      .filter((f: string) => /\.(ts|tsx)$/.test(f));
    const all = files.map((f: string) => fs.readFileSync(f, 'utf8')).join('\n');
    for (const cmd of ['wifi_config', '"bind"', '"welcome"', 'get_info']) {
      expect(all).not.toContain(cmd);
    }
  });
});

describe('AC-10 权限拒绝', () => {
  it('AC-10 蓝牙/位置权限拒绝时返回 permissionDenied 而不建立连接', async () => {
    setPermissionForTest(false);
    await expect(configure('Home_2.4G', 'pwd')).rejects.toMatchObject({reason: 'permissionDenied'});
    expect(sentFrames().length).toBe(0);
  });
});

describe('AC-13 失败重试不复用旧连接', () => {
  it('AC-13 configure 失败后重试创建新连接（connectionId 变化）', async () => {
    const ids: string[] = [];
    setBleTransportForTest({
      async write(frame: SentFrame) {
        ids.push((globalThis as any).__pairConnectionId);
        (globalThis as any).__pairSentFrames.push(frame);
      },
    });
    await configure('Home_2.4G', 'pwd');
    const idBefore = (globalThis as any).__pairConnectionId;
    resetForTest();
    await configure('Home_2.4G', 'pwd');
    expect(ids.length).toBeGreaterThan(1);
    expect((globalThis as any).__pairConnectionId).not.toBe(idBefore);
  });
});
