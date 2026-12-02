/**
 * 离线态「重新连接」语义化 helper（owner 20261201_offline-reconnect / AC-45~47）。
 * 页面只调本 helper、零通道 API 直调（INV-4）：内部刷新设备台账校正 currentId、
 * 重连 app WS 通道（服务端认证成功即重推 state 快照），以当前默认设备的 state 快照
 * 帧到达为 busy 结束判据（含超时兜底）。不写 device/home 分区——事实仍只由服务端帧写入。
 */
import { comm, startPush, stopPush } from '../comm/comm';
import { syncDevicesFromServer } from '../device/store';
import { store } from '../store/store';
import type { PushFrame } from '../comm/types';

/** busy 兜底时限：覆盖 app WS 握手退避 + 服务端快照往返（DEC-2 定稿 8000 ms）。 */
const RECONNECT_TIMEOUT_MS = 8000;

export interface ReconnectHandle {
  /** 幂等清理：退订帧监听、清兜底定时器；busy 结束或组件卸载时调用。 */
  dispose(): void;
}

/** 读取台账当前默认设备 id（归属判定的真源；读取失败按 null，帧一律不结束 busy）。 */
function currentDeviceId(): string | null {
  try {
    const devices = store.read<unknown>('devices');
    if (devices !== null && typeof devices === 'object') {
      const id = (devices as { currentId?: unknown }).currentId;
      if (typeof id === 'string' && id.length > 0) return id;
    }
  } catch {
    // 台账未注册——不臆造归属
  }
  return null;
}

/**
 * 发起一次真实重连。onSettled 恰被调用一次（当前设备快照到达或超时兜底）。
 * 返回值供调用方在 busy 结束 / 卸载时 dispose（幂等）。
 */
export function startDeviceReconnect(
  onSettled: () => void,
  timeoutMs: number = RECONNECT_TIMEOUT_MS,
): ReconnectHandle {
  const targetId = currentDeviceId();
  let settled = false;
  let unsubscribe: (() => void) | null = null;
  let timer: ReturnType<typeof setTimeout> | null = null;

  const settle = (): void => {
    if (settled) return;
    settled = true;
    if (unsubscribe) unsubscribe();
    if (timer !== null) clearTimeout(timer);
    unsubscribe = null;
    timer = null;
    onSettled();
  };

  // ① 刷新台账校正 currentId（失败不抛、不阻断重连）
  syncDevicesFromServer().catch(() => undefined);
  // ② 重连 app WS 通道（服务端认证成功即经 push_user_snapshot 重推 state 快照）
  stopPush();
  startPush();
  // ③ 当前设备 state 快照到达即结束 busy（非当前设备帧 / 缺 online 字段不结束）
  unsubscribe = comm.subscribe((frame: PushFrame) => {
    if (frame.n !== 'state' || frame.t !== 'evt') return;
    const data = frame.d;
    if (data === null || typeof data !== 'object') return;
    if (typeof data.deviceId !== 'string' || data.deviceId !== targetId) return;
    if (typeof data.online !== 'boolean') return;
    settle();
  });
  // ④ 兜底：通道不可达 / 快照未到时仍解除 busy，避免永久「连接中…」
  timer = setTimeout(settle, timeoutMs);

  return {
    dispose: (): void => {
      if (settled) return;
      settled = true;
      if (unsubscribe) unsubscribe();
      if (timer !== null) clearTimeout(timer);
      unsubscribe = null;
      timer = null;
    },
  };
}
