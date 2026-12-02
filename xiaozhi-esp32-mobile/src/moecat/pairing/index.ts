/**
 * 配网域出口（moecat-pairing，20261202_ble-provisioning）。
 * registry.ts 从本处取四屏组件；业务侧只用 api.ts 五签名，不直接触达 ble/* 实现。
 */
export {Pair1Screen} from './Pair1Screen';
export {Pair2Screen} from './Pair2Screen';
export {Pair3Screen} from './Pair3Screen';
export {Pair4Screen} from './Pair4Screen';
export {PAIR_TEXT_KEYS} from './i18n-entries';
export type {PairTextKey} from './i18n-entries';
