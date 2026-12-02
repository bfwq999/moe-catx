/**
 * 通信层类型（data-model.md §3 / api.md API-1/6/8/9）。
 * 上行 = HTTP 请求按实际参数（统一请求封装唯一出口、统一响应体）；下行 = WebSocket 推送统一 JSON 帧（仅下行）。
 */

/** 统一响应体：所有上行请求一致的应答结构（AC-41；键名 ok/code/message/data 已由 DEC-9 定稿） */
export interface MoeCatResponse<R = unknown> {
  /** 状态：本次请求成功 / 失败（单一判定源） */
  ok: boolean;
  /** 错误码：失败时的机器可判码（成功可缺省；码表单源在本组件 server 份 §4.1） */
  code?: string;
  /** 错误描述：失败时的人可读描述 */
  message?: string;
  /** 业务数据：随请求语义携带 */
  data?: R;
}

/** 下行推送帧：WS 通道统一一套 JSON，仅下行（data-model.md §3.1） */
export interface PushFrame {
  t: 'evt';
  /** 事件名；必须在推送事件登记表内，未登记整帧丢弃（AC-30） */
  n: string;
  /** 序号：服务端赋号、应用不解释 */
  s: number;
  /** 载荷；逐字段增量合入分区（AC-20） */
  d?: Record<string, unknown>;
}

/** WS 控制帧（上行，通道保活/认证专用；不属 PushFrame 业务帧契约，CHK-18 定稿） */
export type ControlFrame = { t: 'auth'; d: { token: string } } | { t: 'ping' };

/** 上行请求的实际参数（不套统一帧、不套统一载荷，第 7 轮） */
export interface HttpSpec {
  method: 'GET' | 'POST' | 'PUT' | 'DELETE';
  /** 相对服务端 base 的请求路径（取值归调用方语义） */
  path: string;
  query?: Record<string, string | number | boolean>;
  body?: unknown;
}

/** 上行 HTTP 请求实现（被统一封装调用，页面不触碰） */
export interface RequestChannel {
  execute: (spec: HttpSpec) => Promise<MoeCatResponse>;
}

export type PushChannelState = 'idle' | 'connecting' | 'ready' | 'reconnecting' | 'stopped';

/** 下行推送通道（服务端 → 应用，WebSocket 长连接） */
export interface PushChannel {
  start: (onFrame: (text: string) => void) => void;
  stop: () => void;
  /** 连接生命周期状态（页面无权读取，AC-36） */
  state: () => PushChannelState;
}

/** 装配组合（data-model.md §3.4）：mode 只有 'net' | 'sim'，页面不得读取（AC-36） */
export interface CommChannel {
  mode: 'net' | 'sim';
  request: RequestChannel;
  push: PushChannel;
  close: () => void;
}

export interface ChannelOptions {
  http?: { baseUrl?: string; timeoutMs?: number };
  ws?: {
    url?: string;
    heartbeatMs?: number;
    backoff?: { initialMs?: number; maxMs?: number };
    /** 首帧认证凭据（server 份 §3.1 定稿：连接后第一条消息 {"t":"auth","d":{"token":<JWT>}}；INV-8 由装配注入） */
    authToken?: string;
  };
  sim?: { latencyMs?: number };
}

export type ChannelMode = 'net' | 'sim';

/** 通信端口（api.md API-1；调用方 = 页面事件处理器，第 7 轮无动作层） */
export interface MoeCatComm {
  request<R = unknown>(spec: HttpSpec): Promise<MoeCatResponse<R>>;
  subscribe(listener: (frame: PushFrame) => void): () => void;
  getCounters(): { sent: number; ignoredFrames: number; requestFailed: number };
}
