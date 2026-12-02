/**
 * 设备镜像装配（moecat-device，20261107_device_manage · design.md §2.6）。
 * 幂等：注册镜像分区 → 订阅变更落盘（离线缓存）→ 读缓存水合（仅作离线展示与冷启动分发判据）。
 * 由 `src/moecat/index.ts` 引入，模块加载期执行。
 */
import { store } from '../store/store';
import { DEVICES_SLICE_ID, getDevices, hydrateFromCache, registerDevicesSlice } from './store';
import { loadDevicesFromCache, saveDevicesToCache } from './persist';

export function assembleDevices(): void {
  // 1) 注册分区（重复注册按机制层口径报错——生产仅本装配调用一次）
  registerDevicesSlice();
  // 2) 订阅变更落盘（跳过订阅即回调的首拍，避免装配期把空镜像写穿缓存；
  //    缓存属降级路径：订阅/落盘失败静默，不影响内存态运行）
  let first = true;
  try {
    store.subscribe(DEVICES_SLICE_ID, () => {
      if (first) {
        first = false;
        return;
      }
      void saveDevicesToCache(getDevices().list);
    });
  } catch {
    // 降级：无订阅则仅内存态
  }
  // 3) 读缓存水合（异步；失败降级内存态；水合落分区即触发 2) 的订阅写穿——缓存自愈）
  void loadDevicesFromCache().then((cached) => {
    if (cached) {
      hydrateFromCache(cached.list);
    }
  });
}

// 生产装配：模块加载期执行一次（与 home/assemble.ts 的 assembleHome() 自调用同口径）。
// 缺少此自调用时 `import './device/assemble'` 只会定义函数、devices 分区永不注册：
// 镜像写入被 store 静默拒绝、入口分发判据恒为空（2026-11-07 修复沿用）。
assembleDevices();
