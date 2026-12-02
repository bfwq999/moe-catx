# 代码审核与验证留档：multilingual（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `../specify/quickstart.md`。
> **诚实基线**：旧 `.loop-state.json` `rounds: []`、`current_step: tasks`、`status: draft`——本组件**从未进入实现/verify 轮**，git 无实现 commit。下列「历史轮」仅为规格文档留档与迁移对齐核实，无实现可审。

## 需求定调轮（2026-09-19，specify/plan 文档，无实现）
- **内容**：确立运行时服务端驱动多语言（OTA→NVS→启动读取，仅 zh-CN/en-US，走 `Storage::file()`、不引 JSON 库）；REQ-1~10 + C1~C10 + AC-1~10 + T-1~T-10 分解落旧四文件。偏差第 0 条更正早期「编译期 Kconfig + 内嵌」误判；偏差第 1 条定「内嵌默认 + assets 覆盖」资源模型。
- **VERIFY**：无（仅文档，未开工实现）。

## 20261020_multilingual 结构迁移 + 实现对齐（2026-10-20）
- **AI 初审（静态核实，未执行构建/运行）**：
  - 五件套齐套（plan/unittest.md/checklists + plan 六份含新增 xiaozhi-server-api.md + tasks + review + .loop-state）；REQ-1~10 全量映射 F-1~F-6，AC-1~10 原号零变更 + 逐条标未落地，新增 TP-4~9 补齐 AC 全覆盖。
  - **对齐核实（代码为事实源）**：REQ-1~10 / AC-1~10 **全部未落地**——`grep`/`find` 证据（quickstart §0）：无 `locale` 模块 / `GetString` / `GetPrompt` / `EmbeddedResource`；无任何 `language.json` / `.ogg`；`main/ota/ota_service.cc` 的 `ParseOtaResponse` 只解 `websocket`/`no_voice_time`/`binding`、**不含 `language`**；NVS 仅 wifi 键在用、无 `language`；`CodecDevice` 无 `PlaySound`；`main/application.cc:166` 仍 `DrawTextCentered("Booting...", ...)`。
  - **漂移修正**：① 打包模型 `EMBED_FILES` → 随固件进 littlefs（asset-build 管线，`main/assets/README.md` 为据，checklist DEC-1）；② OTA 落点 `main/services/` → `main/ota/`（embedded2-api 偏差④）；③ `"hello world"` 判据据实去除（现码不存在）。
  - **跨组件核实**：语言经 OTA 下发——现码双端均未落地（服务端不下发、设备不解析；ota 组件 AC-16 仅登记 `no_voice_time`），multilingual F-1 声明消费方并交叉引用 `specs/specs/ota/` + 新增 `xiaozhi-esp32-server-api.md` 目标契约。资源打包依赖 asset-build（`specs/specs/asset-build/`，已迁入五件套）；显示消费指向 clock-theme / font-render，仅声明消费。
- **运行级**：无任何实现可验，构建/打包/QEMU 行为全记 **`SKIPPED(no-impl)`**，不判 FAIL、不伪造 PASS（constitution §4）。
- **状态裁定**：旧 `status: draft` 与实现对齐结论一致——**统一保留 draft**（无「done 时代遗留」需回退，与 ota 从 done 校正 implementing 的情形不同）。
- **收口边界**：本次仅新建 `specs/specs/multilingual/` 与 `specs/changes/20261020_multilingual/`，**未**编辑共享索引、**未**移除旧 `specs/multilingual/`、**未**触碰批次进行中组件目录、**未**执行任何构建/测试命令。索引改指与旧目录处置留待人工收口。
- **遗留（转 tasks 未闭环节 V1~V11）**：全部实现工作从未开工。
- **人工终审**：待用户复核本迁移（结构重切 + 打包模型漂移修正 + 全量未落地如实标 draft；需求语义无变更，无落地实现可审）。


## 20261028_specs-rewrite 迁移快照

> 自 `spec/spec.md`「验证状态汇总」原文照抄迁移（不校真伪）；现行规范下覆盖状态以 changes 报告与测试代码为准。

| 组 | 状态 |
| --- | --- |
| AC-1（OTA 语言下发 + 写存储） | **未落地**（现 OTA 不解析/不下发 `language`；语言下发依赖 OTA 组件同步增量） |
| AC-2（启动读语言 + 初始化加载器） | **未落地**（现启动扩展点无读取/初始化） |
| AC-3（白名单校验） | **未落地**（无加载器/无常量） |
| AC-4/AC-5（文案/提示音随固件进 littlefs） | **未落地**（无任何 `language.json`/`.ogg`） |
| AC-6/AC-9（加载器与回退） | **未落地**（无加载器模块） |
| AC-7（界面文字本地化） | **未落地**（`"Booting..."` 仍硬编码绘制） |
| AC-8（`Codec` 播放 + 提示音播放） | **未落地**（设备无 `PlaySound`、无调用点） |
| AC-10（分层与登记红线） | **未落地**（无登记） |
| 运行级（QEMU 行为 / 双板构建 / 打包） | **SKIPPED**（无实现可验，2026-10-20 记） |
