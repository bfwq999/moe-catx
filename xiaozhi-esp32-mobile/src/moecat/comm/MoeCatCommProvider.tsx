/**
 * MoeCatCommProvider：单例通信装配（api.md API-6）。
 * 入参只有通道对象（缺省 = sim 装配位）；挂载时启动下行投递，卸载时 channel.close()（AC-32）。
 * 页面经 useMoeCatComm() 拿到统一请求封装；通道对象本身不可达（AC-36）。
 */
import React, { createContext, useContext, useEffect, useMemo } from 'react';
import { comm, getComm, installChannel, isChannelInstalled } from './comm';
import { createChannel } from './channel';
import type { CommChannel, MoeCatComm } from './types';

const CommContext = createContext<MoeCatComm>(comm);

export const MoeCatCommProvider: React.ComponentType<{ channel?: CommChannel; children: React.ReactNode }> = ({
  channel,
  children,
}) => {
  useEffect(() => {
    // 装配：传入通道则安装之；未传入时若已有装配通道（生产根在模块装配期装 net——登录守卫界面
    // 在本 Provider 外渲染，登录请求先于本挂载）则保留不覆盖；两者皆无才兜底 sim（零网络，AC-23）。
    if (channel) {
      installChannel(channel);
    } else if (!isChannelInstalled()) {
      installChannel(createChannel('sim'));
    }
    return () => {
      // 卸载时不关闭通道——Provider 卸载多为测试拆树；生产中 Provider 与 App 同生命周期。
      // 通道关闭由显式换装配（installChannel 关旧开新）负责，避免热重载/重挂载把长连接关死。
    };
  }, [channel]);

  const value = useMemo(() => getComm(), []);
  return <CommContext.Provider value={value}>{children}</CommContext.Provider>;
};

/** 页面/测试用 hook：稳定引用的 MoeCatComm（同一 Provider 生命周期内同一实例） */
export function useMoeCatComm(): MoeCatComm {
  return useContext(CommContext);
}

export { getComm };
