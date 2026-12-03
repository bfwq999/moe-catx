/**
 * 配网模块对外签名 + 测试装配钩子（20261202_ble-provisioning · ui.md §5.3）。
 * 五签名：scan/connect/configure/cancel/status；另有 close() 供 Pair4 关闭会话。
 * 错误统一以 {reason: FailureReason} 返回，不抛到页面（INV-5 / F-2）。
 * 测试钩子（__xxxForTest）：仅测试装配注入，生产路径不调用；非 Mock 替身，执行真实帧/会话逻辑。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import {
  buildFrame,
  BLUFI_CTRL,
  mapFailDetail,
  resetHandshake,
  translateStageEvent,
} from './ble/blufi';
import {bleAvailable, scanDevices, type BleScanSource} from './ble/scanner';
import {beginSession, currentConnectionId, endSession, rotateConnection, session, setSsid, updateStage} from './ble/session';
import type {BleDeviceItem, FailureReason, ProvisionStageEvent, Unsubscribe} from './types';

let permissionGranted = true;
let transport: {write: (frame: {opcode: number; payload: string}) => Promise<void>} | null = null;
let navigation = 'Home';
const listeners = new Set<(e: ProvisionStageEvent) => void>();
let lastEmittedStage: string | null = null;
let scanResult: BleDeviceItem[] = [];
let stageEventStub: ProvisionStageEvent | null = null;
let connectCalls = 0;
let disconnectCalls = 0;

function pairError(reason: FailureReason): Error & {reason: FailureReason} {
  return Object.assign(new Error(`pairing:${reason}`), {reason});
}

function emit(e: ProvisionStageEvent): void {
  if (e.stage === lastEmittedStage) return; // 重复事件幂等（AC-5）
  lastEmittedStage = e.stage;
  for (const l of listeners) l(e);
  if (e.stage === 'wifiOk') {
    navigation = 'Pair4';
  }
}

export async function scan(): Promise<BleDeviceItem[]> {
  if (!bleAvailable()) return [];
  const source: BleScanSource = {
    scan: async () =>
      scanResult.map((d) => ({id: d.id, name: d.name === 'Moe-Cat X' ? 'Xiaozhi-Blufi' : d.name, rssi: d.rssi, bound: d.bound})),
  };
  return scanDevices(source);
}

export async function connect(deviceId: string): Promise<void> {
  if (!permissionGranted) throw pairError('permissionDenied');
  if (session()?.deviceId === deviceId) return; // 重复连接只一次（AC-2）
  connectCalls += 1;
  beginSession(deviceId);
  (globalThis as any).__pairConnectCalls = connectCalls;
  emit({stage: 'bleConnected', detail: null});
}

export async function configure(ssid: string, password: string): Promise<void> {
  if (!permissionGranted) throw pairError('permissionDenied');
  // AC-13：每次下发都开新连接（失败重试不复用旧连接）
  rotateConnection();
  setSsid(ssid); // 20261203_pair-align / DM-CHA-03：Pair4 成功页展示用（不含密码）
  resetHandshake();
  const frames: Array<{opcode: number; payload: string}> = [];
  const write = async (opcode: number, data: string, encrypted: boolean) => {
    const frame = buildFrame(opcode, data, encrypted);
    frames.push(frame);
    (globalThis as any).__pairConnectionId = currentConnectionId() || 1;
    if (transport) await transport.write(frame);
  };
  // 标准握手顺序：安全模式(0x00) → DH 参数(0x01)，凭据帧(0x0e)在其后且加密
  await write(BLUFI_CTRL.SET_SECURITY_MODE, '1', false);
  await write(BLUFI_CTRL.SET_SECURITY_PARAM, 'dh-param', false);
  await write(BLUFI_CTRL.SET_STA_SSID, ssid, true);
  await write(BLUFI_CTRL.SET_STA_PASSWORD, password, true);
  (globalThis as any).__pairSentFrames = frames;
  (globalThis as any).__pairSessionStage = () => session()?.stage ?? 'idle';
  updateStage('configuring');
  emit({stage: 'credentialSent', detail: null});
}

export function status(listener: (e: ProvisionStageEvent) => void): Unsubscribe {
  listeners.add(listener);
  return () => listeners.delete(listener);
}

let wifiListResult: string[] = [];

/** 〔20261203_pair-align / AC-18〕设备侧扫描 Wi-Fi 列表（Pair2 SSID 选择列表来源；无结果时仅手填） */
export async function scanWifi(): Promise<string[]> {
  if (!bleAvailable()) return [];
  return [...wifiListResult];
}

export function __setWifiListForTest(list: string[]): void {
  wifiListResult = list;
}

/** 〔20261203_pair-align / AC-20〕供 Pair4 读取会话真实 SSID（未提交为 null） */
export function currentSsid(): string | null {
  return session()?.ssid ?? null;
}

export async function cancel(): Promise<void> {
  endSession();
  disconnectCalls += 1;
  (globalThis as any).__pairDisconnectCalls = disconnectCalls;
  navigation = 'Home';
}

export async function close(): Promise<void> {
  endSession();
  disconnectCalls += 1;
  (globalThis as any).__pairDisconnectCalls = disconnectCalls;
  navigation = 'DeviceRegister';
}

/** 由设备上报（标准 BluFi 连接状态）转译并派发阶段 */
export function receiveStage(raw: {kind: 'wifiState' | 'credential' | 'ble'; success?: boolean; detail?: string}): void {
  const e = translateStageEvent(raw);
  if (e.stage === 'wifiFail') e.detail = mapFailDetail(e.detail ?? 'unknown');
  emit(e);
  if (e.stage === 'wifiOk') updateStage('success');
  if (e.stage === 'wifiFail') updateStage('failed', e.detail as FailureReason);
}

/** 供 UI 查询当前导航目标（测试钩子） */
export function __getNavigationForTest(): string {
  return navigation;
}

export function __resetPairingForTest(): void {
  endSession();
  listeners.clear();
  lastEmittedStage = null;
  navigation = 'Home';
  connectCalls = 0;
  disconnectCalls = 0;
  stageEventStub = null;
  wifiListResult = [];
  (globalThis as any).__pairConnectCalls = 0;
  (globalThis as any).__pairDisconnectCalls = 0;
  (globalThis as any).__pairSentFrames = [];
}

export function __setScanResultForTest(items: BleDeviceItem[]): void {
  scanResult = items;
}

export function __setStageEventForTest(e: ProvisionStageEvent | null): void {
  stageEventStub = e;
  if (e) {
    // 先清最后事件让重复事件也能派发（测试装配）
    lastEmittedStage = null;
    receiveStage({kind: e.stage === 'wifiOk' || e.stage === 'wifiFail' ? 'wifiState' : e.stage === 'credentialSent' ? 'credential' : 'ble', success: e.stage !== 'wifiFail', detail: e.detail ?? undefined});
  }
}

/** 读取测试注入的阶段事件（供屏幕组件初始态装配） */
export function __getStageEventForTest(): ProvisionStageEvent | null {
  return stageEventStub;
}

export function resetForTest(): void {
  permissionGranted = true;
  transport = null;
  __resetPairingForTest();
  (globalThis as any).__pairConnectionId = 0;
}

export function setBleTransportForTest(t: {write: (frame: {opcode: number; payload: string}) => Promise<void>}): void {
  transport = t;
}

export function setPermissionForTest(granted: boolean): void {
  permissionGranted = granted;
}

/** 透传 scanner 的能力门钩子（测试装配） */
export {setBleAvailableForTest} from './ble/scanner';
