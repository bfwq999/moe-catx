---
feedbackId: FB-20261112-cross-tab-lazy-it-path
captureStage: UAT
triggerSource: 用户验收缺陷「点击首页设备进入设备详情，点击返回不生效」
deviationType: 规范漏洞
requirementId: 20261110_moecat-header（AC-52 返回契约）/ 20261102_moecat-shell（AC-6~8）
component: specs/specs/moecat-app
relatedSkills: specify, implement
status: 待挑选
---

# IT 编排只走安全顺序掩盖真实入口路径（同类第二次，升级门禁候选）

## 期望 vs 实际

期望（既有冻结契约）：AC-6~AC-8（子页返回逐层弹栈）与 AC-52（外壳返回按钮弹一层）在全部真实入口路径下成立。

实际：`navigateTo` 跨 tab 分支用一步嵌套语法 `navigate(tab, { screen: id })`；目标 tab 尚未被访问（bottom-tabs lazy、子栈 state 未初始化）时，react-navigation 把目标屏设为该 tab **栈根**（index=0、无历史）而非压栈——呈现正常但 `isFocusedInSubPage()`（要求 nested.index>0）判 false，返回恒无效。复现证据：冷启动首页跨 tab 一步进 DeviceDetail → 连续 3 次 goBack 全部无效（临时复现测试实测）；先访问过 me tab 根再进则一切正常。既有 IT-14（MoeCatHeaderBackIT）编排为「先切 Me 根 → 同栈压 Lang」的安全顺序，真实路径（冷启动从 home tab 一步跨 tab 压 me tab 子页）零覆盖，假绿交付。

## 根因归因

规范漏洞（门禁缺失，**同类 ≥2 次升级**）：与 `FB-20261112-moecat-switch-race-it-timing`（IT-15 先落镜像再注帧掩盖快照竞态）同型——集成测试编排把真实链路中「首次/竞态」路径人为替换为「已初始化/安全顺序」路径，测试全绿但真实用户路径失效。现有 integration-test 设计口径只要求「装配同构」（不桩容器），未要求「**编排路径同构**」（测试驱动入口必须与用户真实触达路径一致，含冷启动首次跨 tab、异步帧先到等首次态）。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `specify` skill（integration-test 设计口径）/ `implement` skill 阶段 B：增判据——「IT 编排路径同构」：凡导航/异步链路集成点，至少一条 IT 变体按真实用户首次触达路径编排（冷启动直接进入、跨 tab 一步压栈、帧先于状态到达），禁止全部变体走已初始化/安全顺序。
- `code-review` skill：审核导航/异步接收侧改动时，核对 IT 是否含「首次态/竞态态」编排变体。

## 修复走向（另立需求 20261112_cross-tab-back，I-4.2 正常回流）

契约零变更（AC-6~8 / AC-52 语义已在册，实现偏离）；修复落 `nav/index.ts` 跨 tab 分支改两步定向（方案 A，用户已拍板）；IP-17 补真实路径编排变体。
