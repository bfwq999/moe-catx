# 确认区（CHK 澄清 + DEC 决策）：multilingual（多语言：界面文字 + 提示音）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。
> **20261028_specs-rewrite 注记**：按新规范（specify/ 单目录）由旧 `spec/checklists.md` + `plan/checklist.md` 合并落盘；已闭环分节压缩为留痕摘要，实现轮待答项原样保留并补推荐。

## 已闭环（留痕摘要，非待答项）

- **2026-09-19 需求定调（偏差①）**：语言为运行时服务端驱动——不做编译期 Kconfig 语言选项；OTA→NVS→启动读取；仅 zh-CN/en-US；走 `Storage::file()` 统一接口、不引 JSON 库。（回写：`./spec.md` 范围与 F 条目）
- **20261020_multilingual 迁移对齐 DEC-1 资源打包模型（`EMBED_FILES` vs littlefs）**：裁定按现 asset-build 管线对齐为「单一 littlefs 来源（随固件原子升级）+ 可选 OTA 覆盖」，加载器只认 `Storage::file()`、去除 `EmbeddedResource` 符号；不保留 `EMBED_FILES` 双源——与现 asset-build 冲突、破坏单一真源。此漂移在落地**前**修正，不改 REQ/AC 语义。（回写：`./spec.md`「实现对齐结论」① / F-2/F-3 正文、`./data-model.md` §3、`./xiaozhi-esp32-embedded2-api.md` 偏差③、`./design.md` §4）
- **20261020_multilingual 迁移对齐 DEC-2 全量未落地的处置（保留 vs 删除）**：逐条 grep 核实 REQ-1~10 / AC-1~10 全部无落地（无 locale 模块、无资源、OTA 不含 `language`、NVS 无 `language` 键、`Codec` 无 `PlaySound`、`"Booting..."` 硬编码）；裁定**保留全部需求不废弃**，spec 以「目标设计口径」承载、AC 逐条标未落地、状态置 draft、运行级记 `SKIPPED(no-impl)`、tasks 全部实现任务入「未闭环」；不删条目视为需求消失、也不迁移轮顺带实现。（回写：`./spec.md` 状态行 + 各 F「未落地」标注 + 验证状态汇总、`./xiaozhi-esp32-embedded2-api.md` 偏差⑤、`../tasks/tasks.md` 未闭环节、`.loop-state.json`）
- **20261020_multilingual 结构迁移轮（无待澄清项）**：旧四文件 → 聚合根五件套仅组织重切（REQ→F 映射表见 `./spec.md` 开头）与实现符号分层下沉；一处打包模型漂移随 DEC-1 修正；核查结论：AC-1~10 编号全保留、无新增 AC，未落地项如实标注未压缩伪装；`"hello world"` 判据据实收敛（现码仅 `"Booting..."` 一处硬编码）；语言经 OTA 下发在 OTA 侧亦未落地，本组件只声明消费并交叉引用 `specs/specs/ota/`（其 AC-16 仅登记 `no_voice_time`）。（过程见 git 与 `specs/changes/20261020_multilingual/`）

## 20261020_multilingual 实现轮待答（实现轮开启前裁定；不阻塞 draft 现状留档）

- [ ] DEC-3 Codec 板级重载策略：QEMU 默认空实现 + 真机板尽力播放 ogg 的具体解码路径（是否引入 ogg 解码组件）与播放时机事件点选择——实现轮提出、交人拍板。
  推荐：先以 `Codec::PlaySound` 空默认实现 + moe 板尽力播放（复用现音频链路、不新增解码组件），播放时机挂运行态进入事件（依据：与现 Codec/音频架构最小改动；影响 AC-8）。
  A: <待答，可答「采纳推荐」>
- [ ] DEC-4 文案解析是否复用 cJSON：红线为「不引 JSON 运行时库」，但 OTA 侧已用 cJSON；加载器是坚持轻量自研解析还是破例复用——须按红线裁定并记由。
  推荐：坚持轻量自研解析（依据：`language.json` 键值平面、量小，跨工程红线统一性优先；影响 AC-4/AC-6）。
  A: <待答>
- [ ] DEC-5 覆盖层 OTA 写入路径：littlefs 语言包热更新已明确为非目标，但覆盖层读取次序是否本轮就实现「覆盖优先」还是先只做单一来源——实现轮定。
  推荐：读取侧直接实现「覆盖优先」次序（依据：加载器入口单点、避免实现后二次回溯；影响 AC-6/AC-9）。
  A: <待答>
