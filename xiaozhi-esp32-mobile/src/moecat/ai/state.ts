/**
 * aiSettings 分区登记模块（owner 20261102_moecat-ai，tasks.md T5；data-model.md TBL-3 单点真源）。
 * 职责：
 *  1. aiSettings 分区注册与唯一写入口 writeAiSettings（INV-3：呈现值只由响应回填写入，页面零直写）；
 *  2. 分区运行期内存态、persist 'none'（冷启动为「未知」，未知态以 undefined 表达而非 0 / 出厂默认值）。
 * 语义请求与响应校验回填落 events.ts（唯一写入口仍在本模块）。
 */
import { store, registerSlice } from '../store/store';

/** 分区 id（data-model.md TBL-3） */
export const AI_SLICE_ID = 'aiSettings';
/** 本需求 ID（登记行 owner） */
export const AI_OWNER = '20261102_moecat-ai';

/** 氛围灯三通道（各 0–255；三通道整体一次设置与回填，TBL-4.F-4） */
export interface AiRgb {
  r: number;
  g: number;
  b: number;
}

/** aiSettings 分区状态形状（TBL-3.F-1~F-5；undefined = 未知态） */
export interface AiSettingsState {
  /** 音量 0–100；undefined = 未知态 */
  volume: number | undefined;
  /** 屏幕亮度 0–100；undefined = 未知态 */
  brightness: number | undefined;
  /** 氛围灯三通道；undefined = 未知态 */
  rgb: AiRgb | undefined;
  /** 聊天输出语言（zh/en；20261121_ai-settings-relocate DM-CHA-09 取代 dialect——
   *  值为设备上报镜像（聚合响应回填），服务端零存储、真源在设备 NVS）；undefined = 未知态 */
  language: string | undefined;
  /** 设备可达性：最近一次服务端交互成功与否（失败态 → false，离线只读，CHK-1/CHK-6） */
  reachable: boolean;
}

/** 分区初始值（TBL-3：全五字段未知态 + reachable false） */
export const AI_SETTINGS_INITIAL: AiSettingsState = {
  volume: undefined,
  brightness: undefined,
  rgb: undefined,
  language: undefined,
  reachable: false,
};

/**
 * aiSettings 分区合并规则（20261115_ai-switch-recover / DM-CHA-05）：浅合并 + 显式 undefined = 移除键。
 * 支撑设备切换复位——writeAiSettings({ ...AI_SETTINGS_INITIAL }) 中四值 undefined 经此删键回落未知态
 * （reachable 为 false 照常覆盖）；对既有无 undefined 的响应回填写入零影响（语义同 comm deviceSliceMerge）。
 */
function aiSettingsSliceMerge(prev: AiSettingsState, patch: Partial<AiSettingsState>): AiSettingsState {
  const base = { ...prev } as Record<string, unknown>;
  for (const key of Object.keys(patch) as (keyof AiSettingsState)[]) {
    if (patch[key] === undefined) {
      delete base[key]; // 显式 undefined = 移除（复位语义）
    } else {
      base[key] = patch[key];
    }
  }
  return base as unknown as AiSettingsState;
}

/** 注册 aiSettings 分区（幂等装配入口负责重复容忍；persist 'none' 运行期内存分区） */
export function registerAiSlice(): void {
  try {
    registerSlice<AiSettingsState>({
      id: AI_SLICE_ID,
      initial: AI_SETTINGS_INITIAL,
      persist: 'none',
      owner: AI_OWNER,
      merge: aiSettingsSliceMerge,
    });
  } catch {
    // 已注册（生产热重载或测试重复装配）——容忍
  }
}

/**
 * 唯一分区写入口（INV-3 / TBL-3 写入路径唯一：页面零直写；events.ts 校验后经此回填，
 * ai/index.ts 切换复位亦经此——写入来源恰两类，INV-3 20261115 口径）。
 * 合并 = 浅合并 + 显式 undefined 移除键（aiSettingsSliceMerge，支撑整分区复位）。
 */
export function writeAiSettings(patch: Partial<AiSettingsState>): void {
  store.write<AiSettingsState>(AI_SLICE_ID, patch);
}
