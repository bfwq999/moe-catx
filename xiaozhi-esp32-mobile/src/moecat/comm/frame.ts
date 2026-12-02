/**
 * WS 帧唯一编解码处（S-6 豁免文件之一；AC-35 单点）。
 * 业务帧：仅下行推送 {t:'evt',n,s,d?}（DEC-9 定稿键名）；控制帧：上行 t:'auth' / t:'ping'（CHK-18 定稿）。
 */
import type { ControlFrame, PushFrame } from './types';

/** 解码一条 WS 文本消息为下行业务帧；非 JSON / 缺必填键 / t!=='evt' → null（整帧丢弃，AC-22/AC-35） */
export function decodeFrame(text: string): PushFrame | null {
  let raw: unknown;
  try {
    raw = JSON.parse(text);
  } catch {
    return null;
  }
  if (raw === null || typeof raw !== 'object') return null;
  const obj = raw as Record<string, unknown>;
  if (obj.t !== 'evt') return null;
  if (typeof obj.n !== 'string' || obj.n.length === 0) return null;
  if (typeof obj.s !== 'number' || !Number.isFinite(obj.s)) return null;
  const d = obj.d === undefined ? {} : obj.d;
  if (d === null || typeof d !== 'object' || Array.isArray(d)) return null;
  return { t: 'evt', n: obj.n, s: obj.s, d: d as Record<string, unknown> };
}

/** 编码上行控制帧（认证 / 心跳；服务端不回显心跳，CHK-18） */
export function encodeControlFrame(frame: ControlFrame): string {
  return JSON.stringify(frame);
}
