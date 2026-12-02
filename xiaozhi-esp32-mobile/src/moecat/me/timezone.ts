/**
 * 「我的」域·设备时区设置（归属 20261114_device-timezone，F-7 / moecat-me data-model.md §2.6·§4）。
 *
 * - `timezone` 分区：本地缓存已选时区偏移（分钟，东为正，默认 480＝UTC+8）；
 *   服务端为真源、设备端为生效端，本分区仅作缓存（`persist: 'async'`，经 AsyncStorage 写穿+水合）。
 * - 保存上行走统一请求封装 `comm.request`（INV-1 首次破例，DEC-6）：页面不直接调 comm.request，
 *   上行与分区写入只经本模块单点（INV-3 同口径）；POST /xiaozhi/timezone 契约见
 *   clock-theme `xiaozhi-server-api.md` §1.5（legacy 形状，经 normalize 归一消费）。
 * - 预设集＝12 个常见 UTC 偏移（不支持夏令时），文案键 `tz.preset.<id>`（locales 唯一出处）。
 */
import AsyncStorage from '@react-native-async-storage/async-storage';
import { comm } from '../comm/comm';
import type { MoeCatResponse } from '../comm/types';
import { registerSlice, store } from '../store/store';

export const TIMEZONE_OWNER = '20261114_device-timezone';
export const TIMEZONE_SLICE_ID = 'timezone';

export interface TimezoneSliceState {
  /** 设备时区偏移（分钟，东为正；480 = UTC+8） */
  timezoneOffset: number;
}

export const TIMEZONE_INITIAL: TimezoneSliceState = { timezoneOffset: 480 };

/** 时区预设（data-model.md §2.6：12 项，值＝东为正分钟数；文案键 `tz.preset.<id>`） */
export interface TimezonePreset {
  id: string;
  offset: number;
}

export const TIMEZONE_PRESETS: readonly TimezonePreset[] = [
  { id: 'utc8', offset: 480 },
  { id: 'utc9', offset: 540 },
  { id: 'utc7', offset: 420 },
  { id: 'utc10', offset: 600 },
  { id: 'utc5_30', offset: 330 },
  { id: 'utc3', offset: 180 },
  { id: 'utc1', offset: 60 },
  { id: 'utc0', offset: 0 },
  { id: 'utc_minus3', offset: -180 },
  { id: 'utc_minus5', offset: -300 },
  { id: 'utc_minus8', offset: -480 },
  { id: 'utc_minus12', offset: -720 },
];

/** 保存上行端点（clock-theme xiaozhi-server-api.md §1.5 冻结契约） */
const TIMEZONE_SAVE_PATH = '/xiaozhi/timezone';

/** 本地持久化键（沿 auth 会话存档命名口径：moecat.<域>.<语义>） */
const TIMEZONE_STORAGE_KEY = 'moecat.me.timezone';

/** 注册 `timezone` 分区（纯注册，persist 声明位 'async'；重复注册由机制 fail fast） */
export function registerMeTimezoneSlice(): void {
  registerSlice<TimezoneSliceState>({
    id: TIMEZONE_SLICE_ID,
    initial: TIMEZONE_INITIAL,
    persist: 'async',
    owner: TIMEZONE_OWNER,
  });
}

/** 分区缺失态容错补注册（沿 i18n `ensureRegistered` 口径：复位/漏装配时幂等恢复，读侧自愈） */
function ensureTimezoneRegistered(): void {
  try {
    store.read(TIMEZONE_SLICE_ID);
  } catch {
    try {
      registerMeTimezoneSlice();
    } catch {
      // 已由并发路径注册——容忍
    }
  }
}

function readTimezone(): TimezoneSliceState {
  ensureTimezoneRegistered();
  return store.read<TimezoneSliceState>(TIMEZONE_SLICE_ID);
}

/** 唯一分区写入口（页面零 `store.write('timezone'` 直调，INV-3 同口径） */
function writeTimezone(patch: Partial<TimezoneSliceState>): void {
  ensureTimezoneRegistered();
  store.write<TimezoneSliceState>(TIMEZONE_SLICE_ID, patch);
}

/** 读当前已选时区偏移（分钟，东为正；未保存过时为默认 480） */
export function getTimezoneOffset(): number {
  return readTimezone().timezoneOffset;
}

/**
 * 保存时区设置（AC-14）：经统一请求封装真实上送服务端（INV-1 破例）；
 * 成功（ok）回写本地 `timezone` 分区缓存；失败（如 `NO_DEVICE`）分区零写入，由页面 toast。
 * 返回统一响应体供页面按 `code` 区分失败语义（永不 reject）。
 */
export async function saveTimezone(offset: number): Promise<MoeCatResponse> {
  const resp = await comm.request({ method: 'POST', path: TIMEZONE_SAVE_PATH, body: { timezone_offset: offset } });
  if (resp.ok) {
    writeTimezone({ timezoneOffset: offset });
  }
  return resp;
}

function isRestorableOffset(value: unknown): value is number {
  return typeof value === 'number' && Number.isFinite(value) && value >= -86400 && value <= 86400;
}

/**
 * `timezone` 分区本地持久化装配（写穿 + 水合，沿 auth `assembleSessionPersistence` 范式）：
 * - 写穿：分区每次写入即落 AsyncStorage（persist: 'async' 声明的适配器由归属需求提供）；
 * - 水合：装配期读取存档，合法偏移才恢复（存档损坏/越界 → 忽略，保持默认 480）。
 * 只由生产装配（App.tsx 模块装配期）调用——registerMeTimezoneSlice 保持纯注册（测试装配零异步竞态）。
 */
export function assembleTimezonePersistence(): void {
  ensureTimezoneRegistered();
  let first = true;
  store.subscribe(TIMEZONE_SLICE_ID, () => {
    if (first) {
      first = false;
      return;
    }
    void AsyncStorage.setItem(TIMEZONE_STORAGE_KEY, JSON.stringify(store.read(TIMEZONE_SLICE_ID)));
  });
  void (async () => {
    try {
      const raw = await AsyncStorage.getItem(TIMEZONE_STORAGE_KEY);
      if (!raw) return;
      const parsed: unknown = JSON.parse(raw);
      const offset =
        parsed !== null && typeof parsed === 'object' ? (parsed as { timezoneOffset?: unknown }).timezoneOffset : undefined;
      if (isRestorableOffset(offset)) {
        writeTimezone({ timezoneOffset: offset });
      }
    } catch {
      // 存档损坏/不可解析 → 忽略，按默认 480 处理
    }
  })();
}
