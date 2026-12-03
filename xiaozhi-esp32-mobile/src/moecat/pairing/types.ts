/**
 * 配网运行时类型（moecat-pairing，20261202_ble-provisioning · data-model §2）。
 * 字段与 data-model.md §2 逐字一致；所有结构仅内存态、不持久化。
 * Wi-Fi 密码只在内存中经标准 BluFi 握手后的加密帧下发，不写日志/界面状态/状态中心。
 */

/** 配网会话阶段（data-model §2.1） */
export type ProvisionStage =
  | 'idle'
  | 'scanning'
  | 'deviceConnected'
  | 'configuring'
  | 'awaitingResult'
  | 'success'
  | 'failed';

/** 失败原因枚举（data-model §2.5） */
export type FailureReason =
  | 'noDevice'
  | 'permissionDenied'
  | 'authFail'
  | 'noAp'
  | 'timeout'
  | 'deviceDisconnected'
  | 'cancelled'
  | 'unknown';

/** 配网会话（内存态，Pair1 建立 → Pair4/取消结束） */
export interface ProvisionSession {
  stage: ProvisionStage;
  deviceId: string | null;
  failureReason: FailureReason | null;
  startedAt: number;
  /** 〔20261203_pair-align / DM-CHA-03〕Pair2 提交的 Wi-Fi 名称（Pair4 展示用，不含密码） */
  ssid: string | null;
}

/** 配网发现项（单次扫描，界面显示友好名、内部按广播名过滤） */
export interface BleDeviceItem {
  id: string;
  name: string;
  rssi: number;
  bound: boolean;
}

/** Wi-Fi 凭据（仅内存，下发后立即释放） */
export interface WifiCredential {
  ssid: string;
  password: string;
}

/** 标准 BluFi 阶段事件（data-model §2.4） */
export type ProvisionStageEventKind =
  | 'bleConnected'
  | 'credentialSent'
  | 'wifiConnecting'
  | 'wifiOk'
  | 'wifiFail'
  | 'bound';

/** 阶段事件（由标准 BluFi 上报转译，单帧） */
export interface ProvisionStageEvent {
  stage: ProvisionStageEventKind;
  detail: string | null;
}

/**  cancellable 订阅返回 */
export type Unsubscribe = () => void;
