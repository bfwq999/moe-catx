/**
 * 配网向导域文案键清单（moecat-pairing，20261202_ble-provisioning · data-model §3）。
 * 键名规范（DEC-12）：点分小写英文 `<域>.<语义>`；零文案字面量（取值仅在 locales 文件）。
 * 键清单单源 = data-model.md §3；**不含「记住网络」键**（2026-12-02 用户裁定取消）。
 */
export const PAIR_TEXT_KEYS = [
  // Pair1 搜索设备
  'pair.search.title',
  'pair.search.scanning',
  'pair.search.empty',
  'pair.search.found',
  'pair.search.rescan',
  'pair.search.hint1',
  'pair.search.hint2',
  'pair.search.hint3',
  'pair.search.help',
  // 〔20261203_pair-align〕对齐原型新增键
  'pair.search.subtitle', // 副文案：请打开手机蓝牙…
  'pair.search.found_title', // found 态状态标题
  'pair.search.found_header', // 「发现 N 台设备」分区标题
  'pair.search.card_bluetooth', // 设备卡副文「蓝牙」段
  'pair.search.signal_strong', // 设备卡副文「信号强」段
  'pair.search.signal_weak', // 设备卡副文「信号弱」段
  'pair.search.not_bound', // 设备卡副文「未绑定」段
  'pair.search.connect', // 设备卡「连接」按钮
  // Pair2 连接 Wi-Fi（无 remember 键）
  'pair.wifi.title',
  'pair.wifi.ssid',
  'pair.wifi.password',
  'pair.wifi.password_placeholder',
  'pair.wifi.eye',
  'pair.wifi.band_hint',
  'pair.wifi.next',
  // 〔20261203_pair-align〕对齐原型新增键
  'pair.wifi.subtitle', // 副文案：联网后才能和你聊天…
  'pair.wifi.badge_24g', // SSID 行 2.4GHz 徽章
  'pair.wifi.band_hint_full', // 完整双频合一告警文案
  // Pair3 连接中
  'pair.connect.title',
  'pair.connect.stage1',
  'pair.connect.stage2',
  'pair.connect.stage3',
  'pair.connect.stage4',
  'pair.connect.hint',
  'pair.connect.cancel',
  'pair.connect.cancel_confirm',
  'pair.connect.fail.authFail',
  'pair.connect.fail.noAp',
  'pair.connect.fail.timeout',
  'pair.connect.fail.deviceDisconnected',
  'pair.connect.fail.permissionDenied',
  'pair.connect.fail.noDevice',
  'pair.connect.fail.unknown',
  // 〔20261203_pair-align〕对齐原型新增键
  'pair.connect.stage_doing', // 阶段行「进行中…」note
  'pair.connect.back', // 失败后「返回 Pair2」重填入口
  // Pair4 配网完成
  'pair.done.title',
  'pair.done.subtitle',
  'pair.done.wifi',
  'pair.done.firmware',
  'pair.done.battery',
  'pair.done.start',
  'pair.done.noValue',
  // Web 不可用提示
  'pair.web.unavailable',
] as const;

export type PairTextKey = (typeof PAIR_TEXT_KEYS)[number];
