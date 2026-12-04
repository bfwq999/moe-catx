/**
 * 推送事件登记表（**机制层零预置条目**，AC-30；归属需求在自身登记处经 registerEvent 扩表）。
 * **不设上行请求登记表**（CHK-17 定稿：页面按实际参数直调统一封装，无请求名概念）。
 */
export interface RegistrationEntry {
  /** 推送事件名（对应推送帧 n） */
  name: string;
  /** 开发期校验用类型描述；不构成事件清单定义 */
  params?: unknown;
  /** 登记方需求 ID */
  owner: string;
}

const registered = new Map<string, RegistrationEntry>();

export function registerEvent(entry: RegistrationEntry): void {
  // 重复登记同事件名：后值生效 + warn（与资源注册表同构的容忍口径）
  if (registered.has(entry.name)) {
    console.warn(`[moecat/comm] 推送事件重复登记（后值生效）: ${entry.name}`);
  }
  registered.set(entry.name, entry);
}

export function isEventRegistered(name: string): boolean {
  return registered.has(name);
}

/** 测试辅助：清空事件登记（仅测试装配使用） */
export function __resetEventsForTest(): void {
  registered.clear();
}

// —— 20261102_moecat-home 登记行（data-model.md §6 / mobile-api.md §1.1；只追加行、不改机制代码）——
// state 由机制层通信写 device 分区；imu/touch 由 src/moecat/home/events.ts 搬运至 home 分区。
registerEvent({
  name: 'state',
  params: { online: 'boolean?', battery: 'number 0-100?', charging: 'boolean?', mood: 'number 0-100?', bound: 'boolean?' },
  owner: '20261102_moecat-home',
});
registerEvent({ name: 'imu', params: { action: "'picked' | 'shaken' | (absent)" }, owner: '20261102_moecat-home' });
registerEvent({ name: 'touch', params: {}, owner: '20261102_moecat-home' });
// 20261202_device-info-align 第二轮：升级 / 恢复出厂状态推送（服务端转发设备上行帧）
registerEvent({
  name: 'ota',
  params: { device_id: 'string', kind: "'upgrade' | 'factory_reset'", status: 'string', stage: 'string?', progress: 'number?', reason: 'string?' },
  owner: '20261202_device-info-align',
});
