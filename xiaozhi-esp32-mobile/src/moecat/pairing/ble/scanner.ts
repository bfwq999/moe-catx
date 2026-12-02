/**
 * BLE 扫描：内部按标准广播名 Xiaozhi-Blufi 过滤，界面显示友好名 Moe-Cat X（CHK-4）。
 * Web 环境无原生 BLE 能力时返回空（由 UI 层显示不可用提示，不降级配网通路）。
 */
import type {BleDeviceItem} from '../types';

/** 标准 BluFi 广播名（内部过滤口径） */
export const BLUFI_AD_NAME = 'Xiaozhi-Blufi';
/** 界面显示友好名（按原型文案） */
export const DISPLAY_NAME = 'Moe-Cat X';

/** 扫描超时（毫秒） */
export const SCAN_TIMEOUT_MS = 15000;

export interface BleScanSource {
  scan(): Promise<Array<{id: string; name: string; rssi: number; bound?: boolean}>>;
}

/** 平台能力探测：Web 无原生 BLE 时返回 false */
export function bleAvailable(): boolean {
  return typeof globalThis !== 'undefined' &&
    !!(globalThis as any).__MOECAT_BLE_AVAILABLE__;
}

/** 测试装配：模拟原生 BLE 能力可用/不可用 */
export function setBleAvailableForTest(available: boolean): void {
  (globalThis as any).__MOECAT_BLE_AVAILABLE__ = available;
}

/** 按广播名过滤 + 友好名映射 + 超时空数组 */
export async function scanDevices(source: BleScanSource): Promise<BleDeviceItem[]> {
  if (!bleAvailable()) return [];
  const raw = await Promise.race([
    source.scan(),
    new Promise<Array<{id: string; name: string; rssi: number; bound?: boolean}>>((resolve) =>
      setTimeout(() => resolve([]), SCAN_TIMEOUT_MS),
    ),
  ]);
  return raw
    .filter((d) => d.name === BLUFI_AD_NAME && !d.bound)
    .map((d) => ({id: d.id, name: DISPLAY_NAME, rssi: d.rssi, bound: false}));
}
