/**
 * 配网会话生命周期（20261202_ble-provisioning）：建立/持有/断开，退出必回收（INV-2）。
 * 同一时刻只维持一个会话；重复连接只建立一次（AC-2）；失败重试不复用旧连接（AC-13）。
 */
import type {ProvisionSession} from '../types';

let current: ProvisionSession | null = null;
let connectionSeq = 0;

/** 强制开启新连接序号（失败重试不复用旧连接，AC-13） */
export function rotateConnection(): void {
  connectionSeq += 1;
}

export function session(): ProvisionSession | null {
  return current;
}

export function beginSession(deviceId: string): ProvisionSession {
  connectionSeq += 1;
  current = {
    stage: 'deviceConnected',
    deviceId,
    failureReason: null,
    startedAt: Date.now(),
    ssid: null,
    connectionId: connectionSeq,
  } as ProvisionSession & {connectionId: number};
  return current;
}

export function currentConnectionId(): number {
  return connectionSeq;
}

export function updateStage(stage: ProvisionSession['stage'], reason?: ProvisionSession['failureReason']): void {
  if (current) {
    current.stage = stage;
    current.failureReason = reason ?? null;
  }
}

/** 〔20261203_pair-align / DM-CHA-03〕记录 Pair2 提交的 SSID（Pair4 展示，不含密码） */
export function setSsid(ssid: string): void {
  if (current) {
    current.ssid = ssid;
  }
}

export function endSession(): void {
  current = null;
}
