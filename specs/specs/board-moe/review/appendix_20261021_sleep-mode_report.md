# specify 完成报告：20261021_sleep-mode 睡眠模式（board-moe 组件）
> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

## 第 1 轮 · 2026-10-21（修改 · 关联需求 20261021_sleep-mode）
- 落盘清单：`changes.md` 本需求行（与 sleep 组件同行，不重复建组件索引）；本组件 `spec/spec.md`（REQ→F 映射表追加 REQ-11→F-6；新增 F-6 按键输入（BOOT 手势归一）+ AC-15/AC-16；未闭环候选按键项标记已立 REQ）、`plan/unittest.md`（+TP-16/TP-17）、`spec/checklists.md` 本需求分节（无待澄清项留痕）
- 执行摘要：AI 自查自改 2 轮全过——第 2 轮按 CHK-1 答复「设备无本地音源」将 keymap 由三手势（含双击白噪音切换）裁剪为单击/长按两项，AC-15/16、TP-16/17、checklists 同步；AC 编号顺延 AC-15/16，无撞号
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 CHK-4/6/7 答复闭环后可随主需求进 plan

## 第 2 轮 · 2026-10-22（增轮 · DEC-4 配套 PWM 背光）
- 落盘清单：本组件 `spec/spec.md`（F-4 增补 AC-17：圆形屏背光 0..100 级 PWM 调节 + 框架亮度设置入口覆写）、`plan/unittest.md`（+UT-18）、`spec/checklists.md`（本需求分节补充 PWM 背光落点说明）
- 执行摘要：按「需求变更先改 spec」纪律，DEC-4（brightness 命令落地）采纳推荐后先补板级规格再实现；AC 编号顺延 AC-17（F-4 域，与 F-6 的 AC-15/16 不冲突）
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 clarify/DEC 均已闭环，可随主需求进 tasks
