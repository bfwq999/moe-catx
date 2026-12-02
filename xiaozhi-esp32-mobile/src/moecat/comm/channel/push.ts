/**
 * 下行 WebSocket 推送通道（data-model.md §3.3；服务端 → 应用，仅下行业务帧）。
 * 心跳保活（默认 30s，上行控制帧 t:'ping'，服务端不回显——CHK-18 定稿）+ 断线指数退避重连（1s→30s，×2，AC-32）。
 * 首帧认证（server 份 §3.1 定稿）：连接建立后第一条消息发 {"t":"auth","d":{"token":<JWT>}}；token 经 getAuthToken() 动态读取（登录态单一真源），未登录（token 空）时不建立推送通道（方案B：未登录不需要推送通道）。
 * 本文件不做 JSON 解析——原始文本经 onFrame 交给 comm 层由 frame.ts 单点解码（S-6 单点口径）。
 */
import { encodeControlFrame } from '../frame';
import { getAuthToken } from '../authToken';
import type { ChannelOptions, PushChannel, PushChannelState } from '../types';

const DEFAULT_HEARTBEAT_MS = 30000;
const DEFAULT_BACKOFF_INITIAL_MS = 1000;
const DEFAULT_BACKOFF_MAX_MS = 30000;

export function createPushChannel(options: ChannelOptions): PushChannel {
  const url = options.ws?.url ?? '';
  const heartbeatMs = options.ws?.heartbeatMs ?? DEFAULT_HEARTBEAT_MS;
  const backoffInitialMs = options.ws?.backoff?.initialMs ?? DEFAULT_BACKOFF_INITIAL_MS;
  const backoffMaxMs = options.ws?.backoff?.maxMs ?? DEFAULT_BACKOFF_MAX_MS;

  let ws: WebSocket | null = null;
  let stateValue: PushChannelState = 'idle';
  let onFrameHandler: ((text: string) => void) | null = null;
  let heartbeatTimer: ReturnType<typeof setInterval> | null = null;
  let reconnectTimer: ReturnType<typeof setTimeout> | null = null;
  let backoffMs = backoffInitialMs;
  let stopped = false;

  const setState = (next: PushChannelState) => {
    stateValue = next;
  };

  const clearTimers = () => {
    if (heartbeatTimer) {
      clearInterval(heartbeatTimer);
      heartbeatTimer = null;
    }
    if (reconnectTimer) {
      clearTimeout(reconnectTimer);
      reconnectTimer = null;
    }
  };

  const connect = () => {
    if (stopped || !url) return;
    if (stateValue === 'connecting' || stateValue === 'ready') return; // 重入保护：避免重复建连
    const token = getAuthToken();
    if (!token) {
      // 未登录：不建立推送通道（方案B：未登录不需要推送通道；消除「认证超时未认证」重连刷屏）
      setState('idle');
      return;
    }
    setState('connecting');
    const socket = new WebSocket(url);
    ws = socket;

    socket.onopen = () => {
      if (stopped) {
        socket.close();
        return;
      }
      // 首帧认证（server 份 §3.1）：token 已保证非空（connect 内部已校验），认证成功不回任何帧
      try {
        socket.send(encodeControlFrame({ t: 'auth', d: { token } }));
      } catch (error) {
        console.warn('[moecat/comm] 认证帧发送失败:', error);
      }
      backoffMs = backoffInitialMs; // 恢复后重置退避
      setState('ready');
      // 心跳：上行控制帧，服务端不回显（CHK-18）
      heartbeatTimer = setInterval(() => {
        try {
          socket.send(encodeControlFrame({ t: 'ping' }));
        } catch {
          // 发送失败按断线处理，onclose 会触发重连
        }
      }, heartbeatMs);
    };

    socket.onmessage = (event: WebSocketMessageEvent) => {
      // 原始文本上交，由 frame.ts 单点解码（AC-35）
      onFrameHandler?.(String(event.data));
    };

    socket.onclose = () => {
      // 诊断埋点：记录 App WS 关闭事件（不清 device 分区、不派发帧，首页会静默
      // 保持最后已知状态）。仅观测，不改变重连行为。
      console.log(`[HOME-DIAG] App WS onclose stopped=${String(stopped)} readyState=${socket.readyState}`);
      clearTimers();
      ws = null;
      if (stopped) {
        setState('stopped');
        return;
      }
      // 指数退避重连（AC-32）
      setState('reconnecting');
      reconnectTimer = setTimeout(() => {
        backoffMs = Math.min(backoffMs * 2, backoffMaxMs);
        connect();
      }, backoffMs);
    };

    socket.onerror = () => {
      // 错误统一走 onclose 的重连路径
      try {
        socket.close();
      } catch {
        // ignore
      }
    };
  };

  return {
    start(onFrame: (text: string) => void) {
      onFrameHandler = onFrame;
      stopped = false;
      connect();
    },
    stop() {
      stopped = true;
      clearTimers();
      if (ws) {
        try {
          ws.close();
        } catch {
          // ignore
        }
        ws = null;
      }
      setState('stopped');
    },
    state: () => stateValue,
  };
}

/** 测试辅助类型：net 下行的可控假 socket 装配由测试侧注入 global.WebSocket 实现 */
export type { PushChannelState };
