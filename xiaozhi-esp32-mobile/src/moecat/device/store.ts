/**
 * 设备台账镜像分区（moecat-device，20261107_device_manage · data-model TBL-1 / mobile-ui §4.2.1）。
 * 服务端设备列表的**本地镜像（非真相）**：真相以服务端 `list` 为准（进入详情实时刷新）；
 * `currentId` 由 `list` 中 `isDefault===true` 项推导（不单独持久化真相）；
 * persist:'custom' 仅作离线镜像缓存（key `moecat.devices.cache.v1`，适配器见 persist.ts / assemble.ts）。
 * 机制层 store 只引用不复制（moecat-app API-2）；与机制层 `device` 实时状态分区（硬件/在线态，
 * 由 WS 推送写入）严格分离——本分区唯一写入口是本文件三个写动作（applyServerList/hydrateFromCache）。
 */
import { useSyncExternalStore } from 'react';
import { store, registerSlice } from '../store/store';
import { useStoreApi } from '../store/MoeCatStoreProvider';
import { listDevices } from './api';

export const DEVICES_SLICE_ID = 'devices';
export const DEVICES_SLICE_OWNER = 'moecat-device';

/**
 * 绑定台账镜像记录（字段映射：device_id→id / device_name→name / is_default→isDefault /
 * status 直通服务端 device/list 的 status，data-model §服务端字段映射）。
 * status 由服务端按当前活跃 WebSocket 连接实时推导（online/offline），非本分区持久真相。
 */
export interface DeviceRecord {
  /** 服务端 device_id（全局唯一，主键） */
  id: string;
  /** 服务端 device_name */
  name: string;
  /** 服务端 is_default：当前设备标记（list 中恒有且仅有一项 true——服务端 set-default/bind 语义保证） */
  isDefault: boolean;
  /** 服务端实时推导的设备在线态：'online'=有活跃连接 / 'offline'=无连接。 */
  status: 'online' | 'offline';
  /** 唤醒词（20261118_wakenet-switch）：服务端所选模型名（仅已设置时存在；缺省 = 默认词你好小智） */
  wakeWord?: string;
  /** 唤醒词展示文本（随 list 回显）：详情屏据此展示所选词（缺省回退默认词文本） */
  wakeWordText?: string;
  /** 当前绑定角色 id（20261117 绑定后显示修复）：来自服务端 device/list 的 role_id（真相）；
   *  仅已绑定时存在，未绑定（null/缺省）缺省——详情屏据此显示角色名/未设置 */
  roleId?: number;
}

export interface DevicesState {
  /** 服务端设备列表的本地镜像 */
  list: DeviceRecord[];
  /** 当前设备 ID（镜像中 isDefault===true 项的推导值） */
  currentId: string | null;
  // 2026-11-08 用户裁定：不再携带 loaded 标识——真相同步不做门控，首页挂载 / 分发每次主动拉取
}

const EMPTY: DevicesState = { list: [], currentId: null };

function deriveCurrentId(list: DeviceRecord[]): string | null {
  return list.find((device) => device.isDefault)?.id ?? null;
}

/** 注册 devices 镜像分区（重复注册按机制层口径报错——mobile-ui §4.2.1；生产由 assemble 模块装配期调用一次） */
export function registerDevicesSlice(): void {
  registerSlice<DevicesState>({
    id: DEVICES_SLICE_ID,
    initial: { list: [], currentId: null },
    owner: DEVICES_SLICE_OWNER,
    // CHK-10②：'custom' 声明位——持久化适配器由本组件 assemble 提供（AsyncStorage 离线缓存）
    persist: 'custom',
  });
}

/** 读取镜像（容错：未注册/结构异常 → 稳定空态，不抛错、不白屏）。
 * 回落必须返回 EMPTY 稳定引用（不可每次 {...EMPTY} 产生新引用）——useDevices 经
 * useSyncExternalStore 消费本函数，快照引用不稳定会触发无限重渲染（slices.ts 时期实测踩坑）。 */
export function getDevices(): DevicesState {
  try {
    const state = store.read<DevicesState>(DEVICES_SLICE_ID);
    if (!state || !Array.isArray(state.list)) return EMPTY;
    return state;
  } catch {
    return EMPTY;
  }
}

/** 当前默认设备（镜像中 isDefault===true 项；无 → null） */
export function getDefaultDevice(): DeviceRecord | null {
  return getDevices().list.find((device) => device.isDefault) ?? null;
}

/** 服务端列表落镜像（唯一业务写入口）：list/currentId 一体化，currentId 由 isDefault 推导重算 */
export function applyServerList(records: DeviceRecord[]): void {
  store.write<DevicesState>(DEVICES_SLICE_ID, {
    list: records,
    currentId: deriveCurrentId(records),
  });
}

/**
 * 按已成功的 set-default 结果本地确认默认设备（切换即时兜底，纯 Bug 修复）。
 *
 * set-default 返回 ok 即服务端已提交 isDefault 变更——这是服务端真相，无需再等 GET list。
 * 现有切换链路仅靠 refresh() 的 list 拉取来更新镜像 currentId，一旦该请求失败或被
 * comm 的 120ms 同键合并窗口吃成旧列表，currentId 会卡在旧设备：新设备的在线快照帧被
 * 归属判定丢弃并暂存、却因 currentId 未变而不回放，旧设备的 online=false 残留在 device
 * 分区 → 首页/睡觉页仍显示离线。本函数直接按已确认的切换结果重排 isDefault，使 currentId
 * 立即落到目标设备，触发 comm 的 devices 镜像订阅复位旧事实 + 回放暂存的在线快照。
 *
 * 只翻转 isDefault 标记（currentId 由 applyServerList 重算），不臆造 status/名称等字段；
 * 目标不在镜像或已是默认时为空操作（防御：避免写穿出「无默认设备」脏态与多余通知）。
 */
export function confirmDefaultDeviceLocally(deviceId: string): void {
  const current = getDevices();
  if (!Array.isArray(current.list) || current.list.length === 0) return;
  if (current.currentId === deviceId) return;
  if (!current.list.some((device) => device.id === deviceId)) return;
  applyServerList(current.list.map((device) => ({ ...device, isDefault: device.id === deviceId })));
}

/** 离线缓存水合（assemble 专用）：缓存形状合法才落（离线展示 fallback；真相同步为挂载/分发每次主动拉取，缓存不承担分发判据——2026-11-08 用户裁定） */
export function hydrateFromCache(list: DeviceRecord[]): void {
  applyServerList(list);
}

/**
 * 从服务端刷新镜像（真相同步单点）：`listDevices` 成功才落镜像（失败**不篡改**现有镜像，
 * 返回 false 交调用方按 AC-12 就地提示）；首页挂载（每次）/ 导航分发 / 详情屏挂载 /
 * 注册与切换与解绑后共用（2026-11-08 用户裁定：真相同步不做 loaded 门控，每次主动拉取）。
 */
export async function syncDevicesFromServer(): Promise<boolean> {
  const result = await listDevices();
  if (result.ok && result.data) {
    applyServerList(result.data);
    return true;
  }
  return false;
}

/** React 订阅 hook：订阅镜像分区，变更即时重渲染（详情屏切换/解绑后信息卡即时反映） */
export function useDevices(): DevicesState {
  const storeApi = useStoreApi();
  const sub = (onStoreChange: () => void): (() => void) => {
    try {
      return storeApi.subscribe(DEVICES_SLICE_ID, onStoreChange);
    } catch {
      return () => {};
    }
  };
  const getSnapshot = (): DevicesState => getDevices();
  return useSyncExternalStore(sub, getSnapshot, getSnapshot);
}
