# review.md — voiceprint 代码审核与验证留档（按需求 ID 分节）

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论依据旧 `specs/voiceprint/.loop-state.json` 三轮 VERIFY 如实归档，无压缩伪装；组件现状以 `spec/` 与 `plan/` 为准。命令判据见 `plan/quickstart.md`。

## R1：本地优先加载 + 自动登记搭车改造（REQ-1~7 / AC-1~9，2026-09-04）VERIFY **PASS**

- **机器证据**：`tests/test_voiceprint_auto_enroll.py + tests/test_voiceprint_local_priority.py` = 9 passed。
- **逐条结论**（转录旧 loop-state）：AC-1/AC-2 PASS（本地优先零下载调用 / 缺失不联网直接报错）；AC-3 **PASS(部分)**（单测面，服务启动运行级未证）；AC-4 PASS；AC-5 PASS（工具结构正确、conn.chat 仅未知说话人注入）；AC-6 PASS（工具调用 enroll、命中配置归原 id、动态注册 roster 持久化）；AC-7 PASS（复用主对话同一次请求、无独立调用/后台任务）；AC-8 **PASS(部分)**（device_id 分目录，复用既有 per_client_isolation）；AC-9 PASS（已知不置标记⇒不注入）。
- **设计变更**：本轮内完成「每句独立 LLM 判定 ⇒ 复用主对话请求注入工具」换血（用户复盘否决 token 浪费），移除冷却/去重/`min_interval_seconds`（T10~T14）。

## R2：音频不落 conn + 频率与 Top-N（REQ-8/9 / AC-10/11，2026-09-04）VERIFY **PASS**

- **机器证据**：13 passed。
- **结论**：AC-10 PASS（base.py 不再设置 `_pending_auto_enroll_wav`；登记改用 `_last_audio`）；AC-11 PASS（频率持久化 `_freq_path`；超 `max_speakers`(5) 留最高频、伐最低频 `auto_`、预配置保护）。
- **设计变更**：音频归属 provider 内部保留；新增频率统计与单设备 Top-5 裁剪。

## R3：登记复用识别特征（REQ-10 / AC-12，2026-09-04）VERIFY **PASS**

- **机器证据**：14 passed。
- **结论**：AC-12 PASS——`enroll_speaker` 无显式音频优先复用 `_last_embedding`，同句不再二次 torchaudio.load+Fbank+推理；`_extract_embedding` 自动登记路径零调用。

## 20261020_voiceprint 结构迁移 + 实现对齐（2026-10-20）VERIFY **迁移自检 PASS（运行级 SKIPPED）**

- **AI 初审（只读 grep/审查，按并行纪律未执行任何测试/服务命令）**：
  - 五件套齐套（../specify/integration-test.md/checklists + plan 五份 + tasks + review + .loop-state.json）；REQ-1~10 全量映射 F-1~F-5 + 补录 F-6；AC-1~12 原号零变更、新增 AC-13~15。
  - **对齐核实（代码为事实源）**：本地优先加载分支与非空判定、FileNotFoundError 指引文案、无任何 `snapshot_download` 执行调用点（仅错误文案字符串）——F-1 一致；chat 注入条件（function_call ∧ depth==0 ∧ `_speaker_unknown` ∧ enabled）与收尾剔除、asr 基类标记与零音频上 conn——F-2/F-4 一致；`_last_embedding` 复用、频率三函数与 Top-N 伐 `auto_`/预配置保护——F-4/F-5 一致；`client_id=device_id or session_id`、隔离目录与三账本命名——F-3 一致；历史符号（judge_self_introduction/_maybe_auto_enroll/min_interval）全仓扫描为空——无回潮。
  - **补录**：`/xiaozhi/voiceprint/{enroll,delete,/{sid},list}` 路由 + register/unregister/get 注册表 + `list_speakers.freq`——已落码未在册 → F-6/AC-13/14（DEC-1）。
  - **漂移登记**：① 旧 design 重复「接口契约」小节与首版历史代码片段（组织级，DEC-3 归并留档）；② provider docstring「依赖 modelscope 下载」与行为不符（注释级，转 tasks N2，不动码）；③ 旧 AC 文本内混实现符号（`base.py`/`_pending_auto_enroll_wav` 等）→ 判定句零符号化重写、原号原绑保留。
  - **状态核定**：无「写了未落地」需求（区别于 ota F-5 型滞留）；AC-3 运行级与 F-6 端点实调从未留证 → 验证状态汇总标 SKIPPED（条件项），组件状态沿用 done（DEC-2）。
- **人工终审**：待用户复核本迁移（结构重切 + F-6 补录 + done 维持；需求语义零变更）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md（上轮迁入，本轮沿用）；spec/checklists.md + plan/checklist.md → specify/checklists.md（本轮合并补齐）；plan/data-model.md → specify/data-model.md（上轮）；plan/plan.md → specify/design.md（上轮）；plan/quickstart.md → specify/quickstart.md（上轮）；plan/xiaozhi-esp32-server-api.md → 同名迁入（上轮，已全名）；plan/unittest.md → specify/integration-test.md（本轮按 IP-1~IP-3 改写补齐）；.loop-state.json 本轮按 §6 模板重写。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 14 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：上轮中断半成品收口：specify 5 份沿用 + 本轮补齐 2 份；上轮迁入部分的路径改写处数未重算（本轮计数仅覆盖可 diff 对）。
