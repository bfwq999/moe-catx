/**
 * ai 事件模块（owner 20261102_moecat-ai，tasks.md T5；server-api.md API-1 / data-model.md TBL-4）。
 * 职责：
 *  1. 语义请求单点（路径只在本模块一处，沿 sleep 域先例）：进屏聚合取值 GET + 四类设置 POST；
 *  2. 响应校验回填（TBL-4 载荷合法性 → 经 state.ts 唯一写入口写入 aiSettings；页面零直写，INV-3）；
 *  3. 坏载荷忽略 + 域内忽略计数（AC-9/AC-27；沿用域内最小计数，不改 comm 机制）；
 *  4. 设备上线沿收集器（20261111_device-switch-online / F-10：本域对 `state` 事件的唯一一处只读消费，
 *     沿 home 域 startHomeEventCollector 先例——在线沿恰触发一次聚合取值，AC-28~AC-30；
 *     20261115_ai-switch-recover：沿记忆改按 deviceId 逐设备隔离，AC-31~AC-33）。
 * 失败以失败态响应体表达（永不 reject），由调用方转 markAiUnreachable / 页内轻提示。
 */
import { comm } from '../comm/comm';
import type { MoeCatComm, MoeCatResponse } from '../comm/types';
import { writeAiSettings, type AiRgb } from './state';

/** 语义请求路径登记值（server-api.md API-1；20261121_ai-settings-relocate：
 *  方言端点删除（CHK-5），新增语言清单与语言设置两路径（server-api §1.15）） */
export const AI_API_PATHS = {
  aggregate: '/xiaozhi/ai/settings',
  volume: '/xiaozhi/ai/settings/volume',
  brightness: '/xiaozhi/ai/settings/brightness',
  rgb: '/xiaozhi/ai/settings/rgb',
  languages: '/xiaozhi/ai/languages',
  language: '/xiaozhi/ai/settings/language',
} as const;

/** 设置项字段（TBL-4.F-2~F-5 应答四类；dialect → language，20261121） */
export type AiSettingField = 'volume' | 'brightness' | 'rgb' | 'language';

/** 语言清单项（server-api §1.15：{id,name,icon} 三字段，icon 为移动端 asset id） */
export interface LanguageOption {
  id: string;
  name: string;
  icon: string;
}

/** 语言清单（进屏取一次；null = 清单未取到/非法——语言卡零选项渲染） */
let languageOptions: LanguageOption[] | null = null;

/** 语言清单读取（测试可用 __resetAiEventsForTest 复位） */
export function getLanguageOptions(): LanguageOption[] | null {
  return languageOptions;
}

/** 语言清单校验（AC-12 屏层守卫依据：非清单值不产生请求——清单来自服务端，端上零硬编码） */
export function isValidLanguageId(id: unknown): id is string {
  return typeof id === 'string' && languageOptions?.some((item) => item.id === id) === true;
}

/** 载荷 → 语言清单（形状不合法 = 整体 null，不部分采纳） */
function toLanguageOptions(raw: unknown): LanguageOption[] | null {
  if (!Array.isArray(raw)) return null;
  const items: LanguageOption[] = [];
  for (const entry of raw) {
    if (entry === null || typeof entry !== 'object') return null;
    const r = entry as Record<string, unknown>;
    if (typeof r.id !== 'string' || typeof r.name !== 'string' || typeof r.icon !== 'string') return null;
    items.push({ id: r.id, name: r.name, icon: r.icon });
  }
  return items.length > 0 ? items : null;
}

// —— 域内忽略计数（AC-9/AC-27：坏载荷忽略且计数；域内最小实现，不改 comm 机制） ——

let ignoredCount = 0;

/** 坏载荷忽略计数（最近一次装配以来累计；诊断用，可观察记录） */
export function getAiIgnoredCount(): number {
  return ignoredCount;
}

/** 测试辅助：复位忽略计数、语言清单与逐设备在线沿记忆（仅测试使用） */
export function __resetAiEventsForTest(): void {
  ignoredCount = 0;
  lastKnownOnlineByDevice.clear();
  languageOptions = null;
}

// —— 载荷校验（TBL-4：数值范围 / rgb 三通道齐全 / 方言枚举） ——

function isNumInRange(value: unknown, min: number, max: number): value is number {
  return typeof value === 'number' && Number.isFinite(value) && value >= min && value <= max;
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** rgb 载荷合法 = 三通道齐全且各 0–255（缺任一通道即非法，AC-9 不写半截 rgb） */
function isValidRgb(value: unknown): value is AiRgb {
  return (
    isObject(value) && isNumInRange(value.r, 0, 255) && isNumInRange(value.g, 0, 255) && isNumInRange(value.b, 0, 255)
  );
}

function isValidVolumePayload(data: unknown): data is { volume: number } {
  return isObject(data) && isNumInRange(data.volume, 0, 100);
}

function isValidBrightnessPayload(data: unknown): data is { brightness: number } {
  return isObject(data) && isNumInRange(data.brightness, 0, 100);
}

function isValidRgbPayload(data: unknown): data is { rgb: AiRgb } {
  return isObject(data) && isValidRgb(data.rgb);
}

/** 语言载荷合法 = 字符串（清单合法值校验由屏层经 isValidLanguageId 守卫；此处只收口形状） */
function isValidLanguagePayload(data: unknown): data is { language: string } {
  return isObject(data) && typeof data.language === 'string' && data.language.length > 0;
}

// —— 语义请求单点（data-model.md TBL-4.F-6 请求体；经统一请求封装，永不 reject） ——

/** 进屏聚合取值（F-8/AC-18/AC-21）：`GET /xiaozhi/ai/settings`；成功 → 校验回填，失败 → 离线只读 */
export function fetchAiSettings(): Promise<MoeCatResponse> {
  return comm.request({ method: 'GET', path: AI_API_PATHS.aggregate }).then((response) => {
    if (response.ok) {
      applyAiResponse(response.data);
    } else {
      markAiUnreachable();
    }
    return response;
  });
}

/** 设音量（F-1）：`POST /xiaozhi/ai/settings/volume {v}`（越界夹紧在屏层完成后到达此处） */
export function requestAiVolume(v: number): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: AI_API_PATHS.volume, body: { v } });
}

/** 设亮度（F-2）：`POST /xiaozhi/ai/settings/brightness {v}` */
export function requestAiBrightness(v: number): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: AI_API_PATHS.brightness, body: { v } });
}

/** 设氛围灯（F-3）：`POST /xiaozhi/ai/settings/rgb {r,g,b}`（三通道整体一次请求） */
export function requestAiRgb(rgb: AiRgb): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: AI_API_PATHS.rgb, body: { r: rgb.r, g: rgb.g, b: rgb.b } });
}

/** 设语言（F-4 真链路，20261121）：`POST /xiaozhi/ai/settings/language {language}`
 *  （仅清单值到达此处——屏层经 isValidLanguageId 守卫；服务端转发 device.set_language
 *  写设备 NVS，确认值回填选中态；语言真源在设备端，服务端零存储） */
export function requestAiLanguage(language: string): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: AI_API_PATHS.language, body: { language } });
}

/** 语言清单（20261121 §1.15）：`GET /xiaozhi/ai/languages`；成功缓存清单（LanguageCards
 *  数据源，端上零硬编码），失败不缓存（保留上次或 null）。永不 reject。 */
export function fetchLanguages(): Promise<MoeCatResponse> {
  return comm.request({ method: 'GET', path: AI_API_PATHS.languages }).then((response) => {
    if (response.ok && isObject(response.data)) {
      languageOptions = toLanguageOptions(response.data.languages);
      if (languageOptions === null) {
        ignoredCount += 1; // 清单载荷不合法：不采纳（AC-9 同口径）
      }
    }
    return response;
  });
}

// —— 响应校验回填（TBL-3 呈现分区唯一写入来源 = 响应 data，INV-3） ——

/**
 * GET 聚合响应回填（TBL-4.F-1 三值齐全 + language，20261121 CHK-2/CHK-6：聚合响应增
 * language 字段——值为设备上报镜像，null = 设备未上报（未知态语义））。
 * 契约口径：服务端三值齐全、任一读取失败即整体失败态；故载荷缺字段 / rgb 缺通道 / 非数字 / 非对象语义
 * 一律整体丢弃（各值保持不变，AC-9），忽略计数 +1；reachable 仍随 ok 置 true（服务端交互成功）。
 * language 宽容收口：字符串（含空串）或 null 采纳、其余类型忽略——设备未上报（null）是
 * 合法未知态而非坏载荷（老设备兼容，AC-140 口径）。
 */
export function applyAiResponse(data: unknown): void {
  writeAiSettings({ reachable: true });
  if (
    isObject(data) &&
    isNumInRange(data.volume, 0, 100) &&
    isNumInRange(data.brightness, 0, 100) &&
    isValidRgb(data.rgb)
  ) {
    const patch: Record<string, unknown> = {
      volume: data.volume,
      brightness: data.brightness,
      rgb: { r: data.rgb.r, g: data.rgb.g, b: data.rgb.b },
    };
    // language：null/缺省 = 设备未上报（未知态，显式 undefined 移除键）；字符串 = 上报镜像
    if (typeof data.language === 'string') {
      patch.language = data.language.length > 0 ? data.language : undefined;
    } else {
      patch.language = undefined;
    }
    writeAiSettings(patch as Parameters<typeof writeAiSettings>[0]);
    return;
  }
  ignoredCount += 1;
}

/**
 * 单项设置应答回填（TBL-4.F-2~F-5：设备确认值 / 方言受理回显）。
 * 只写对应项、其余三项保持（AC-5/AC-19）；载荷非法 → 对应项不写入 + 忽略计数 +1（AC-9/AC-27）；
 * reachable 随 ok 置 true（任一设置成功 → 可达，TBL-3.F-5）。
 */
export function applySettingResponse(field: AiSettingField, data: unknown): void {
  writeAiSettings({ reachable: true });
  switch (field) {
    case 'volume':
      if (isValidVolumePayload(data)) {
        writeAiSettings({ volume: data.volume });
        return;
      }
      break;
    case 'brightness':
      if (isValidBrightnessPayload(data)) {
        writeAiSettings({ brightness: data.brightness });
        return;
      }
      break;
    case 'rgb':
      if (isValidRgbPayload(data)) {
        writeAiSettings({ rgb: { r: data.rgb.r, g: data.rgb.g, b: data.rgb.b } });
        return;
      }
      break;
    case 'language':
      if (isValidLanguagePayload(data)) {
        writeAiSettings({ language: data.language });
        return;
      }
      break;
    default:
      // 未知字段类型：整体忽略（AC-19 校验面）
      break;
  }
  ignoredCount += 1;
}

/** 失败态响应体转写（AC-3/AC-23）：reachable → false，离线只读；四值保持（不造值、不重试） */
export function markAiUnreachable(): void {
  writeAiSettings({ reachable: false });
}

// —— 设备上线沿收集器（F-10 / AC-28~AC-30；20261111 增量上线沿，20261115 增量逐设备记忆，沿 home 域收集器先例） ——

/**
 * 逐设备在线沿记忆（20261115_ai-switch-recover / AC-32）：deviceId → 该设备最近已知 online 布尔。
 * 沿判定逐设备独立（prev !== true && next === true）——设备 A 的记忆不抑制设备 B 的首帧触发；
 * 设备量级个位数，无淘汰（design.md D-CHA-03）。
 */
const lastKnownOnlineByDevice = new Map<string, boolean>();

/**
 * 设备上线沿收集器（INV-5 改口径：本域对 `state` 事件的唯一一处只读消费，不写 device 分区、
 * 不解析 online 与 deviceId 以外的载荷字段、零定时器零轮询——AC-30）。
 * 订阅经机制层归属过滤后的下行业务帧（收到即当前默认设备帧）：只读 `state` 帧的 `d.deviceId`
 * 与 `d.online`——在线沿记忆按设备隔离（AC-32），该设备首次 true 或 false→true 时恰触发 1 次
 * 进屏聚合取值（AC-28；切换设备后新设备首帧必构成沿）；`reachable` 仍只由聚合取值成功与否驱动
 * （在线事实不得直接置真，AC-30）；取值失败保持只读、不重试不轮询，下一在线沿再触发恰 1 次
 * （AC-29）；`online:false` / 非 state 帧 / 缺 deviceId 或未携带 online 的 state 帧一律不触发。
 * 返回退订函数（assembleAi 先退订再订，重复装配容忍——幂等语义沿 startHomeEventCollector 先例）。
 * 形参命名为 commPort：避免遮蔽本模块既有的 comm 单例导入（GET 仍走该单点 fetchAiSettings）。
 */
export function startAiOnlineRecoverCollector(commPort: MoeCatComm): () => void {
  return commPort.subscribe((frame) => {
    if (frame.n !== 'state') {
      return; // 非 state 帧：本域唯一只读面是 state 事件（INV-5）
    }
    const deviceId = frame.d?.deviceId;
    const next = frame.d?.online;
    if (typeof deviceId !== 'string' || deviceId.length === 0 || typeof next !== 'boolean') {
      return; // 缺 deviceId（无法归属到设备）或未携带 online 布尔：不触发也不记忆（逐设备只记「已知」值）
    }
    const prev = lastKnownOnlineByDevice.get(deviceId);
    lastKnownOnlineByDevice.set(deviceId, next);
    if (prev !== true && next === true) {
      // 该设备在线沿恰触发 1 次聚合取值（不 await：帧监听器为同步上下文；失败由 markAiUnreachable 表达，不重试）
      void fetchAiSettings();
    }
  });
}
