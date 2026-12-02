/**
 * 角色接口封装（20261115_xiaozhi-role · mobile-ui §4.3.2，机制层 API-1 出口）。
 * 统一经 `comm.request`（唯一网络出口，Bearer 由机制层自动注入）调用
 * `GET /xiaozhi/app/roles` / `POST /xiaozhi/app/roles/bind`（server 份 §1.10/§1.11）；
 * 服务端统一响应体 → 移动端 `RoleApiResult` **就地透传**（失败体 `code` 供页面分支）；
 * 网络/解析异常 → `{ok:false,message}`，**永不 reject**（机制层 AC-41 同口径）。
 */
import { comm } from '../../comm/comm';
import type { MoeCatResponse } from '../../comm/types';

/** 统一返回语义（mobile-ui §4.3.2） */
export interface RoleApiResult<T = unknown> {
  ok: boolean;
  code?: string;
  data?: T;
  message?: string;
}

/** 角色记录（服务端 §1.10 载荷；性别/年龄档枚举以服务端返回为准，界面只做键映射） */
export interface RoleRecord {
  id: number;
  name: string;
  gender: 'male' | 'female';
  age_tier: 'infant' | 'child' | 'teen' | 'youth' | 'middle' | 'senior';
  personality_tags: string[];
  persona_note?: string;
}

/** 网络 / 解析 / 载荷缺失类失败的兜底文案（api 层非界面代码，先例 device/api.ts） */
const NETWORK_FAIL_MESSAGE = '网络异常，请重试';

/** 机制层响应体 → 移动端语义（失败透传 code/message；异常兜底网络类失败，永不 reject） */
async function toResult<T>(
  run: () => Promise<MoeCatResponse<T>>,
): Promise<RoleApiResult<T>> {
  try {
    const res = await run();
    if (!res.ok) {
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

/** 载荷校验：非法形状整条丢弃（防御服务端异常/脏值，永不 reject 口径的一部分） */
function toRoleRecord(raw: unknown): RoleRecord | null {
  if (raw === null || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;
  if (typeof r.id !== 'number' || typeof r.name !== 'string') return null;
  if (r.gender !== 'male' && r.gender !== 'female') return null;
  const tier = r.age_tier;
  if (
    tier !== 'infant' && tier !== 'child' && tier !== 'teen' &&
    tier !== 'youth' && tier !== 'middle' && tier !== 'senior'
  ) {
    return null;
  }
  const tags = Array.isArray(r.personality_tags)
    ? r.personality_tags.filter((t): t is string => typeof t === 'string')
    : [];
  return {
    id: r.id,
    name: r.name,
    gender: r.gender,
    age_tier: tier,
    personality_tags: tags,
    ...(typeof r.persona_note === 'string' && r.persona_note.length > 0
      ? { persona_note: r.persona_note }
      : {}),
  };
}

/** 清单：GET /xiaozhi/app/roles（仅 enabled；成功 data.roles → RoleRecord[]） */
export async function listRoles(): Promise<RoleApiResult<{ roles: RoleRecord[] }>> {
  const res = await toResult<{ roles?: unknown }>(() =>
    comm.request<{ roles?: unknown }>({
      method: 'GET',
      path: '/xiaozhi/app/roles',
    }),
  );
  if (!res.ok) {
    return { ok: false, message: res.message ?? NETWORK_FAIL_MESSAGE };
  }
  const raw = res.data?.roles;
  if (!Array.isArray(raw)) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  const roles: RoleRecord[] = [];
  for (const item of raw) {
    const record = toRoleRecord(item);
    if (record) roles.push(record);
  }
  return { ok: true, data: { roles } };
}

/** 绑定/更换/解绑：POST /xiaozhi/app/roles/bind（roleId=null = 解绑） */
export async function bindRole(
  deviceId: string,
  roleId: number | null,
): Promise<RoleApiResult<{ device_id: string; role_id: number | null }>> {
  const res = await toResult<{ device_id?: unknown; role_id?: unknown }>(() =>
    comm.request<{ device_id?: unknown; role_id?: unknown }>({
      method: 'POST',
      path: '/xiaozhi/app/roles/bind',
      body: { device_id: deviceId, role_id: roleId },
    }),
  );
  if (!res.ok) {
    return { ok: false, message: res.message ?? NETWORK_FAIL_MESSAGE };
  }
  const data = res.data;
  if (
    data === null || typeof data !== 'object' ||
    typeof (data as Record<string, unknown>).device_id !== 'string'
  ) {
    return { ok: false, message: NETWORK_FAIL_MESSAGE };
  }
  const d = data as Record<string, unknown>;
  return {
    ok: true,
    data: {
      device_id: d.device_id as string,
      role_id: typeof d.role_id === 'number' ? d.role_id : null,
    },
  };
}
