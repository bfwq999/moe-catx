---
feedbackId: FB-20261113-watch-prototype-baseline
captureStage: SPEC
triggerSource: 用户实时纠正「时钟主题没按界面原型来 /home/leiyf/esp/moe-catx-20261019/moecat-app/」（2026-11-13）
deviationType: 规范漏洞（门禁缺失：设计份未强制登记原型事实源路径与「对齐基准」拍板）
requirementId: 20261112_watch-align-themes（口径推翻轮）；关联存量组件 clock-theme
component: specs/specs/clock-theme
relatedSkills: specify, constitution
status: 待挑选
---

# 有原型事实源时，「对齐基准」不得由 AI 默认选「冻结契约优先」

## 期望 vs 实际

期望：需求带界面原型时（本次原型事实源 = `/home/leiyf/esp/moe-catx-20261019/moecat-app/design/project/Watch.dc.html`，同目录另有 27 个原型页），设计份须**显式登记原型事实源路径**，界面元素逐项对齐原型（文案、布局、控件形态、色值、圆角尺寸），且「对齐基准取原型还是取冻结契约」由用户拍板。

实际：

1. **20261112 轮用户原话已含原型路径**：该轮需求台账原文第 2 条即「没有按原型 /home/leiyf/esp/moe-catx-20261019/moecat-app 来」，而当轮 DEC-3 定「**对齐基准 = `mobile-api.md` §2 冻结契约（非原型 HTML 逐像素）**」，并据此交付了 Watch 屏——**用户当时已给出原型事实源，AI 单方面把基准从原型改成契约并据此实现**。本轮（20261113）用户重提同一句「时钟主题没按界面原型来」，属**上一轮未按用户已明确的原型事实源实现**，不是用户改主意。
2. `specs/specs/clock-theme/specify/mobile-api.md` §2「对齐基准（DEC-3 定稿）」与 `spec.md` AC-25（Watch 屏呈现口径）均未登记原型事实源路径，实现（`src/moecat/watch/WatchScreen.tsx`）产出的 Watch 屏与原型差异显著：圆形预览无主题色描边/外发光/径向渐变、无四款表盘样式（经典/极简/指针/晨昏）区分、七天与四款表盘未落成 4 列网格卡片、开关无副标题与卡片容器、底部应用按钮非三色渐变。
3. 服务端 `data/clock/index.json` 的「经典款 / 极简款」两包仅是**包名**，视觉复用既有猫娘主题（`default` / `sunday`），与原型两款的视觉无关；原型的「指针款 / 晨昏款」在全工作区无任何包与主题资源。
4. 固件侧（`xiaozhi-esp32-embedded2/main/clock/`）是通用 CLKP 渲染器（底板 JPEG + 布局 JSON + 发光/热气/眨眼动态），**无表针绘制能力**，故「指针款」的真机呈现尚无载体。

## 根因归因

1. **规范覆盖盲区（主因）**：`specify/references/ui-design.md` §4.6「原型逐元素穷尽对账表」的触发条件写「本需求**有原型 / 设计稿**等用户可见文案事实源」，但该参考件**只在写 `<子工程>-ui.md` 时强制读取**；`clock-theme` 组件的前端设计份是旧式命名的 `mobile-api.md`（见 `20261110-mobile-frontend-ui-design` 候选），不触发 §4.6 → 组件既有的原型事实源与逐元素对账**没有任何门禁覆盖**，AI 因此可以单方面把对齐基准从「原型」改成「冻结契约」而不被拦截。
2. **AI 单方面改基准（执行偏差）**：用户当轮已给出原型路径，AI 未把「原型事实源路径」写进设计份、也未向用户确认对齐基准，即在 DEC-3 定「非原型逐像素」；DEC 的「对齐基准」选项本应进入待裁定清单（CHK/DEC）由人拍板，却被 AI 直接采纳——**缺少「对齐基准类决策必须由用户拍板」的判据**。
3. **纯设计纠正部分不属本候选**：DEC-3 本身是设计决策，被用户推翻后按 I-4.2 正常 SPEC 回流（先改需求份/设计份再改实现），**不作为 feedback 落点**；本候选只承载「门禁缺失 / 覆盖盲区」这一可沉淀部分。
4. **存量设计份命名遗留（旁证，不在本候选落地范围）**：`clock-theme` 的前端设计份仍名为 `mobile-api.md`（前端本应出 `-ui.md`），相关候选见 `20261110-mobile-frontend-ui-design.md`，本条不重复登记。

## 回流落点建议（候选，由用户挑选，AI 不擅自回补）

- `specify/references/ui-design.md` §4.6 触发条件与适用范围：**不再只绑 `<子工程>-ui.md`**，改为「本需求存在界面原型事实源即触发」——含旧式命名的前端设计份（`*mobile-api.md` 等），并要求该份**登记原型文件路径与页名**。
- `specify/SKILL.md`（步骤 3 需求澄清 / 步骤 4 设计出口卡点）增一条判据：需求**存在界面原型事实源**时，设计份头部须登记原型路径，且「对齐基准」属**必须由用户拍板的 DEC**（选项含「按原型逐元素对齐」与「按冻结契约」），**AI 不得单方面默认**。
- `constitution/SKILL.md` I-9 自检清单增一句可 grep 判据（项目无关、跨阶段通用）：设计份中出现「对齐基准」类措辞时，须能 grep 到原型文件路径与用户拍板结论。
- 按三层路由判定：本条「离开本工程仍成立」，属项目无关流程纪律，**只进 speckit 包的 skill / 总纲**，不写各工程 `AGENTS.md` 的 `CB-n`。
