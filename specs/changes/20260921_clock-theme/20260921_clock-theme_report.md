# specify 完成报告：20260921_clock-theme 时钟主题/钟表显示

> 需求级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史。
> 第 1~6 轮为事后补记（依据：本组件两份清单各条目的变更记录、`checklists.md` 迁移分节与 `review/review.md`），第 7 轮为本次实际执行。

## 第 1 轮 · 2026-09-21（新建，补记）

- 落盘清单：`changes.md` 本需求行；`changes/20260921_clock-theme/requirement.md`；`clock-theme` 的 `spec/spec.md`（F-1 钟表二级态、F-2 状态驱动模块、F-3 钟面内容与校时、F-4 板级绘制）与对应 TP；影响聚合根 1 个。
- 执行摘要：初始迁移落成第一批条目（钟表二级态、状态驱动模块、钟面内容与校时、面板绘制）及其测试点，口径沿用旧固件的既有实现。
- 下一步就绪：可进 plan。

## 第 2 轮 · 2026-09-23（修改，补记）

- 落盘清单：`clock-theme` 的 `spec/spec.md`（F-1 增可选入口开关、F-5 AI 会话入口自动会话、P-2 流程）、`plan/data-model.md` D4。
- 执行摘要：入口界面由固定钟表改为编译期可选（默认仍钟表），并补 chat 入口自动会话的两时机与一次性约束。
- 下一步就绪：可进 plan。

## 第 3 轮 · 2026-09-26（修改，补记）

- 落盘清单：`clock-theme` 的 `spec/spec.md`（F-3 增星期行、三行等间距默认坐标）、`plan/embedded2-ui.md` 页面布局表。
- 执行摘要：钟面由两行扩为三行并统一 1Hz 同步刷新口径。
- 下一步就绪：可进 plan。

## 第 4 轮 · 2026-09-28（修改，补记）

- 落盘清单：`clock-theme` 的 `spec/spec.md`（F-6 皮肤背景、F-7 刷新纪律、F-8 面板上屏通路、F-9 皮肤与表情互斥、F-10 资源与任务边界、P-3 流程）、`plan/data-model.md` D1/D2。
- 执行摘要：引入 EAF 时钟皮肤增量；确立降级优先与互斥两层保证，移除被判定冗余的暂停钩子。
- 下一步就绪：可进 plan。

## 第 5 轮 · 2026-10-16（修改，补记）

- 落盘清单：`clock-theme` 的 `spec/spec.md`（F-11 时钟主题更新消息应用内订阅、AC-16）、`plan/data-model.md` D3、`plan/embedded2-api.md` I7。
- 执行摘要：只落订阅与字段提取入口，下载—校验—翻槽—热替换本体列为后续增量。
- 下一步就绪：可进 plan。

## 第 6 轮 · 2026-10-19（修改 · 结构迁移，补记）

- 落盘清单：组件由旧四文件结构迁入聚合根五件套 `specs/specs/clock-theme/{spec,plan,tasks,checklists.md,review}`；`checklists.md` 增本分节留痕。
- 执行摘要：非新需求、无需求口径变化；修正旧 `tasks.md` T6/T7 与设计现状 D-clock-eaf-04 的矛盾为两层互斥保证；状态口径按真实进度置 `implementing`。
- 下一步就绪：本分节经人确认后删除。

## 第 7 轮 · 2026-10-19（修改 · 按 specify 新规范去符号复核整改）

- 落盘清单：
  - `specs/specs/clock-theme/specify/spec.md`（全篇按新规范改写，详见下）
  - `specs/specs/clock-theme/plan/unittest.md`（同步 TP-F12 口径至改写后的 AC-15）
  - `specs/specs/clock-theme/checklists.md`（`20261019_spec-restructure` 分节经人工确认后删除，改留痕节）
  - 无新增/修改组件；本轮**未改动** `plan/`（下沉的实现口径已由既有 `plan/plan.md` 第 4 节、`embedded2-api.md` I1~I8、`data-model.md` D1~D4 完整承载，核查无遗漏）
  - 本轮为修改既有需求，非新建；影响聚合根 1 个
- 执行摘要：
  - AI 自查自改 2 轮全过（第 1 轮改写、第 2 轮清除残留符号与文本残缺）。
  - 回写触及：`spec/spec.md` F-1~F-11 全部条目正文与 AC-1~AC-16 的验证手段锚点、P-1~P-3 流程章节、SC-1~SC-3、E1/E2 实体、新增「范围与非目标」章节、头部元信息；`unittest.md` TP-F12。
  - 具体整改项：① 修正头部需求台账回链死链（`../../../changes/...`）；② 全篇去实现符号（状态常量/函数/宏/文件路径/Kconfig/任务与内存参数），仅保留于 AC 验证手段作锚点，术语统一为「钟表界面态 / AI 会话界面态 / 皮肤容器 / 面板」；③「组件契约与不变量」改为纯业务口径（东八区呈现、不得中断动画），技术约束留在 plan；④ F-8、F-10 收缩为用户可观测口径，技术参数下沉；⑤ 实体补 `[← 需求ID]` 回链；⑥ 变更记录清理为 `<需求ID> <变更描述>`（去重复日期、去 `D-*` 决策号、去未来计划）；⑦ 每个 F-n 补 P1/P2/P3 优先级 + 为何此优先级 + 独立验收方式；⑧ 正文改为「系统必须…」断言句式；⑨ 新增「范围与非目标」；⑩ 澄清门禁闭环。
- 下一步就绪：澄清门禁已闭环，可进 plan（本组件已在 implementing，`plan/`、`tasks/` 现状不受本轮影响）。

## 第 8 轮 · 2026-10-19（修改 · 遗留坐标冲突已解决）

- 触发：第 7 轮遗留待办「跨工件坐标口径冲突」，经用户授权按实现现状定真值。
- 真值判定依据（以外工程事实源为准）：`xiaozhi-esp32-embedded2/main/clock/clock_app.cc` 的行偏移常量——时间 −56、日期 −8、星期 +40。即 spec 与 UI 份的口径正确，`plan/data-model.md` D2 的 week/date 默认值互换属笔误。
- 回写触及：`plan/data-model.md` D2（week/date 默认值互换纠正、表行顺序调整为 time/date/week 并与中线序列一致、追加变更记录）；`spec/spec.md` F-3 表下的冲突提示改回常规口径回指（不再标冲突）。
- 未改动：`spec/spec.md` F-3 三行数值、`plan/embedded2-ui.md` §2（二者与实现一致）；未改动任何实现代码。
- 下一步就绪：澄清门禁仍闭环，plan/tasks 现状不受影响。

## 遗留待办（历轮累计，未擅自处理）

- ~~**跨工件坐标口径冲突**~~ —— 已于第 8 轮解决。
- **`unittest.md` 其余条目的技术措辞**（TP-F2 `kBootEntryAiChat`、TP-B2 `vTaskDelete`、TP-X3 `kWeekDays[tm_wday % 7]` 等）本轮只同步了 TP-F12；是否与 spec 同口径去符号，建议在下一次涉及 F-2/F-3 的增量时顺带处理。
