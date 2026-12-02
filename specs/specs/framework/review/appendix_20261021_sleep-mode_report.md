# specify 完成报告：20261021_sleep-mode 睡眠模式（framework 组件）
> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

## 第 1 轮 · 2026-10-21（修改 · 关联需求 20261021_sleep-mode）
- 落盘清单：`changes.md` 本需求行（与 sleep 组件同行，不重复建组件索引）；本组件 `spec/spec.md`（F-3 新增 AC-73：板级输入语义集合追加睡眠切换意图一项，事件名映射覆盖、既有语义零改判）、`plan/unittest.md`（+UT-76，覆盖对照表补 AC-73→UT-76）、`spec/checklists.md` 本需求分节（无待澄清项留痕）
- 执行摘要：AI 自查自改 2 轮全过——第 2 轮按 CHK-1 答复「设备无本地音源」将新增语义由两项（睡眠切换/白噪音切换）裁剪为一项（睡眠切换），AC-73/UT-76/checklists 同步；AC-9 设备 EventId 文件计数不受影响（Board 单文件内增 id，不新增设备基类头）
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 CHK-4/6/7 答复闭环后可随主需求进 plan
