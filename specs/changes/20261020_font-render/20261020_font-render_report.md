# 字体资源与光栅化引擎完成报告（合并总工单 20261020_font-render）

> 本文件聚合各轮完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/font-render/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260925_font-render（初版 + 三次同源追加）

#### [specify+plan+implement] 同日四段轮（VERIFY：rounds 1~3，2026-09-25）

- **规格**：初版 REQ-1~6（LVGL 全量显示栈 + lv_font_conv 原生字体路线，推翻 framework "不引入字体"决策 D-FONT-01）→ 追加 REQ-7~10（矢量 tiny_ttf + fonttools 子集入 /assets，D-FONT-04 推翻 02/03）→ REQ-11（移除点阵回落，修正 REQ-4 手段）→ REQ-12（加载上移应用层，D-FONT-07）。
- **实现**：rounds-1（T-10/11/12：引擎开启、46KB 单套子集烤入、矢量创建+任意缩放+A8 blit，QEMU 构建过）→ rounds-2（T-14：字体代码并入 framework、独立组件撤销、lvgl ^8.3.0 依赖随框架）→ rounds-3（T-15：加载上移应用层，**AC-12 全项 VERIFY PASS**——grep 0/双板构建 0/QEMU 30s 运行 font ready 先于 display ready、无 panic）。
- **崩溃修复**（design D-FONT-05 同号异义见组件偏差⑧）：`CONFIG_LV_MEM_CUSTOM=y` 走系统 malloc（不调 lv_init 内置池必崩 + 2KB 池不足），QEMU 5595 段实跑验证。
- **完成度**：轮记 next_goal（T-13 上屏细节观测、hello 重叠复核）此后未再以 loop-state 记录——遗留转本次迁移后的 tasks V2。

## 20260926~20261014（无台账轮次的实施演进，本工单建立时补记）

#### [implement] 双套字体回落（2026-09-26，git 117d925）+ 堆预检降级（2026-10-13/14，git 795e5d4）

- **实现**：单套 46KB 界面子集 → 拉丁主字体（20KB）+ Droid Sans Fallback 中文常用字回落（~1MB）双套，`DisplayFontLoadCJKFromFile` 独立加载、显式数组回落（LVGL 8.x 无 next 链）、字号同步缩放、度量像素直存口径固化（防横向重叠）；board-moe 同管线接入（第三消费者）。堆预检 `display_font_fits_heap` 零依赖纯函数 + `test/display_font/` host Unity/CTest 单测，修复无 PSRAM 降级下分配失败经 -fno-exceptions stub abort 的启动重启循环。
- **过程缺陷（如实，不追溯改写）**：两轮均未追加 requirements REQ、未记 `.loop-state.json` rounds——实现先行于 spec。本迁移以补录方式闭环（REQ-13/14、AC-13/14、偏差③⑥；过程留痕见组件 review 同名节）。

## 20261020_font-render 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS；运行级 SKIPPED——任务纪律禁执行构建/测试，仅 grep/read）

- **交付**：旧四文件（`specs/font-render/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/font-render/`（spec 七条 F + REQ→F 映射 + 基线/约束 + P-1/P-2；unittest TP-1~15；plan 五份：plan.md / data-model.md（资源格式·度量·构建产物契约，无库表已写明）/ embedded2-api.md（渲染接口契约+板级接线+偏差①~⑧）/ quickstart.md（命令唯一落点，含字体生成/构建/校验/运行，未跑运行级标环境前提）/ checklist.md（DEC-1/2 留档）；tasks 历史轮 T-1~T-15 归档 + 迁移轮 T-16~T-19 + 未闭环 V1~V7；review 逐轮归档；`.loop-state.json` 迁移轮）+ 本合并总工单。
- **对齐修正**（代码为事实源）：漂移 5（①依赖落位/版本线 framework·8.x；②全量显示栈未落地拆出 F-7 保留——DEC-1 类比 ota 先例；③双套字体在册化；④qemu 点阵残留 AC-11 判 PARTIAL；⑤体积/分区口径 AC-10 PARTIAL-PASS·AC-6 改记）；补录 3（REQ-13 堆预检、REQ-14 双套回落、运行时度量并入 AC-9）；未落地保留 4（F-7 全量显示栈+esp_lvgl_port、T-13 运行细节 V2、framework 回写 V3、残留资源 V4）；编号冲突留痕 1（偏差⑧）。AC-1~12 原号零变更（AC-2 历史口径不执行）、新增 AC-13/14；命令归 quickstart、符号归 plan、spec 主体零实现符号。
- **验证**：静态判据按 quickstart §2 复跑（结果逐条记 `.loop-state.json` last_verify.structure_asserts）；构建/运行/宿主机测试本轮未跑——沿用历史轮证据并记 SKIPPED，不伪造；索引与旧目录处置属批次协调方（tasks T-19，本迁移按硬约束未执行）。
- **遗留（转 tasks 未闭环）**：V1 qemu 回落清理、V2 TP-13 运行补跑、V3 framework 回写（批次 A 联动）、V4 残留与体积、V5 子集脚本化、V6 F-7 终局裁定（人工复核时拍板）、V7 可测性候选。
