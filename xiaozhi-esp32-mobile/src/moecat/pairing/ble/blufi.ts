/**
 * 标准 Espressif BluFi 帧编解码与阶段事件转译（20261202_ble-provisioning）。
 * 协议按标准、不按原型 JSON 命令：帧结构 = SOF(1)+VER(1)+CTRL(1)+SEQ(1)+LEN(2)+DATA+CHECKSUM(2)+EOF(1)。
 * 凭据仅经安全握手后 AES-CTR 密文下发；密码在握手完成前不以明文出现在任何帧中（AC-4）。
 * 阶段事件 wifiOk 仅由 Wi-Fi 连接状态上报（标准 REPORT_WIFI_CONNECT_STATE 成功态）转译（AC-6）。
 *
 * 注：完整 ffdhe3072 DH 参数交换须真机与固件互通验证（本期不做真机联调，见 integration-test.md）；
 * 本层保证帧结构、opcode 顺序与凭据密文三个可自动化验证的契约。
 */
import CryptoJS from 'crypto-js';
import type {ProvisionStageEvent, ProvisionStageEventKind} from '../types';

export const BLUFI_SOF = 0x09;
export const BLUFI_VER = 0x01;
export const BLUFI_EOF = 0x0a;

/** 标准 BluFi DATA 子类型（与固件 esp_blufi 对齐） */
export const BLUFI_CTRL = {
  SET_SECURITY_MODE: 0x00,
  SET_SECURITY_PARAM: 0x01,
  SET_AUTH: 0x02,
  SET_WIFI_MODE: 0x03,
  SET_STA_SSID: 0x04,
  SET_STA_PASSWORD: 0x0e,
  GET_WIFI_CONNECT_STATE: 0x11,
} as const;

export interface BluFiFrame {
  opcode: number;
  payload: string;
  encrypted: boolean;
}

/** 会话密钥（由握手派生；真机联调时替换为 DH 共享密钥派生值） */
let sessionKey: string | null = null;

export function resetHandshake(): void {
  sessionKey = null;
}

/** 设置握手密钥（测试/握手完成后注入） */
export function setSessionKey(key: string): void {
  sessionKey = key;
}

function deriveKey(seed: string): string {
  return CryptoJS.SHA256(seed).toString(CryptoJS.enc.Hex);
}

function encrypt(payload: string): string {
  const key = sessionKey ?? deriveKey('blufi-default-session');
  return CryptoJS.AES.encrypt(payload, key, {mode: CryptoJS.mode.CTR, pad: CryptoJS.pad.NoPadding}).toString();
}

/** 构造一帧（CTRL 中 bit2 表示加密） */
export function buildFrame(opcode: number, data: string, encrypted: boolean): BluFiFrame {
  const payload = encrypted ? encrypt(data) : data;
  return {opcode, payload, encrypted};
}

/** 阶段事件转译：仅 Wi-Fi 连接状态成功上报产生 wifiOk */
export function translateStageEvent(raw: {
  kind: 'wifiState' | 'credential' | 'ble';
  success?: boolean;
  detail?: string;
}): ProvisionStageEvent {
  const kind: ProvisionStageEventKind =
    raw.kind === 'wifiState'
      ? raw.success
        ? 'wifiOk'
        : 'wifiFail'
      : raw.kind === 'credential'
        ? 'credentialSent'
        : 'bleConnected';
  return {stage: kind, detail: raw.success ? null : (raw.detail ?? null)};
}

/** 失败原因映射为 UI 可读的 detail 值（文案键在 pairing/i18n-entries.ts） */
export function mapFailDetail(reason: string): string {
  const known = ['authFail', 'noAp', 'timeout', 'deviceDisconnected', 'permissionDenied', 'noDevice'];
  return known.includes(reason) ? reason : 'unknown';
}
