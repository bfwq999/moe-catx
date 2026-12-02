/**
 * moecat 域出口（design.md §3：App 只 import 这一处）。
 */
import './home/assemble'; // 归属 20261102_moecat-home：home 分区/事件登记/事件条搬运装配
import './device/assemble'; // 归属 20261107_device_manage：设备台账注册 + 读盘回填 + 订阅落盘
export { MoeCatApp } from './nav/MoeCatApp';
export { MOECAT_SCREENS, MAIN_TABS, findScreen } from './nav/registry';
export type { MoeCatScreenId, MoeCatScreenDef, MoeCatTab } from './nav/registry';
export { navigateTo, goBack } from './nav/index';
export { tokens } from './theme/tokens';
export { themeValues } from './theme/values';
export { registerSlice, store } from './store/store';
export { MoeCatStoreProvider, useStore, useStoreApi } from './store/MoeCatStoreProvider';
export { registerLaunchGuard } from './launch/guards';
export { LaunchGate } from './launch/LaunchGate';
export { comm, getComm, installChannel } from './comm/comm';
export { MoeCatCommProvider, useMoeCatComm } from './comm/MoeCatCommProvider';
export { createChannel } from './comm/channel';
export { registerEvent } from './comm/registry';
export { registerAsset, asset } from './assets/registry';
export { registerLanguageSlice, t, useText, getLanguage, setLanguage, DEFAULT_LANGUAGE } from './i18n/index';
