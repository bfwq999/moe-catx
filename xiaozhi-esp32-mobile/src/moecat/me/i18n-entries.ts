/**
 * 「我的」域文案键（归属 20261102_moecat-me；含 Lang 屏机制级既有键与 DM-CHA-01 原型补登记键）。
 * 键名规范（DEC-12）：点分小写英文 `<域>.<语义>`；零文案字面量（取值仅在 locales 文件）。
 * 本需求五域键集（me、lang、privacy、help、about 五域）全部在本文件单点登记，
 * i18n/schema.ts 沿用 ME_TEXT_KEYS 推导、零改动（机制契约 INV-3）。
 */
export const ME_TEXT_KEYS = [
  // —— me.*（Me 屏；me.title/me.subtitleUnbound/me.subtitleBound/me.signout 为冻结键）——
  'me.title',
  'me.subtitleUnbound',
  'me.subtitleBound',
  'me.signout',
  'me.edit', // DM-CHA-01：编辑资料按钮（UI-only，DEC-3）
  'me.groupDevice', // DM-CHA-01：分组一标题
  'me.groupAccount', // DM-CHA-01：分组二标题
  'me.remind', // DM-CHA-01：Remind 行标题（屏归 moecat-remind，行标签归本组件）
  'me.privacy', // DM-CHA-01：Privacy 行标题（屏标题为 privacy.title）
  'me.langSub', // DM-CHA-01：Lang 行副文（DEC-1 收敛 zh/en）
  'me.remindSub', // DM-CHA-01
  'me.privacySub', // DM-CHA-01
  'me.helpSub', // DM-CHA-01
  'me.aboutSub', // DM-CHA-01
  'me.timezone', // 20261114_device-timezone：时区设置行标题（屏归本组件 F-7）
  'me.timezoneSub', // 20261114_device-timezone：时区设置行副文
  // —— tz.*（Timezone 屏；20261114_device-timezone F-7，12 预设值＝东为正分钟数）——
  'tz.title',
  'tz.save',
  'tz.saveOk', // DM-CHA-02：保存成功反馈（屏内状态提示行承载 toast 职责）
  'tz.saveFail', // DM-CHA-02：保存失败反馈前缀（后拼服务端 message）
  'tz.preset.utc8',
  'tz.preset.utc9',
  'tz.preset.utc7',
  'tz.preset.utc10',
  'tz.preset.utc5_30',
  'tz.preset.utc3',
  'tz.preset.utc1',
  'tz.preset.utc0',
  'tz.preset.utc_minus3',
  'tz.preset.utc_minus5',
  'tz.preset.utc_minus8',
  'tz.preset.utc_minus12',
  // —— lang.*（Lang 屏；lang.title/lang.current/lang.zh/lang.en 为既有机制键）——
  'lang.title',
  'lang.current',
  'lang.zh',
  'lang.en',
  'lang.syncTitle', // 冻结键（DEC-2：UI-only 开关标题）
  'lang.syncHint', // 冻结键
  'lang.dialectNote', // 冻结键
  'lang.sectionApp', // DM-CHA-01：语种卡分区标题
  'lang.zhSub', // DM-CHA-01：zh 行副文
  'lang.enSub', // DM-CHA-01：en 行副文
  // —— privacy.*（Privacy 屏；perm*/policy 等为冻结键）——
  'privacy.title', // DM-CHA-01：屏标题
  'privacy.sectionPerm', // DM-CHA-01
  'privacy.permBle',
  'privacy.permLocation',
  'privacy.permNotify',
  'privacy.permLan',
  'privacy.permPhoto',
  'privacy.permBleSub', // DM-CHA-01
  'privacy.permLocationSub', // DM-CHA-01
  'privacy.permNotifySub', // DM-CHA-01
  'privacy.permLanSub', // DM-CHA-01
  'privacy.permPhotoSub', // DM-CHA-01
  'privacy.permStatus', // 冻结键（词汇表保留；界面行内态用 permOn/permOpen）
  'privacy.permOn', // DM-CHA-01：行内「已开启」
  'privacy.permOpen', // 冻结键：行内「去开启」
  'privacy.micNote', // DM-CHA-01
  'privacy.sectionData', // DM-CHA-01
  'privacy.policy',
  'privacy.collectList',
  'privacy.shareList',
  'privacy.revoke',
  // —— help.*（Help 屏；q/a/表单键为冻结键）——
  'help.title', // DM-CHA-01：屏标题兼 Me 行标题
  'help.sectionFaq', // DM-CHA-01
  'help.sectionFeedback', // DM-CHA-01
  'help.q1',
  'help.q2',
  'help.q3',
  'help.q4',
  'help.q5',
  'help.a1',
  'help.a2',
  'help.a3',
  'help.a4',
  'help.a5',
  'help.fbDesc',
  'help.fbDescPlaceholder', // DM-CHA-01：文本域占位
  'help.fbUpload',
  'help.fbContact',
  'help.fbSubmit',
  'help.fbSent', // DM-CHA-01：提交后就地提示态
  'help.fbNote',
  // —— about.*（About 屏；品牌/条款键为冻结键）——
  'about.title', // DM-CHA-01：屏标题兼 Me 行标题
  'about.tagline', // DM-CHA-01：品牌区副文
  'about.brand',
  'about.version',
  'about.checkUpdate',
  'about.terms',
  'about.policy',
  'about.company',
  'about.icp',
  'about.copyright',
] as const;
