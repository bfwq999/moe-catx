/**
 * 设备镜像离线缓存（moecat-device，20261107_device_manage · data-model TBL-1）。
 * 复用已依赖的 `@react-native-async-storage/async-storage`（基础设施优先复用，I-8.2）；
 * key `moecat.devices.cache.v1`；**缓存非真相**（真相以服务端 list 为准，进入详情实时刷新）；
 * 读写失败降级为内存态（不抛错、不白屏）。
 */
import AsyncStorage from '@react-native-async-storage/async-storage';
import type { DeviceRecord } from './store';

const STORAGE_KEY = 'moecat.devices.cache.v1';

export interface CachedDevices {
  list: DeviceRecord[];
}

function isDeviceRecord(value: unknown): value is DeviceRecord {
  if (value === null || typeof value !== 'object') return false;
  const r = value as Record<string, unknown>;
  if (typeof r.id !== 'string' || typeof r.name !== 'string' || typeof r.isDefault !== 'boolean') return false;
  // status 向后兼容：旧缓存可能缺省；仅当存在时校验合法值（非 online/offline 视为非法）
  if (r.status !== undefined && r.status !== 'online' && r.status !== 'offline') return false;
  return true;
}

/** 从本地缓存读取镜像；无数据 / 解析失败 / 形状非法 → null（降级内存态）。
 * 旧缓存缺 status 时归一化为 'offline'（服务端真相以每次挂载拉取为准）。 */
export async function loadDevicesFromCache(): Promise<CachedDevices | null> {
  try {
    const raw = await AsyncStorage.getItem(STORAGE_KEY);
    if (!raw) return null;
    const parsed: unknown = JSON.parse(raw);
    if (parsed === null || typeof parsed !== 'object') return null;
    const list = (parsed as Record<string, unknown>).list;
    if (!Array.isArray(list) || !list.every(isDeviceRecord)) return null;
    const normalized: DeviceRecord[] = (list as DeviceRecord[]).map((d) => ({
      id: d.id,
      name: d.name,
      isDefault: d.isDefault,
      status: d.status === 'online' ? 'online' : 'offline',
    }));
    return { list: normalized };
  } catch {
    return null;
  }
}

/** 写入镜像到本地缓存；失败静默降级（不影响内存态运行） */
export async function saveDevicesToCache(list: DeviceRecord[]): Promise<void> {
  try {
    await AsyncStorage.setItem(STORAGE_KEY, JSON.stringify({ list } satisfies CachedDevices));
  } catch {
    // 降级：缓存失败不影响内存态
  }
}
