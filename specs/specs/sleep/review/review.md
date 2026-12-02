# review/review.md — sleep（睡眠模式）

> 2026-10-28 随结构重写补建（原组件无 review/ 目录；本文件自补建时点起承载代码审核与验证留档，按需求 ID 分节）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md（头部 status 由 draft 校正为 implementing，依据见本快照）；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并）；plan/data-model.md → specify/data-model.md；plan/embedded2-api.md → specify/xiaozhi-esp32-embedded2-api.md（改名）；plan/xiaozhi-server-api.md → specify/xiaozhi-esp32-server-api.md（改名）；plan/mobile-ui.md → specify/xiaozhi-esp32-mobile-ui.md（改名）；plan/plan.md → specify/design.md；plan/quickstart.md → specify/quickstart.md；plan/unittest.md → specify/integration-test.md（IP-1~IP-9）；review/review.md 与 .loop-state.json 为本次补建（原组件均无）；spec/20261021_sleep-mode_report.md → 与 changes 台账不一致 → review/appendix_* 留档（先前轮次已建）。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 220 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：spec.md 头部 status 由 draft 校正为 implementing——原行为建纲时点状态，tasks S 节部分勾选 + 20261021_sleep-mode_report 留档 + 索引 2026-10-22 增轮记录证明已进入实现，按状态机口径校正并在 .loop-state.json 与本快照双留痕；.loop-state.json 为无旧值补建（status 取值依据即本条）。

## 20261102_moecat-sleep（F-8 · Moe-Cat 移动端睡眠页）

- 状态：**待填**（2026-11-07 ④ 代码审核 AI 独立初审清单已落盘；人在本分节逐条填写「评审结论」后改为 **已裁定**）。
- 需求/PR：`specs/changes/20261102_moecat-sleep/requirement.md` · 本轮会话实现产物（未提 PR、未推主干）。
- 覆盖范围：`specify/spec.md` F-8 / MoeCat-AC-1~19 · `specify/data-model.md` §7 · `specify/xiaozhi-esp32-mobile-ui.md` §1/§3 · `specify/integration-test.md` IP-11/IT-11 · `specify/quickstart.md` §7；冻结口径 CHK-1~6 / DEC-1~4（2026-11-07 设计冻结 + 并入裁定）。
- 冻结契约版本：2026-11-07 并入轮（`specs/specs/sleep/` 聚合根承载；独立组件目录已撤销）；机制层 `moecat-app` 契约只引用不复制。
- 目标工程基线：`xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款（本工程「跨工程基线」小节暂无 CB-n 条目 → 跳过基线项、不阻塞）；机制层 `moecat-app/specify/spec.md` AC-18（120ms 合并窗口）、INV-10/INV-11。
- 审核范围（交付物）：`src/moecat/sleep/` ×10、`src/assets/images/sleep/` ×7、`src/images.d.ts`、`__tests__/sleep/` ×5（含 `it/MoeCatSleepScreenIT.test.tsx`）、`src/moecat/i18n/{schema.ts,locales/zh.ts,locales/en.ts}` 键集追加、`src/moecat/nav/registry.ts` Sleep 行替换。
- **评审人**：
- **日期**：

### 1. AI 初审问题与人工裁决（只列有问题项；每条末尾留裁定行）

#### Q1 [P2·需求符合度] 合并窗口内连续点击的行为无 AC / 用例守护，且测试注释仍引用并入前旧判定句

- 关联：F-8/AC-5、F-8 边界穷尽（并发与重复）、机制层 `moecat-app/specify/spec.md` AC-18、IT-11②。
- 证据：`specs/specs/sleep/specify/spec.md:239`（F-8/AC-5 现行判定句）；`xiaozhi-esp32-mobile/__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx:6-7`（头注释仍引「AC-5 两次请求各自发出」）、`:24-28`（`flushRequests()` 等待 150ms）、`:125`（IT-11② 用例）；`specs/specs/moecat-app/specify/spec.md:186`（AC-18：120ms 合并窗口内只发最后一次）。
- 背景：并入前独立组件需求份 AC-5 判定句含「连续快速点击两档 → 两次请求各自发出（语义请求不经跨屏防抖合并掩盖）」；该判定句与机制层冻结的合并窗口语义相抵触，并入压缩 F-8 时未保留，也未改写成「由机制层承接」的书面声明。
- 代码/工件现状：F-8/AC-5 现只判「点击任一档位 → 网络桩恰好一次请求」；IT-11② 通过等待 150ms 跨过合并窗口来测「每次点击恰一次请求」；窗口内快速连点（实际只发末次值）既无 AC 判定、又无用例、也无书面豁免声明。生产行为由机制层 `comm.request` 的合并窗口决定，页面不感知。
- 为何是问题：现行验收无法回答「120ms 窗口内连点应发几次」这一可复现边界；真实端点就绪（依赖缺口①升级）后，若业务预期「每次点击都下发」则与机制层行为不符；⑥ UAT 也缺判据。属覆盖缺口 + 跨工件术语漂移，按 `partial` / P2 计。另按 I-4.4.1，若人裁定回 ② 改 SPEC，须同步反思对应 SKILL/总纲并登记 `specs/feedback/` 候选（不实时回补）。
- AI 建议：二选一由人裁定，不擅自改冻结契约——① 回 ② 在 F-8 边界穷尽补一句「窗口内连点按机制层 AC-18 合并（只发末次），跨窗口每次恰一次」，IT-11② 补一条窗口内合并用例，并同步更正 IT 头注释；② 书面声明该边界完全由机制层 AC-18 承接、本组件不重复验，仅更正 IT 头注释去掉旧 AC-5 引用。
- **评审结论**：

#### Q2 [P3·需求符合度] tick 生命周期语义未在 SPEC 立口径（切走睡眠 Tab 仍递减）

- 关联：F-8/AC-18（秒级递减）、F-8/AC-9（返回状态保持）、DEC-4（登记模块单一定时器）。
- 证据：`xiaozhi-esp32-mobile/src/moecat/sleep/SleepScreen.tsx:69`（`useEffect(() => startSleepTicker(), [])`）；`src/moecat/sleep/state.ts:142-150`（tick 只读分区 playing/minutes/remain，不看屏幕可见性）；机制层 bottom-tabs 非激活 Tab 保持挂载。
- 背景：F-8 只声明「播放中且具体分钟档每秒递减」与「切 Tab 返回状态保持」，未声明计时是否只在睡眠屏可见时进行。
- 代码/工件现状：首次进入睡眠 Tab 后定时器随屏挂载启动，切往其它 Tab 时屏不卸载 → 剩余秒数继续递减；等价于「睡眠定时在 App 存续期内持续走表」。
- 为何是问题：两种语义都自洽（持续走表 vs 仅可见时走表），但会影响真实计时结果、⑥ UAT 判定与需求解释；由实现替 SPEC 做了取舍，属需求口径欠明确（P3，不阻断）。原实现会话自审 O1 已记录为观察项，本轮独立复核升级为待裁定问题。
- AI 建议：接受现状并在 F-8 边界穷尽补一句「非激活 Tab 期间计时继续，App 存续期走表」；若业务要求「仅本屏可见时走表」，回 ② 立口径 + 改实现（按挂载/可见性事件停启 tick）。
- **评审结论**：

#### Q3 [P3·联调一致性] 播放/暂停请求参数取渲染快照，与分区读时翻转可能不一致

- 关联：F-8/AC-14（playing 翻转 + 一次上行请求）、MoeCat-INV-3（分区单源）、`data-model.md §7.5`（`POST /xiaozhi/app/sleep/play {playing}`）。
- 证据：`xiaozhi-esp32-mobile/src/moecat/sleep/SleepScreen.tsx:84-87`（`toggleSleepPlaying()` 后紧接 `requestSleepPlay(!sleep.playing)`）；`src/moecat/sleep/state.ts:89-91`（翻转读的是 `readSleep().playing` 当前值）。
- 背景：AC-14 要求点击后播放态翻转且请求参数与之对应；`sleep.playing` 是本次渲染的分区快照。
- 代码/工件现状：写分区在登记模块内读时翻转，请求参数在页面用渲染快照取反；同一渲染批次内两次点击、或推送回填帧与点击并发时，二者可能不一致（请求体 `{playing}` 与分区终态相反）。
- 为何是问题：本期 `sim` 回环不消费该参数故不暴露；真实端点就绪（依赖缺口①升级）后会下发错误播放态，属潜在联调缺陷（P3）。
- AI 建议：由人裁定是否本期修——建议把「翻转 + 取终值 + 发请求」收敛进登记模块一次读-写-发（页面只调一个函数），并补一条并发点击的 AC-14 派生用例；或书面登记为已知限制、升级时一并修。
- **评审结论**：

- 覆盖声明：五维逐维核验后，F-8/MoeCat-AC-1~19 其余条目、CHK-1~6 / DEC-1~4 冻结口径、S-M1~M4 机判项、安全与性能红线（无凭据落码、无外发、单定时器、无 Platform 分支）均已核验通过、无问题，不单列。原实现会话自审「Q1~Q5 全通过」结论经独立复核仍成立；其 O2（重复装配 warn×7，仅测试双装配出现）、O3（缩略图令牌色与原型色差，归 ⑥ UAT 校准）经复核维持「记录不阻断」，并在 ③ 收尾把并入后残留的注释章节引用与设计份 IT 编号统一（不改行为，全量测试复跑仍全绿）。
- 覆盖度小结（只列缺口）：F-8/AC-5 合并窗口内连点边界无 AC / 用例守护 → 计 P2（见 Q1）；其余无覆盖缺口；IP-11 缺口 0，本期不做四项均带升级条件。

### 2. 功能验证（开发负责人）

- 界面按 `specify/xiaozhi-esp32-mobile-ui.md` §1/§3 与原型 `Sleep.dc.html` 六区块实看：`npm run web` 起屏（或真机），核对头图与渐隐、定时六档、主题四档与表盘设置入口、白噪音六宫格、播放条选中态与联动、切 Tab 返回状态保持；不符合时按「是否触碰冻结契约」分流（不改接口/数据契约 → 就地改回 ③；需改 → 回 ② 重设计）。此项 AI 看不到渲染效果，留人实看。
- **评审结论**：

### 3. 跟踪代码执行（动态核查）

- **[AI ✓]** 全量单测：`npm test -- --runInBand` → 47 套件 / 284 用例通过（1 套件 7 用例 skipped，为 `MoeCatRealServerIT` 真服务端条件项），0 新增失败；含 `__tests__/sleep/` 5 个套件 32 用例全绿。
- **[AI ✓]** 集成测试：`npx jest --runInBand __tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` → `IT-11①~⑥` 六组 6/6 通过（渲染初始态 / 交互请求计数 / 虚拟时钟 tick / 增量回填 / 纯导航零请求 / 静态纪律）；改名与注释统一后复跑仍全绿。
- **[AI ✓]** 构建期：`npx tsc --noEmit` 0 错；`npm run web:build`（vite build）exit=0，572 模块、7 张睡眠图正确打包（仅既有 chunk >500kB 提示）。
- **[AI ✓]** 定向规范：`npx eslint src/moecat/sleep src/moecat/i18n src/moecat/nav/registry.ts` exit=0、0 新增告警。
- 人工异议（仅当不认同上述执行结果时填，附命令/文件:行）：

### 4. 合规检查（客观可判定项由 AI 实跑落证）

- **[AI ✓]** 凭据未硬编码：`grep -rniE 'password|secret|apikey|access[_-]?token' src/moecat/sleep/` → 0 命中。
- **[AI ✓]** 零色值字面量：`grep -rnE '#[0-9a-fA-F]{3,8}|rgba?\(' src/moecat/sleep/` → 0 命中；`__tests__/sleep/static-scan.test.ts` 5/5 通过（含扫描器变异判红自检）。
- **[AI ✓]** 页面零帧/通道/网络原语：`grep -rnE "t: ?'evt'|PushFrame|WebSocket|fetch\(|createChannel|sleep_timer|play_noise" src/moecat/sleep/*.tsx` → 0 命中；页面零定时器/分区直写同口径 0 命中（F-8/AC-19）。
- **[AI ✓]** 用户需求侧红线（工作区规则）：本需求为 RN 页面，无 DDL / 无 vp-config 调用 / 无实体配置，证据为交付物清单不含 `sql/`、`server/` 改动。
- **[AI ✓]** 注释中文：新增 10 个源文件与 5 个测试文件注释全中文（英文仅限标识符、测试名与类型名）。
- **[需人判断]** 语义请求路径 `/xiaozhi/app/sleep/*` 为依赖缺口登记值、本期 sim 回环验收是否接受（CHK-1 已冻结）；真实联调升级条件见 `data-model.md §7.5` / `integration-test.md` 本期不做表。
  - **评审结论**：
- 人工异议（仅当不认同某条 AI 判定时填，附 文件:行）：

### 5. 阶段 C 结果复核（AI 给推荐结论 + 证据 + 「怎么查」；人据此独立核验后确认/否决）

#### C1 AC 全覆盖 + 集成点全覆盖判定

- AI 推荐：属实。F-8/MoeCat-AC-1~19 逐条有实现 + 带号测试；`integration-test.md` IP-11 缺口 0 且 IT-11 测试类已回填并实跑六组；仅 Q1 所指「合并窗口内连点」边界未覆盖（计 P2）。
- 证据：本轮逐号对账 `grep AC-1..AC-19 __tests__/sleep/` 各 2~11 命中；`__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx:85,125,180,224,246,287`；`integration-test.md:28,110`。
- 怎么查：打开 `specify/spec.md` F-8 AC 列表逐条问「实现/带号测试/书面本期不做」三者是否至少有一；再 `grep -n "IT-11" __tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 看六组用例存在且无 skip；窗口内连点边界若在三处都找不到即判 Q1 成立（属实覆盖缺口）。
- **评审结论**：

#### C2 缺口四分类（含 unrequested 判定）

- AI 推荐：③ 阶段 C 声称「missing/partial/contradicts/unrequested 均 0」不完全属实——Q1 属 `partial`（覆盖缺口），应按 P2 登记；Q2 属需求口径欠明确（不作代码缺口）；Q3 属潜在风险（不作代码缺口）。本轮交付物均回链任务卡文件范围，未发现 `unrequested`。
- 证据：`src/moecat/sleep/` 10 文件均在 T3/T4/T6~T10 文件范围；`src/moecat/i18n/*` 与 `nav/registry.ts` 为 T5/T10 允许的登记点；Q1 证据同上。
- 怎么查：`git status --porcelain` 列本需求新增文件，逐个回链 `tasks/tasks.md` 本需求分节 T1~T12 的「文件范围」，回链不到即 `unrequested`；`partial` 须「AC 要了 + 代码/测试没做全 + 有书面声明」三者齐，Q1 缺的正是判定句与用例。
- **评审结论**：

#### C3 交付闸门 / 交付物

- AI 推荐：闸门未成立、也未误判归档——AC 全覆盖与 IT 落地 ✓，但 ④ 的 Q1(P2) 未裁定关闭、⑤ 用户验收未做、`changes.md` 未置「已交付」、`tasks` 本需求分节保留（12 条已勾 `[x]` 附证据），归档动作因此正确。
- 证据：`specs/changes/changes.md` 本需求行状态为「实现完成…待 ④ 代码审核与 ⑤ 用户验收」；`tasks/tasks.md:335-368` 12 条 `[x]`；`review.md` 本分节状态「待填」。
- 怎么查：核 `changes.md` 是否出现「已交付」、`tasks.md` 本需求分节是否已被清除——任一已发生而 ④/⑤ 未完即误判归档；`testcases.xlsx` 未生成属 ⑤ 产物、当前不算交付物缺失。
- **评审结论**：

#### C4 归档动作与证据一致性

- AI 推荐：③ 收尾归档动作正确（状态与分节保留同步）；本轮独立复核还修正了两处事实不一致：T1~T12 勾选状态（原 `- [ ]` 与「全部完成」证据冲突，按代码为准回填 `[x]`）、IT 用例编号与设计份引用（IP-1/IT-1①~⑥ → IP-11/IT-11①~⑥），并统一注释章节引用；改名后全量复跑 284 全绿。
- 证据：`tasks/tasks.md:335-368`；`__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx:2,83,85-287`；`integration-test.md:110`；`loop-state.json` lastVerify。
- 怎么查：`grep -n "^- \\[[ x]\\] T" tasks/tasks.md` 看本需求 12 条是否全 `[x]` 且证据块存在；`grep -n "IP-11\\|IT-11" __tests__/sleep/it/MoeCatSleepScreenIT.test.tsx integration-test.md` 看两侧编号一致；查不到即证据不一致。
- **评审结论**：

### 6. 评审结论与关闭状态

- P0–P2 关闭：Q1（P2）待人工裁定；P0 0 条、P1 0 条；P3 观察项 Q2/Q3 待裁定（记录不阻断）。全部 P0–P2 有人工结论并关闭后方可进入 ⑤ 用户验收测试与合入。
- 实现会话自审原「五维全通过」结论：独立复核后调整为「五维主线通过 + 1 条 P2 覆盖缺口 + 2 条 P3 待裁定」。
- **评审结论**（总结论由人签、AI 不给「通过」）：

### 7. 规则回补（每条 P0–P2 关闭必附「是否沉淀」判定）

- Q1 → 待裁定后判定：若裁定为「SPEC 工件漏洞型」（并入压缩时丢失边界判定句且无书面承接声明），落点 = 本组件 `specify/spec.md` F-8 边界穷尽 + `specify/integration-test.md` IP-11，并按 I-4.4.1 反思「并入压缩时旧判定句如何留痕」是否属项目无关流程纪律漏洞 → 登记 `specs/feedback/` 候选、不实时回补；若裁定为「机制层承接」，属一次性口径说明、不补（理由：机制层 AC-18 已冻结，本组件无需重复约束）。
- Q2 / Q3 → P3 观察项，暂不回补（理由：单条需求语义取舍，非跨需求通用红线；若后续同类复现再升级回补）。
- 回补失效复查：已读本组件历史分节「20261028_specs-rewrite 迁移快照」，无历史「规则回补」条款；本轮未再踩同类规范问题。


## 20261108_sleep-real-e2e 三端真实集成联调（③ IMPLEMENT 阶段 C 交付证据快照）

> 状态：**③ 交付闸门通过 · 需求分支已自动合并主干**（2026-11-08）。本分节承载 implement 阶段 C 完工检查与交付证据快照，供 ④ 代码审核在合并后主干上逐条复核；**AI 不下「通过」结论**。
> 需求原文 `specs/changes/20261108_sleep-real-e2e/requirement.md`；设计真源 `specs/specs/sleep/specify/`；本需求 `tasks/tasks.md` 分节已按阶段 C 归档清除，任务→AC→证据留本节快照，历史查 git。

### 1. 交付闸门三项（机器判定）

| 项 | 结论 | 证据 |
| --- | --- | --- |
| AC 全覆盖 | F-9 AC-1~12 逐条落地、无静默缺口 | 以 `specify/spec.md` 全量 AC 做差；下表任务→AC 映射；按 AC 号可 `grep` 到单测方法 |
| 集成点全覆盖 | IP-12 集成点矩阵缺口 0、IT-12 12 组断言实跑通过 | `specify/integration-test.md` IP-12 已回填 `TestSleepRealThreeEndIT`；`tests/it/` |
| 交付物齐备 | 三端代码 / 单测 / 集成测试 / 真实资源 / 设计份齐备 | 本分节 §2 / §3 |

### 2. 任务 → AC → 证据（清分节前快照）

| 任务 | 回链 AC / IT | 验证证据 |
| --- | --- | --- |
| T-76 两真实场景资源派生单测 | AC-11 | `tests/test_sleep_real_scenes.py` 4 passed |
| T-77 清单裁剪 + 第二真实场景资源 | AC-11 | `data/sleep/index.json` 恰 `rain`/`fireplace`；`fireplace/manifest.json` + `fireplace.mp3` + `clock.bin` 真实字节；`sleep_rain.sltp` 打包工具可复现（sha256 `f2a76c92…`） |
| T-78 五语义端点 AC 派生单测 | AC-1/6/7/9/10 | `tests/test_sleep_app_api.py` 6 passed |
| T-79 移动端真实通道单测 | AC-1/5/11 | `__tests__/sleep/it/MoeCatSleepRealChannelIT.test.tsx` passed |
| T-80 IT-12 测试类与起停 fixture | IP-12 / IT-12 | `tests/it/conftest.py` + `test_sleep_real_three_end.py`；12 passed |
| T-81 设备固件登录态改造 | AC-12 | `XIAOZHI_BOARD=qemu idf.py -B build-it build` 全绿；QEMU UART0 真实上行 |
| T-82 OTA 下发真实登录态 | AC-12 | `tests/test_ota_login_token.py` 3 passed；OTA `websocket.user_token` 由绑定用户经 `UserLogin` 签发 |
| T-83 五语义端点与统一响应体 | AC-1/6/7 | `core/api/sleep_app_handler.py` + `core/http_server.py`；IT-12 ①⑥⑦ |
| T-84 主题三态与服务端计时 | AC-9/10 | IT-12 ⑨⑩；app WS `s=11` `remain:60` → 72s 后 `s=13` `playing:false` |
| T-85 app WS `sleep` 帧 | AC-5 | `tests/test_sleep_app_ws.py` 4 passed；IT-12 ⑤ |
| T-86 移动端真实装配与两场景映射 | AC-1/5/11 | `App.tsx` / `state.ts` / `vite.config.mts`；Web 构建通过、eslint 0 problems |
| T-87 全链执行、IT 回填与证据 | AC-2/3/4/8 + IP-12 | **12 passed in 122.93s**；证据见 §3 |
| T-88 阶段 C 缺口：既有测试口径同步 | AC-11 回归 | `tests/test_sleep.py` / `test_sleep_theme_pack.py` 5 例改按两真实场景断言且强度不降；`68 passed` |

### 3. IT-12 实跑与真实证据

- 判据命令（唯一入口）：`/home/leiyf/.conda/envs/esp/bin/python -m pytest tests/it/test_sleep_real_three_end.py -v` → **12 passed in 122.93s**。
- 真实环境由 `tests/it/conftest.py::real_env` 自行拉起 / 停止：服务端 `18200`(设备 WS)/`18203`(HTTP)、QEMU `-nic user` + REPL `5597`、独立 `data/it_evidence/it_sleep.db`、独立测试 JWT 密钥；宿主既有 `8000/8003/8103` 一律不劫持；固件运行期临时改板级 `sdkconfig_qemu` 的 OTA 端口重编到 `build-it` 后逐字恢复。
- 十二组断言：① 统一响应体 ② 起播下发 + QEMU 上行 ③ 设备真实态与身份 ④ 停止链路 ⑤ app WS 帧结构 ⑥ 离线/未绑定错误 ⑦ 无 JWT 401 且零下发 ⑧ 三端进程时间戳同窗 ⑨ 主题三态 ⑩ 服务端定时到点停播 ⑪ 两真实场景各跑起播→停止 ⑫ 设备登录态与零鉴权白名单。
- 证据（`data/it_evidence/`，原始日志按 `.gitignore` 不入仓，结论留本节）：`http_calls.jsonl`（真实响应字节）、`app_ws_frames.jsonl`（真实 `sleep` 帧，`s=1`~`s=17`）、`server_stdout.log`（真实 `self.sleep.start/stop` 下发）、`qemu_uart0.log`（真实 `sleep-state-changed` 与状态机迁移）、`process_timestamps.json`（fixture/server/qemu 同窗、device_id `000000000003`）、`firmware_build.log`、`qemu_stderr.log`。

### 4. 回归结论与遗留风险

- 服务端定向：`tests/test_sleep.py` + `test_sleep_theme_pack.py` + `test_sleep_real_scenes.py` + `test_sleep_app_api.py` + `test_sleep_app_ws.py` + `test_ota_login_token.py` → **68 passed**；排除既有收集错误后全量 `389 passed / 9 failed`，9 条均为本轮无关的既有缺陷（7 条 `test_clock_package_resolve.py` 与 1 条收集错误 `test_clock_package_import.py` 均因 `build_clock_theme` 模块不可导入、2 条 `test_db_migration.py` 因 `duplicate column name: current_clock_package_id`）。
- 移动端：`pnpm exec jest` 全量 `386 passed / 2 failed`，2 条失败为 `__tests__/moecat/nav.test.tsx` 与 `__tests__/it/MoeCatNavIT.test.tsx` 的 `CommonActions.popToTop is not a function`（HEAD 既有代码，本轮未改 `MoeCatTabBar.tsx`）；`pnpm exec tsc --noEmit` 同一处既有类型错误；sleep 相关套件全绿、`pnpm exec eslint` 0 problems、`pnpm web:build` 构建成功。
- 遗留风险（不在本需求范围、未擅自扩围修）：上述 clock/迁移/导航/`popToTop` 既有缺陷；`popToTop` 在 Web 构建亦有 `IMPORT_IS_UNDEFINED` 警告，属生产运行时隐患，建议单独立需求处理。
- 端口由 8000/8003 改 18200/18203 属宿主既有实例占用的环境事实，未改变任何冻结契约；按 I-4.6「一次性环境/工具故障」不登记 feedback 候选。

### 5. ④ 代码审核待人工复核（C1~C4）

| 复核项 | 复核要点 | 人工结论 |
| --- | --- | --- |
| C1 阶段 C 完工检查判定 | 核 AC 全覆盖 / 集成点全覆盖 / 缺口四分类（F-1 `contradicts` P1 已由 T-88 补齐、F-2 `missing` P3 已回改设计份）是否属实 | 待人工裁定 |
| C2 缺口与 unrequested | 核 `sleep_rain.sltp` 重打包、`.gitignore` 证据规则、`app_ws.activity_timeout=300` 运行期配置是否有正当性、未越范围 | 待人工裁定 |
| C3 交付闸门与交付物 | 核 12 passed / 68 passed 证据真实性、`changes.md` 已交付与 tasks 分节清除是否与闸门成立同步 | 待人工裁定 |
| C4 归档动作与证据一致性 | 核 `loop-state.json.codeLocation=merged`、worktree 已清理、review 快照与 git 提交一致 | 待人工裁定 |

> ⑤ 用户验收测试用例 `specs/changes/20261108_sleep-real-e2e/testcases.xlsx` 尚未生成，由人工执行后落 `test-report.md`。

## 20261108_sleep-chip-layout 任务 → AC → 证据快照（③ IMPLEMENT 阶段 C）

### 任务与 AC 对应

| 任务 | 回链 AC / 集成点 | 证据 | 结论 |
| --- | --- | --- | --- |
| T28 测试先行 | F-8/AC-20、AC-21 | `__tests__/sleep/chip-layout.test.tsx` 两条 `test('AC-20 …')` / `test('AC-21 …')`；实现前实跑 2/2 判红（width undefined / 找不到行容器），实现后 2/2 转绿 | 真实执行生产代码断言渲染树，非读源码或关键词命中；另加 `height` 守护防「样式未展开」假绿 |
| T29 [P] 主题卡 | AC-20、AC-21 / UI-C3 | `SleepThemeCard.tsx`：`width: CHIP_WIDTH(84)`、去 `flexGrow`/`flexBasis`、`ScrollView horizontal` + `contentContainerStyle={styles.row}`（不换行） | 四档全保留、点击/选中态与文案键不变 |
| T30 [P] 白噪音卡 | AC-20、AC-21 / UI-C4 | `SleepNoiseCard.tsx`：同上口径，六项全在同一横向行容器、无第二行 | 六项封面与名称全保留、资源登记零改动 |
| T31 收尾回归 | AC-20、AC-21 / IT-11、集成点矩阵缺口 0 | 定向 3 套件 13 用例全绿；全量对账；`tsc` 基线对比；`eslint`；`web:build` | 零新增失败；IT-11 六组未弱化；本轮无新增跨单元集成点、矩阵缺口仍 0 |

### 机器证据（2026-11-08，均在需求 worktree 内跑）

- 定向：`pnpm exec jest __tests__/sleep/chip-layout.test.tsx __tests__/sleep/static-scan.test.ts __tests__/sleep/it/MoeCatSleepScreenIT.test.tsx --silent` → `3 passed, 13 passed`。
- 全量基线对账（各自单独串行跑，排除并行资源竞争干扰）：主干 `3 failed / 2 skipped / 70 passed / 75 suites`、`5 failed / 11 skipped / 430 passed / 446 tests`；worktree `3 failed / 2 skipped / 70 passed / 75 suites`、`5 failed / 11 skipped / 432 passed / 448 tests`。失败套件名完全一致（`__tests__/moecat/nav.test.tsx`、`__tests__/it/MoeCatNavIT.test.tsx`、`__tests__/it/DeviceApiIT.test.tsx`），差值恰为新增套件的 2 条全绿用例 → **零新增失败**。
- 并行跑两个全量套件时出现 flaky 超时失败（worktree 一度 9 failed suites），已按「隔离变量」纪律串行复跑取可信结论，未把 flaky 结果冒充为 PASS 或 FAIL。
- `npx tsc --noEmit`：主干 34 个既有错误、worktree 34 个，集合一致；本轮改动文件（`SleepThemeCard.tsx` / `SleepNoiseCard.tsx` / `chip-layout.test.tsx`）零类型错误。既有错误为 device 域 `status` 字段与 nav `popToTop`，按 I-8.5 不在本需求范围内修复，如实登记。
- `pnpm exec eslint src/moecat/sleep __tests__/sleep/chip-layout.test.tsx` → 0 错。
- `pnpm web:build` → `BUILD_EXIT=0`（react-native-web 下横向 ScrollView 可构建；既有 `popToTop` 警告为基线）。

### 一致性 / 范围 / 执行偏差登记

- 范围：仅两卡布局改动；定时卡、交互、请求、分区、文案键、资源、接口契约、数据模型、集成点矩阵零变更，与 `mobile-ui.md §6.1`、`design.md` 回流节、`spec.md` F-8/AC-20/21 一致。
- 方案取舍（固定 84px / 两卡均横滚承接溢出 / 定时卡不动 / 旧分支备份后删除重建）均由用户 2026-11-08 显式拍板，确认区无待裁定项。
- 旧分支 `xiaozhi-esp32-sleep` 唯一未合并提交 `5536d09`（仅 `specs/feedback/20261107_sleep-real-e2e-no-mock.md`）删除前已备份到 `refs/backup/xiaozhi-esp32-sleep-20261108`，可随时恢复。
- 执行偏差：本需求以单个原子提交交付（未按每一任务拆分为多组提交）；SPEC 文档先于实现落盘的时间序与内容一致性不受影响，此处如实登记供 ④ 人工复核。

### 待 ④ 人工复核

C1 AC-20/AC-21 是否被测试真实覆盖；C2 既有 34 个 tsc 错误 / 5 条全量失败是否确认为基线且不在本需求范围；C3 `changes.md` 已交付态、tasks 分节清除与闸门是否同步；C4 `loop-state.json.codeLocation=merged`、worktree 清理与 git 提交是否一致。

## 20261110_sleep-playback-controls 任务 → AC → 证据快照（③ IMPLEMENT 阶段 C）

### 任务与 AC 对应

| 任务 | 回链 AC / 集成点 | 证据 | 结论 |
| --- | --- | --- | --- |
| T-P1 暂停/恢复状态机 | F-8/AC-23、AC-24 / IP-13①② | `sleep_app_handler.py`：`_pause`/`_resume`/`_rebuild_timer` + 计时三表（`_TIMER_TASKS`/`_TIMER_MINUTES`/`_TIMER_DEADLINES`）；先红后绿（6 新增用例红→实现→绿，`b6be818`） | 暂停帧/恢复帧不带 remain；播放中重复 play 幂等（IT-12 无依赖，已核对） |
| T-P2 播放态白噪/主题切换 | F-8/AC-25 / IP-13③ | `handle_app_noise` 播放态复用 `_start_scene`（重发 start + 换泵）；`handle_app_theme` 下发结果校验（异常如实 auto_pushed=False）；4 用例红→绿（`44702b8`） | 非播放态维持只映射；服务端计时不被换泵破坏 |
| T-P3 终止推帧重置 | F-8/AC-26 / IP-13④ | `_real_stop` 推 `remain=档位总秒数`（档位未同步时缺省不带，疑点已记）；3 用例红→绿（`9fe3c90`） | 失败不伪装已停止（MCP 未就绪零推帧） |
| T-P4 移动端失败回滚与提示 | F-8/AC-27 / IP-13⑤ | `state.ts` 增 `snapshotSleep`/`dispatchSleepAction`（唯一写入口回滚）；`SleepScreen` 五点击走「快照→乐观写→dispatch」，失败屏内一行 `sleep.error.requestFailed`（`791007b`） | 分区形状零变更；离线提示优先；序号最新者胜 |
| T-P5 边界穷尽单测 | F-8/AC-23~27 | 持续播放档暂停/恢复、暂停期间定时/主题不破坏状态机；server 16 + mobile 3 用例名带 AC 号（`7985347`） | AC 号 grep 对账通过 |
| T-P6 IT-13 落地回填 | IP-13 / IT-13①~⑥ | server `TestSleepPlaybackControlsIT` 5 PASS（真 handler + 真 ffmpeg 泵）+ mobile `SleepPlaybackControlsIT` 3 PASS（三连跑稳定）；`integration-test.md` 回填实跑证据（`a37ea90`） | 矩阵缺口 0；设备侧真实链路归 IT-12 条件项 |

### 机器证据（2026-11-11，均在需求 worktree 内跑）

- server 定向：`pytest tests/test_sleep_playback_controls.py tests/test_sleep_app_api.py` → 22 passed；IT：`pytest tests/test_sleep_playback_controls_it.py` → 5 passed（真 ffmpeg 进程起停、自清无残留）。
- server 全量：`pytest tests --ignore=tests/it --ignore=tests/test_clock_package_import.py` → 446 passed / 9 failed，失败集合与 stash 基线逐条同名（clock_package_resolve×7 + db_migration×2 既有），零新增。
- mobile 定向：`jest __tests__/sleep` → 9 suites 51 passed；`jest __tests__/it/SleepPlaybackControlsIT.test.tsx` 三连跑 3 passed。
- mobile 全量：失败集合与基线逐条同名（`moecat/nav`、`MoeCatNavIT`、`DeviceApiIT` 共 5 条既有 flaky），零新增；`tsc --noEmit` 34 errors 与基线持平（全部 device/nav 域既有）；`eslint src/moecat/sleep …` → 0 错 0 警。
- IT-12 真三端（QEMU）本 worktree 实跑 ERROR 为**既有基线**（fixture 断言 bind 响应 `success` 字段 vs 服务端现行统一响应体 `ok/data`，早于本需求存在；stash 对照确认），设备侧真实链路按 IP-13 口径不并入 IT-13 结论，留 ④ 人工复核。

### 一致性 / 范围 / 疑点登记（供 ④ 人工复核）

- 不变量守护：`sleep` 分区形状与 `SLEEP_API_PATHS` 零变更；app WS `sleep` 帧字段集合零新增（仅语义收紧）；设备端 `self.sleep.*` 协议零变更；AC-22 离线守卫不变（离线 IT 全绿）。
- 疑点 1（AC-25 边界）：暂停态点白噪音按「非播放态只映射不下发」处理（设计未明写 paused 归类；IT-13⑥ 仅要求不破坏状态机）——若期望「暂停切噪音恢复后生效新场景」，须回 ② SPEC 补 AC。
- 疑点 2（AC-26 边界）：未设定时即终止时档位未同步给服务端，推帧缺省不带 `remain`（移动端保持本地档位总秒数，分区终态仍满足 AC-17）；若要求服务端必推档位总秒数，须移动端起播时同步档位（回 ② SPEC 补契约）。
- 疑点 3（AC-25 主题校验）：`send_xiaozhi` 无回执契约（内部吞错恒返回 None），handler 层「真实下发结果校验」= 调用未异常即 auto_pushed=true；真实热替换生效判定归设备端（IT-12 条件项）。
- 既有基线登记：IT-12 bind 断言漂移、server clock/db_migration 9 失败、mobile nav/DeviceApi 5 失败、tsc 34 错——均早于本需求，未在本需求内静默修复（范围纪律）。

## 20261112_sleep-switch-effective 任务 → AC → 证据快照（③ IMPLEMENT 阶段 C，清分节前落盘）

### 任务与 AC 对应

| 任务 | 回链 AC / 集成点 | 证据 | 结论 |
| --- | --- | --- | --- |
| T-28 server 单测先行（起播场景四分支） | F-9/AC-13 | `test_sleep_playback_controls.py` 4 用例（`test_AC_13_20261112_*`）先红：真实形状起播取最近选择失败（manifest=rain + 主题=fireplace 错配日志复现） | 红→绿 |
| T-29 mobile 单测先行（主题映射） | F-8/AC-28 | `__tests__/sleep/state.test.ts` AC-28 映射表全量用例；三处旧契约断言（theme 原样上送）更新 | 红→绿 |
| T-30 server `handle_app_play` 场景来源收口 + pack≡scene | F-9/AC-13 | `sleep_app_handler.py`：场景 = 显式 noise → `_SELECTED_THEME` → rain；`theme_pack_url` 恒取场景 id；定向 27/27 绿 | passed |
| T-31 mobile 主题四档映射实现 | F-8/AC-28 | `state.ts` `SLEEP_THEME_SCENE_MAP`（与 `toRealSceneId` 同址单点）+ `requestSleepTheme` 发映射 id；sleep 套件 52/52 绿、tsc 35 错与 master 基线持平、定向 eslint 0 | passed |
| T-32 IT-12/IT-13 形状订正 + 断言⑦⑧落地 | IP-13⑦⑧、IP-12⑨ | IT-13 新增 `test_IT_13_7`（四分支真 ffmpeg 泵）6/6 绿；IT-12 形状订正 + conftest bind 对齐 `{ok,data}`（20261110 登记基线漂移修复）+ test_10 窗口内等待 playing=false；IT-12 12/12（121.70s，真服务端 + QEMU 真固件）；证据落 `data/it_evidence/`（http_calls.jsonl / app_ws_frames.jsonl / qemu_uart0.log / firmware_build.log / process_timestamps.json） | passed |
| T-33 设备端回归与文档收口 | 本需求独立验证出口 | embedded2 host 全量 21 模块（sleep 绿；clock `clock_pack_roundtrip` / digital_human `test_rig_pack` 为既有基线、master 对照同源零交集）；moe 板 `idf.py build` EXIT=0；IT-12 build-it QEMU 固件构建成功；tasks 勾选 + 本快照 | passed |

### 机器证据（2026-11-12/13，均在需求 worktree 内跑）

- server：定向 `pytest tests/test_sleep_playback_controls.py tests/test_sleep_app_api.py` → 27 passed；IT-13 `pytest tests/test_sleep_playback_controls_it.py` → 6 passed；全量 `pytest tests --ignore=tests/it --ignore=tests/test_clock_package_import.py` → 536 passed / 2 failed（`test_db_migration` ×2 既有基线，与 20261110 轮登记一致，零新增）。
- mobile：`jest __tests__/sleep` → 9 suites 52 passed；`jest __tests__/it/SleepPlaybackControlsIT.test.tsx` → 3 passed；`tsc --noEmit` → 35 错与 master 基线逐条同源（sleep 域零错误）；`eslint src/moecat/sleep` → 0。
- embedded2：`test/run_all_host_tests.sh` 全量 → sleep 等 19 模块绿，clock/digital_human 失败为既有基线（master 对照：clock 同败；digital_human `test_rig_pack` 在 master 已由 dh-lipsync-active 修复、worktree 停于旧基线，与本轮零交集）；moe 板 `idf.py build` EXIT=0。
- IT-12 真实三端：`pytest tests/it/test_sleep_real_three_end.py` → **12 passed in 121.70s**（自起真实服务端 18200/18203 + QEMU 真固件 REPL 5597，全链真实形状）。

### 一致性 / 范围 / 遗留观察（供 ④ 人工复核）

- 契约对齐：起播请求形状按冻结契约 `{playing}`（server-api §1.7 原文）订正测试侧；`body.noise` 显式分支兼容保留并单列用例；设备 `self.sleep.*` 协议零变更；`sleep` 分区形状与帧字段零新增。
- 范围内基线修复（已留痕）：IT-12 conftest bind/set-default 断言 `{success}` → `{ok,data}`（20261110 轮 review 登记的既有基线漂移，属 IT 与真实服务端形状对齐、本需求 T-32 同族任务）。
- 遗留观察 1（不阻断）：IT-12 首跑暴露设备端回执可被主题下载长任务排队 ~73s 后送达（QEMU + 真实下载环境；test_10 已改为窗口内等待，服务端到点停播由 s=14/15 帧证实）——真机端「定时到点停播」的用户可感知时延归 ⑤ 真机验收观察。
- 遗留观察 2（不阻断）：全量 server 套件中打包工具用例会就地重写 `data/sleep/rain/sleep_rain.sltp`（权威主题资产被测试副作用改动，已还原）——测试写权威资产目录属卫生问题，建议后续轮收敛（本轮不动，避免范围扩缩）。
- DEC-S1/S2 为实现期采推荐项裁定（用户未及答复，I-8.7 连续自主执行段），依据与备选取舍见 `specs/changes/20261112_sleep-switch-effective/requirement.md`，请 ④ 逐条复核。
- 规范漏洞回流：`FB-20261112-sleep-it-request-shape`（`specs/feedback/`，待挑选）——IT/E2E 请求形状须取自真实客户端调用点。

## 20261117_sleep-converge-real 任务 → AC → 证据快照（③ IMPLEMENT 阶段 C，清分节前落盘）

### 任务与 AC 对应

| 任务 | 回链 AC / 集成点 | 证据 | 结论 |
| --- | --- | --- | --- |
| T-34 单测先行 state/chip-layout | F-8/AC-7, AC-8, AC-11, AC-12, AC-17, AC-28 | `__tests__/sleep/state.test.ts` + `chip-layout.test.tsx` 收敛口径（初始 rain/rain、两档合法集==真实场景集、直发 id、回填同名不归一）；先红 17 failed / 33 passed | 红→绿 |
| T-35 单测先行 装配/导航侧 | F-8/AC-9, AC-10；IP-11/IT-11、IP-13/IT-13 | registrations 两档封面、IT-11①~⑤ 收敛改写（⑤=无入口/无子屏+注册表 28 行）、RealChannelIT 直发口径、nav 28/27/22、HeaderIT 22（先红） | 红→绿 |
| T-36 state.ts 收敛实现 | F-8/AC-7, AC-8, AC-11, AC-28 | `state.ts`：`SLEEP_NOISE_IDS`/`SLEEP_THEME_IDS`→`['rain','fireplace']`、删 `toRealSceneId`/`SLEEP_THEME_SCENE_MAP`、请求体直发、回填去归一；state.test 13/13 绿 | passed |
| T-37 文案键集收敛 | F-8/AC-8, AC-11（显示名侧） | i18n-entries 两档化、删 screenTheme/screenTitle/screenHint；zh「雨夜/暖光、雨声/壁炉」en「Rainy Night/Warm Glow」；tsc 键集兜底过 | passed |
| T-38 主题卡两档 SVG + 删入口 | F-8/AC-7~9, AC-20, AC-21 | `SleepThemeCard` RainDial/FireplaceDial（全令牌，warn→err 火焰渐变）、删 onScreenTheme/胶囊；`SleepScreen` 删 navigateTo；chip-layout+state 15/15 绿 | passed |
| T-39 注册面收敛 | F-8/AC-9, AC-10；IT-13 | index.ts 登记 7→3、删 `SleepThemeSettingsScreen.tsx`、registry 删行（28 行）、删 `nav.title.SleepTheme`、退役 noise-2/3/5/6.jpg；补漏 OfflineHintIT fireplace 档 | passed |
| T-40 全量回归与回填 | 本需求独立验证出口 | `pnpm test` 失败 18 条==基线 21d8915b 集合（零新增）、`tsc --noEmit` 23 条==基线、eslint 触及路径零告警；IT-11/IT-13 实跑证据回填 `integration-test.md` | passed |

### 机器证据（2026-11-17，均在需求 worktree 内跑）

- mobile 定向：`npx jest __tests__/sleep __tests__/moecat/nav.test.tsx __tests__/it/MoeCatNavIT.test.tsx __tests__/it/MoeCatHeaderIT.test.tsx` → 65/66 过（余 1 = 主干既有 IT-13⑥，DeviceDetailScreen 注释命中自绘扫描，与本需求零交集）。
- 全量对账：`pnpm test` 失败标题集合与基线 `21d8915b` 完全一致（18 条，device/me 域主干在途欠账，本轮零新增、零消除）；`npx tsc --noEmit` 23 条==基线集合；`npx eslint`（sleep/nav/触及测试）零告警。
- IT-11 六组断言实跑全过并回填 `specs/specs/sleep/specify/integration-test.md`（TC-CHA-02 → done）；moecat-app IT-13 重跑 ①~⑤⑦ PASS（22 屏）并回填其 integration-test.md。
- moecat-app 契约文档同步（CHK-1 定稿）：data-model §7 删行 26→25、mobile-ui §1.3.1/MC-1/MC-2 21→20 屏、spec.md F-2/AC-20（应为 AC-50）/实体表计数回退、integration-test IP-13、quickstart S-10③——各份带变更记录留痕。

### 一致性 / 范围 / 遗留观察（供 ④ 人工复核）

- server / embedded2 零改动（冻结口径）；设备 `self.sleep.*` 协议、`sleep` 分区形状、帧字段集合零变更。
- 存量违规文件 `moecat-app/specify/xiaozhi-esp32-mobile-api.md` 按 moecat-app 20261110 冻结口径零改动（其 `SleepTheme`/26 项残留随已登记 feedback 候选另立需求清理）。
- 遗留观察 1（不阻断）：moecat-app 屏数文档与代码计数存在**既有欠账**——代码注册表实际 29 行（含 RemindEditor/Timezone/RoleSelect），moecat-app 文档 26 项口径缺三行登记；本轮仅按 CHK-1 做「删 SleepTheme 行 + 计数回退」（26→25），未扩范围补齐三行；建议 ④ 登记、另立文档对账需求。
- 遗留观察 2（不阻断）：主干既有 IT-13⑥ 静态扫描失败（DeviceDetailScreen.tsx 注释命中自绘返回扫描）与 tsc 23 条基线错误（DeviceRecord.status 等）均属 device 域在途欠账，本轮未动、不弱化。
