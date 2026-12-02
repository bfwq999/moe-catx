# 确认区（CHK 澄清 + DEC 决策）：moecat-me

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 `[x]`、答复已回写相关清单与设计、且分节已删除。
> 分工：CHK 只问需求口径（完整性/明确性/一致性/可度量/覆盖）；DEC 只问技术决策与契约取舍。

## 20261102_moecat-me 我的主页与设置支持子页

> 本轮 5 项设计决策均已于 2026-11-07 由用户拍板定稿，答复已回写 `spec.md`（F-1~F-5 / AC-1~AC-10）、`xiaozhi-esp32-mobile-ui.md`、`data-model.md`、`design.md`。

### DEC-1 语种数量
- 问题：原型 Lang 屏列 4 语种（zh/en/ja/ko），机制只落了 zh/en 取值表；本期是否交付 ja/ko？
- 裁决（2026-11-07）：**只交付 zh/en 两种**（否定四语种口径），ja/ko 本期不做；`listLocales()` 返回 `['zh','en']`；Lang 屏视觉收敛为两行。回写：`spec.md` AC-4/AC-9、`ui` §1.2、`data-model` 文案键集与语种表。

### DEC-2 「小泡泡同步使用该语言」开关
- 问题：原型该开关开启会向设备/云端发 set_language；本期无真实后端。
- 裁决：**纯 UI 开关**（本地态、不触发上行请求、不发帧）；仅视觉与本地态，不做上送/持久化。回写：`spec.md` AC-5、`ui` §1.2。

### DEC-3 头像与编辑资料
- 问题：原型有头像卡 + 编辑资料入口，但本期无真实账号后端。
- 裁决：头像经 `asset('me.avatar')` 取用、缺项灰块占位；编辑资料按钮仅 UI（无实际跳转/无真实资料写入）；About 图标经 `asset('about.appIcon')`。回写：`spec.md` AC-1/AC-10、`ui` §1.1/§1.5、`data-model` 资源登记。

### DEC-4 隐私权限状态与反馈提交
- 问题：隐私权限状态（已开启/去开启）、意见反馈提交是否发真实请求？
- 裁决：权限状态**纯 UI 呈现**（不发真实系统权限请求、不写分区）；反馈提交 UI-only（不发上行、不真实上传）。回写：`spec.md` AC-6/AC-7、`ui` §1.3/§1.4。

### DEC-5 退出登录
- 问题：退出登录如何实现？
- 裁决：直接复用 `moecat-auth` 既有 `signOut()` 契约（清 `session` 分区），登录守卫重求值回 `LoginScreen`；零上行请求。回写：`spec.md` AC-3、`ui` §1.1、`data-model` 状态分区引用。

> 本分节决策均已闭环，待 SPEC 设计出口卡点通过后删除并列入「已闭环分节」索引。

## 已闭环分节（留痕索引）

- 20261102_moecat-me：DEC-1~DEC-5（见上，2026-11-07 已闭环）。
- `20261107_device_manage` 增量 CHK-A / CHK-B（入口归位）—— **已闭环删除（2026-11-07）**：经 `20261107_device_manage` CHK-7 批量拍板**均按 AI 推荐口径答复**（「我的设备」行按 F-6 增量覆盖改接 `navigateToDeviceManagement()`、不新增行，AC-2 原文不动；`device.entry` 由 `moecat-device` 域单点定义、本组件零新增译文）；现行口径以 `spec.md` F-1 / F-6 / AC-11、AC-12 与 `data-model.md` 为真源。
- `20261114_device-timezone` DEC-6（打破 INV-1 零上行边界·时区设置真实上送）—— **已闭环删除（2026-11-14）**：用户采纳推荐方案 A——「时区设置保存」经统一请求封装 `comm.request` 真实上送服务端（INV-1 增量例外），其余五屏/六屏仍保持零上行；保存成功回写本地 `timezone` 分区（`persist async`）作缓存，服务端为真源、设备端为生效端。现行口径以 `spec.md` INV-1/F-7/AC-14、`xiaozhi-esp32-mobile-ui.md` §1.6/§1.7、`data-model.md` §2.6/§4、`integration-test.md` IP-8/IT-5 为真源；时区口径类 CHK/DEC 以 `clock-theme` 对应分节为真源。用户 2026-11-14 指令「进入实现阶段」＝设计出口卡点确认，冻结批 `20261114_tz-b1`。
