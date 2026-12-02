/**
 * 角色选择入口分发 helper（20261115_xiaozhi-role · mobile-ui §4.3.3）。
 * **导出供注册流程（moecat-device 旁路登记）与设备编辑页调用**；
 * 本组件不渲染入口 UI，只经 navigateTo（API-4）携 deviceId 压子页。
 * 〔20261117_device-switch-page〕mode 收敛 `'edit' | 'register'` 两种暂存模式（xiaozhi-service
 * DEC-1 已裁定：原 `'bind'` 选中即绑定模式随「注册成功后角色引导」取消一并移除；
 * 角色绑定调用收敛在 moecat-device 注册提交链 / 编辑保存链，屏内零绑定请求）。
 * 〔20261119_inline-edit〕恢复即选即绑形态为 `mode='detail'`（F-CHA-05：详情屏角色行
 * 编辑图标进入，选中即屏内 bindRole 并返回详情屏，不经草稿暂存）。
 */
import { navigateTo } from '../../nav/index';

/** 携目标设备进入角色选择屏（deviceId 必传，绑定目标设备）。
 *  mode='edit'（缺省，20261117 设备编辑）：选中仅暂存草稿、返回编辑页，点保存才落库。
 *  mode='register'（20261117 注册角色行）：选中仅暂存草稿、返回注册屏，随注册提交链落库。
 *  mode='detail'（20261119 详情屏行级编辑）：选中即屏内 bindRole 即选即绑、成功返回详情屏。
 *  origin（20261122 AI 页签入口）：声明跨主入口来源栈——RoleSelect 注册归属 me 栈（AC-106
 *  冻结口径：goBack 弹回乙栈根屏 Me），从 AI 页签进入时传 'ai'，绑定成功后由选择屏切回
 *  AI 主入口（见 RoleSelectScreen onPickBind），不经「我的」中转。 */
export function navigateToRoleSelect(
  deviceId: string,
  mode: 'edit' | 'register' | 'detail' = 'edit',
  origin?: 'ai' | 'me',
): void {
  navigateTo('RoleSelect', { deviceId, mode, ...(origin !== undefined ? { origin } : {}) });
}
