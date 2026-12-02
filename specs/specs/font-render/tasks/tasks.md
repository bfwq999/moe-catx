# tasks.md — font-render 任务清单（按需求 ID 分节）

> **测试追溯指针**：本清单验收点中的 `UT-n`/`TP-n` 为旧 `plan/unittest.md` 编号（历史语境），旧编号 → 新落点映射见 `../specify/integration-test.md` 文末表。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `../specify/`；需求级交付留档在 `specs/changes/20261020_font-render/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。T-1~T-15 沿用旧 `specs/font-render/tasks.md` 原号；迁移轮续号 T-16 起（组件内唯一、跨需求递增）。

## 历史轮归档（2026-09-25，旧四文件时代）[converged]

> 首轮路线（LVGL 全量显示栈 + lv_font_conv 原生字体 + 点阵回落，T-1~T-9）同日即被矢量路线修正（D-FONT-04）与后续追加轮改写；逐条按结局归档，VERIFY 明细见 `review/review.md` 与 `.loop-state.json`（旧轮原号 rounds 1~3）。

- [x] **T-10（字体引擎切换，REQ-7）**：开启 `LV_USE_TINY_TTF`；移除固定 20px 点阵字体 `.c` 依赖；改 tiny_ttf 运行时创建矢量字体。VERIFY：rounds-1（2026-09-25）构建通过、旧 20px 点阵已移除；运行级并入 rounds-3 观测。**闭环。**
- [x] **T-11（TTF 子集生成，REQ-8）**：fonttools 子集化 `font_puhui_subset.ttf`（46KB，界面用字）入 `/assets/font/` 经流水线烤入 littlefs。VERIFY：rounds-1 烤入成功。**闭环（现状被偏差③双套方案扩展——旧单套文件残留转 V4）。**
- [x] **T-12（运行时加载 + 任意缩放，REQ-8/9）**：`/assets` 读 TTF 入内存 `lv_tiny_ttf_create_data`；`SetFontSize` → `lv_tiny_ttf_set_size`；blit/测量零改动切换矢量指针。VERIFY：rounds-1/3。**闭环。**
- [x] **T-14（字体并入 framework，loop-state 决策/偏差⑧编号冲突注记）**：撤销独立 `components/display_font/`，并入 `framework/display_font/`（裸名头保留）；framework 承担 lvgl 依赖与编译；QEMU 板构建通过（libframework.a 含字体源）。VERIFY：rounds-2（2026-09-25）PASS。**闭环。**
- [x] **T-15（字体加载上移应用层，REQ-12/D-FONT-07）**：板级移除加载调用与路径字面量；应用层常量化承载并在装配切口加载。VERIFY：rounds-3（2026-09-25）**PASS**——grep 断言板级 0 命中 + 双板构建 0 + QEMU（5595 段）30s 运行：`tiny_ttf font ready, size=40`(822ms) 先于 `display ready`(852ms)、启动文案上屏、无 panic、状态机 Booting→Running。AC-12 全项。**闭环（现状扩展为双加载点，仍合规——见 AC-12 注记）。**
- [~] **T-1~T-9（首轮路线组）**：路线修正后逐条结局——
  - T-1（各板加 lvgl≥9 + esp_lvgl_port 依赖）：**未按原文执行**——依赖实际落 framework、版本 8.x、无 esp_lvgl_port（偏差①）；目标以现状形态达成，余下半句归 F-7 未落地。
  - T-2（lv_font_conv 生成原生字体 .c 内嵌）：**废止**（D-FONT-04；REQ-2/AC-2 历史口径）。
  - T-3（display.h 接口守恒确认）：达成（现码 AC-5 PASS 为证）。
  - T-4/T-5（两板 LVGL 显示栈 flush_cb 接入）：**未落地**——归 F-7（偏差②）；两板绘制现走替代管线（AC-3 按现状判 PASS）。
  - T-6（lv_font_load 加载绑定）：**废止**（改用 create_data 内存模式，T-12 达成）。
  - T-7（失败回落 8×8 点阵）：**废止**（REQ-11 改占位前进）；qemu 板残留点阵为偏差④反向遗留（V1）。
  - T-8（双板构建 + QEMU 观测含中文）：达成（rounds-3 证据覆盖构建与首轮观测）。
  - T-9（framework design.md:2011 回写推翻决策）：**未执行**——framework 当轮尚未迁移、禁越界编辑他组件文件；2026-10-21 framework 已迁入五件套，其 `plan/` 不再承载该句（`display_font` 归属已改指本组件），本条随收口轮闭环。

## 20261020_font-render 结构迁移 + 实现对齐 [converged]

- [x] **T-16 [← 20261020_font-render] 五件套落位**：`spec/`（spec.md F-1~F-7 + REQ→F 映射 + 基线/约束 + P-1/P-2、unittest.md TP-1~15、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、embedded2-api.md、quickstart.md〔命令唯一落点〕、checklist.md〔DEC-1/2 留档〕）+ 本 tasks + `review/review.md` + `.loop-state.json`。
- [x] **T-17 [← 20261020_font-render] 实现对齐核实**（代码为事实源逐项 grep/read，本轮按纪律不跑构建/测试）：全量显示栈三板零命中（偏差②，F-7 如实标注）；依赖落位/版本线漂移（偏差①，AC-1 修订）；双套字体回落与 `DisplayFontLoadCJKFromFile`（偏差③，REQ-14/AC-14 补录，且该轮未记 loop-state 的过程事实如实留痕）；堆预检 + host 单测（偏差⑥，REQ-13/AC-13 补录）；qemu 点阵回落 4 处仍在（偏差④，AC-11 判 PARTIAL）；资源体积实测 ~1,024KB vs 旧目标 ~121KB、QEMU 分区现值 ≈9.87MB（偏差⑤，AC-10/AC-6 按现状改记）；`font_puhui_subset.ttf` 无引用残留（偏差⑦）；framework 回写仍未执行（V3）；loop-state/design 决策编号冲突（偏差⑧留痕）。
- [x] **T-18 [← 20261020_font-render] 迁移自检**：REQ-1~12 全量映射 F-1~F-7 + 基线/约束（映射表见 spec.md 开头）+ 补录 REQ-13/14；AC-1~12 原号零变更 + 新增 AC-13/14（AC-2 历史口径留档不执行）；TP 新建 TP-1~15 全覆盖 AC-1/3~14、AC-2 显式标不执行；命令归 quickstart、符号归 plan（spec 主体零实现符号）；交叉一致性——引用 `specs/specs/clock-theme/`（消费方·字集契约）、`specs/multilingual/`〔旧目录，批次 C〕（文案解耦）、`specs/asset-build/`〔旧目录，批次 B〕（烤入流水线只引用不猜新结构）、`specs/framework/`〔旧目录，批次 A〕（接口本体归属与回写联动）、board-moe（组件迁移进行中，只登记第三消费者）——全部全路径 + 状态注记。
- [x] **T-19 [← 20261020_font-render] 收口（**批次协调方职责，本迁移不执行**）**：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径 + 旧 `specs/font-render/` 四文件 + `.loop-state.json` 处置。任务书硬约束禁改共享索引与旧目录——本条仅作交接登记，不计入本组件交付判定。**完成证据（2026-10-21 主会话）**：三处索引已改指 `specs/specs/font-render/` 并登记 `20261020_font-render` 台账行；旧目录已删除（删前 `git ls-files` 确认全部处于 git 历史）。

## 未闭环与下轮目标

- **V1 qemu 板点阵回落清理（AC-11 全口径）**：移除 `board_qemu/qemu_display.cc` 的 `kGlyphs`/`Glyph`/`FindGlyph`/`Blit8x8Char` 及 BlitText 回落分支，三板统一"缺字形占位前进"。前置判定：先核实拉丁子集 ASCII 覆盖是否完整（`font_latin.ttf` cmap ⊇ 现界面 ASCII 用字，quickstart §4-③ 同款 fontTools 校验），覆盖足则直接删；不足则扩拉丁子集后删。属代码改动轮，迁移轮不动码。
- **V2 运行级细节补跑（UT-14 / AC-3/4/7/9/12 运行面）**：原 T-13 遗留——QEMU 上屏不同字号中文对比、hello 重叠复核（双套字体 + 像素直存口径后）、"移除字体资源启动仍正常 + 占位前进"降级场景实测。依赖空闲 QEMU 与端口纪律（5590–5599）；环境不满足记 SKIPPED。
- **V3 framework 决策回写（T-9 遗留）**：`specs/specs/framework/`（已迁入五件套）design.md:2011"不引入字体组件"句须改记已被本组件推翻（D-FONT-01）。**禁在本批次外编辑他组件文件**——待 framework 迁移轮联动。**状态：已闭环（2026-10-21 收口轮核实）**——framework 已迁入 `specs/specs/framework/`，其现状 `plan/`（plan.md §Project Structure、embedded2-api §归属）把 `framework/display_font` 主权指向本组件（「已迁移」），旧 design.md:2011「不引入字体组件」句未进现状 plan，推翻决策已由 framework 侧承载；grep `specs/specs/framework/` 现无「不引入字体」字样。
- **V4 资源余量与残留**：清理 `font_puhui_subset.ttf`（47KB 无引用、仅注释残迹）+ `display_font.h` 文件头旧路径措辞更新；中文子集体积缩减候选（更紧凑常用字表 / 按模块分字集 / 位图缓存），对齐 AC-10 旧目标或正式改定新目标。涉资产流水线联动（`specs/specs/asset-build/`（已迁入五件套）域），改动前读其现状。
- **V5 字集子集化脚本化**：fonttools 子集生成命令现散落文档、子集清单未入库（quickstart §4）——落 `main/assets/font/` 旁生成脚本 + 用字清单文件入库，使 AC-8/14 资源可复现再生成；新增界面汉字时的字集覆盖门禁（联动 clock-theme AC-4 判据）。
- **V6 F-7 全量 LVGL 显示栈终局裁定**：正式废止（连同 esp_lvgl_port）或另开需求实施（UT-15 启用条件）——人工复核本迁移时拍板；裁定废止则 spec F-7 改「废止留档」、`../specify/checklists.md` DEC-1 补终局结论。
- **V7 可测性改进候选（非任何 AC 判据）**：光栅化模板（依赖 LVGL 类型、不可 host 编译）的度量/排版纯逻辑（adv_w 像素口径换算、UTF-8 解码、占位步进）可再抽零依赖纯函数纳入 host ctest（AGENTS L1 方向）；随后续功能改动顺带做。

## 20261028_specs-rewrite

- [x] **落盘结构重写**：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md）；unittest.md 按 IP/IT 改写；api 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- [ ] **旧目录核验后删除**：五项自检已过、删前已核 git 跟踪（旧 8 文件全在册，历史可查）；本代理删除命令被安全护栏拦截（子代理无交互审批通道），待协调方直接执行 `Remove-Item -Recurse -Force specs/specs/font-render/spec, specs/specs/font-render/plan`。
