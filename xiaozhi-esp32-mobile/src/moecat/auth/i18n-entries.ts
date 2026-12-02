/**
 * 登录屏文案键登记（moecat-auth 登记处；键名清单单源——schema.ts 与 locales/zh.ts 据此对账）。
 * 键名规范：`auth.<语义>` 点分小写英文（moecat-app DEC-12）；**本文件零用户可见文案字面量**（中文值在 locales/zh.ts，S-1/S-8 扫描面）。
 */
export const AUTH_TEXT_KEYS = [
  'auth.title',
  'auth.subtitle',
  'auth.phone.dial_code',
  'auth.phone.placeholder',
  'auth.field.phone',
  'auth.field.code',
  'auth.code.placeholder',
  'auth.code.send',
  'auth.code.countdown',
  'auth.agreement.prefix',
  'auth.protocol.service',
  'auth.agreement.mid',
  'auth.protocol.privacy',
  'auth.agreement.suffix',
  'auth.protocol.body.placeholder',
  'auth.protocol.close',
  'auth.submit',
  'auth.other',
  'auth.thirdparty.wechat',
  'auth.thirdparty.onekey',
  'auth.thirdparty.apple',
  'auth.thirdparty.wechat.label',
  'auth.thirdparty.onekey.label',
  'auth.thirdparty.apple.label',
  'auth.thirdparty.unavailable',
  'auth.error.empty',
  'auth.error.agreed',
  'auth.error.phone',
  'auth.error.code',
  'auth.error.server',
  'auth.error.network',
] as const;

export type AuthTextKey = (typeof AUTH_TEXT_KEYS)[number];
