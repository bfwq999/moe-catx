# tasks.md — voiceprint 任务清单（按需求 ID 分节）

> **测试追溯指针**：本清单验收点中的 `UT-n` 指向 `../specify/integration-test.md` 的跨单元集成测试设计；保留的 `TP-n`/`UT-n` 为原编号，映射见该文件文末「旧 TP/UT → 新落点映射」表。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `specify/`；需求级交付留档在 `specs/changes/20261020_voiceprint/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。历史轮任务沿用旧 `specs/voiceprint/tasks.md` 原号 T1~T18（旧文件即 T 编号清单，原号可沿）；迁移轮任务从 T19 起续号，标 `[← 20261020_voiceprint]`。

## 历史轮归档（2026-09-04 三轮，旧四文件时代的已闭环工作）[converged]

> 旧文件无需求 ID 分节，按 `.loop-state.json` 三round（R1/R2/R3）归档；VERIFY 证据（pytest 9/13/14 passed）见 `review/review.md` 与 `.loop-state.json` history_archive。

### R1：本地优先加载 + 自动登记改搭车主对话请求（REQ-1~7 / AC-1~9）[converged]

- [x] **T1** `_load_model` 改本地优先（先查 save_dir，存在则跳过下载，否则联网回退——首版中间态）。
- [x] **T2** 补加载日志区分「本地加载/联网下载」两路径并保留失败报错。
- [x] **T3** mock `snapshot_download` 落地验证（AC-1 本地优先分支 + AC-2 缺失分支），pytest 通过。
- [x] **T4** 用户裁定移除联网回退：本地缺失**不下载**直接抛 FileNotFoundError（含路径与指引）；回写 REQ-2/AC-2/AC-4/design（决策留档 specify/checklists.md 摘要）。
- [x] **T5** 更新测试：AC-2 断言本地缺失不联网且报错；pytest 通过。
- [x] **T6** 新增自动登记模块首版（`judge_self_introduction` 独立 LLM 判定 + `auto_enroll_voiceprint`）——**同轮被复盘废止**，见 T10。
- [x] **T7** provider 扩展：`auto_enroll_enabled`、`enroll_speaker_by_name`、`_resolve_or_register_speaker`、动态 roster 持久化与重载。
- [x] **T8** asr 基类后台挂钩首版 + `data/.config.yaml` 增 `auto_enroll` 配置。
- [x] **T9** 单测 AC-5/6/7 + 既有用例保绿；更新 loop-state。
- [x] **T10** （废弃标记）独立 LLM 判定 + 冷却门控经用户指出浪费 token，改复用同一次 LLM 请求。
- [x] **T11** 重写自动登记模块：删独立判定，新增 `REPORT_SPEAKER_IDENTITY_TOOL` 与 `handle_speaker_identity_report`。
- [x] **T12** `connection.chat`：未识别说话人且 function_call 时注入工具；收到调用 enroll 并从工具链剔除。
- [x] **T13** asr 基类：暂存 `_speaker_unknown`（本版本仍暂存 `_pending_auto_enroll_wav`，由 R2 移除）；删旧 `_maybe_auto_enroll_voiceprint`。
- [x] **T14** 移除 `min_interval_seconds` 冷却与旧测试；重写单测覆盖 AC-5/6/7/8/9。VERIFY PASS（2026-09-04，9 passed）。

### R2：音频不落 conn + 说话频率与 Top-N（REQ-8/9 / AC-10/11）[converged]

- [x] **T15** asr 基类移除 `conn._pending_auto_enroll_wav` 暂存，仅留布尔标记；provider 识别记录 `_last_audio`。
- [x] **T16** provider 频率统计（`_speaker_freq`/`_bump_freq`/`_load_freq`/`_persist_freq`）+ 单设备 Top-N 裁剪（`max_speakers`、`_maybe_prune_speakers`、`_delete_speaker_internal`）；`enroll_speaker` 缺省音频回退 `_last_audio`；`list_speakers` 增 `freq`。
- [x] **T17** 回调改 provider 最近音频；配置增 `max_speakers: 5`；单测覆盖 AC-10/11。VERIFY PASS（2026-09-04-R2，13 passed）。

### R3：登记复用识别特征零重复提取（REQ-10 / AC-12）[converged]

- [x] **T18** 识别缓存 `_last_embedding`；无显式音频时优先复用，消除同句二次特征提取。VERIFY PASS（2026-09-04-R3，14 passed）。

## 20261020_voiceprint 结构迁移 + 实现对齐 [converged]

- [x] **T19 五件套落位** `[← 20261020_voiceprint]`：`spec/`（spec.md F-1~F-6 + 契约/基线/约束 + P-1/P-2、unittest.md TP-1~13+R1~R3、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、xiaozhi-esp32-server-api.md、quickstart.md、checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json`。
- [x] **T20 实现对齐核实**（代码为事实源逐条 grep/read，禁跑命令）`[← 20261020_voiceprint]`：REQ-1~10/AC-1~12 全落地核实（无「写了未落地」项）；已落码未承载项补录 F-6/AC-13/14（管理端点 + 注册表 + list 的 freq 字段）；漂移登记：旧 design 重复契约小节/历史代码片段（DEC-3 归并留档）、provider docstring「modelscope 下载」与不联网行为不符（转 N2）；配置/权重现状核实（`data/.config.yaml` auto_enroll 段与 `models/voiceprint/.../campplus_cn_common.bin` 在位）。
- [x] **T21 迁移自检** `[← 20261020_voiceprint]`：REQ-1~10 全量映射 F-1~F-5 + F-6 补录（映射表见 specify/spec.md 开头）；AC-1~12 原号零变更 + 新增 AC-13~15；TP 新建号并全覆盖自检表；判定句零符号化（符号判据全下沉 plan/quickstart）；db-schema 只引用旧路径注「迁移进行中」、不重复表契约（本组件无表）；会话链路引用 `specs/specs/xiaozhi-service/`。
- [x] **T22 状态裁定与留档** `[← 20261020_voiceprint]`：组件状态沿用 done（DEC-2）；运行级条件项（UT-14~TP-R3、单测复跑）记 SKIPPED 不伪造；旧目录 `specs/voiceprint/` 保留原位不动（本批次硬约束：不编辑/删除旧目录；索引与旧目录处置由批次收尾统一执行，见 N1）。
  - 验证判据：quickstart §2~§4 静态断言本轮只读复核全命中。**状态：PASS（2026-10-20 迁移轮）。**

## 未闭环与下轮目标

- **N1 批次收尾联动（非本 agent 权限）**：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径 + 旧 `specs/voiceprint/` 四文件与 `.loop-state.json` 移除——共享索引与旧目录本迁移轮严禁触碰，留批次收尾。
- **N2 docstring 注释修**：`LocalVoiceprintProvider` 类文档「依赖 speakerlab 与 modelscope 下载模型权重」改为「本地优先、缺失不联网」（一行豁免级文档改动，实现轮顺带；specify 已按行为口径为准）。
- **N3 运行级补证（UT-14/TP-R2/R3）**：服务启动 + 真实语音「亮明身份」一轮 + 管理端点 curl 实调，留日志/文件证据后升级 AC-3 与 AC-13 运行级判定。前提：服务启动须人工批准（占端口/外呼 LLM）。
- **N4 单测复跑**：quickstart §1 命令在空闲环境复跑 14 用例（本轮并行纪律禁跑）；失败走有界修复循环。
- **N5 可测性改进候选（非 AC 判据）**：chat 注入条件分支（`_speaker_unknown` ∧ enabled）无独立单测、现靠静态断言+审查——可抽纯函数判定面补 host 用例；随后续功能改动顺带做。

## 20261028_specs-rewrite
- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-server-api.md）；unittest.md 按 IP/IT 改写；api/ui 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- 说明：上轮中断半成品收口：specify/ 已有 5 份沿用，本轮补齐 checklists.md（合并）与 integration-test.md（按 IP/IT 改写）、loop-state 重写；plan/xiaozhi-esp32-server-api.md 已全名迁入（上轮）。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
