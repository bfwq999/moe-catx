# 声纹识别需求台账（合并总工单 20261020_voiceprint）

> 本工单聚合 voiceprint 组件（`specs/specs/voiceprint/`）2026-09-04 三个实现轮（同一需求源，旧 loop-state 记 R1/R2/R3）+ 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/voiceprint/` 四文件的需求/验收/设计偏差原文，不丢失追溯）；完成报告见 `20261020_voiceprint_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/voiceprint/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/voiceprint/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。旧文件无需求 ID 分节（单特性单目录、REQ 连续编号），本台账按 loop-state 轮次分节；REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）。落点全部在 `xiaozhi-esp32-server/`（服务端 Python），非固件侧。

## 20260904-R1 声纹本地模型「本地优先」加载 + 自动登记声纹（REQ-1~7 / AC-1~9）

- 需求 ID：`20260904-R1`（旧时代无 ID，本台账按 loop-state 首轮登记）
- 创建时间：2026-09-04
- 状态：done（VERIFY PASS，9 passed）
- 涉及子工程：xiaozhi-esp32-server
- 来源轮次：voiceprint 初版（用户已本地放置 CAM++ 权重 + 「亮明身份」自动登记诉求）
- 组件现状入口：`specs/specs/voiceprint/spec/spec.md`（F-1 / F-2 / F-3）

### 背景 / 关联意图（原文留档，旧 requirements.md 头部）

用户已将 CAM++ 声纹模型权重下载到 `models/voiceprint/speech_campplus_sv_zh-cn_16k-common/campplus_cn_common.bin`，希望运行时优先使用该本地文件、不再联网 `snapshot_download`；仅当本地缺失时才回退联网下载。同时希望：用户向设备"亮明身份"（如"我是张三"）时，由**大模型判断**其是否在自我介绍（不靠关键词匹配），自动把本轮语音登记为该身份的声纹；声纹按设备 id 分目录隔离。

**设计复盘（2026-09-04）**：首版自动登记用"每句话额外发一次 LLM 判定身份"，用户指出浪费 token。改为**复用同一次主对话 LLM 请求**：未识别说话人时，向该请求注入 `report_speaker_identity` 工具，大模型在回答的同时顺带返回姓名，后端据此 enroll。无任何额外 LLM 调用。

### 原始需求（原文留档）

#### 本地优先加载
- REQ-1: 加载本地声纹模型时，若 `local_model_dir/<model_id 末段>/campplus_cn_common.bin` 已存在且非空，应直接使用该本地文件，不再调用 `snapshot_download`（联网）。
- REQ-2: 若本地文件不存在，**不联网下载**，直接抛出清晰错误提示（指明缺失的权重文件路径及如何获取模型），便于用户自行放置模型。
- REQ-3: 本地文件缺失时，应给出清晰错误日志（含缺失路径与获取指引），不静默加载失败导致识别静默不可用。

#### 自动登记声纹
- REQ-4: 用户一句话若被大模型判定为"亮明身份"，应自动用该轮语音（16k/16bit/mono WAV）登记声纹。身份判定**必须复用同一次主对话 LLM 请求**（向该请求注入 `report_speaker_identity` 工具，由大模型在回答时顺带返回姓名），**不得单独再发一次 LLM 请求**；判定基于大模型语义理解，不得用关键词规则匹配。
- REQ-5: 自动登记的声纹按 `device_id`（连接级 `client_id`）分目录隔离存储（沿用 `per_client_isolation` 既有能力）；若说话人是配置中已存在的姓名则归入其 `speaker_id`，否则动态新建并持久化（重启后仍可用）。
- REQ-6: 自动登记复用主对话 LLM 请求，不额外发起 LLM 调用、不引入独立后台任务；登记失败仅记日志，不影响主对话回复。
- REQ-7: `report_speaker_identity` 工具仅在**未识别说话人**（本轮声纹识别为"未知"）时注入主对话请求；已识别为已知说话人不注入，避免无效触发。该工具仅对 `intent_type=function_call` 模式生效（复用 tools 通道）。

### 验收标准（原文留档，旧 spec.md R1 段）

- AC-1: 当 `models/voiceprint/speech_campplus_sv_zh-cn_16k-common/campplus_cn_common.bin` 存在且非空时，加载走本地路径，`snapshot_download` 不被调用（mock 验证）。 bind: REQ-1
- AC-2: 当本地文件缺失时，不调用 `snapshot_download`（不联网），直接抛出清晰错误（FileNotFoundError 含缺失路径与模型获取指引）。 bind: REQ-2
- AC-3: 本地文件存在时，加载日志明确打印本地路径，服务启动后声纹识别可用。 bind: REQ-1,REQ-3
- AC-4: 本地缺失时报错日志清晰可见（含路径与获取指引），识别不可用而非静默崩溃。 bind: REQ-2,REQ-3
- AC-5: 未识别说话人时，主对话请求（`conn.chat` function_call 路径）被注入 `report_speaker_identity` 工具；大模型可在回答时顺带返回 `{"name": "姓名"}`。身份判定由同一请求的大模型完成，无独立 LLM 调用。 bind: REQ-4,REQ-7
- AC-6: 收到 `report_speaker_identity(name)` 工具调用后，用暂存的本轮 WAV 调用 `enroll_speaker_by_name` 登记；命中配置姓名归入其 `speaker_id`，新姓名动态注册并持久化到 roster 文件（重启可重载）。 bind: REQ-4,REQ-5
- AC-7: 自动登记不额外发起 LLM 调用、不引入独立后台任务；登记失败仅记日志，不影响主对话回复。 bind: REQ-6
- AC-8: 声纹存储目录按 `device_id` 隔离（启用 `per_client_isolation` 时 `enroll_dir/<device_id>/`），与既有隔离一致。 bind: REQ-5
- AC-9: `report_speaker_identity` 仅在未识别说话人时注入；已识别为已知说话人不注入。 bind: REQ-7

### 追加轮 changelog（原文留档，旧 design/tasks 偏差记录）

- 2026-09-04：首版 `_load_model` 曾设计为「本地优先、缺失回退联网下载」，同轮 T4 用户裁定改为**缺失不下载、直接报错**（REQ-2/AC-2/AC-4/design 回写）。
- 2026-09-04：初版自动登记用"每句独立 LLM 判定 + 冷却/去重（min_interval_seconds）"，用户指出浪费 token；改为复用主对话同一次 LLM 请求（注入 `report_speaker_identity` 工具）。相应移除 `_maybe_auto_enroll_voiceprint`、冷却/去重逻辑、`min_interval_seconds` 配置。
- 历史现状注：旧 design「现状」节所贴 snapshot_download 先行代码为**改造前**事实（该分支缺陷致本地权重永不被读——`snapshot_download` 成功即用 cache_dir、失败即抛异常、回退分支不可达），迁移轮按现码重写后该段仅存台账。

## 20260904-R2 音频不暂存于连接对象 + 说话频率与 Top-N 保留（REQ-8~9 / AC-10~11）

- 需求 ID：`20260904-R2`
- 创建时间：2026-09-04（同日第二轮）
- 状态：done（VERIFY PASS，13 passed）
- 涉及子工程：xiaozhi-esp32-server
- 组件现状入口：`specs/specs/voiceprint/spec/spec.md`（F-4 / F-5）

### 原始需求（原文留档）

- REQ-8: 未知说话人音频**不得暂存在连接对象（conn）上跨轮滞留**。声纹 provider 在 `identify_speaker` 时内部保留"最近一次识别音频"，自动登记时复用该音频完成 enroll。
- REQ-9: 声纹 provider 统计每个说话人的说话次数（识别命中或自动登记均 +1）并持久化；单个设备仅保留说话频率最高的 N 个说话人（默认 N=5，可经 `auto_enroll.max_speakers` 配置）。超过上限时，按频率升序裁剪最低频的**自动登记**说话人；预配置说话人受保护，不参与自动裁剪。

### 验收标准（原文留档）

- AC-10: 未知说话人识别音频不经过 conn 暂存：`base.py` `handle_voice_stop` 不再设置 `conn._pending_auto_enroll_wav`；自动登记由 provider 通过 `_last_audio`（同轮识别音频）完成 enroll。 bind: REQ-8
- AC-11: 说话人说话频率被统计并持久化（`_freq_path`）；单设备超出 `auto_enroll.max_speakers`（默认 5）时仅保留最高频说话人，最低频自动登记说话人被裁剪，预配置说话人不被自动裁剪。 bind: REQ-9

### 追加轮 changelog（原文留档）

- 2026-09-04：自动登记首版把未知说话人 WAV 暂存在 `conn._pending_auto_enroll_wav`，用户指出不应把音频挂在连接对象上跨轮滞留⇒移除；用户进一步要求统计说话频率、单设备仅保留最常说 N 人（默认 5）⇒频率统计/持久化/Top-N 裁剪落地。全量单测 13 passed。

## 20260904-R3 登记复用识别阶段 embedding（REQ-10 / AC-12）

- 需求 ID：`20260904-R3`
- 创建时间：2026-09-04（同日第三轮）
- 状态：done（VERIFY PASS，14 passed）
- 涉及子工程：xiaozhi-esp32-server
- 组件现状入口：`specs/specs/voiceprint/spec/spec.md`（F-4）

### 原始需求（原文留档）

- REQ-10: 自动登记应复用识别阶段已算出的说话人 embedding（`_last_embedding`），避免对同一句实时音频重复执行解码+重采样+Fbank+模型推理；仅在识别阶段 embedding 缺失时回退到最近识别音频重新提取。

### 验收标准（原文留档）

- AC-12: 自动登记路径不重复提取特征：复用识别阶段已算出的 embedding（`_last_embedding`）完成 enroll，不再对同一句实时音频二次 `torchaudio.load`+Fbank+推理；`_extract_embedding` 在自动登记路径下不被二次调用。 bind: REQ-10

### 追加轮 changelog（原文留档）

- 2026-09-04：enroll_speaker 在无显式音频时优先复用 _last_embedding，消除重复特征提取。全量单测 14 passed。

## 20261020_voiceprint 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_voiceprint`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体状态维持 done——REQ-1~10 全落地无滞留）
- 涉及子工程：specs（规格资产），不动服务端代码
- 组件现状入口：全组件

### 原始需求（用户指令要旨）

把旧四文件规格 `specs/voiceprint/` 迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/voiceprint/`，并新建需求台账 `specs/changes/20261020_voiceprint/`。范围=**迁移+重新对齐实现**：逐条对照当前代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。硬约束：只新建上述两路径；不触碰共享索引与旧目录；不执行任何构建/测试/连库（验证仅 grep/read）；交叉一致性——db-schema 只引用旧路径注「迁移进行中」，会话链路引用 `specs/specs/xiaozhi-service/`。

### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；REQ 按能力域重切为 F-1~F-6，**AC-1~12 原号全保留**（判定句零符号化重写），新增 AC-13~15。
- 对齐修正（口径变更点）：① 补录已落码未承载的**声纹运行时管理面**（HTTP enroll/delete/list + 客户端注册表 + list 含 freq）为 F-6/AC-13/14；② 新增基线 AC-15（异常全捕获仅日志化 + 推理不阻塞事件循环，从 REQ-3/6 抽出）；③ 旧 design 重复「接口契约」小节与首版历史代码片段归并（原文存本台账）；④ 代码注释级漂移登记（provider docstring「依赖 modelscope 下载」与不联网行为不符，转 tasks N2，本轮不动码）。
- 无「写了未落地」需求项；无需求语义变更（除符号口径重排与补录承载）。

### U-x 假设（迁移时点核实依据，均只读 grep/审查取得）

- U-1：以 `xiaozhi-esp32-server/core/utils/voiceprint_provider.py`（849 行）现码为行为事实源——本地优先分支（exists∧getsize>0）、缺失 FileNotFoundError 无任何下载执行点、`_last_audio/_last_embedding`、频率三函数、`_maybe_prune_speakers`（伐 `auto_` 保预配置）、`per_client_isolation` 与三账本命名、注册表三函数，逐项核实一致。
- U-2：`core/connection.py` chat 注入条件（function_call ∧ depth==0 ∧ `_speaker_unknown` ∧ auto_enroll_enabled，注入即复位）与收尾剔除（`report_speaker_identity` 不进 func_handler）、`client_id=device_id or session_id` 装配与 register/unregister 生命周期——grep+read 核实。
- U-3：`core/providers/asr/base.py` 无 `_pending_auto_enroll_wav`；全仓 `judge_self_introduction`/`_maybe_auto_enroll`/`min_interval` 扫描为空（无历史方案回潮）。
- U-4：测试与证据面——`tests/test_voiceprint_local_priority.py`（2 用例）+ `tests/test_voiceprint_auto_enroll.py`（12 用例）在位、与旧 loop-state「14 passed」轮对应；**本轮未复跑**（任务禁跑命令），历史证据按旧 `.loop-state.json` 如实转录；运行级（服务启动、端点实调）从未留证，标 SKIPPED 条件项。
- U-5：本地权重 `models/voiceprint/speech_campplus_sv_zh-cn_16k-common/campplus_cn_common.bin` 文件在位；`data/.config.yaml` voiceprint 段（mode:local、auto_enroll.enabled/max_speakers:5、per_client_isolation:true）与配置键表一致。
- U-6：全仓无库表涉及——`sql/` 与 ORM 模型无声纹表（db-schema 组件为表真源，批次 B 迁移中，本组件登记不涉表）；git 历史仅一条 `b007843 增加声纹`（只读 log 核实，无多轮提交拆分）。

### 完成报告

见同目录 `20261020_voiceprint_report.md`。
