# 20261121_ai-settings-relocate 交付证据快照（③ IMPLEMENT 阶段 C · 2026-11-22）

## 范围与批次

- 批 1（服务端 + 固件，commit `24386fc2` / `8a19632c`）：T46~T53（服务端）+ T54~T56（固件）。
- 批 2（移动端，commit 见 `git log --grep '批2'`）：T47~T52（moecat-ai）+ T22~T24（moecat-device）。
- 工作分支：`xiaozhi-esp32-moecat-ai`（worktree `/home/leiyf/esp/xiaozhi-esp32-moecat-ai`），待交付闸门合并主干。

## 验证记录

| 端 | 命令 | 结果 |
| --- | --- | --- |
| server（批 1） | `python -m pytest tests/test_ai_languages.py tests/test_ai_settings.py -q` | 67 passed |
| embedded2（批 1） | host UT（ai_language 6 例）+ `idf.py build` | 6 例全过 / EXIT=0 |
| mobile（批 2） | `pnpm jest src/moecat/device/__tests__/DeviceRegister.test.tsx` | 10 passed |
| mobile（批 2） | `pnpm jest src/moecat/device/__tests__/DeviceDetail.test.tsx` | 17 passed |
| mobile（批 2） | `pnpm jest __tests__/ai/it`（ScreenIT/OnlineRecoverIT/SettingsChainIT） | 25 passed（4 skipped = RealLinkIT env 门控） |
| mobile（批 2） | `pnpm jest __tests__/ai`（language.test 5 例 + events 等） | 全绿 |
| mobile（批 2） | `pnpm jest __tests__/it/DeviceRegisterRoleIT.test.tsx` | 3 passed |
| mobile（批 2） | `pnpm jest __tests__/it/DeviceHardwareIT.test.tsx __tests__/it/DeviceInlineEditIT.test.tsx` | 6 passed |
| mobile（批 2） | `pnpm jest`（全量） | 703 passed / 5 failed / 15 skipped（失败全部为既有基线，见下） |

## 既有基线失败（与本次无关，留待对应需求回补）

1. `__tests__/moecat/header-shell.test.tsx` S-10③④：nav registry titleKey 机判 22 → 实测 23（历史需求加屏未回补机判；本次未触碰 `src/moecat/nav/registry.ts`）。
2. `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` IT-11⑤：MOECAT_SCREENS 28 → 29（同上 registry 漂移）。
3. `__tests__/moecat/home/OfflineForm.test.tsx` AC-27 三例：电池低电表单（本次未触碰 home 域）。

`tsc --noEmit` 错误同样全部位于本次未触碰文件（TS2741 DeviceRecord.status 必填散布于 device/home/me 既有测试、`comm/channel/request.ts` TS2352），属既有基线。

## 关键裁定留痕

- CHK-5 方言端点直接删除（不做兼容）；CHK-2/CHK-6 聚合端点增 `language`（null = 设备未上报未知态，AC-140 宽容收口）。
- CHK-9 详情屏仅名称行保留行级编辑图标、唤醒词/角色行纯展示（编辑入口统一迁 AI 页签）。
- 语言图标素材暂用方言 dialect-1/2.jpg 占位（`registry.entries.ts` language-zh/language-en），待设计物料替换。
- 服务端语言清单回退语义：空清单/坏 JSON → 空清单（任务卡原文「内置默认」未采用，实现从简；如需回退内置默认由后续需求承接）。
- 批 1 提交说明已留痕该项偏差，待人审。

## 待人工事项

- ④ 代码审核（五维问题清单人工裁定）。
- ⑤ 用户验收测试（specs/changes/20261121_ai-settings-relocate/testcases.xlsx 流程）。
- 交付闸门合并主干 + worktree 清理（合并后 loop-state 交付即删）。
