# 交付证据快照：20261114_device-timezone（moecat-me 侧 · 任务→AC→证据）

> 阶段 C 归档留证（本组件侧增量：入口行 + Timezone 子页 + 真实上行破例）。跨组件机制侧（server 存储/下发 + 设备端 TZ）证据见 `../clock-theme/review/20261114_device-timezone_delivery-evidence.md`。冻结批 `20261114_tz-b1`，分支 `xiaozhi-esp32-device-timezone`。合入主干时 clock-theme 侧集成产物改号 IP-10/IT-16（master 侧 watch-prototype-align 已占 IP-9/IT-15）；本组件侧 IP-8/IT-5 编号无冲突。

## 任务→AC→证据

| 任务 | AC | 证据 |
| --- | --- | --- |
| T13 文案键 17 枚登记（tz.* 15 键含 DM-CHA-02 补 tz.saveOk/tz.saveFail + me.timezone/me.timezoneSub） | AC-13/AC-14 文案前提 | `src/moecat/me/i18n-entries.ts` + `i18n/locales/zh.ts`/`en.ts`（zh/en 双语齐备）；static-scan AC-9 零文案字面量 PASS |
| T14 `timezone` 分区（persist 'async'）+ `saveTimezone` 域单点 | AC-14 | `src/moecat/me/timezone.ts`：写穿+水合（沿 auth assembleSessionPersistence 范式）+ comm.request POST `/xiaozhi/timezone` 单点；INV-3 单写入口 + static-scan INV-1 破例单点收窄放行 PASS |
| T15 Timezone 屏 + registry Timezone 行 + Me 分组入口行 | AC-13/AC-14 | `TimezoneScreen.tsx`（12 预设环点选中 + pill 保存 + 状态提示行承载 toast，DM-CHA-02）+ `nav/registry.ts`（title-back 套统一外壳）+ `MeScreen.tsx` me-row-timezone；AC-2 行数 6→7（F-CHA-01 实现期回流，先文档后实现） |
| T16 单测 + IT-5 | AC-13/AC-14、IP-8/IT-5 | `__tests__/me/TimezoneScreen.test.tsx` 5 用例全 PASS（预设列表 12 项与环点选中 / 点击置本地态零上行 / 保存恰 1 次上行携 timezone_offset 值层断言 + 分区回写 spy + 反馈呈现 / NO_DEVICE 失败分区零写入 / IT-5 真实根组件装配全链含统一外壳断言）；`MeScreen.test.tsx` AC-2 七行逐行驱动含时区行；`pnpm test` 全量 659 passed 0 failed（15 skipped 环境门控）、tsc 基线零新增 |

## 六步取证（本组件侧）

1. IP-8 矩阵缺口 0，IT-5 测试类已回填 `integration-test.md`。
2. IT-5 真渲染 MoeCatApp 全链不桩屏、应答经真实 sim 通道注入（不直喂 props）。
3. 断言到值层：请求体 timezone_offset 值（-300/0）、分区回写值（getTimezoneOffset 读回）、反馈文案呈现。
4. 装配同构：真装配链 + sim 应答经真实通道 normalize。
5. 单测深度：分区写入 spy `toHaveBeenCalledWith('timezone', {timezoneOffset: -300})` + 值读回双重断言。
6. AC 号对账：AC-13/AC-14 测试名 grep 命中 11 处；INV-1 破例仅 timezone.ts 单点（static-scan 收窄放行 + 原始通道全域禁）。

## 实现期 SPEC 回流（I-4.1 先文档后实现）

- `DM-CHA-02`：§2.6 补 `tz.saveOk`/`tz.saveFail`（AC-14 写明 toast 而框架无 toast 机制——状态提示行承载，键单源登记）。
- `F-CHA-01`：AC-2 行数 6→7（F-7 增量遗漏 AC-2 同步）。
- 两条均已回写 spec.md/data-model.md 并落 loop-state pendingChangeIds，随本快照归档置 done。
