/**
 * ai 域装配登记入口（owner 20261102_moecat-ai，tasks.md T5；注册点②，沿 sleep 域先例）。
 * 幂等：aiSettings 分区注册（缺则注册）+ 在线沿收集器先退订再订（恰一订阅）。
 * 推送事件登记口径（INV-5 改口径，20261111_device-switch-online）：零新增登记行
 * （`state` 已由 moecat-home 在 comm/registry.ts 登记，本域不重复登记、不改机制代码），
 * 仅经 startAiOnlineRecoverCollector 对 `state` 事件做一处只读消费（F-10 / AC-28~AC-30）；
 * 20261115_ai-switch-recover：另登记 `devices` 台账镜像 currentId 变化订阅恰 1 处（AC-31
 * 切换复位；非帧消费、不解析帧载荷，AC-24 静态扫描面不变）——currentId 变化即经唯一写入口
 * writeAiSettings 整分区复位初始态（清除态零造值零上行，INV-3 20261115 口径）。
 * 文案键经 i18n 静态登记链生效（schema.ts 联合追加 + locales 全量必填，机制零改动）。
 * 生产装配 = 模块加载执行一次（经 AIScreen 导入本模块触发，App 启动即完成注册与订阅）。
 */
import { comm } from '../comm/comm';
import { store } from '../store/store';
import { registerAiSlice, writeAiSettings, AI_SETTINGS_INITIAL } from './state';
import { startAiOnlineRecoverCollector } from './events';

export { AI_OWNER, AI_SLICE_ID, AI_SETTINGS_INITIAL } from './state';
export { AI_API_PATHS } from './events';
export { fetchLanguages, type LanguageOption } from './events';

/** 在线沿收集器当前退订函数（assembleAi 先退订再订；null = 尚未订阅） */
let unsubscribeOnlineRecover: (() => void) | null = null;

/** 切换复位订阅当前退订函数（ensureAiResetSubscription 先退订再订；null = 尚未订阅成功） */
let unsubscribeAiReset: (() => void) | null = null;

/**
 * 已对齐的镜像 currentId 基准（AC-31 复位判据；undefined = 尚未对齐）。
 * store.subscribe 订阅时立即回调一次——首次回调只对齐基准不复位（冷启动分区本为初始态）。
 */
let lastResetDeviceId: string | null | undefined = undefined;

/**
 * devices 镜像 currentId 变化回调（AC-31 切换复位独立触发点，不等待任何帧）：
 * currentId 变化（含 null↔非 null 的归属确定 / 解绑）即经唯一写入口整分区复位初始态
 * （四值经 aiSettingsSliceMerge 显式 undefined 删键回落未知态 + reachable=false）——
 * 旧设备值不得冒充新设备状态；复位是清除态，零上行请求；同设备镜像刷新不复位。
 * 防御读取与 comm resolveCurrentDeviceId 同层：分区未注册 / 读失败 → 不触发复位。
 */
function onDevicesMirrorChangedForAiReset(): void {
  let currentId: string | null = null;
  try {
    const devices = store.read<unknown>('devices');
    const value = (devices as { currentId?: unknown } | null)?.currentId;
    currentId = typeof value === 'string' && value.length > 0 ? value : null;
  } catch {
    return; // devices 分区未注册 / 读失败：不触发复位
  }
  if (lastResetDeviceId === undefined) {
    lastResetDeviceId = currentId; // 首次（订阅立即回调）：只对齐基准，不复位
    return;
  }
  if (currentId === lastResetDeviceId) {
    return; // 归属未变（含同设备镜像刷新）——不复位
  }
  writeAiSettings({ ...AI_SETTINGS_INITIAL }); // 整分区复位初始态（INV-3 写入口唯一）
  lastResetDeviceId = currentId;
}

/** 建立切换复位订阅（幂等：已建立则跳过；devices 分区未注册时容错，待装配/帧路径重试） */
function ensureAiResetSubscription(): void {
  if (unsubscribeAiReset) {
    return; // 已建立（装配重入与帧路径重试共用守卫；__resetAiDomainForTest 清空后可重建）
  }
  try {
    unsubscribeAiReset = store.subscribe('devices', onDevicesMirrorChangedForAiReset);
  } catch {
    // devices 分区尚未注册（装配时序）——容错；生产装配顺序（device/assemble 先于 ai 域加载）
    // 下模块加载即成功；测试经 __resetAiDomainForTest + assembleAi 重挂，或随帧路径重试重建。
  }
}

/** 测试辅助：复位切换复位订阅与基准（仅测试使用；随后 assembleAi 重挂即重新对齐） */
export function __resetAiDomainForTest(): void {
  if (unsubscribeAiReset) {
    unsubscribeAiReset();
    unsubscribeAiReset = null;
  }
  lastResetDeviceId = undefined;
}

/** 装配 ai 域（幂等；重复装配先退订旧收集器再重订，测试复位 comm 后重调即重挂） */
export function assembleAi(): void {
  registerAiSlice();
  if (unsubscribeOnlineRecover) {
    unsubscribeOnlineRecover();
  }
  // 收集器订阅经薄代理挂到真实 comm：每帧先兜底重试复位订阅（devices 分区晚于 ai 域注册的
  // 装配时序容错，与 comm ensureDevicesMirrorSubscription 同款手法；已建立则守卫直返）。
  unsubscribeOnlineRecover = startAiOnlineRecoverCollector({
    request: (spec) => comm.request(spec),
    subscribe: (listener) =>
      comm.subscribe((frame) => {
        ensureAiResetSubscription();
        listener(frame);
      }),
    getCounters: () => comm.getCounters(),
  });
  ensureAiResetSubscription();
}

// 生产装配：模块加载恰好执行一次（registerAiSlice 幂等、收集器与复位订阅先退订再订，重复装配容忍）
assembleAi();
