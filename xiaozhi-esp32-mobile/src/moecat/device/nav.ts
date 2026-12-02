/**
 * 设备管理入口分发 helper（moecat-device，20261107_device_manage · design §2.3 / mobile-ui §4.3.2）。
 * **导出供 moecat-home（首页设备管理卡）/ moecat-me（我的页设备入口行）按压处理器调用**
 * （CHK-6 / DEC-7）；本组件不渲染任何入口 UI；只经 navigateTo（API-4），不新建屏。
 * 分发判定（F-1 / AC-1；2026-11-08 用户裁定改写）：**每次分发前先 `GET /xiaozhi/device/list`
 * 拉取服务端真相**（不做 loaded 门控、无零请求路径），按拉取后的台账分发；拉取失败按当前
 * 镜像（含离线缓存水合值）口径判定——空 → 注册屏（AC-12 不白屏）。
 */
import { navigateTo } from '../nav/index';
import { getDevices, syncDevicesFromServer } from './store';

/** 点击任意设备入口时的分发：先拉服务端真相，再按台账空/非空分发 */
export function navigateToDeviceManagement(): void {
  void syncDevicesFromServer().then(() => {
    const refreshed = getDevices();
    navigateTo(refreshed.list.length === 0 ? 'DeviceRegister' : 'DeviceDetail');
  });
}
