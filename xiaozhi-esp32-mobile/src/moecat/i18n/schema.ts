/**
 * 文案键集声明（机制契约）：**零文案字面量**（AC-37）。
 * DEC-12 定稿：键名 = `<域>.<语义>` 点分小写英文；键集为字面量联合，随归属需求登记追加；
 * 取值表 `Record<MoeCatTextKey, string>` 全量必填（缺键编译期暴露）。
 * 键清单单源 = 各归属需求登记处（当前：`20261103_moecat-auth` 的 `auth/i18n-entries.ts`、
 * `20261102_moecat-home` 的 `home/i18n-entries.ts`、`20261102_moecat-me` 的 `me/i18n-entries.ts`、
 * `20261102_moecat-sleep` 的 `sleep/i18n-entries.ts`、`20261102_moecat-ai` 的 `ai/i18n-entries.ts`、
 * `20261102_moecat-expr-watch` 的 `watch/i18n-entries.ts`）；
 * 本文件从登记处推导类型（键名字面量非用户可见文案，S-8② 命中 0 保持）。
 */
import { AUTH_TEXT_KEYS } from '../auth/i18n-entries';
import { AI_TEXT_KEYS } from '../ai/i18n-entries'; // 20261102_moecat-ai registration
import { DH_TEXT_KEYS } from '../dh/i18n-entries'; // 20261106_dh-expr-pack-ui registration
import { HOME_TEXT_KEYS } from '../home/i18n-entries'; // 20261102_moecat-home registration
import { ME_TEXT_KEYS } from '../me/i18n-entries'; // 20261102_moecat-me（语言切换入口）
import { SLEEP_TEXT_KEYS } from '../sleep/i18n-entries'; // 20261102_moecat-sleep registration
import { DEVICE_TEXT_KEYS } from '../device/i18n-entries'; // 20261107_device_manage registration
import { WATCH_TEXT_KEYS } from '../watch/i18n-entries'; // 20261102_moecat-expr-watch（Watch 屏并入 clock-theme）
import { NAV_TEXT_KEYS } from '../nav/i18n-entries'; // 20261110_moecat-header registration（统一外壳标题/返回）
import { PAIR_TEXT_KEYS } from '../pairing/i18n-entries'; // 20261202_ble-provisioning registration（配网向导）

import { REMIND_TEXT_KEYS } from '../remind/i18n-entries'; // 20261102_moecat-remind registration
import { ROLE_TEXT_KEYS } from '../screens/role/i18n-entries'; // 20261115_xiaozhi-role registration

export type MoeCatTextKey =
  | (typeof AUTH_TEXT_KEYS)[number]
  | (typeof AI_TEXT_KEYS)[number]
  | (typeof DH_TEXT_KEYS)[number]
  | (typeof HOME_TEXT_KEYS)[number]
  | (typeof ME_TEXT_KEYS)[number]
  | (typeof SLEEP_TEXT_KEYS)[number]
  | (typeof DEVICE_TEXT_KEYS)[number]
  | (typeof REMIND_TEXT_KEYS)[number]
  | (typeof WATCH_TEXT_KEYS)[number]
  | (typeof NAV_TEXT_KEYS)[number]
  | (typeof PAIR_TEXT_KEYS)[number]
  | (typeof ROLE_TEXT_KEYS)[number];


/** 键名规范（DEC-12）：点分小写英文，`<域>.<语义>`；重复登记按错误口径处理（data-model.md §8.1） */
export type TextDomain = string;
