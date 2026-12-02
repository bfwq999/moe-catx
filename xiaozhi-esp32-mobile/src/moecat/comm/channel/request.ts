/**
 * 上行 HTTP 请求实现（data-model.md §3.2；被统一封装调用，页面不触碰）。
 * 按该请求的实际参数构造 → 目的地址只有服务端（AC-34）；解析响应体为统一响应体；
 * 网络失败 / 解析失败 → 失败态响应体（永不 reject）。
 * S-6 豁免文件：请求体序列化与响应体解析属 HTTP 语义（非帧），JSON 使用仅限本文件与 comm/frame.ts。
 */
import type { ChannelOptions, HttpSpec, MoeCatResponse, RequestChannel } from '../types';
import { getAuthToken } from '../authToken';

const DEFAULT_TIMEOUT_MS = 5000;

function buildUrl(baseUrl: string, spec: HttpSpec): string {
  const base = baseUrl.replace(/\/+$/, '');
  const path = spec.path.startsWith('/') ? spec.path : `/${spec.path}`;
  let url = `${base}${path}`;
  if (spec.query) {
    const qs = Object.entries(spec.query)
      .filter(([, v]) => v !== undefined)
      .map(([k, v]) => `${encodeURIComponent(k)}=${encodeURIComponent(String(v))}`)
      .join('&');
    if (qs) url += `?${qs}`;
  }
  return url;
}

/** 把任意 HTTP 响应体解析结果归一为统一响应体（失败也以失败态响应体表达，AC-41） */
export function normalizeResponse(raw: unknown): MoeCatResponse {
  if (raw !== null && typeof raw === 'object') {
    const r = raw as Record<string, unknown>;
    // moecat 统一响应体（CHK-19 后新接口）：{ ok, code, message?, data? }
    if (typeof r.ok === 'boolean') {
      return r as MoeCatResponse;
    }
    // 兼容 legacy 响应（20261102 已交付的时钟接口等仍用 { success, code, ... }）：
    // 把 success 映射为 ok，整个原始响应作为 data，使旧接口也能走统一请求封装（AC-23）
    if (typeof r.success === 'boolean') {
      return {
        ok: r.success as boolean,
        code: (r.code as string) ?? (r.success ? 'OK' : 'ERROR'),
        message: (r.message as string) ?? undefined,
        data: r as Record<string, unknown>,
      };
    }
  }
  // 服务端未按任何已知响应体返回 → 失败态归一（AC-41）
  return { ok: false, code: 'SERVER_ERROR', message: '响应体不是统一响应体结构' };
}

export function createRequestChannel(options: ChannelOptions): RequestChannel {
  const baseUrl = options.http?.baseUrl ?? '';
  const timeoutMs = options.http?.timeoutMs ?? DEFAULT_TIMEOUT_MS;

  return {
    async execute(spec: HttpSpec): Promise<MoeCatResponse> {
      const controller = new AbortController();
      const timer = setTimeout(() => controller.abort(), timeoutMs);
      try {
        const hasBody = spec.body !== undefined;
        // 登录后凭据协议（moecat-app API-13）：每个上行 request 注入 `Authorization: Bearer <token>`；
        // token 为 null（未登录/已退出/session 未注册）时不注入该头；注入点唯一（统一请求封装链路内本文件一处）
        const token = getAuthToken();
        // eslint-disable-next-line no-console
        console.log('PROBE-full-token=', token);
        const response = await fetch(buildUrl(baseUrl, spec), {
          method: spec.method,
          signal: controller.signal,
          headers: {
            'Content-Type': 'application/json',
            ...(token ? { Authorization: `Bearer ${token}` } : {}),
          },
          body: hasBody ? JSON.stringify(spec.body) : undefined,
        });
        let parsed: unknown = null;
        try {
          parsed = await response.json();
        } catch {
          // 非 JSON 响应体 → 失败态（解析失败归一，AC-41）
          return { ok: false, code: 'SERVER_ERROR', message: `响应体解析失败（HTTP ${response.status}）` };
        }
        return normalizeResponse(parsed);
      } catch (error) {
        // 超时 / 网络失败 → 失败态响应体，不重试（§3.2 / §4.2）
        const message = error instanceof Error && error.name === 'AbortError' ? `请求超时（${timeoutMs}ms）` : '网络请求失败';
        return { ok: false, code: 'SERVER_ERROR', message };
      } finally {
        clearTimeout(timer);
      }
    },
  };
}
