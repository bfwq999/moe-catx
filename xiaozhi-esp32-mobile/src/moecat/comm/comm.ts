/**
 * 统一请求封装（api.md API-1；第 7 轮重写，无动作层）。
 * 全应用唯一网络出口：同请求防抖合并窗口（默认 120ms，AC-18，发出参数 = 窗口内最后一次调用值）
 * → 通道 execute（超时/错误归一在通道内）→ 统一响应体解包单点（AC-41）→ 计数。
 * 失败以失败态响应体表达，永不 reject、不重试。
 * 下行：推送帧单点解码（frame.ts）→ 登记校验（零登记整帧丢弃 + 忽略计数，AC-30）
 * → state 帧归属判定（deviceId = devices 镜像 currentId 才合入，AC-55）→ 写 device 分区 → 订阅派发。
 */
import { store, registerSlice } from '../store/store';
import { isEventRegistered } from './registry';
import { decodeFrame } from './frame';
import type { CommChannel, HttpSpec, MoeCatComm, MoeCatResponse, PushFrame } from './types';
import { createChannel } from './channel';

const DEFAULT_MERGE_WINDOW_MS = 120;
/** 设备事实分区（data-model.md §2.1：device 由通信层装配时注册；写入入口唯一，AC-34） */
const DEVICE_SLICE_ID = 'device';
/** 设备事实字段全集（登记表 state params 域内字段；deviceId 为归属键，不属事实字段）。
 *  当前默认设备 id 变化时从分区移除这些键——键不存在 = 未知态（moecat-home AC-42 口径）。 */
const DEVICE_FACT_FIELDS = ['online', 'battery', 'charging', 'mood', 'bound', 'upgrade'] as const;

/**
 * device 分区自定义 merge（机制内部实现，不改分区形状契约；T35 归属变更复位专用）。
 * 与默认浅合并（store.ts defaultMerge：显式 undefined 视为「不带」）的唯一差异：
 * 本分区 patch 中**显式 undefined 的键 = 移除该键**（复位语义），支撑「currentId 变化时
 * 清空旧设备事实字段」——defaultMerge 无法删键。安全性：本分区唯一写入者是 comm（AC-34），
 * 帧载荷 d 恒来自 JSON 解码（JSON 无 undefined 值），复位 patch 仅由 comm 内部构造，
 * 两条写路径不会混淆语义。
 */
function deviceSliceMerge(prev: unknown, patch: Record<string, unknown>): unknown {
  const base: Record<string, unknown> =
    prev !== null && typeof prev === 'object' && !Array.isArray(prev)
      ? { ...(prev as Record<string, unknown>) }
      : {};
  for (const key of Object.keys(patch)) {
    if (patch[key] === undefined) {
      delete base[key]; // 显式 undefined = 移除（复位；仅 device 分区自定义语义）
    } else {
      base[key] = patch[key];
    }
  }
  return base;
}

// 通信层模块装配期注册 device 分区（native-stack 会在首帧渲染栈内全部屏，
// 占位骨架的 useStore('device') 早于 Provider effect；重复注册由 registerSlice 报错兜底）
try {
  registerSlice({ id: DEVICE_SLICE_ID, initial: {}, owner: 'moecat-comm-装配', merge: deviceSliceMerge });
} catch {
  // 已注册（如测试先行注册）——容忍
}

let channelInstance: CommChannel | null = null;
const frameListeners = new Set<(frame: PushFrame) => void>();
const counters = { sent: 0, ignoredFrames: 0, requestFailed: 0 };

/** 防抖合并窗口表（C-3 内部模块，页面/测试不得直接访问） */
interface PendingCall {
  timer: ReturnType<typeof setTimeout> | null;
  /** 窗口内最后一次调用的实际参数（发出时使用，AC-18） */
  latestSpec: HttpSpec;
  promise: Promise<MoeCatResponse>;
  resolve: (response: MoeCatResponse) => void;
}
const pendingCalls = new Map<string, PendingCall>();

function callKey(spec: HttpSpec): string {
  // 合并键 = 请求身份（method+path）：窗口内重复点击不同参数按最后一次合并（F-5 并发与幂等 / AC-18）
  return `${spec.method} ${spec.path}`;
}

function ensureDeviceSlice(): void {
  try {
    store.read(DEVICE_SLICE_ID);
  } catch {
    // device 分区由通信层装配注册（不含业务字段语义）；重复注册由 registerSlice 报错兜底
    try {
      registerSlice({ id: DEVICE_SLICE_ID, initial: {}, owner: 'moecat-comm-装配', merge: deviceSliceMerge });
    } catch {
      // 已由其它装配路径注册——容忍
    }
  }
}

/** 上一帧解析出的当前默认设备 id（归属变更检测基准；仅被接纳的 state 帧更新，测试复位清零） */
let lastOwnedDeviceId: string | null = null;

/**
 * devices 台账镜像分区 id（镜像分区由 moecat-device 装配注册：list + currentId；
 * 机制层不 import 业务域模块，只经 store 按该 id 防御读取/订阅——与 resolveCurrentDeviceId 同层）。
 */
const DEVICES_MIRROR_SLICE_ID = 'devices';

/**
 * 竞态暂存表（AC-105，20261112_device-switch-reset）：归属判定丢弃的带 deviceId 的 state 帧
 * 按设备暂存最近 1 帧（payload 含 deviceId）。镜像 currentId 更新为该设备后自动回放合入，
 * 回放后清除该暂存项；无 TTL（设备量级个位数，本期不做过期淘汰——design.md D-CHA-12）。
 */
const pendingSnapshots = new Map<string, Record<string, unknown>>();

/** devices 镜像订阅是否已建立（分区未注册时容错待重试；__resetStoreForTest 清空分区后置回 false） */
let devicesMirrorSubscribed = false;

/**
 * devices 镜像 currentId 变化回调（AC-104 复位独立触发点 + AC-105 竞态回放 + AC-107 回放派发，
 * D-CHA-12 / D-CHA-04·20261115）：
 * - currentId 变化（相对 lastOwnedDeviceId）即写入复位 patch——事实字段全集显式 undefined
 *   （经 deviceSliceMerge 删键 = 未知态），不等待任何帧；镜像未变化（同设备刷新）不复位。
 * - 暂存表中有 deviceId 等于新 currentId 的快照帧时按归属变更路径合入（先复位清空、
 *   再合入暂存帧载荷），随后清除该暂存项；无关设备不回放。
 * - 回放合入后向帧监听器补派发该帧恰 1 次（AC-107，20261115_ai-switch-recover）：帧与正常
 *   到达路径同构（n='state' + 暂存 d 载荷，含 deviceId；序号 s 不承继置 0——回放非传输帧），
 *   使各帧消费方按既有逻辑消费；派发顺序与 handleFrameText 一致（写分区 → 对齐归属基准 → 派发）。
 * - 忽略计数口径不变（丢弃即 +1，回放不补偿）；复位写入（无暂存匹配）不是帧，不派发帧监听器。
 */
function onDevicesMirrorChanged(): void {
  const currentId = resolveCurrentDeviceId();
  if (currentId === lastOwnedDeviceId) {
    return; // 归属未变（含同设备镜像刷新）——不复位
  }
  const patch: Record<string, unknown> = {};
  let replayFrame: PushFrame | null = null;
  for (const field of DEVICE_FACT_FIELDS) {
    patch[field] = undefined; // 复位：旧设备事实字段移除（键不存在 = 未知态，moecat-home AC-42 口径）
  }
  if (currentId !== null) {
    const stashed = pendingSnapshots.get(currentId);
    if (stashed !== undefined) {
      pendingSnapshots.delete(currentId);
      Object.assign(patch, stashed); // 竞态回放：先复位清空、再合入暂存帧载荷（AC-105）
      replayFrame = { t: 'evt', n: 'state', s: 0, d: stashed }; // AC-107：回放帧与正常帧同构（s 不承继）
    }
  }
  ensureDeviceSlice();
  store.write(DEVICE_SLICE_ID, patch);
  lastOwnedDeviceId = currentId; // 同步归属基准（后续帧按正常归属合入）
  if (replayFrame !== null) {
    // AC-107：回放合入后补派发恰 1 次（与 handleFrameText 正常路径同序：写分区后派发）
    for (const listener of frameListeners) {
      listener(replayFrame);
    }
  }
}

/**
 * 建立 devices 台账镜像订阅（机制层模块级订阅，不经 React hook——与 resolveCurrentDeviceId
 * 防御读取同层）。分区未注册（装配时序）时容错待重试：通道装配与帧处理路径都会再尝试，
 * 订阅建立成功前的镜像变化由「帧到达时兜底比对 lastOwnedDeviceId」与回放路径收敛。
 */
function ensureDevicesMirrorSubscription(): void {
  if (devicesMirrorSubscribed) {
    return;
  }
  try {
    store.subscribe(DEVICES_MIRROR_SLICE_ID, onDevicesMirrorChanged);
    devicesMirrorSubscribed = true;
  } catch {
    // devices 分区尚未注册（装配时序）——容错，待下一次装配/帧处理时重试
  }
}

/**
 * 当前默认设备 id 真源解析（devices 台账镜像的 currentId）。
 * 机制层不 import 业务域模块，只经 store 按 id 防御读取：分区未注册 / 读失败 / 形状异常
 * 一律视为 null（fail-closed：全部 state 帧丢弃，20261111 冻结口径）。
 */
function resolveCurrentDeviceId(): string | null {
  try {
    const devices = store.read<unknown>('devices');
    if (devices !== null && typeof devices === 'object') {
      const currentId = (devices as { currentId?: unknown }).currentId;
      if (typeof currentId === 'string' && currentId.length > 0) {
        return currentId;
      }
    }
    return null;
  } catch {
    return null;
  }
}

// 模块级订阅首试（AC-104/D-CHA-12：comm 以模块级 store.subscribe('devices', …) 订阅台账镜像；
// devices 分区注册晚于本模块时在 catch 中容错，由通道装配/帧处理路径重试）
ensureDevicesMirrorSubscription();

/** 处理一条下行原始文本：单点解码 → 登记校验 → state 帧归属判定 → 写分区 → 派发（AC-22/AC-30/AC-35/AC-55） */
function handleFrameText(text: string): void {
  ensureDevicesMirrorSubscription(); // 防御性重试：订阅未建立（分区晚于本模块注册）时随帧处理重建
  const frame = decodeFrame(text);
  if (!frame) {
    // 非 JSON / 缺必填键 / t!=='evt'：整帧丢弃 + 忽略计数（每帧计 1 次，AC-22）
    counters.ignoredFrames += 1;
    return;
  }
  if (!isEventRegistered(frame.n)) {
    // 未登记事件：整帧丢弃 + 忽略计数（AC-30）
    counters.ignoredFrames += 1;
    return;
  }
  if (frame.n === 'state') {
    // 归属判定（AC-55，20261111_device-switch-online）：真源 = devices 台账镜像 currentId。
    // deviceId 缺失 / currentId 解析为 null（镜像未装配或读失败）/ 两者不等 → 整帧丢弃：
    // 忽略计数 +1、不写分区、不派发帧监听器；无异常、无提示、不重试。
    const currentId = resolveCurrentDeviceId();
    const deviceId = frame.d?.deviceId;
    if (currentId === null || typeof deviceId !== 'string' || deviceId.length === 0 || deviceId !== currentId) {
      // 竞态暂存（AC-105）：带 deviceId 的丢弃帧按设备暂存最近 1 帧——镜像 currentId 更新为
      // 该设备后由 onDevicesMirrorChanged 回放合入；缺 deviceId 无暂存键、不暂存。
      if (typeof deviceId === 'string' && deviceId.length > 0 && frame.d !== null && typeof frame.d === 'object') {
        pendingSnapshots.set(deviceId, frame.d as Record<string, unknown>);
      }
      // 诊断埋点：记录被丢弃的 state 帧归属信息，用于定位切换设备后首页
      // 静默保持旧状态的路径（online:false 被 currentId 判定丢弃）。仅观测。
      console.log(
        `[HOME-DIAG] state帧丢弃 currentId=${String(currentId)} deviceId=${String(deviceId)} online=${String(frame.d?.online)} ignoredTotal=${counters.ignoredFrames}`,
      );
      counters.ignoredFrames += 1;
      return;
    }
    ensureDeviceSlice();
    if (currentId !== lastOwnedDeviceId) {
      // 归属变更（相对上一帧；首帧从无到有 = 空分区复位无操作）：先清空旧设备事实字段
      // 为未知态（moecat-home AC-42——键不存在 = 未知），同一次写入合入本帧字段：
      // 事实字段置 undefined（自定义 merge = 移除），再以 frame.d 覆盖（既有逐字段合入）。
      const patch: Record<string, unknown> = {};
      for (const field of DEVICE_FACT_FIELDS) {
        patch[field] = undefined;
      }
      Object.assign(patch, frame.d);
      store.write(DEVICE_SLICE_ID, patch);
    } else {
      // 逐字段增量合入设备分区（分区写入入口唯一：通信层，AC-34）
      store.write(DEVICE_SLICE_ID, frame.d ?? {});
    }
    // 诊断埋点：记录被合入设备分区的 state 帧（online / 电量等），用于确认
    // 服务端推的 online:false 是否真的到达并更新首页数据源。仅观测。
    console.log(
      `[HOME-DIAG] state帧合入 currentId=${String(currentId)} online=${String(frame.d?.online)} fields=${Object.keys(frame.d ?? {}).join(',')}`,
    );
    lastOwnedDeviceId = currentId;
  } else if (frame.n === 'ota') {
    // 20261202_device-info-align 第二轮：ota 推送帧按 device_id 归属过滤（与 state 同口径，
    // 但无竞态暂存——终态帧丢即丢，不做回放）；校验通过后写 device 分区 `upgrade` 字段组。
    const currentId = resolveCurrentDeviceId();
    const deviceId = frame.d?.device_id;
    if (currentId === null || typeof deviceId !== 'string' || deviceId.length === 0 || deviceId !== currentId) {
      counters.ignoredFrames += 1;
      return;
    }
    ensureDeviceSlice();
    store.write(DEVICE_SLICE_ID, {
      upgrade: {
        kind: frame.d?.kind,
        status: frame.d?.status,
        stage: frame.d?.stage,
        progress: frame.d?.progress,
        reason: frame.d?.reason,
        ts: Date.now(),
      },
    });
  } else {
    // imu / touch 等事件帧不按设备归属过滤（AC-56：事件条是流水）；逐字段增量合入设备分区
    ensureDeviceSlice();
    store.write(DEVICE_SLICE_ID, frame.d ?? {});
  }
  for (const listener of frameListeners) {
    listener(frame);
  }
}

/** 装配：安装通道实现并启动下行（换装配只改这一处入参，SC-3/AC-19） */
export function installChannel(channel: CommChannel): void {
  if (channelInstance) {
    channelInstance.close();
  }
  channelInstance = channel;
  ensureDeviceSlice();
  ensureDevicesMirrorSubscription(); // 装配期建立 devices 镜像订阅（AC-104 复位触发点）
  channel.push.start(handleFrameText);
}

/** 显式启动推送通道（登录态确立后调用；未登录时 push.connect 内部不建连，AC-46 登录态单一真源 + AC-32 WS 通道） */
export function startPush(): void {
  if (channelInstance) channelInstance.push.start(handleFrameText);
}

/** 显式停止推送通道（退登时调用；stopped 后 onclose 不重连） */
export function stopPush(): void {
  if (channelInstance) channelInstance.push.stop();
}

/** 装配：按 mode + options 创建并安装（缺省 sim 装配位，零网络，INV-8/AC-23） */
export function installChannelByMode(mode: 'net' | 'sim', options?: Parameters<typeof createChannel>[1]): void {
  installChannel(createChannel(mode, options));
}

/** 是否已有装配通道（Provider 兜底判据：生产在模块装配期装 net，Provider 挂载不得以 sim 覆盖） */
export function isChannelInstalled(): boolean {
  return channelInstance !== null;
}

function currentChannel(): CommChannel {
  if (!channelInstance) {
    // 未显式装配时缺省 sim（零网络，AC-23）
    installChannel(createChannel('sim'));
  }
  return channelInstance as CommChannel;
}

/** 统一请求封装：页面事件处理器直接调用（永不 reject，AC-17/AC-18/AC-41） */
async function request<R = unknown>(spec: HttpSpec): Promise<MoeCatResponse<R>> {
  const key = callKey(spec);
  const existing = pendingCalls.get(key);
  if (existing) {
    // 合并窗口内共享同一次发出与同一个响应结果；发出参数 = 窗口内最后一次调用值（AC-18）
    existing.latestSpec = spec;
    return existing.promise as Promise<MoeCatResponse<R>>;
  }
  let resolveFn!: (response: MoeCatResponse) => void;
  const promise = new Promise<MoeCatResponse>((resolve) => {
    resolveFn = resolve;
  });
  const pending: PendingCall = { timer: null, latestSpec: spec, promise, resolve: resolveFn };
  pendingCalls.set(key, pending);
  pending.timer = setTimeout(() => {
    pendingCalls.delete(key);
    counters.sent += 1;
    currentChannel()
      .request.execute(pending.latestSpec)
      .then((response) => {
        if (!response.ok) {
          // 失败态响应体：计数 + 不重试、不抛到页面（AC-41/§4.2）
          counters.requestFailed += 1;
          console.warn(
            `[moecat/comm] 上行失败 ${pending.latestSpec.method} ${pending.latestSpec.path}: ${response.code ?? ''} ${response.message ?? ''}`,
          );
        }
        pending.resolve(response);
      });
  }, DEFAULT_MERGE_WINDOW_MS);
  return promise as Promise<MoeCatResponse<R>>;
}

/** 订阅合法下行业务帧（机制级订阅；页面读值走状态中心，api.md API-1） */
function subscribe(listener: (frame: PushFrame) => void): () => void {
  frameListeners.add(listener);
  return () => {
    frameListeners.delete(listener);
  };
}

/** 通信端口单例（api.md API-1 / API-3 getComm()） */
export const comm: MoeCatComm = {
  request,
  subscribe,
  getCounters: () => ({ ...counters }),
};

export function getComm(): MoeCatComm {
  return comm;
}

/** 测试辅助：复位通信层（装配、计数、防抖表；仅测试使用） */
export function __resetCommForTest(): void {
  if (channelInstance) {
    channelInstance.close();
    channelInstance = null;
  }
  frameListeners.clear();
  counters.sent = 0;
  counters.ignoredFrames = 0;
  counters.requestFailed = 0;
  lastOwnedDeviceId = null; // 归属变更检测基准复位（跨测试隔离）
  pendingSnapshots.clear(); // 竞态暂存表复位（跨测试隔离，AC-105）
  devicesMirrorSubscribed = false; // 订阅标记复位：__resetStoreForTest 清空分区后原订阅已失效，待重建
  for (const pending of pendingCalls.values()) {
    if (pending.timer) clearTimeout(pending.timer);
  }
  pendingCalls.clear();
}
