/**
 * 时钟主题上行请求（moecat 侧封装，AC-23）。
 * 统一经 src/moecat/comm 发起（自动带 Bearer token；服务端按 token 解析默认设备，
 * 无需客户端显式传 deviceId）。
 *
 * 注意：服务端时钟接口为 legacy 形状（{ success, code, items/clock_id, ... }），
 * 经 comm 的 normalizeResponse 归一后，MoeCatResponse.data 即原始响应对象，
 * 故下述接口类型把 data 声明为 legacy 原始结构。
 */
import { comm } from '../comm/comm';
import type { MoeCatResponse } from '../comm/types';

const CLOCK_TODAY_PATH = '/xiaozhi/clock/today';
const CLOCK_LIST_PATH = '/xiaozhi/clock/list';
const CLOCK_UPDATE_PATH = '/xiaozhi/clock/update';
const CLOCK_PROGRESS_PATH = '/xiaozhi/clock/progress';
const CLOCK_DEVICE_CONFIG_PATH = '/xiaozhi/clock/device-config';

export interface ClockPackageItem {
  weekday: number;
  theme_id: string;
  name?: string;
  /** 该天主题封面相对路径（按 /xiaozhi/clock/asset/{theme_id}/{cover} 拼图 URL） */
  cover?: string;
}

export interface ClockPackage {
  id: string;
  name: string;
  cover?: string;
  url?: string;
  /** 主题包类型：normal=固定主题；week=按星期切换（AC-20/AC-21/AC-22） */
  package_type: 'normal' | 'week';
  default_theme_id?: string;
  /** 默认设备当前绑定的包（server 在 list 时标记并置顶，AC-25「当前」角标） */
  is_default?: boolean;
  items: ClockPackageItem[];
}

/** legacy 时钟清单响应（data 透传） */
export interface LegacyClockList {
  success: boolean;
  code: string;
  items: ClockPackage[];
  default_theme_id?: string;
  /**
   * 服务端 handle_list 实际原始体为 { success, count, data: ClockPackage[] }（data 键），
   * 经 normalize 透传后本字段即包数组；items 键为既有客户端 fixture 形状，两形状并存期
   * 由调用方兼容读取（20261112_watch-align-themes AC-25 对齐）。
   */
  data?: ClockPackage[];
}

/** legacy 今日主题响应（data 透传） */
export interface LegacyClockToday {
  success: boolean;
  code: string;
  clock_id: string;
  url: string;
  size_bytes?: number;
}

/** 获取设备当日应展示的主题（服务端判定，设备/客户端只取结果，AC-21） */
export function getClockToday(): Promise<MoeCatResponse<LegacyClockToday>> {
  return comm.request<LegacyClockToday>({ method: 'GET', path: CLOCK_TODAY_PATH });
}

/** 获取主题包清单（含 package_type 与 7 天预览，AC-22） */
export function listClockPackages(): Promise<MoeCatResponse<LegacyClockList>> {
  return comm.request<LegacyClockList>({ method: 'GET', path: CLOCK_LIST_PATH });
}

/** 把指定主题包下发到默认设备 */
export function applyClockPackage(id: string): Promise<MoeCatResponse> {
  return comm.request({ method: 'GET', path: `${CLOCK_UPDATE_PATH}/${id}` });
}

/** legacy 进度任务单元（服务端 clock_task_store.TaskEntry 形状透传，AC-28） */
export interface ClockProgressTask {
  task_id: string;
  user_id?: number;
  device_id?: string;
  url?: string;
  /** 0..100 百分比；-1 = 服务端未返回总量（反代去 Content-Length），前端按 40% 占位 */
  progress: number;
  /** 已下载字节；total=0 表示未知总量 */
  received: number;
  total: number;
  /** pending | downloading | completed | failed */
  status: string;
  detail?: string;
  created_at?: number;
  updated_at?: number;
}

/** legacy 进度查询响应（data 透传）：{ success, task?, message? } */
export interface LegacyClockProgress {
  success: boolean;
  code?: string;
  task?: ClockProgressTask;
  message?: string;
}

/**
 * 设备端表盘配置（20261126_clock-device-config）：设备为唯一真源。
 * source=device = 设备在线直调回传真源；source=mirror = 设备不可达降级，
 * package_id 为服务端镜像（use_24h 未知 null）。端点恒 200（鉴权失败除外）。
 */
export interface DeviceClockConfig {
  success: boolean;
  source: 'device' | 'mirror';
  device_online: boolean;
  package_id: string;
  use_24h: boolean | null;
  code?: string;
  message?: string;
}

/** 读取设备端表盘配置（进配置页时拉取选中态与 24h 制式真源） */
export function getDeviceClockConfig(): Promise<MoeCatResponse<DeviceClockConfig>> {
  return comm.request<DeviceClockConfig>({ method: 'GET', path: CLOCK_DEVICE_CONFIG_PATH });
}

/** 写入设备端表盘配置（当前仅 24h 制式）：设备离线时明确失败，调用方回滚乐观更新 */
export function setDeviceUse24h(
  use24h: boolean,
): Promise<MoeCatResponse<{ source?: string; use_24h?: boolean }>> {
  return comm.request<{ source?: string; use_24h?: boolean }>({
    method: 'POST',
    path: CLOCK_DEVICE_CONFIG_PATH,
    body: { use_24h: use24h },
  });
}

/**
 * 轮询异步下发进度（AC-28）：applyClockPackage 返回 task_id 后按 1s 间隔调用本函数，
 * 服务端按 token 校验任务归属。legacy 形状透传（{ success, task } → data 即原始响应对象）。
 */
export function getClockProgress(taskId: string): Promise<MoeCatResponse<LegacyClockProgress>> {
  return comm.request<LegacyClockProgress>({
    method: 'GET',
    path: CLOCK_PROGRESS_PATH,
    query: { task_id: taskId },
  });
}
