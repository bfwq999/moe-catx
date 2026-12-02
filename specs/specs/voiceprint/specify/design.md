# design.md — voiceprint 公共·主纲（设计现状）

> 本文是声纹组件（本地模型「本地优先」加载 + 自动登记 + 运行时管理）的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-server-api.md`（服务端契约：加载策略、自动登记链路、与主对话 LLM 请求的复用点、管理端点）、`data-model.md`（模型文件布局、device_id 目录结构、持久化实体与配置键；本组件无库表）、`quickstart.md`（单测/静态断言/运行级验证命令的唯一落点）、`checklists.md`（确认区，历史 CHK/DEC 已闭环留痕）。
>
> 设计前置门禁：`.speckit/constitution.md` 在 2026-10-20 迁移时点已存在于仓（本迁移轮按任务纪律只读 specs 与实现代码，未复诵宪法全文；冲突核对以子工程 `AGENTS.md` 更严格条款优先）。`xiaozhi-esp32-server/AGENTS.md` 工程事实：Python 3.10；`torch/torchaudio==2.2.2`、`numpy==1.26.4` 版本锁定；改动只在 server 目录内；运行配置 `data/.config.yaml`（`config.yaml` 为默认模板勿直接改用于运行）；入口 `app.py`（WebSocket + HTTP + GC）。
>
> **宪法/门禁符合性：通过（以子工程 AGENTS.md 为基准核对；provider 与工具模块落 `core/utils/`、HTTP 面落 `core/api/`、挂钩落 `core/connection.py` 与 `core/providers/asr/base.py`，均沿既有分层，无跨子工程改动）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | Python 3.10（xiaozhi-esp32-server 子工程内） |
| 目标平台 | 服务端进程（每设备连接实例化一个本地声纹 provider）；推理 CPU/CUDA 自适应（torch） |
| 主要依赖 | `torch`/`torchaudio`（版本锁定 2.2.2）、`speakerlab`（3D-Speaker 推理库，git 安装）、`modelscope`（仅作获取指引文案与单测 mock 对象，**运行期不调用其下载**）、`aiohttp`（管理端点）、loguru 日志 |
| 存储 | **无数据库表、无 Redis**：全部为按设备隔离的本地文件（模型权重、注册音频、向量缓存、动态名册、频率账本——布局真源见 data-model.md §2） |
| 测试框架 | pytest（`tests/test_voiceprint_local_priority.py` + `tests/test_voiceprint_auto_enroll.py`，14 用例；`pytest.ini` 登记）；结构断言 grep + 代码审查 |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：本地推理经线程池执行不阻塞事件循环；自动登记复用识别阶段 embedding（零重复特征提取，F-4 的行为级性能要求） |
| 约束（AGENTS 红线） | ① 只在 server 目录内改动；② 依赖版本锁定升级须先确认兼容；③ 运行配置走 `data/.config.yaml`；④ 身份判定不得引入独立 LLM 请求（REQ-4 定稿，复用 `conn.chat` tools 通道） |
| 规模/范围 | `core/utils/voiceprint_provider.py`（provider 三实现 + 注册表）、`core/utils/voiceprint_auto_enroll.py`（工具定义与回调）、`core/connection.py`（chat 注入/收尾剔除、provider 装配/注册/注销）、`core/providers/asr/base.py`（未知标记）、`core/api/voiceprint_handler.py` + `core/http_server.py`（管理路由）；会话协议其余部分契约真源在 `specs/specs/xiaozhi-service/`，本组件仅声明挂接点 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_voiceprint/             # 需求台账（旧四文件原文 + 2026-09-04 三轮分节留档 + 完成报告）
│   └── specs/voiceprint/                        # 本组件五件套
├── xiaozhi-esp32-server/                        # 唯一实现子工程 · 对应 xiaozhi-esp32-server-api.md
│   ├── core/utils/voiceprint_provider.py        # Local/Http provider + 进程级客户端注册表（849 行现状）
│   ├── core/utils/voiceprint_auto_enroll.py     # REPORT_SPEAKER_IDENTITY_TOOL + handle_speaker_identity_report
│   ├── core/connection.py                       # chat 工具注入/收尾剔除；连接装配 register、关闭 unregister
│   ├── core/providers/asr/base.py               # handle_voice_stop：并发识别 + _speaker_unknown 标记
│   ├── core/api/voiceprint_handler.py           # enroll/delete/list HTTP 面
│   ├── core/http_server.py                      # /xiaozhi/voiceprint/* 路由装配
│   ├── models/voiceprint/speech_campplus_sv_zh-cn_16k-common/   # 本地权重（campplus_cn_common.bin，已就位）
│   ├── data/.config.yaml                        # voiceprint 段（运行配置真源）
│   └── tests/test_voiceprint_*.py               # 14 用例套件
└── xiaozhi-esp32-embedded2/                     # 设备侧（仅音频上行与会话承载，不感知声纹逻辑；契约归 xiaozhi-service/transport 组件）
```

## 3. 宪法/门禁符合性核对

- 分层：工具定义与回调独立成模块（`core/utils/`）、HTTP 面落 `core/api/`、连接挂钩落 `core/connection.py`/`asr/base.py`——符合 server AGENTS 目录分层；provider 不反向 import handler。
- 复用第三方（总纲 §6.2）：推理用 3D-Speaker/speakerlab + CAM++ 预训练权重（成熟开源方案），向量比对用 `torch.nn.CosineSimilarity`，无自研推理/特征基础设施；WAV 封装用标准库 `wave`。
- 依赖方向：自动登记搭车既有 function_call tools 通道（与 DIRECT_ANSWER_TOOL 同型虚拟工具范式），未新起 LLM 客户端/后台任务——满足 REQ-4/6 红线。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（补录 F-6 仅登记既有代码，不动实现）。
- 已知漂移登记（不动码，留实现轮修）：`LocalVoiceprintProvider` 类 docstring 仍写「依赖 modelscope 下载模型权重」，与「缺失不联网」现行为不符——注释级漂移，记入 tasks 未闭环候选。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 自动登记「搭车」机制（工具注入 + 收尾剔除） | 用户 2026-09-04 复盘否决「每句独立 LLM 判定」（浪费 token）；判定要语义化（关键词规则被 REQ-4 明令禁止） | 候选①独立 LLM 判定被否；候选②纯关键词匹配违反需求；搭车既有 tools 通道复用同一次请求为零额外调用的唯一既有条款路径（与 direct_answer 同型先例） |
| 说话频率/Top-N 裁剪、动态 roster 文件持久化 | 单设备内存声纹库须有界；自动登记说话人重启后仍可用 | 候选「入数据库表」被范围裁定否决——本组件为连接级文件态（多设备隔离天然按目录达成），且表设计真源在 db-schema 组件（批次 B 迁移中），不为其开表；体量小（三个 JSON 账本文件），无第三方必要 |
| 识别特征复用（`_last_embedding`） | 同一句音频识别已提取过 embedding，登记再提取为纯浪费；conn 暂存音频被用户否决（REQ-8） | provider 内单槽缓存是最小充分方案；无第三方 |

- 可测性现状：核心链路（加载分支/登记/裁剪/回调）以 pytest + monkeypatch/mock 可独立验证（14 用例即证）；连接挂钩注入条件（chat 内分支）无独立单测、靠静态断言 + 代码审查 + 运行级条件项——如实记录，改进候选见 tasks 未闭环节。

## 5. 变更记录

- 20261020_voiceprint 自旧 `design.md`（三段式：本地优先加载 / 自动登记追加 / 音频不暂存+频率裁剪追加）拆分迁入：技术上下文/结构/门禁/自研举证归本文件；接口与加载策略/登记链路/复用点契约归 `xiaozhi-esp32-server-api.md`；文件布局/配置键/实体归 `data-model.md`；验证命令归 `quickstart.md`。并**按当前实现对齐**：REQ-1~10 逐条核实全落地（无「写了未落地」项）；补录运行时管理面（F-6）；旧 design 两处重复「接口契约」小节与首版历史代码片段归并留档台账（组织级漂移修正）；docstring 行为漂移登记 §3。
- 20261112_voiceprint-rename 用户纠偏「同一声纹变名字后要更新不要总是插入」：登记判定依据=本轮识别结果（识别命中已知说话人后自称新名字 ⇒ 更名既有记录，保留 speaker_id/频率，不插入；未知 ⇒ 维持动态新增），不做相似度比对；身份上报工具注入门控放宽为未知/已知均可注入。机制增量见 `xiaozhi-esp32-server-api.md` §2，需求增量见 `spec.md` F-2/AC-6/AC-9。
