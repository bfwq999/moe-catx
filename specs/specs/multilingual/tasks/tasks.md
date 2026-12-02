# tasks.md — multilingual 任务清单（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_multilingual/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。T/V 编号为本组件迁移新建号；旧 `specs/multilingual/tasks.md` 的 T-1~T-10 分解项**全部未勾选（从未实现）**，原样归档于未闭环节、不标 [converged]。

## 历史轮归档（2026-09-19，旧四文件时代）[converged]（仅规格文档轮，无实现）

> 说明：本组件历史只有一轮「specify/plan 文档定调」，无任何实现轮（旧 `.loop-state.json` `rounds: []`、`current_step: tasks`、`status: draft`；无 git 实现 commit）。归档的 [converged] 仅指**规格文档就位**，不代表功能落地。

- [x] **H1 需求定调与规格初版（2026-09-19）**：基于用户纠偏确立「运行时服务端驱动多语言」（OTA→NVS→启动读取，仅 zh-CN/en-US，走 `Storage::file()`、不引 JSON 库），落旧 `requirements.md`（REQ-1~10）、`design.md`（C1~C10 + TP-1~3 + 偏差第 0/1 条）、`spec.md`（AC-1~10）、`tasks.md`（T-1~T-10 分解）。VERIFY：仅文档，无构建/运行轮次。
- [ ] **H2 分解任务 T-1~T-10（2026-09-19）**：**从未开工**——全部转本文件「未闭环与下轮目标」，见下。

## 20261020_multilingual 结构迁移 + 实现对齐 [converged]

- [x] **T1 五件套落位**：`spec/`（spec.md F-1~F-6 + 基线/约束 + P-1、unittest.md TP-1~9、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、embedded2-api.md、xiaozhi-esp32-server-api.md、quickstart.md、checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json`。
- [x] **T2 实现对齐核实（代码为事实源逐条核对）**：REQ-1~10 / AC-1~10 全量未落地核实——`locale` 模块/`GetString`/`GetPrompt`/`EmbeddedResource` 零命中、无 `language.json`/`.ogg`、`ota_service.cc` 不含 `language`、NVS 无 `language` 键、`CodecDevice` 无 `PlaySound`、`application.cc` 仍硬编码 `"Booting..."`（`grep`/`find` 证据见 quickstart §0；embedded2-api 偏差⑤）。
- [x] **T3 漂移修正**：① 资源打包模型 `EMBED_FILES` → 随固件打包进 littlefs（asset-build 管线，checklist DEC-1 / embedded2-api 偏差③ / data-model §3）；② OTA 落点路径 `main/services/` → `main/ota/`（偏差④）；③ `"hello world"` 判据据实收敛（现码仅 `"Booting..."`）。
- [x] **T4 跨组件交叉引用**：OTA 语言下发指向 `specs/specs/ota/`（AC-16 仅 `no_voice_time`，语言为 OTA 未落地增量）+ 新增 `xiaozhi-esp32-server-api.md`（服务端 `language` 目标契约）；资源打包引用 asset-build（`specs/specs/asset-build/`，已迁入五件套）；显示文案消费声明指向 clock-theme（`specs/specs/clock-theme/`）/ font-render（`specs/specs/font-render/`，已迁入五件套），只声明消费、不重复契约。
- [x] **T5 迁移自检**：REQ-1~10 全量映射 F-1~F-6（映射表见 spec.md 开头）；AC-1~10 原号保留 + 逐条标未落地 + 追加注记「20261020_multilingual 迁移对齐补录」；TP-1~3 原号保留 + 新增 TP-4~9 补齐 AC 全覆盖；命令归 quickstart、符号归 plan（spec 主体零符号）；向后补录=0（无已落码未在册能力）。
  - **本迁移轮状态：PASS（迁移自检，仅文档/静态核实；不动固件代码、不执行构建）。**

> **收口边界（与样板 ota 迁移不同，按本任务硬约束）**：**未**编辑共享索引（`specs.md`/`changes.md`/`README.md`）、**未**移除旧 `specs/multilingual/` 目录、**未**触碰批次进行中组件目录。索引改指新路径与旧目录处置留待人工/收口环节统一处理（不在本次迁移范围）。**状态：收口已执行（2026-10-21 主会话收口轮）**——旧 `specs/multilingual/` 删前经 `git ls-files` 确认在 git 历史后移除；`specs/specs/specs.md`/`specs/changes/changes.md`/`specs/README.md` 三处索引已加 multilingual 行并改指 `specs/specs/multilingual/`。组件实现仍未开工（status draft），与本收口无关。

## 未闭环与下轮目标（本组件全部实现工作，从未开工）

> 旧 `specs/multilingual/tasks.md` 的 T-1~T-10 + V/C 验证项原样登记于此，粒度目标已在 `plan/` 冻结，实现轮按此拆细开工。**全部未闭环**。

- **V1（OTA·语言解析与持久化，AC-1/AC-3）**：`main/ota/ota_service.cc` 响应解析新增顶层 `language` 取用，仅白名单值经 `Storage::nvs().SetStr("language", lang)` 写入，缺失/非法不写不崩；不引 JSON 库。跨组件：服务端下发 `language` + OTA 组件登记（见 xiaozhi-server-api.md §2）。
- **V2（启动读取与初始化，AC-2）**：`App::CreateContext()`（`Storage::Init` 后、`OnBoardReady` 前）内 `GetStr("language", ...)`，空/非法取 `kDefaultLanguage("zh-CN")`，调 `locale::Init(lang)`。
- **V3（语言白名单，AC-3）**：`main/locale/locale.cc` 定义白名单常量与校验辅助；OTA 写入与启动读取两处均校验、集合外拒绝。
- **V4（UI 文案资源，AC-4）**：`main/assets/locales/zh-CN/language.json` 与 `en-US/language.json`（随固件进 littlefs，asset-build 打包），键表含 `BOOTING`/`HELLO`/`LISTENING`/`SPEAKING`/`CONNECTING`/`CONNECTED`/`SERVER_NOT_CONNECTED`，双语文案正确、键名稳定。
- **V5（提示音资源，AC-5）**：`main/assets/locales/<lang>/boot.ogg`（中/英各一，可占位）；`Locale::Init` 构建「提示音名 → 来源」索引。
- **V6（本地化加载器，AC-6/AC-9）**：`main/locale/locale.{h,cc}`——`Init(lang)`（白名单校验 → 经 `Storage::file()` 按「覆盖 → 选定语言 → `en-US`」加载文案入 `std::map` + 构建提示音索引）、`GetString(key,default)`、`GetPrompt(name,&data,&size)`（回退次序，均未命中返 false，缓冲加载器持有）；缺失资源降级不崩、访问前判存在；不引 JSON 库。
- **V7（界面文字本地化，AC-7）**：`main/application.cc` 的 `OnBoardReady()` 改 `locale::GetString("BOOTING","Booting...")`；删除裸 `"Booting..."` 字面绘制。显示渲染消费 font-render/clock-theme 通路（只声明消费）。
- **V8（Codec 播放接口与接线，AC-8/AC-10）**：`components/framework/device/codec.h` `CodecDevice` 增 `virtual void PlaySound(const uint8_t*, size_t)` 默认空实现；QEMU/板级重载；启动完成/进入运行态经 `GetBoard()->GetCodec()->PlaySound(...)` 播 `GetPrompt("boot")`，取回 false 静默跳过。
- **V9（资源打包与工程登记，AC-10/AC-4/AC-5）**：`main/CMakeLists.txt` 登记加载器源文件 + 头目录；`main/assets/locales/*` 经 asset-build 打进 littlefs（依赖 asset-build，迁移进行中）；框架不引主工程头、无 JSON 库（扫描空）。
- **V10（验证轮，全 SKIPPED）**：结构断言（TP-1/4~9）+ 构建与资产打包（UT-2，双板）+ QEMU 行为（UT-3：默认中文显示 / 下发英文重启生效 / 白名单外拒绝 / 缺失回退不崩 / boot 播放意图）。**运行级截至 2026-10-20 全部 `SKIPPED(no-impl)`**。
- **V11（可测性候选）**：文案轻量解析抽零依赖纯逻辑走 host ctest（plan §4），非任何 AC 判据，随实现顺带做。

## 20261028_specs-rewrite

- [x] 落盘结构重写（承接上轮已完成主体，本轮收口）：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md / xiaozhi-esp32-server-api.md）；缺的 checklists.md / integration-test.md 本轮补齐（integration-test.md 自 plan/unittest.md 按 IP/IT 改写，旧 TP/UT 映射见其文末）；api 份更名 xiaozhi-esp32-embedded2-api.md；specify 与 tasks/review 内全部旧路径引用改写；需求与判据零变更。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
