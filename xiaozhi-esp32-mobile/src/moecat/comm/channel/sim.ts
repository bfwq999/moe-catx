/**
 * 本地回环装配位（data-model.md §3.4 `sim`；开发/测试默认，零网络，AC-23）。
 * 上行：统一封装的请求由测试/开发侧注册的应答回环成统一响应体；
 * 下行：不发网络，测试经 SimPushHandle.inject 注入帧文本（帧解码仍走 frame.ts 单点）。
 * 仅供机制层使用，页面不感知（第 7 轮）。
 */
import type { ChannelOptions, CommChannel, MoeCatResponse } from '../types';

export type SimResponder = (spec: {
  method: string;
  path: string;
  query?: Record<string, string | number | boolean>;
  body?: unknown;
}) => MoeCatResponse | Promise<MoeCatResponse>;

let responder: SimResponder | null = null;

/** 测试/开发侧注册回环应答（sim 装配位专用） */
export function registerSimResponder(handler: SimResponder | null): void {
  responder = handler;
}

export function createSimChannel(options: ChannelOptions): CommChannel {
  const latencyMs = options.sim?.latencyMs ?? 0;
  let onFrameHandler: ((text: string) => void) | null = null;

  const channel: CommChannel = {
    mode: 'sim',
    request: {
      async execute(spec) {
        if (!responder) {
          return { ok: false, code: 'SERVER_ERROR', message: 'sim 通道未注册回环应答' };
        }
        if (latencyMs > 0) {
          await new Promise<void>((resolve) => {
            setTimeout(() => resolve(), latencyMs);
          });
        }
        return responder(spec);
      },
    },
    push: {
      start(onFrame) {
        onFrameHandler = onFrame;
      },
      stop() {
        onFrameHandler = null;
      },
      state: () => (onFrameHandler ? 'ready' : 'idle'),
    },
    close() {
      onFrameHandler = null;
    },
  };
  return channel;
}

/** sim 下行注入句柄：把帧文本喂进真实 onFrame 链路（不直接 store.write 喂值——装配同构要求） */
export interface SimPushHandle {
  inject: (text: string) => void;
}

export function createSimChannelWithHandle(
  options: ChannelOptions,
): { channel: CommChannel; push: SimPushHandle } {
  let handler: ((text: string) => void) | null = null;
  const channel = createSimChannel(options);
  const originalStart = channel.push.start.bind(channel.push);
  channel.push.start = (onFrame: (text: string) => void) => {
    handler = onFrame;
    originalStart(onFrame);
  };
  return {
    channel,
    push: {
      inject: (text: string) => {
        if (!handler) {
          console.warn('[moecat/comm] sim push 尚未 start，注入被忽略');
          return;
        }
        handler(text);
      },
    },
  };
}
