# 多语言（界面文字 + 提示音）完成报告（合并总工单 20261020_multilingual）

> 本文件聚合 2 个轮次的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/multilingual/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。
> **诚实基线**：本组件**无任何实现轮**（旧 `.loop-state.json rounds: []`、无 git 实现 commit），不存在「功能已交付」的完成报告；仅有规格定调 + 迁移对齐两节，且迁移结论为「全量未落地·保留 draft」。

## 20260919_multilingual

#### [specify→plan] 2026-09-19 需求定调轮（无实现，VERIFY：N/A）

- **规格**：确立运行时服务端驱动多语言（OTA 下发语言→写 NVS→启动读取，仅 zh-CN/en-US，走 `Storage::file()`、不引 JSON 库），落 REQ-1~10、C1~C10（设计契约）、AC-1~10、T-1~10（任务分解）、TP-1~3。
- **偏差留档**：第 0 条更正早期「编译期 Kconfig + 内嵌资源」误判；第 1 条定资源模型为「内嵌默认 + assets 覆盖」。
- **完成度**：仅规格文档就位，实现**从未开工**（`rounds: []`）。全部实现任务转 20261020_multilingual 迁移轮 tasks 未闭环节 V1~V11。

## 20261020_multilingual 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS；功能实现 VERIFY：NOT-LANDED / 运行级 SKIPPED(no-impl)）

- **交付**：旧四文件（`specs/multilingual/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/multilingual/`：
  - `spec/`：spec.md（F-1 语言落地 / F-2 资源随固件打包 / F-3 统一加载器 / F-4 界面文字本地化 / F-5 提示音播放 / F-6 分层约束；REQ→F 映射表；P-1 目标流程；AC-1~10 原号挂载、逐条标未落地 + 迁移注记；验收原则；验证状态汇总）、unittest.md（TP-1~9，TP-1~3 原号 + TP-4~9 补齐 AC 全覆盖）、checklists.md（迁移占位，无待答 CHK）。
  - `plan/`：plan.md（技术上下文/结构/门禁/复杂度）、data-model.md（NVS `language` 键 + `language.json` 键表契约 + 提示音清单与 littlefs 打包布局；无库表）、embedded2-api.md（加载器/文案接口 + OTA 落点 + Codec 扩展 + 偏差①~⑤）、xiaozhi-esp32-server-api.md（服务端 OTA `language` 目标契约，因涉下发条件触发）、quickstart.md（命令唯一落点，§0 只读现状核实已跑、§1~§4 落地后判据未跑标 SKIPPED）、checklist.md（DEC-1/2 已裁 + DEC-3/4/5 待实现轮）。
  - `tasks/tasks.md`（历史 H1 [converged] 仅文档 + 迁移 T1~T5 [converged] + 未闭环 V1~V11）、`review/review.md`（逐轮核实归档）、`.loop-state.json`（status draft，alignment_findings，last_verify 2026-10-20 SKIPPED）+ 本合并总工单。
- **对齐修正**（代码为事实源，仅 grep/find/read/git log 只读）：
  1. **全量未落地**：REQ-1~10 / AC-1~10 全部无落地（无 locale 模块/`language.json`/`.ogg`；`ota_service.cc` 不解析 `language`；NVS 无 `language` 键；`CodecDevice` 无 `PlaySound`；`application.cc` 仍 `"Booting..."` 硬编码），逐条标未落地、状态保留 draft、未删除需求（DEC-2）。
  2. **漂移①打包模型**：`EMBED_FILES` 双源 → 单一 littlefs 随固件打包（对齐 asset-build 现管线，DEC-1，data-model §3 / embedded2-api 偏差③）。
  3. **漂移②OTA 路径**：`main/services/` → `main/ota/`（偏差④）。
  4. **漂移③硬编码判据**：`"hello world"` 现码不存在，AC-7 收敛为仅 `"Booting..."`。
  5. **语言下发整链**：双端未落地，新增服务端目标契约 + 交叉 `specs/specs/ota/`（AC-16 仅 `no_voice_time`）。
- **向后补录**：0 条（无已落码未在册能力；仅复用底座在位，记 plan 不占 F/AC）。
- **验证**：静态判据以 quickstart §0 只读扫描核实「未落地」属实；构建/资产打包/QEMU 运行级维持 `SKIPPED(no-impl)`，不伪装 PASS（constitution §4）。本迁移不动固件代码、不执行构建。
- **收口边界**：未编辑共享索引（`specs.md`/`changes.md`/`README.md`）、未移除旧 `specs/multilingual/`、未触碰批次进行中组件目录；索引改指与旧目录处置留待人工统一收口。
- **遗留（转 tasks 未闭环 V1~V11）**：OTA 语言解析/启动读语言/白名单/文案资源/提示音资源/加载器/界面文字/Codec 播放/打包登记/验证轮/可测性候选——**全部实现工作从未开工**。
- **建议组件状态**：**draft**（需求与目标设计口径已就位可评审，实现零落地；待 `approved → implementing` 由实现轮开启）。
