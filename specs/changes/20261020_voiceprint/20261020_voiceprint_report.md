# 声纹识别完成报告（合并总工单 20261020_voiceprint）

> 本文件聚合 4 个轮次的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/voiceprint/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260904-R1

#### [specify→implement] 2026-09-04 首轮（VERIFY V-VP-1：AC-1~9，9 passed）

- **实现**：`LocalVoiceprintProvider._load_model` 改本地优先——`<local_model_dir>/<model_id 末段>/<model_pt>` 存在且非空⇒直用并记「本地声纹模型已加载(本地优先)」日志；缺失⇒抛 FileNotFoundError（含完整路径 + modelscope/手动放置指引），**无任何联网下载执行点**（T4 用户裁定推翻首版回退下载设计）。新增 `core/utils/voiceprint_auto_enroll.py`：`REPORT_SPEAKER_IDENTITY_TOOL`（name 必填虚拟工具）+ `handle_speaker_identity_report` 回调；provider 扩展 `auto_enroll_enabled`/`enroll_speaker_by_name`/`_resolve_or_register_speaker`/动态 roster 持久化重载；`connection.chat` 在 function_call ∧ depth==0 ∧ 未知标记 ∧ 开关时注入工具、收尾挑出并剔除、注入即复位；asr 基类 `handle_voice_stop` 置 `_speaker_unknown` 标记；配置增 `auto_enroll: {enabled: true}`。
- **设计变更（轮内）**：首版「每句独立 LLM 判定 + 冷却」经用户复盘否决（浪费 token），换血为搭车主对话同一次请求——移除 `_maybe_auto_enroll_voiceprint`、冷却/去重、`min_interval_seconds`。
- **验证**：pytest 两用例文件 9 passed（AC-1 mock 下载计次归零、AC-2 缺失不联网+异常文案断言、AC-5/6 工具 schema 与回调登记组、AC-3 PASS(部分)、AC-8 PASS(部分)）。

## 20260904-R2

#### [implement] 2026-09-04 第二轮（VERIFY：AC-10/11，13 passed）

- **实现**：移除 `conn._pending_auto_enroll_wav`——音频改由 provider `_identify_blocking` 内记 `_last_audio`；新增说话频率统计（`_speaker_freq`/`_bump_freq`/`_load_freq`/`_persist_freq`，`_freq_path` 账本文件）与单设备 Top-N 裁剪（`max_speakers` 默认 5、`_maybe_prune_speakers` 按频率升序伐 `auto_`、逐项重算、预配置保护、`_delete_speaker_internal` 全账本清退）；`enroll_speaker` 缺省音频回退 `_last_audio`；`list_speakers` 增 `freq` 字段；配置增 `auto_enroll.max_speakers: 5`。
- **验证**：13 passed（含 `test_base_no_longer_stashes_wav_on_conn`、`test_speaker_freq_tracked_and_persisted`、`test_prune_keeps_top5_by_freq`、`test_preconfigured_protected_from_prune`）。

## 20260904-R3

#### [implement] 2026-09-04 第三轮（VERIFY：AC-12，14 passed）

- **实现**：识别路径缓存 `_last_embedding`；自动登记无显式音频时**优先复用识别阶段 embedding**（零重复解码+重采样+Fbank+推理），仅缺失时回退音频重提。
- **验证**：14 passed（`test_auto_enroll_reuses_identify_embedding` 计次断言）；loop-state 置 done、next=收敛态描述。

## 20261020_voiceprint 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS；运行级 SKIPPED）

- **交付**：旧四文件（`specs/voiceprint/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/voiceprint/`（spec 六条 F + 契约/基线/约束 + P-1/P-2、AC-1~12 原号 + 新增 AC-13~15；unittest TP-1~13 + 运行级条件项 R1~R3；plan 五份：plan.md/data-model.md/xiaozhi-esp32-server-api.md/quickstart.md/checklist.md；tasks 历史 T1~T18 原号归档 + 迁移轮 T19~T22 + 未闭环 N1~N5；review 四轮归档；`.loop-state.json` 迁移轮）+ 本合并总工单。
- **对齐结论**：① **漂移**（修正/登记）3 项——旧 design 重复「接口契约」小节与首版历史代码片段（组织级，归并、原文留档台账）；provider 类 docstring「依赖 modelscope 下载模型权重」与「缺失不联网」行为不符（注释级，转 tasks N2，不动码）；旧 AC 判定句混实现符号（零符号化重写、原号原绑保留）。② **补录** 2 项——运行时管理 HTTP 端点（`/xiaozhi/voiceprint/enroll|delete|/{sid}|list`、device-id/client-id 请求头定位、注册表 register/unregister/get、HTTP 模式明确提示）→ F-6/AC-13/14 + api 契约 §1；`list_speakers.freq` 字段 → data-model §3。③ **未落地 0 项**——REQ-1~10/AC-1~12 逐条只读核实全落地；运行级判据（AC-3 服务启动完整口径、端点实调、单测复跑）无留证，一律 SKIPPED（本轮禁跑命令、历史未证），不伪造 PASS。
- **验证**：静态判据按 quickstart §2~§4 只读复核全命中（本地优先分支/异常文案/无下载执行点/注入-消费-剔除闭环/标记语义/符号回归扫描空/隔离命名/路由与错误分支）；组件状态维持 done（checklist DEC-2）；旧目录与共享索引（specs.md/changes.md/README）按硬约束**未触碰**，批次收尾联动登记 tasks N1。
- **遗留（转 tasks 未闭环）**：N1 批次收尾索引与旧目录处置、N2 docstring 注释修、N3 运行级补证（TP-R1~R3，服务启动须人工批准）、N4 单测复跑、N5 chat 注入分支可测性候选。
