/**
 * 角色镜像分区（20261115_xiaozhi-role · mobile-ui §4.1）。
 * `currentByDevice` 为设备 id → 角色 id 的**本地镜像（非真相）**：真相以服务端绑定
 * 结果为准；`persist:'none'`（角色绑定真相在服务端，离线不展示）。
 * 机制层 store 只引用不复制（moecat-app API-2）；唯一写入口是本文件写动作。
 */
import { store, registerSlice } from '../../store/store';

export const ROLE_SLICE_ID = 'role';
export const ROLE_SLICE_OWNER = '20261115_xiaozhi-role';

export interface RoleState {
  /** 设备 id → 当前绑定角色 id（本地镜像；null = 已解绑/未设置） */
  currentByDevice: Record<string, number | null>;
  /** 设备 id → 编辑弹层暂存的角色草稿（20261117 设备编辑：选角色仅暂存、点保存才落库）。
   *  键存在即「有草稿」（值 null = 明确选择未设置/解绑）；键不存在 = 无草稿。persist:'none'。 */
  draftByDevice?: Record<string, number | null>;
}

const EMPTY: RoleState = { currentByDevice: {} };

/** 注册 role 镜像分区（重复注册按机制层口径报错；生产由屏模块装配期调用一次） */
export function registerRoleSlice(): void {
  registerSlice<RoleState>({
    id: ROLE_SLICE_ID,
    initial: { currentByDevice: {} as Record<string, number | null> },
    owner: ROLE_SLICE_OWNER,
    persist: 'none',
  });
}

// 屏模块装配期自动注册（native-stack 会在首帧渲染栈内全部屏；同 comm.ts device 分区先例）
try {
  registerRoleSlice();
} catch {
  // 已注册（如测试先行注册）——容忍
}

/** 读取镜像（容错：未注册/结构异常 → 稳定空态，不抛错、不白屏） */
export function getRoleState(): RoleState {
  try {
    const state = store.read<RoleState>(ROLE_SLICE_ID);
    if (!state || typeof state !== 'object' || !state.currentByDevice) return EMPTY;
    return state;
  } catch {
    return EMPTY;
  }
}

/** 当前设备绑定的角色 id（无绑定 → null） */
export function getCurrentRoleId(deviceId: string): number | null {
  return getRoleState().currentByDevice[deviceId] ?? null;
}

/** 服务端绑定结果落镜像（唯一业务写入口）：绑定/更换/解绑共用 */
export function setCurrentRole(deviceId: string, roleId: number | null): void {
  const state = getRoleState();
  store.write<RoleState>(ROLE_SLICE_ID, {
    currentByDevice: { ...state.currentByDevice, [deviceId]: roleId },
    ...(state.draftByDevice ? { draftByDevice: state.draftByDevice } : {}),
  });
}

/** 编辑弹层暂存角色草稿（20261117）：仅本地暂存、不落库；值 null = 明确未设置/解绑 */
export function setRoleDraft(deviceId: string, roleId: number | null): void {
  const state = getRoleState();
  store.write<RoleState>(ROLE_SLICE_ID, {
    currentByDevice: { ...state.currentByDevice },
    draftByDevice: { ...(state.draftByDevice ?? {}), [deviceId]: roleId },
  });
}

/** 读取编辑草稿：undefined = 无草稿；number|null = 已暂存（null 表示未设置） */
export function getRoleDraft(deviceId: string): number | null | undefined {
  const drafts = getRoleState().draftByDevice;
  if (!drafts || !(deviceId in drafts)) return undefined;
  return drafts[deviceId];
}

/** 清除编辑草稿（保存成功后 / 取消编辑时）：删该设备键，不影响其它设备 */
export function clearRoleDraft(deviceId: string): void {
  const state = getRoleState();
  if (!state.draftByDevice || !(deviceId in state.draftByDevice)) return;
  const next = { ...state.draftByDevice };
  delete next[deviceId];
  store.write<RoleState>(ROLE_SLICE_ID, {
    currentByDevice: { ...state.currentByDevice },
    draftByDevice: next,
  });
}
