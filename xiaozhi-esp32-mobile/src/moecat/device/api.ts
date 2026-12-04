/**
 * 设备接口封装（moecat-device，20261107_device_manage · mobile-ui §4.3.1，机制层 API-1 出口）。
 * 统一经 `comm.request`（唯一网络出口，Bearer 由机制层自动注入）调用
 * `/xiaozhi/device/{bind,list,set-default,unbind}`；服务端**统一响应体**
 * （F-CHA-02：`{ok,data}` / `{ok,code,message}`，handler 层已改造）→ 移动端
 * `DeviceApiResult`；载荷形状不合法与异常路径一律兜底为网络类失败；**永不 reject**
 * （机制层 AC-41 同口径，防御分支兜住机制层契约外异常）。`setDefaultDevice` 双用途
 * （DEC-8 注册后设默认 / DEC-9 切换设备），api 层不感知场景；真相只在服务端——
 * 接口结果不直接落镜像，由 store.syncDevicesFromServer 统一刷新。
 */
import { comm } from '../comm/comm';
import type { MoeCatResponse } from '../comm/types';
import type { DeviceRecord } from './store';

/** 统一返回语义（mobile-ui §4.3.1） */
export interface DeviceApiResult<T = unknown> {
  ok: boolean;
  data?: T;
  message?: string;
  /** 失败机器码（20261108_device-rebind：跨账号占用为 DEVICE_BOUND_BY_OTHER，注册屏据此弹重绑确认框） */
  code?: string;
}

/** 网络 / 解析 / 载荷缺失类失败的兜底文案（设计份 §3 错误语义定稿取值；api 层非界面代码） */
const NETWORK_FAIL_MESSAGE = '网络异常，请重试';

/** 机制层响应体 → 移动端语义（失败透传 message；异常/载荷缺失兜底网络类失败，永不 reject） */
async function toResult<T>(
  run: () => Promise<MoeCatResponse<T>>,
): Promise<DeviceApiResult<T>> {
  try {
    const res = await run();
    if (!res.ok) {
      // 失败体透传机制层 code（缺省不写入，保持既有失败体形状不变）
      return {
        ok: false,
        message: res.message ?? NETWORK_FAIL_MESSAGE,
        ...(res.code !== undefined ? { code: res.code } : {}),
      };
    }
    return { ok: true, data: res.data };
  } catch {
    // 防御分支：统一请求封装契约内永不 reject（AC-41）——此处兜契约外异常
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
}

function toDeviceRecord(raw: unknown): DeviceRecord | null {
  if (raw === null || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;
  if (typeof r.device_id !== 'string' || typeof r.device_name !== 'string') return null;
  // status 直通服务端 device/list 的实时在线态（online/offline）；非 'online' 一律归为离线（防御缺省/脏值）
  const status: 'online' | 'offline' = r.status === 'online' ? 'online' : 'offline';
  // wake_word 回显（20261118_wakenet-switch）：服务端 list 恒携带 wake_word（null=默认词）
  // 与 wake_word_text（已设置时为清单词文本）；仅字符串时携带键，未设置/缺省保持形状一致
  //（详情屏据此回退展示默认词文本「你好小智」）
  // role_id 角色回显（20261117 绑定后显示修复）：device/list 已返回 role_id，透传为 DeviceRecord.roleId，
  // 详情屏据此读服务端真相显示当前角色（替代旧的 persist:'none' 本地镜像）；仅 number 时携带键，
  // 未绑定（null/缺省）不携带，保持形状一致
  return {
    id: r.device_id,
    name: r.device_name,
    isDefault: r.is_default === true,
    status,
    ...(typeof r.wake_word === 'string' && r.wake_word ? { wakeWord: r.wake_word } : {}),
    ...(typeof r.wake_word_text === 'string' && r.wake_word_text
      ? { wakeWordText: r.wake_word_text }
      : {}),
    ...(typeof r.role_id === 'number' ? { roleId: r.role_id } : {}),
  };
}

function toDeviceRecords(raw: unknown): DeviceRecord[] | null {
  if (!Array.isArray(raw)) return null;
  const records: DeviceRecord[] = [];
  for (const item of raw) {
    const record = toDeviceRecord(item);
    if (!record) return null;
    records.push(record);
  }
  return records;
}

/**
 * 绑定/注册：POST /xiaozhi/device/bind（成功 data.device → DeviceRecord）
 * `force` 仅重绑确认后显式传 true 时携带（20261108_device-rebind，DEC-1 候选 A）。
 * `wakeWord` 唤醒词（20261118_wakenet-switch，UI-CHA-03）：可选——**缺省/trim 后空串不发送
 * 该字段**（bind 请求体不含 `wake_word` 键 = 服务端落 NULL 默认词）；携带 = 随 bind 提交
 * （服务端固化清单枚举校验；选词下拉默认预选你好小智，正常路径恒携带所选模型名）。
 */
export async function bindDevice(
  deviceId: string,
  deviceName: string,
  force?: boolean,
  wakeWord?: string,
): Promise<DeviceApiResult<DeviceRecord>> {
  const trimmedWakeWord = (wakeWord ?? '').trim();
  const res = await toResult<{ device?: unknown }>(() =>
    comm.request<{ device?: unknown }>({
      method: 'POST',
      path: '/xiaozhi/device/bind',
      body: {
        device_id: deviceId,
        device_name: deviceName,
        ...(force === true ? { force: true } : {}),
        ...(trimmedWakeWord ? { wake_word: trimmedWakeWord } : {}),
      },
    }),
  );
  if (!res.ok) {
    return {
      ok: false,
      message: res.message ?? NETWORK_FAIL_MESSAGE,
      ...(res.code !== undefined ? { code: res.code } : {}),
    };
  }
  const record = toDeviceRecord(res.data?.device);
  if (!record) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  return { ok: true, data: record };
}

/** 列表：GET /xiaozhi/device/list（成功 data.devices → DeviceRecord[]） */
export async function listDevices(): Promise<DeviceApiResult<DeviceRecord[]>> {
  const res = await toResult<{ devices?: unknown }>(() =>
    comm.request<{ devices?: unknown }>({
      method: 'GET',
      path: '/xiaozhi/device/list',
    }),
  );
  if (!res.ok) {
    return { ok: false, message: res.message ?? NETWORK_FAIL_MESSAGE };
  }
  const records = toDeviceRecords(res.data?.devices);
  if (!records) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  return { ok: true, data: records };
}

/** 设为默认：POST /xiaozhi/device/set-default（幂等；注册后设默认与切换设备两处复用） */
export async function setDefaultDevice(deviceId: string): Promise<DeviceApiResult> {
  return toResult(() =>
    comm.request({
      method: 'POST',
      path: '/xiaozhi/device/set-default',
      body: { device_id: deviceId },
    }),
  );
}

/**
 * 唤醒词清单：GET /xiaozhi/wake-words（20261118_wakenet-switch AC-131）。
 * 服务端固化清单（默认词你好小智 + 8 个内置词）；选词下拉数据源，端上零硬编码词表。
 * 成功 data.wake_words → WakeWordOption[]；载荷形状不合法兜底网络类失败（永不 reject）。
 */
export interface WakeWordOption {
  model: string;
  text: string;
  isDefault: boolean;
}

export async function getWakeWords(): Promise<DeviceApiResult<WakeWordOption[]>> {
  const res = await toResult<{ wake_words?: unknown }>(() =>
    comm.request<{ wake_words?: unknown }>({
      method: 'GET',
      path: '/xiaozhi/wake-words',
    }),
  );
  if (!res.ok) {
    return { ok: false, message: res.message ?? NETWORK_FAIL_MESSAGE };
  }
  const raw = res.data?.wake_words;
  if (!Array.isArray(raw)) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  const options: WakeWordOption[] = [];
  for (const item of raw) {
    if (item === null || typeof item !== 'object') return { ok: false, message: NETWORK_FAIL_MESSAGE };
    const r = item as Record<string, unknown>;
    if (typeof r.model !== 'string' || typeof r.text !== 'string') {
      return { ok: false, message: NETWORK_FAIL_MESSAGE };
    }
    options.push({ model: r.model, text: r.text, isDefault: r.is_default === true });
  }
  return { ok: true, data: options };
}

/**
 * 修改设备信息：POST /xiaozhi/device/update（20261117 设备编辑需求；20261118_wakenet-switch
 * 称呼改唤醒词）。名称与唤醒词均可选（服务端「缺省不改」）：唤醒词传空串 = 清空回默认词；
 * 名称不允许空串。请求体只携带调用方显式提供的字段；成功 data.device → DeviceRecord；
 * 真相只在服务端——调用方成功后经 syncDevicesFromServer 统一刷新镜像。
 */
export async function updateDevice(
  deviceId: string,
  fields: { name?: string; wakeWord?: string },
): Promise<DeviceApiResult<DeviceRecord>> {
  const res = await toResult<{ device?: unknown }>(() =>
    comm.request<{ device?: unknown }>({
      method: 'POST',
      path: '/xiaozhi/device/update',
      body: {
        device_id: deviceId,
        ...(fields.name !== undefined ? { device_name: fields.name.trim() } : {}),
        ...(fields.wakeWord !== undefined ? { wake_word: fields.wakeWord.trim() } : {}),
      },
    }),
  );
  if (!res.ok) {
    return { ok: false, message: res.message ?? NETWORK_FAIL_MESSAGE };
  }
  const record = toDeviceRecord(res.data?.device);
  if (!record) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  return { ok: true, data: record };
}

/** 解绑：DELETE /xiaozhi/device/unbind/{device_id}（解绑默认设备由服务端顺延新默认） */
export async function unbindDevice(deviceId: string): Promise<DeviceApiResult> {
  return toResult(() =>
    comm.request({
      method: 'DELETE',
      path: `/xiaozhi/device/unbind/${encodeURIComponent(deviceId)}`,
    }),
  );
}

// 〔20261202_device-info-align 第二轮〕设备维护三封装（契约：moecat-device server 份 S-4.1~S-4.3）
export interface DeviceFirmwareInfo {
  current_version: string | null;
  latest_version: string | null;
  has_update: boolean;
}

/** 查询固件版本：GET /xiaozhi/device/firmware（升级过程状态走机制层 ota 推送帧，不在此接口） */
export async function getDeviceFirmware(
  deviceId: string,
): Promise<DeviceApiResult<DeviceFirmwareInfo>> {
  return toResult(() =>
    comm.request<DeviceFirmwareInfo>({
      method: 'GET',
      path: `/xiaozhi/device/firmware?device_id=${encodeURIComponent(deviceId)}`,
    }),
  );
}

/** 触发固件升级：POST /xiaozhi/device/upgrade */
export async function triggerDeviceUpgrade(deviceId: string): Promise<DeviceApiResult> {
  return toResult(() =>
    comm.request({ method: 'POST', path: '/xiaozhi/device/upgrade', body: { device_id: deviceId } }),
  );
}

/** 触发恢复出厂：POST /xiaozhi/device/factory-reset */
export async function factoryResetDevice(deviceId: string): Promise<DeviceApiResult> {
  return toResult(() =>
    comm.request({
      method: 'POST',
      path: '/xiaozhi/device/factory-reset',
      body: { device_id: deviceId },
    }),
  );
}
