/**
 * 分区登记入口（**内容登记处，本条零内置分区**，AC-28）。
 * 各归属需求在自己的登记处调用 registerSlice 扩表：
 * - `session`（登录态）归 20261103_moecat-auth（registerAuth）
 * - `device`（设备事实）由通信层装配时注册（comm/MoeCatCommProvider）
 * - `language`（当前语言）由首个需要它的归属需求装配时注册（i18n registerLanguageSlice）
 * 机制代码不因登记而改动。
 */
export {};
