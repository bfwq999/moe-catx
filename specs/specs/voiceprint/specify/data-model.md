# 数据模型：voiceprint 组件（现状）

> 本组件**无数据库表、无 ORM 实体、无迁移脚本**（2026-10-20 对齐核实：`xiaozhi-esp32-server/sql/` 与 `core/user/models` 无任何声纹相关表/实体；`specs/db-schema/`（旧路径，批次 B 迁移进行中）为全仓表设计真源——本组件登记为**不涉表**；若未来声纹登记入库，须回 ② SPECIFY 重开条目并遵从该组件新五件套，勿猜其结构）。本文承载：模型文件布局、device_id 目录结构、持久化 JSON 账本实体与配置键。

## 1. 配置键（voiceprint 段，运行配置真源 `data/.config.yaml`；`config.yaml` 为默认模板）

| 键 | 默认值 | 现值（data/.config.yaml） | 语义 |
| --- | --- | --- | --- |
| `voiceprint.mode` | `http` | `local` | 工厂选择 Local/Http provider（本组件条目均约束 local 模式） |
| `voiceprint.speakers` | 空 | test1/test2/test3 三条 | `speaker_id,名称,描述` 逗号三元组 ⇒ speaker_map |
| `voiceprint.similarity_threshold` | 0.4 | 0.4 | 1:N 余弦相似度判定阈 |
| `voiceprint.auto_enroll.enabled` | true | true | 自动登记开关（F-2 注入前置条件之一） |
| `voiceprint.auto_enroll.max_speakers` | 5 | 5 | 单设备 Top-N 保留上限（F-5；`<=0` 视为不裁剪） |
| `voiceprint.local.model_id` | `iic/speech_campplus_sv_zh-cn_16k-common` | 同左 | CAM++ 模型标识（SUPPORTS 表三项之一，不在表内⇒禁用） |
| `voiceprint.local.local_model_dir` | `./models/voiceprint` | 同左 | 本地权重根目录（F-1 判据路径 = 该目录 + model_id 末段 + 权重文件名） |
| `voiceprint.local.enroll_dir` | `./data/voiceprint/enroll` | 同左 | 注册音频目录（隔离后实际为 `enroll/<safe_id>/`） |
| `voiceprint.local.enroll_cache` | `./data/voiceprint/enroll_embeddings.json` | 同左 | 向量缓存（隔离后加 `_<safe_id>` 后缀） |
| `voiceprint.local.per_client_isolation` | true | true | 按设备隔离总开关（F-3） |
| （已废弃）`auto_enroll.min_interval_seconds` | — | 不存在 | 首版冷却配置，2026-09-04 复盘轮移除（全仓扫描为空，AC-7 判据之一） |

**变更记录**
- 20261020_voiceprint 迁移登记（旧 design §接口契约 + 配置段口径；`max_speakers` 为 R2 轮增、现码与配置两处一致核实）

## 2. 文件布局与 device_id 目录结构

```
xiaozhi-esp32-server/
├── models/voiceprint/                                  # local_model_dir
│   └── speech_campplus_sv_zh-cn_16k-common/            # model_id 末段（=save_dir）
│       └── campplus_cn_common.bin                      # 权重文件（存在且非空⇒本地优先加载；缺失⇒报错不联网）
└── data/voiceprint/
    ├── enroll/<safe_client_id>/                        # 注册音频目录（按设备隔离）
    │   └── <speaker_id>.wav|.pcm                       # 预置说话人注册音频（16k/16bit/mono；.pcm 自动封装 WAV）
    ├── enroll_embeddings_<safe_client_id>.json         # 向量缓存 {speaker_id: [192 维 float]}
    ├── enroll_embeddings_speakers_<safe_client_id>.json# 动态说话人 roster（仅 auto_ 前缀：{sid:{name,description}}）
    └── enroll_embeddings_freq_<safe_client_id>.json    # 频率账本 {speaker_id: int}
```

- `safe_client_id`：连接级 `client_id = device_id or session_id`（connection 装配点）经非法字符替换（`[^A-Za-z0-9_.-]→_`）的文件名形态。
- 三账本路径同源派生自 `enroll_cache`（splitext 后拼 `_<safe_id>`），未启用隔离时落无前缀全局文件（`default` 名册语义）。
- roster/频率/缓存均启动重载、变更即写回（重启后自动登记说话人仍可识别，REQ-5/9 的持久化面）。

**变更记录**
- 20261020_voiceprint 迁移登记（旧 design 仅口述 enroll_dir 隔离，三账本文件命名为 R2/R3 轮实现事实，本次结构化落表；无迁移动作——纯文件态，删除设备目录即整库重置）

## 3. 内存实体（provider 实例态，连接级）

| 实体 | 类型/形态 | 语义 | 归属条目 |
| --- | --- | --- | --- |
| `speaker_map` | `{speaker_id: {name, description}}` | 配置说话人 + 启动时合并动态 roster | F-2/F-3 |
| 动态 speaker_id 规则 | `auto_<姓名净化 slug>`，slug 空回退 `auto_<abs(hash)>` | 自动登记命名空间前缀（裁剪/保护判据即此前缀） | F-3/F-5 |
| `_enroll_embeddings` | `{speaker_id: embedding(192 维)}` | 1:N 比对库（缓存优先、enroll_dir 补齐） | F-1/F-5 |
| `_speaker_freq` | `{speaker_id: int}` | 说话次数（识别命中或登记 +1，持久化） | F-5 |
| `_last_audio` / `_last_embedding` | bytes / embedding 单槽 | 最近一次识别音频与特征（自动登记复用源；不挂 conn） | F-4 |
| `_speaker_unknown`（连接对象） | bool | 未知说话人标记（asr 基类置位、chat 注入即复位） | F-2 |
| 进程级注册表 | `{safe_client_id: provider}`（register/unregister/get 三函数） | HTTP 管理端点按请求头定位声纹库；连接建立注册、关闭注销 | F-6 |
| `list_speakers` 输出项 | `{speaker_id, name, enrolled, freq, description?}` | 管理面列表（freq 为 R2 轮契约增项） | F-5/F-6 |

**变更记录**
- 20261020_voiceprint 迁移登记（`list_speakers` 的 freq 字段属「已落地未承载」项，随 F-6 一并补录）

## 4. 库表

- **N/A（无表）**：本组件不落库（§开头裁定）。表设计真源引用：`specs/specs/db-schema/`（已迁入五件套）。
- 会话/连接/设备标识（`device_id` 来源与鉴权）实体归 `specs/specs/xiaozhi-service/`（已迁全路径）与其引用的 db-schema 真源，本组件只消费连接级字段、不定义。

## 5. 迁移与回滚

- N/A：无数据库/NVS 迁移。文件态变更（如命名规则调整）随代码生效；回滚=回退代码，历史文件不损坏（读取路径均容错：缺文件/坏 JSON ⇒ 空态起，仅告警）。
