# 交付证据快照：20261113_watch-prototype-align（任务 → AC → 证据）

> ③ IMPLEMENT 阶段 C 收口留痕（tasks 分节与 loop-state 清除前快照，历史查 git）。收口日期：2026-11-14。

## 任务 → AC → 证据映射

| 任务 | AC 覆盖 | 证据（提交 / 实跑） |
| --- | --- | --- |
| T15 theme `watch` 取值组登记 | AC-25 / AC-30~33 token 基础 | 提交 `834f9b3`；`pnpm test -- moecat/theme` 15/15 绿；tsc 零新增 |
| T16 watch i18n 副标题键登记 | AC-31（副标题随态文案） | 提交 `61f4318`；`pnpm test -- moecat/i18n` 全绿 |
| T17 WatchScreen 按原型逐元素重写 | AC-25 / AC-30 / AC-31 / AC-32 / AC-33（AC-28/29 链路回归） | 提交 `f9080a0`；`WatchScreen.test.tsx` 13/13（带 AC 号）；`api-progress.test.tsx` 7/7；IT-13 mobile 段 4/4 |
| T18 IT-14 既有契约 IT 适配 | IP-8 / IT-14（AC-25/28/29 回归） | 提交 `b96d364`；`MoeCatWatchContractIT` 5/5 全绿，断言条数不减（38 expect） |
| T19 IT-15 `MoeCatWatchPrototypeIT` 新建 + 回填 | IP-9 / IT-15（AC-25 / AC-30~33） | 提交 `b96d364`；`MoeCatWatchPrototypeIT` 7/7 全绿（断言 ①~⑥ 全落地、55 expect；④ 以 2/3 两组 normal 包样本兑现「卡数 == 清单数、不硬编码」）；integration-test.md IP-9 已回填 |

## 全量验证

- watch 套件 39/39 全绿（WatchScreen 13 + api-progress 7 + IT-13 4 + IT-14 5 + IT-15 7 + api 3）
- 全量 Jest：111 套件通过（3 skipped 既有）、667 passed / 0 failed
- `npx tsc --noEmit`：28 个既有基线失败（Device*/comm/me 域，与本需求零交集），零新增
- 服务端 / 设备端 / 打包脚本零改动（范围 = 移动端 UI 对齐，CHK-1），无平台配置落库项

## 阶段 C 六步取证核验结论

1. 集成点矩阵缺口 0（IP-9 已回填 IT-15）；2. 三条 IT 测试类全部实跑定位；3. 断言未弱化（IT-14 38 / IT-15 55）；4. 装配同构兑现（真装配 mountApp 全链不桩屏、应答经真实 sim 通道、不直喂 props）；5. 结构化产物断言深度达标（卡数==清单数 + 卡内封面 Image + 包名，变异判红成立）；6. AC-25/30~33 逐条 `grep` 命中带号测试（单测 + IT 双守护）。缺口四分类：missing/partial/contradicts 均为 0；unrequested 1 条已登记（见下）。

## 实现疑点与 unrequested 登记（留待人审 ④ 汇总）

1. **「按星期自动切换」自绘开关可点切换模式**（开 → week 包 / 关 → 首个 normal 包）：20261112「只读指示」口径与 20261113 双网格可达性的组合最小实现——week/normal 网格互切的唯一入口，选包语义不变（AC-32）。已记 T17 提交说明。
2. **IT-13（WatchClockThemeIT）适配超出 T18 任务卡文件范围**：其断言「七天预览取自包内 7 主题」与 AC-32 新口径冲突（实现暴露 SPEC 过时文本）；按 I-4.2 先回流 integration-test.md IT-13 断言① 句（随 TC-CHA-04 批次补记）再改测试。属范围扩展留痕，非静默扩围。
3. **星期卡封面统一取 week 包 `cover`**（`items` 无独立封面字段）；**normal 网格不含 week 包卡**（仅经开关进入 week 模式）。
