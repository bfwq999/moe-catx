# SPEC 完成报告：20261102_moecat-sleep 睡眠页（Moe-Cat 移动端）（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

> 本份只留档「这轮改了什么、能不能进下一阶段」，不承载规格/设计口径；有效现状以 **`specs/specs/sleep/specify/`（F-8 及配套设计份）** 为真源（2026-11-07 并入裁定后，本需求由 `sleep` 聚合根承载）。

## 第 1 轮 · 2026-11-06（独立组件新建 · 停在设计出口卡点）

- **触发与归属判定**：用户指令「原型目录：/home/leiyf/esp/moe-catx-20261019/moecat-app，按睡眠页签原型还原界面」；当时沿用 moecat-home/moecat-ai 先例新建独立组件 `specs/specs/moecat-sleep/`（七份：spec / checklists / design / data-model / mobile-ui / integration-test / quickstart，按 moecat-ai 口径不设 mobile api 份）。
- **要点**：本条与 moecat-home 不同——原型 `Sleep.dc.html` 与配套图片（`sleep-hero.jpg`、`noise-1..6.jpg`）已随工作区交付，视觉以原型取证、资源可真实登记；需求份 F-1~F-6 / AC-1~AC-19（全局连续）、INV-1~5、P-1~P-3、SC-1~3；确认区 CHK-1~6 / DEC-1~4 附推荐；REQ-1~3「发帧」按演示装置口径改写（CHK-1/CHK-5）；原型「睡眠主题」区块为 requirement 摘录遗漏、纳入 F-3（CHK-2）；依赖缺口两处（服务端 sleep 端点未定义 / 设备端命令执行归设备端 F-2/F-3）；零实现代码。

## 第 2 轮 · 2026-11-07（设计冻结）

- **触发**：用户指令「进入 moecat-sleep 实现」。
- **处置**：CHK-1~6 / DEC-1~4 **按清单 AI 推荐口径全量答复闭环**（CHK-1 本期 sim + 真实链路缺口登记；CHK-2 睡眠主题纳入；CHK-3 表盘设置纯导航 Watch；CHK-4 初始态 60/rain/star/未播放/剩余 3600 + 本地 1s tick + 回填校准；CHK-5 事件名 `sleep`、载荷均可选；CHK-6 7 图 ESM 真实登记 + 缩略图 SVG；DEC-1 落点 `src/moecat/sleep/`；DEC-2 `sleep` 分区；DEC-3 `sleep.*` 文案域 zh+en；DEC-4 `countdown.ts` 纯函数 + 登记模块单定时器）；checklists 分节删除、契约冻结；**CHG-01**：播放条进度默认值对齐 AC-15 算式（未播放且剩余 = 档位总秒数 → 0%）；集成点矩阵缺口 0，进 IMPLEMENT。
- **留档说明**：本报告在并入轮补写时发现被清空，本轮明细以 `changes.md` 本需求行「设计冻结」留档为准，本节为忠实转录；冻结轮对独立组件文件的改写随第 3 轮目录撤销不再单独留存（历史看 git）。

## 第 3 轮 · 2026-11-07（并入 sleep 组件 · 本轮落盘）

- **触发**：用户裁定「moecat-sleep 应该合并到 sleep 中去，重复了」——睡眠域 mobile 呈现与既有设备端 F-1~F-7 同属 sleep 业务域，独立组件重复。
- **落盘清单**（先需求侧后设计侧，全部在 `specs/specs/sleep/`）：
  - `specify/spec.md`：头部补 mobile 子工程与并入指针；REQ→F 映射表增行（REQ-1~5 → F-8）；新增 **F-8 Moe-Cat 移动端睡眠页**（能力表 ①~⑥ + MoeCat-AC-1~19 全局连续口径，引用写作 `F-8/AC-n`，独立于既有 F 内 AC 编号空间）；新增 P-4~P-6 三条移动端链路；关键业务实体补三行；文末新增「20261102_moecat-sleep 并入登记」节；CHG-01 随迁注记。
  - `specify/xiaozhi-esp32-mobile-ui.md`：**整份改写**为 Moe-Cat 睡眠页设计（六区块 / UI-C1~C5 / 落点树 / 变更记录），旧 20261022 版（旧小智 SleepScreen，shell 替换后不可达）退役。
  - `specify/data-model.md`：新增 **§7 移动端数据契约**（7.1 `sleep` 分区 / 7.2 资源 7 项 / 7.3 文案键集 / 7.4 `sleep` 事件登记 / 7.5 语义请求形状与依赖缺口）。
  - `specify/design.md`：新增「20261102_moecat-sleep 并入节」（一句话方案 / 结论 1~7 / 数据流与落点 / 依赖缺口 / 基线核对）；子工程表 mobile 行更新；变更日志补行。
  - `specify/integration-test.md`：矩阵新增 **IP-11**（移动端 sim 装配全链路，缺口仍 0）+ IT-11 六组断言 + 本期不做两条（真实联调缺口①、iOS/Android 真机）。
  - `specify/quickstart.md`：新增 **§7 移动端验证**（命令总表 / S-M1~M4 静态扫描 / P-M1 Web 冒烟 / IT 清单）。
  - `specify/checklists.md`：并入轮以**闭环留档**记入头注记（CHK-1~6 / DEC-1~4 冻结口径随迁、分节删除，无需重答）。
  - 台账：`specs/specs/specs.md`（sleep 行补并入口径、删 moecat-sleep 独立组件行）；`changes.md`（本行追加并入裁定）；`requirement.md`（注记改并入）；`.loop-state.json`（sleep 组件 pendingSteps 更新）。
  - **任务迁移**：冻结轮派生的 `tasks/tasks.md`（T1~T12）原样迁入 `specs/specs/sleep/tasks/tasks.md` 本需求分节（引用随并入修正：F-8 / data-model §7 / IP-11/IT-11 / quickstart §7 S-M 系）；原 `specs/specs/moecat-sleep/` 全目录删除。
  - **实现在途移交**：并入时发现实现会话已落盘 `src/moecat/sleep/` 十文件 + `src/assets/images/sleep/` 7 图 + `__tests__/sleep/` 四测试文件（T1 与 T2~T10 部分产物），tasks 勾选与测试证据尚未回填——随并入移交 `sleep` 组件 IMPLEMENT 流程续跑（回填勾选、补 IT-11 与 T12 总闸证据）。
- **AC 覆盖表**：F-8 / MoeCat-AC-1~19 全部随并入冻结（逐条设计条目与机判手段见 `spec.md` F-8 验收标准与 `integration-test.md` IP-11）；集成点缺口 **0**。
- **下一步就绪**：**IMPLEMENT 续跑**——按 `specs/specs/sleep/tasks/tasks.md` 本需求分节 T1~T12 核对在途实现、回填勾选与证据、补 IT-11 与 T12 验证总闸。

## 第 4 轮 · 2026-11-07（③ 独立复核收尾 + ④ 代码审核 AI 初审）

- **触发**：用户「继续」；重入读 `changes.md` 本行 + `sleep/loop-state.json` + `tasks.md` 本需求分节后发现：状态桥声称 T1~T12 全部完成，但 tasks 12 条仍全为 `- [ ]`；IT 文件与设计份仍用并入前编号 `IP-1/IT-1①~⑥`。按「勾选与代码现状冲突时以代码为准」独立复核，不轻信机器结论。
- **机器证据（本轮实跑）**：`npm test -- --runInBand` 47 套件 / 284 用例全绿（1 套件 7 用例 skipped 为 `MoeCatRealServerIT` 真服务端条件项）；`npx jest __tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 6/6；`npx tsc --noEmit` 0 错；`npx eslint` 定向 0 新增；`npm run web:build` exit=0（572 模块、7 图打包）；合规 grep（凭据 / 色值 / 帧通道原语 / 页面定时器与分区直写）各 0 命中；AC-1~19 逐号对账各 2~11 个带号用例。
- **③ 收尾修复（不改行为）**：tasks T1~T12 回填 `[x]`（12 条）；IT 用例与 `integration-test.md` 编号统一为 IP-11 / IT-11①~⑥；`src/moecat/sleep/` 10 文件与 `__tests__/sleep/` 测试头注释中并入前章节引用统一为 `data-model §7.x` / `design.md 并入节` / `mobile-ui.md`；改名与注释统一后全量复跑仍 284 全绿。
- **④ 独立初审（按 code-review 规程重写 `review/review.md` 本需求分节）**：8 块齐备、全文无表格、问题逐条六项 + 一行「评审结论」待填、C1~C4 各带「怎么查」；状态 **待填**、AI 不下通过结论。发现 Q1（**P2**·需求符合度：F-8/AC-5 合并窗口内连点边界无 AC/用例守护，IT 头注释仍引并入前旧判定句，证据 `spec.md:239` / IT `:6-7,24-28,125` / `moecat-app/spec.md:186`）、Q2（P3·tick 生命周期语义未立口径）、Q3（P3·播放/暂停请求取渲染快照）；阶段 C 复核据 Q1 把原「partial 0」修正为「partial 1」，其余 C2~C4 结论成立。
- **状态**：`loop-state.json` 置 `currentStep=REVIEW`、pendingSteps 记 Q1 待裁定与 ⑤ 前置；`changes.md` 本行追加④待裁定；本需求**未置已交付**、tasks 分节保留。
- **下一步就绪**：**不可进 ⑤**。阻塞点 = 人在 `specs/specs/sleep/review/review.md` 本需求分节逐条填写「评审结论」（Q1 必须关闭，Q2/Q3 可记录），并完成功能验证（Web 界面实看）、C1~C4 复核签字与总结论；P0–P2 关闭后按 I-4.4.1 处理 Q1 的规格回补（若裁定回 ② 改 SPEC，同步登记 `specs/feedback/` 候选），再进 ⑤ 用户验收测试（testcases.xlsx + P-M1 手验）与合入。

## 第 4 轮 · 2026-11-07（IMPLEMENT 续跑完成 · 实现归档）

- **触发**：第 3 轮移交的续跑指令（核对在途实现、回填勾选与证据、补 IT-11 与 T12 验证总闸），用户指令「所有阶段都自动执行完成」。
- **契约对齐核对**：在途实现与合并后 F-8 契约逐项核对一致——AC 判定内容不变（引用改写 F-8/AC-n）、IT-11 六组 = 原 IT-1 六组、S-M1~M4 = 原 S-1~S-4、CHG-01 随迁；实现零返工，仅按 lint 收敛两处（void 丢弃前缀 ×5、未用导入 ×1）。
- **T11/IT-11**：`__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 六组断言全绿（①渲染+CHK-4 初始态 ②交互+每次点击恰一次请求+播放条联动 ③虚拟时钟 3 秒恰减 3/减至 0 转停止/持续档不减 ④回填增量+未登记帧无变化 ⑤表盘设置纯导航零请求+返回状态保持 ⑥静态互证）；测试类已回填 `integration-test.md` IP-11。口径注记：AC-5「两次请求各自发出」在机制层 120ms 合并窗口语义下以间隔 > 窗口的连续点击验证（机制 moecat-app AC-18 承接，IT 内注释同记）。
- **T12 验证总闸**：`npm test` 全量 **46 套件 / 275 用例全绿**（基线 242 + 新增 33，0 新增失败）；`npx tsc --noEmit` 0 错；`npm run lint` 仓库 332→326（净减 6 = 修复项；sleep 域定向 lint 0 新增）；S-M1 色值 0 / S-M2 文案 0 / S-M3 页面禁用原语 0 / S-M4 登记点各恰 1 处。
- **阶段 C 完工检查（缺口四分类）**：以 F-8 全量 MoeCat-AC-1~19 做差——**missing 0 / partial 0 / contradicts 0 / unrequested 0**；每条 AC 均有带号测试方法（29 个，`grep AC-n` 可定位）；集成点矩阵 IP-11 缺口 0。机制层零修改核对：仅 `nav/registry.ts` Sleep 行替换（注册点①）与 i18n schema/locales 键集追加（DEC-3 登记口径），moecat-app 其余零触碰。
- **落盘**：`specs/specs/sleep/tasks/tasks.md` 本需求分节 T1~T12 全部 `[x]` + 完工证据块；`loop-state.json` pendingSteps 更新（F-8 完成记 doneSteps，组件级 S-7/运行级验证维持原口径）、lastVerify=PASS（F-8 范围）；`changes.md` 本行追加「实现完成」。**未清 tasks 分节、未删 loop-state**：组件级 IMPLEMENT 仍承接设备端在途任务，组件级收敛与清台由其完成时负责。
- **条件项与移交**：P-M1 Web 冒烟手验、iOS/Android 真机、语义请求真实联调（缺口①）、设备端命令执行观测（缺口②）——升级条件已登记，归 ⑤ UAT 与后续增量。**下一步 = ④ 代码审核**（AI 初审已记 `specs/specs/sleep/review/review.md` 20261102_moecat-sleep 分节；人工终审 + P0–P2 关闭 + ⑤ 验收由用户推进）。
