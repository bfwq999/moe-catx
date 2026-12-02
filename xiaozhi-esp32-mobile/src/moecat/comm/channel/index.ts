/**
 * 通道工厂 createChannel(mode, options?)（api.md API-9）。
 * mode 只有 'net' | 'sim'（无 'poll' 档位——被否；无任何设备直连档位，AC-34）。
 * 真实端点/凭据由装配注入（INV-8；取值出自本组件 server 份 xiaozhi-esp32-server-api.md）。
 */
import { createRequestChannel } from './request';
import { createPushChannel } from './push';
import { createSimChannel } from './sim';
import type { ChannelMode, ChannelOptions, CommChannel } from '../types';

export function createChannel(mode: ChannelMode, options: ChannelOptions = {}): CommChannel {
  if (mode === 'sim') {
    return createSimChannel(options);
  }
  const push = createPushChannel(options);
  return {
    mode: 'net',
    request: createRequestChannel(options),
    push,
    close() {
      // 停下行连接并清理定时器（api.md API-6：卸载时 channel.close()）
      push.stop();
    },
  };
}
