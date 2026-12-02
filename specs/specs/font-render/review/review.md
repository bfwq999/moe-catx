# review.md — font-render 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `UT-n`/`TP-n` 为旧 `plan/unittest.md` 编号（历史语境），旧编号 → 新落点映射见 `../specify/integration-test.md` 文末表。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮 VERIFY 结论按旧 `.loop-state.json` rounds 逐轮归档、**不伪造不美化**；组件现状以 `../specify/` 为准。命令判据见 `../specify/quickstart.md`。

## 首轮路线定稿 + 三次同源追加（REQ-1~12，2026-09-25，规格轮）

- 同日四段：初版（LVGL 全量显示栈 + lv_font_conv 原生字体，REQ-1~6）→ 同源追加矢量修正（REQ-7~10，D-FONT-04 推翻 02/03）→ 追加移除点阵（REQ-11/D-FONT-06）→ 追加加载上移应用层（REQ-12/D-FONT-07）。均为用户直接拍板（旧 loop-state decisions 留痕），无独立 VERIFY。

## 实现轮 rounds-1（T-10/11/12，2026-09-25）VERIFY：**构建面通过、运行验证待做**
- 据旧 loop-state：`LV_USE_TINY_TTF` 开启；fonttools 生成 46KB `font_puhui_subset.ttf` 烤入 assets 分区；引擎改全局矢量字体指针 + `SetFontSize` 任意缩放、blit 改读 A8；两板 Init 加载（当时板级加载，后被 T-15 上移）。QEMU 板构建通过、旧 20px 点阵移除。
- 遗留（轮记原文）：待运行时确认 `/assets/font/` 加载日志与"hello 同位置重叠"问题复现观测。**未判 PASS。**

## 实现轮 rounds-2（T-14 并帧，2026-09-25）VERIFY：**构建 PASS**
- 独立 `components/display_font/` 撤销、并入 `framework/display_font/`（裸名头经 PUBLIC INCLUDE_DIRS 传递、各板 include 零改动）；framework 承担 lvgl 依赖（^8.3.0——即版本线漂移偏差①的落地现场）与源/头/REQUIRES 登记。QEMU 板构建通过（libframework.a 含字体源）。
- 遗留（轮记原文）：T-13 QEMU 上屏运行时验证仍待做。

## 实现轮 rounds-3（T-15 加载上移，2026-09-25）VERIFY：**PASS（AC-12 全项）**
- 两板显示实现移除加载调用与字体路径字面量；`main/application.cc` 常量化承载、`SetupEventListeners()` 开头加载（时序依据 framework 装配序"存储已挂载、板级未初始化"唯一切口）。
- 证据（轮记原文口径）：① grep 断言板级命中 0（应用层 2 处）；② QEMU 板与 1.75C 板构建均通过；③ QEMU 实跑 30s（直调 qemu-system-xtensa、端口 5595 段避开用户 5555/5557）：`tiny_ttf font ready, size=40`(822ms) 先于 `display ready`(852ms)、启动文案上屏正常、无 panic/abort、状态机 Booting→Running。
- 轮记 next_goal：补 T-13 上屏细节观测（AC-7/8/9 行为口径）与 hello 重叠复核；spec 整体保持 implementing。**该目标此后未再以 loop-state 记录**（见下两节的如实留痕）。

## 无轮次记录的实施演进（2026-09-26 ~ 2026-10-14）——迁移核实补记

- **双套字体回落（2026-09-26，git 提交 `117d925`"应用端"带出）**：单套 `font_puhui_subset.ttf`（46KB）→ 拉丁主字体（20KB）+ Droid Sans Fallback 中文常用字回落（~1MB）两套；`DisplayFontLoadCJKFromFile`、显式数组回落（LVGL 8.x 无 next 成员）、像素直存度量口径同步落地。**过程缺陷（如实）**：该轮未追加 requirements REQ、未记 loop-state rounds——实现先行、spec 未回补，违反顺序铁律后半段；旧 requirements.md 文件时间戳 2026-10-19 的修订仍未承载双套口径（以最新旧文核对确认）。本次迁移以 REQ-14/AC-14 + 偏差③后补录闭环。
- **堆预检降级（2026-10-13/14，git 提交 `795e5d4` 带出）**：无 PSRAM 降级启动时 CJK 字体缓冲 `vector::resize` 超堆 → `-fno-exceptions` 下 new 失败经 stub abort → 启动重启循环、一级状态永不达 running。修复：零依赖纯函数预检（不足即告警跳过，合"加载失败不阻断"契约）+ host Unity/CTest 单测（`test/display_font/`，2026-10-14 补测试点）。**同样未记 loop-state**；本次迁移以 REQ-13/AC-13 + 偏差⑥补录闭环。
- 同期 board-moe 接入同管线（第三消费者；board-moe 组件迁移进行中，本组件只登记联动，不代其判定）。

## 20261020_font-render 结构迁移 + 实现对齐（2026-10-20）

- **AI 初审（本轮按任务纪律仅 grep/read，未跑构建/测试/运行）**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + .loop-state.json）；REQ-1~12 全量映射 F-1~F-7 + 基线/约束，映射表见 spec.md 开头；AC-1~12 原号零变更（AC-2 历史口径留档不执行）、新增 AC-13/14；TP-1~15 新建并全覆盖。
  - 对齐核实（代码为事实源，逐项复跑 quickstart §2 静态判据）：**PASS 组**——引擎开关/内存策略三项 sdkconfig 命中；创建/缩放调用在位（缩放主/回落两处）；framework 依赖 `lvgl ^8.3.0`、mmap_assets/emote/esp_lvgl_port 全仓扫描 0（后者=未落地反证②）；应用层 3 常量 + 2 加载调用位于 `SetupEventListeners` 开头、三板加载/路径 0 命中；堆预检两入口调用在位；双字体解析与同步缩放在位；`font_puhui_basic_20_4`/`lv_font_conv` 代码引用 0；resources 实测 `stat` 20,624 + 1,003,812 + 47,144 B。**PARTIAL/漂移组**——qemu 板点阵符号 4 处命中（AC-11 偏差④）；双套合计 ~1,024KB > 旧目标 ~121KB（AC-10 偏差⑤，QEMU 分区现值 0x9E0000≈9.87MB 判"≤分区"仍 PASS）；`font_puhui_subset.ttf` 残留无引用（偏差⑦，含头文件注释旧措辞）；framework design.md:2011 原句仍在未回写（V3，跨批次禁动）。
  - 旧状态一致性：requirements/spec/tasks 头部 status 均为 implementing、loop-state 停在 rounds-3 "next_step: converge"——与"主链路已交付、细节观测与设计回写未闭环"的现状相符，迁移后统一 implementing（无 ota 式自相矛盾需纠偏，但 T-1~T-9 未勾而路线已改写的账目由本 review 与 tasks 归档轮理清）。
- **运行级**：本轮未跑——UT-14 全组与 AC-4 移除字体场景记 **SKIPPED**（历史运行证据止于 rounds-3 单字体时代；双套后细节=原 T-13 遗留，V2）。构建判据沿用历史轮双板 PASS，不以"文档一致"冒充新构建。
- **遗留（转 tasks 未闭环节）**：V1 qemu 回落清理、V2 运行补跑、V3 framework 回写、V4 残留/体积、V5 子集脚本化、V6 F-7 终局裁定、V7 可测性候选、T-19 索引与旧目录处置（批次协调方）。
- **人工终审**：待用户复核本迁移（结构重切 + F-7 处置建议 = checklist DEC-1；需求语义除按现状修订的 AC-1/6/8/10/11/12 注记外无变更）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：旧 `spec/`+`plan/` → `specify/`（七份），内容零丢失核验通过、删前已核 git 跟踪（旧 8 文件全在册，历史可查）；旧目录删除待协调方执行（本代理删除命令被安全护栏拦截，见 tasks 20261028 节）。

- **旧→新映射**：`spec/spec.md`→`specify/spec.md`（正文零变更，仅路径改写 11 处）；`spec/checklists.md`+`plan/checklist.md`→`specify/checklists.md`（合并：20261020 迁移占位节 + DEC-1/DEC-2 闭环裁定 + D-FONT-01~07 历史摘要，无新增待答项）；`plan/plan.md`→`specify/design.md`（原文迁入，宪法符合性门禁结论行保留，路径改写 10 处）；`plan/data-model.md`→`specify/data-model.md`（原样迁入，2 处）；`plan/quickstart.md`→`specify/quickstart.md`（原样迁入，命令一字未改，4 处）；`plan/embedded2-api.md`→`specify/xiaozhi-esp32-embedded2-api.md`（改名迁入，1 处）；`plan/unittest.md`→`specify/integration-test.md`（按 IP/IT 改写：IP-1 装配时序 / IP-2 三板接线 / IP-3 资源烤入—读取，IT-1~6；U-1~U-5/UT-1~UT-15 承接版清单按新规范退役，TP-1~TP-15 与 UT-1~UT-15（含 TP-13↔UT-14、TP-14↔UT-13 交错）全量映射见文末表，跨单元断言要点由 IP 小节吸收）。
- **核验结论**：旧 8 文件全部有落点（checklist.md 并入 checklists.md、unittest.md 改写，其余 6 文件原文迁移）；F-1~F-7/REQ/AC-1~14 编号未变；TP/UT 编号全保留于映射表；路径改写合计 36 处（spec 13 / design 10 / data-model 2 / quickstart 4 / api 1 / tasks 4 / review 2）；api 新文件名在全部引用处同步；组件内无指向 `spec/`、`plan/` 的活引用（历史语境除外）；.loop-state.json 重写为规范模板（status=implementing 同值、current_step converge→CONVERGE、lastVerify 如实判 PARTIAL、旧 alignment_findings/structure_asserts/history_archive 大块不带入）。
- **遗留**：framework 组件仍为旧结构（无 specify/），`xiaozhi-esp32-embedded2-api.md` 头部「契约本体归 framework 组件五件套（`specs/framework/`〔旧目录〕……其回流后本文件引用改指 `specs/specs/framework/`」注记按历史语境保留原样，待 framework 迁 specify 轮跟进；V1~V7 未闭环项与本次迁移无关、不受影响。
