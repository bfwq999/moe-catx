# 数据模型：xiaozhi-service 组件（现状）

> 本组件**无新增数据库表**；本文承载设备侧 NVS 键、内存配置结构、报文/帧结构契约，以及服务端只读数据消费。跨子工程共享口径，公共一份。

## 1. NVS 键（设备侧，embedded2）

### 键 bound_flag（绑定本地缓存）
- 归属：framework NVS（`framework::storage::Storage::nvs()`），键常量 `kBoundKey`；语义源 `specs/specs/framework/`（REQ-42②），本组件为写入/消费方。

| 项 | 值 |
| --- | --- |
| 类型 | int（true=1 / false=0），`SetInt` 自动 commit |
| 写入方 | `Binding::SetBound(bool)`：OTA 解析 `binding.bound` 后（F-8）；绑定成功演示桩（F-8/AC-28）；开发期模拟注入（偏差 D22，`App::Init` 内真实绑定服务落地后移除） |
| 读取方 | `Binding::IsBound()`：`WakeTargetState` 前置判定、`kBindStateSynced` 重判、`StartChat` 入口守卫、`kCloudUp` 兜底 |
| 缺失语义 | 无值⇒视为未绑定（REQ-30 不放行会话） |

**变更记录**
- 20260925_binding-recovery 新增演示桩写入路径；无需迁移（单键置位）
- 20260926_binding-gate 新增 OTA 权威写入 + 同步事件；无需迁移
- 20260926_binding-gate 追加开发期模拟注入（D22，临时桩）

### 1.2 键 `last_act`（最后一次成功交互时刻）· DM-2

| 项 | 值 |
| --- | --- |
| 类型 | `int64_t` 秒级时间戳，经 `SetInt<int64_t>` 写入并自动提交 |
| 键长 | 8 字符，须以 `static_assert` 锁死 ≤15 字符（ESP-IDF NVS 键长硬约束，超限真机静默失败） |
| 写入方 | **大模型对本轮对话成功返回后**写入（用户 DEC-1/DEC-2：网络不可达 / 未收到成功响应则不写）；单次成功交互恰好一次（F-12/AC-61/AC-62） |
| 读取方 | 同一次唤醒受理时读取旧值，随 `listen.detect` 上报（F-12/AC-60） |
| 缺失语义 | 无值⇒视为首次使用，上报报文不带时间字段（F-12/AC-61） |
| 有效性判据 | 设备时间 ≥ 可校准门槛才允许写入；未校时 / 应答超时不得写入 |

**变更记录**
- 20261110_record-interaction-memory 新增（受影响 AC-58、AC-60、AC-61、AC-62）；无迁移（存量无值⇒首次使用语义，兼容）；裁定回写（2026-11-10）：写入时机改为「成功返回后」，未达服务端不写（CHK-2/DEC-1/DEC-2）

### 1.3 键 `last_mood`（最后一次心情）· DM-3

| 项 | 值 |
| --- | --- |
| 类型 | 字符串（情绪名，取自服务端下发的 23 名集合），经 `SetStr` 写入并自动提交 |
| 键长 | 9 字符，须以 `static_assert` 锁死 ≤15 字符 |
| 写入方 | 下行 `llm` / `emote` 消息取到情绪名时；**仅值变化才写**，空值与未知名不写（F-12/AC-59/AC-62） |
| 读取方 | 设备本机留档消费；**不随任何上行报文携带**（守 `moecat-home` INV-6「固件不上报心情」） |
| 缺失语义 | 无值⇒无最后心情，不产生默认心情、不阻塞唤醒 |

**变更记录**
- 20261110_record-interaction-memory 新增（受影响 AC-59、AC-62、AC-63）；无迁移

## 2. 配置结构（设备侧内存，不落存储）

### `XiaozhiConfig`（协议层注入配置，REQ-9：不读 NVS、显式注入）

| 字段 | 类型 | 默认 | 含义 | 来源 |
| --- | --- | --- | --- | --- |
| protocol_version | int | 1 | hello.version 与二进制封装版本（1=裸流/2/3） | F-2/F-6 |
| audio_sample_rate | int | 16000 | 期望上送采样率（hello.audio_params） | F-2 |
| audio_channels | int | 1 | 声道 | F-2 |
| audio_frame_duration | int | 60 | OPUS 帧时长 ms | F-2/F-6 |
| feature_mcp | bool | true | hello.features.mcp | F-2/F-9 |
| feature_aec | bool | false | hello.features.aec | F-2 |
| hello_timeout_ms | int | 10000 | 协商超时⇒回落 | F-2/AC-8 |

- 协商产物（服务端权威）：`session_id`（归消息通道持有）、`server_sample_rate`（默认 24000，仅 >0 覆盖）、`server_frame_duration`（默认 60）。
- 空闲超时：不属 `XiaozhiConfig`——运行期经 `OtaService::GetVoiceTimeoutMs()` 读取（服务端约定字段 `close_connection_no_voice_time`，默认 30s），会话服务内不得硬编码（F-7/AC-20）。

**变更记录**
- 20260922_migration 新增结构（D7 补回定义）
- 20260925_run-loop 新增 OTA 超时读取路径
- 20261016_envelope 修改——session_id 持有由协议层迁通道层

## 3. 报文与二进制帧结构（跨仓契约，单点真源在此）

### 3.1 上行信封（REQ-45）
`{ "session_id": "<通道持有>", "type": "<listen|abort|mcp|…>", "payload": { <业务字段> } }`

| type | payload | 备注 |
| --- | --- | --- |
| listen start | `{"state":"start","mode":"auto"|"manual"|"realtime"}` | F-4 |
| listen stop | `{"state":"stop"}` | F-4 |
| listen detect | `{"state":"detect","text":"<唤醒词>"[,"last_interaction":<秒级整数>]}` | F-4 / F-12；`last_interaction` 为可选字段，取值与缺席语义见 §1.2，首次 / 未校时不得出现 |
| abort | `{"state":…, "reason":"wake_word_detected"?}` | reason 可缺 |
| mcp | 透传 payload | F-4/F-9 |
| pong | `{"type":"pong","transport":"websocket"}` | F-3 |
| hello | 组包归通道层（2026-10-18 移交），字段契约见 `specs/specs/transport/`：`{"type":"hello","version":1,"features":{"mcp":true},"transport":"websocket","audio_params":{"format":"opus","sample_rate":16000,"channels":1,"frame_duration":60}}` | F-2 |

### 3.2 下行（设备双模解析：有 payload 取子对象、无则整条透传）
`hello`（通道保留类型）/ `ping` / `tts`（`state=start|stop`、其余字段对齐原 embedded 参考样例；**注：旧 design 引用的 `artifacts/xiaozhi-downlink-example.json` 在仓库中不存在，为悬空引用**，样例待补或判据改指 server 测试夹具，已记 review）/ `stt` / `llm`（`emotion` 字段）/ `emote`（`emotion`）/ `mcp` / `xiaozhi`（主题，原 `dh_theme` 更名）。

### 3.3 二进制音频帧（v2/v3 布局，实测固化）
- `BinaryProtocol2`（packed，**16 字节头**，网络序）：`version(u16) / type(u16) / reserved(u32) / timestamp(u32) / payload_size(u32) + payload[]`——真实布局以固件结构体为准（非早期"12 字节"理解，REQ-44 测试固化）。
- `BinaryProtocol3`（packed，4 字节头）：`type(u8) / reserved(u8) / payload_size(u16，网络序) + payload[]`；v3 的 timestamp 恒 0。
- 其他版本：裸 payload。
- `AudioStreamPacket`（解封产物）：`sample_rate / frame_duration / timestamp / payload[]`。

**变更记录**
- 20260922_migration 新增消息表与帧结构
- 20261014_wire-testability 固化 v2 真实 16 字节布局（结构体复用防漂移）
- 20261016_envelope 新增信封/payload 拍平口径
- 20261018_hello-handover hello 组包真源改指 transport
- 20261110_record-interaction-memory 新增 `listen.detect` 可选字段 `last_interaction`（受影响 AC-60、AC-63、AC-66、AC-68）

## 4. 服务端数据消费（只读，无表变更）

| 数据 | 来源 | 用途 | 迁移 |
| --- | --- | --- | --- |
| `Device` 表绑定记录（按 `Device-Id`） | `core/user/models` + 同进程 DB | OTA 响应 `binding.bound` 判定（server-api §1.3） | 无（只读查询） |
| `EMOJI_MAP`（代码内表，23 名） | `core/utils/textUtils.py` | 情绪名集，跨仓契约断言对象 | 无 |
| 唤醒上报的 `last_interaction`（连接上下文，不落库） | 设备 `listen.detect` 可选字段 | 服务端按自身时钟算间隔并仲裁招呼路径（server-api §1.5 / §1.6） | 无（进程内消费，不新增表 / 字段） |

## 5. 迁移与回滚

- 本组件历次改动**均无数据迁移**：NVS 为新增单键（存量无值⇒默认未绑定语义，兼容）；服务端为响应增字段（设备侧缺失不动作，双向兼容）；帧结构无变。回滚=应用回退即可，无脚本序列。
- 20261110_record-interaction-memory 新增两个设备端非易失键（`last_act` / `last_mood`）与一个可选上送字段，**均无数据迁移**：存量无值⇒首次使用 / 无最后心情语义（兼容）；服务端不新增表 / 字段、不产生 DDL、不调用 vp-config；回滚=应用回退，键残留不影响既有唤醒链路。心情只本机留档、不上行，不与 `moecat-home` 心情真源冲突。
- DM-CHA-01（20261110_record-interaction-memory/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §1.2 / §1.3 两键、§3.1 可选字段、§4 服务端消费行、§5 迁移口径 · 原因：既有数据模型无交互记忆与历史时刻字段 · 关联 AC-58~AC-63、AC-64、AC-66、AC-68 · batchId `20261110_record-interaction-memory-01` · 对端需求份回写：`spec.md` F-12/F-13。

## 6. 本需求零变更声明（20261114_full-duplex-voice）

全双工语音输入（F-18/AC-100~104）不新增、不修改任何报文结构、二进制帧布局与存储表：设备侧复用既有 `abort` 帧（CHK-3 零新增帧类型）与既有上行音频帧；服务端即时 VAD abort 增强复用既有 abort 处理路径（AC-102）；零 DDL、零配置结构变更。

## 7. 小智角色数据模型（20261115_xiaozhi_role · DM-CHA-01，待 DEC-1 裁定冻结）

> 本需求新增自建表与设备表扩展列；DDL 落 `xiaozhi-esp32-server/sql/migrations/V<时间戳>__xiaozhi_role.sql`（纯 SQL、SQLite 方言、前向-only）并同步 `sql/schema.sql` 快照；运行时事实源 `core/user/models.py`。**不使用 VP 实体配置**（workspace 数据库规范），vp-config 护栏不触发。

### 7.1 角色库（文件模式）· DM-4 · D-CHA-03 改造

> **t_roles 表已去除**（2026-11-16 用户裁定：去掉表，改成文件模式）；**角色目录形态**（20261116_role-prompt 条件 1，DM-CHA-05）：角色定义唯一真源 =
> `data/roles/`（角色目录：索引 `roles.json` + 各角色提示词文档，随仓库进库），单点读取 `core/user/roles_file.py`；
> 清单/绑定校验/人设与音色解析全部读文件，改角色 = 改 JSON + 重启（零迁移）。
> 字段口径不变（枚举校验由 `roles_file._normalize_role` 承接，替代原表 CHECK）：

| 字段（JSON 键） | 类型 | 约束 | 含义 |
| --- | --- | --- | --- |
| id | integer | 必填、正整数、全局唯一 | 角色 id（`t_devices.role_id` 引用它，须稳定不复用） |
| name | string | 必填、全局唯一 | 角色名称（展示用，如「豆豆」） |
| gender | string | 仅 male/female | 性别（男/女） |
| age_tier | string | 仅 infant/child/teen/youth/middle/senior | 年龄档六档：幼儿 3-6 / 儿童 7-12 / 少年 13-17 / 青年 18-39 / 中年 40-59 / 老年 60+ |
| personality_tags | string[] | 元素取预置八枚（活泼/温柔/幽默/毒舌/高冷/暖心/冷静/元气；未知安全忽略） | 性格标签 |
| persona_note | string\|null | 可缺省 | 自定义补充描述（自动生成角色段时原样融入；角色 `prompt` 非空时不融入，CHK-2 采推荐待裁定） |
| prompt_file | string\|null | 可缺省 | **角色提示词文档引用**（条件 1，DM-CHA-05，推翻首轮 DEC-2 的内联 `prompt`）：相对**索引文件所在目录**（`data/roles/`）解析（CHK-5 采推荐，如 `"豆豆.md"`）；文档存在且内容非空（strip 后）⇒ 角色段直接取文档原文 strip（替代自动生成段，AC-123）；文档缺失/为空/属性缺省/非字符串 ⇒ 沿用自动生成段（零回归）；路径穿越（`..`/绝对路径）拒绝并 warn（AC-122）；按字面量原样注入（不做模板展开，CHK-3）；运行时每次读盘即时生效（AC-124）；不出现在移动端载荷（AC-125，DEC-1） |
| enabled | boolean | 缺省 true | 是否可选（false 不进清单、不可绑定） |

- 预置 8 角色（覆盖六档×两性别）以文件初版进库；缺失/非法条目跳过并 warn，清单整体缺失 → 空清单不崩服务；启动期（`app.py`）加载校验一次。
- **移除角色 = JSON 删条目（无墓碑）**：已绑定设备的 `role_id` 悬空，解析链按三分支优先级回退（role 查不到 → role_description → 全局默认），绑定不清理、不可恢复属预期（用户 2026-11-16 裁定）。
- 年龄档语言风格锚点（生成角色段用，代码内配置数据）：幼儿=奶声奶气、多用叠词、句子短；儿童=好奇活泼、词汇简单；少年=有网感、叛逆或求知；青年=自然口语主力；中年=沉稳、有生活阅历；老年=慈祥、语速慢、爱叮嘱。

### 7.2 表 `t_devices` 扩展列 `role_id` / `wake_word` · DM-5 / DM-CHA-06（20261118_wakenet-switch 改写）

| 字段 | 类型 | 约束 | 含义 |
| --- | --- | --- | --- |
| role_id | INTEGER | NULL，无外键约束（SQLite 宽松关联，应用层校验存在性） | 绑定的小智角色；NULL＝未选角色 |
| wake_word | VARCHAR(64) | NULL | 唤醒词（20261118_wakenet-switch，F-23）：所选 esp-sr WakeNet 模型名，取值＝服务端固化清单（`core/wake_words.py`）；bind/update 可选设置（清单内校验、空串清空回 NULL）、OTA 响应恒携带（未设置＝默认 `wn9l_nihaoxiaozhi_tts3`）+ WS 热更新帧下发、会话提示词注入（AC-136）；NULL＝默认词 |
- 废弃：`bot_name` 列（20261116_role-prompt 称呼链）随 20261118_wakenet-switch 迁移**删除**（V 迁移 DROP COLUMN；存量自由文本不映射、统一回默认词，DEC-3 采推荐）。

- 优先级（AC-108）：`role_id` 非空 → 结构化角色；为空且 `role_description` 非空 → 既有自由文本角色（现状零回归）；皆空 → 全局默认。
- 既有 `role_name`/`role_description` 列保留不动（兼容旧端点 `device_handler.handle_update_role` 与旧客户端）。

### 7.3 服务端配置数据结构（代码内，非 DB 表）

| 数据 | 载体 | 内容 | 消费方 |
| --- | --- | --- | --- |
| 性格标签→行为化描述 | 服务端模块级常量 | 预置标签 → 行为化描述文案；未知标签安全忽略 | 分段组装·角色段生成（AC-120） |
| TTS 音色映射清单 | 各 TTS provider 模块级常量（CHK-5 采推荐） | {male,female} × 六档 → voice 配置（12 槽位，不支持项显式缺省） | 音色解析纯函数（AC-112/113） |

> **表情清单不在本需求数据模型内**（2026-11-15 用户裁定移除）：23 名表情清单与其「何时用」介绍**维持模板内联现状**（`agent-base-prompt.txt`），载体决策（代码内配置数据 vs DB 表）随 digital-human 组件的表情段另立需求再定。

**变更记录**
- DM-CHA-01（20261115_xiaozhi-role/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §7（t_roles / t_devices.role_id / 表情清单与性格标签与音色映射三组配置数据） · 原因：既有数据模型无结构化角色与音色映射 · 关联 AC-105、AC-106、AC-107、AC-112、AC-118、AC-121、AC-123 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-19/F-20/F-21。迁移：新增 1 表 + 1 列 + 种子迁移；回滚=应用回退，`role_id`/`t_roles` 残留不影响既有链路（NULL＝未选角色语义）。
- DM-CHA-02（20261115_xiaozhi-role/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§7.3 删表情清单一行（维持模板内联现状、载体决策移交 digital-human 组件表情需求）、性格标签行 AC 引用重编（AC-121→AC-120） · 原因：用户 2026-11-15 拍板表情段移除 · 关联 AC-105、AC-106、AC-107、AC-112、AC-120 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-21/F-CHA-02。迁移口径不变。
- DM-CHA-03（20261115_xiaozhi-role/③ IMPLEMENT 交付后用户纠偏回流）状态 `done` · 方向 用户纠偏→设计 · 变更项：§7.1 t_roles 表去除改**文件模式**（角色定义唯一真源 `data/roles.json`，单点 `core/user/roles_file.py`；迁移回炉仅承载 `t_devices.role_id` 列；tags 兼容列表/逗号串双形态；移除角色 = JSON 删条目悬空回退） · 原因：用户 2026-11-16 拍板「去掉表，改成文件模式」（JSON 唯一真源 + 启动同步生效 + 移除策略采悬空回退） · 关联 AC-105、AC-106、AC-107、AC-112、AC-120、AC-121 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-19（角色定义载体）。接口契约零变化（载荷形状不变）。
- DM-CHA-04（20261116_role-prompt/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：§7.1 角色条目新增**可选属性 `prompt`**（string\|null，角色手写提示词：非空 ⇒ 完全替代自动生成段、persona_note 不融入、原样注入不做模板展开、读盘即时生效、不出现在移动端载荷） · 原因：用户 2026-11-16 需求「角色定义增加角色提示词属性，运行时动态注入 agent-base-prompt.txt」——自动生成段模板化，无法直接掌控角色人设 · 关联 AC-122、AC-123、AC-124、AC-125 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-22（F-CHA-01）。DDL 零改动（文件属性、无表结构变更）。
- DM-CHA-05（20261116_role-prompt/SPEC 增量日志 · 条件回写轮）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§7.1 角色定义改**目录形态**（角色目录 `data/roles/`：索引 `roles.json` 进目录 + 各角色提示词文档；`prompt` 内联属性改 `prompt_file` 文档引用，相对索引目录解析、穿越拒绝；文档非空 ⇒ 完全替代自动生成段；预置 8 角色提示词文档初版 = 自动生成段等价文案，CHK-6 采推荐） · 原因：用户条件 1（原话见 requirement.md §5） · 关联 AC-122、AC-123 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-22（F-CHA-02）。
- DM-CHA-06（20261116_role-prompt/SPEC 增量日志 · 条件新增）状态 `done` · 方向 需求→设计 · 变更项：§7.2 `t_devices` 新列 `bot_name`（VARCHAR(32) NULL，机器人称呼；DDL 走 V 迁移） · 原因：用户条件 2「绑定设备时增加机器人称呼」 · 关联 AC-126、AC-127 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。
- 20261116_role-prompt 契约冻结（2026-11-16 ② SPEC 设计出口收口，用户指令「进入 xiaozhi-service 实现阶段」构成 7c 显式确认）：§7.1 角色目录形态（`data/roles/` 索引 + `prompt_file` 文档引用、穿越拒绝）、§7.2 `t_devices.bot_name`（VARCHAR(32) NULL）冻结；后续变更须重走 SPEC 设计出口评审并同步 tasks。
- DM-CHA-07（20261118_wakenet-switch/SPEC 增量日志 · 需求改写回流，状态 `done`） · 方向 需求→设计 · 变更项：§7.2 表头与行改写——新增 `wake_word`（VARCHAR(64) NULL，固化清单枚举），`bot_name` 列废弃随迁移删除 · 原因：F-23 改写（F-CHA-03） · 关联 AC-132、AC-137 · batchId `20261118_wakenet-switch-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）；迁移口径见 `xiaozhi-esp32-server-api.md` §1.13（API-CHA-06）。
- 20261118_wakenet-switch 契约冻结（2026-11-19，用户批量拍板授权）：§7.2 `wake_word` 列与 bot_name 删除口径冻结；后续变更须重走 SPEC 设计出口评审并同步 tasks。

## 20261121_ai-settings-relocate 数据/配置增量（SPEC 步骤 4 · CHK 待裁定）

### §7.3 语言定义 `data/ai_languages`（文件形态，非 config.yaml、非数据库）

- 语言定义存**文件**（用户明确否决"加到 config.yaml"），路径 `data/ai_languages.json` 单索引文件（CHK-3 落定：两项定义、无提示词文档，不需目录），每语言三项：`id`（`zh`/`en`）、`name`（展示名称）、`icon`（移动端 asset id，方言卡同款 `asset(id)` 机制）。
- **服务端零存储**：`t_devices` 零新增列、零迁移、零 DDL（AC-142）；语言业务值唯一真源在设备端 NVS。
- `data/ai_languages` 为**静态定义**（语言有哪些/怎么展示），非设备状态；与角色定义 `data/roles/` 同构（文件/目录形态、读取单点化）。

- DM-CHA-08（20261121_ai-settings-relocate/SPEC 增量日志 · 状态 `pending-sync`） · 方向 需求→设计 · 变更项：新增 §7.3（语言定义文件三项字段、零存储声明） · 关联 AC-139、AC-142 · batchId `20261121_ai-settings-relocate-01`。

- DM-CHA-09（20261123_interrupt-audio-continuity/SPEC 增量日志 · 零变更声明）状态 `done` · 数据模型零变更：无新增/修改表、字段、字典、配置存储；上行音频缓冲为连接内存态、非持久化实体 · 关联 AC-158~163 · batchId `20261123_interrupt-audio-continuity-01` · 对端需求份回写：`spec.md` F-26（F-CHA-01）。

## 8. TTS 语言路由配置结构（20261128_tts-language-route · 非 DB 表 · DM-CHA-10）

配置段落点：服务端本地配置文件（`config.yaml` 模板 + `data/.config.yaml` 运行值），启动期读取为内存态字典；**非数据库表、不进迁移链、不调 vp-config**（workspace 规则：本工程表一律自建 SQL；本需求零表变更）。

- **DM-6 段 `tts_language_route`**（配置结构，DEC-6 裁定落点）：
  - `enabled`（布尔，默认 `false`）：路由总开关；缺省/关闭时 TTS 选择与既有 `selected_module.TTS` 逐字节一致。
  - `default`（字符串，TTS 配置名，必填于启用态）：未命中映射时的回落配置名；缺省回落到既有 `selected_module.TTS`。
  - `routes`（语言 id → TTS 配置名的映射字典）：本期键集为 `zh`/`en`（对应 `data/ai_languages.json` 两个语种），开放字典支持未来语种增项无需改代码；值为 `TTS` 配置段中已存在的配置名（英文项取**本地 Kokoro v1.0 配置名**，见 §8.1）。
- **字段口径与不变量**：语言 id 取值来自设备 hello 上报（F-24 既有 `client_language`），服务端不新增第二份语言状态；映射值为配置名而非 provider 类型，实例化仍走既有 `create_instance`；角色音色映射（F-20）在选出配置内叠加，不在本段重复声明。
- **兼容策略**：关闭/缺段 → 既有路径；映射无该语言或配置名失效 → `default` 回落 + warning 日志；不因路由失败阻断会话建立。
- **§8.1 英文 TTS 配置条目（DEC-8 终稿 · 本地离线）**：新增一个 `TTS` 配置段承载英文音色——`type: sherpa_onnx`、`model_type: kokoro`、`model_dir: models/kokoro-multi-lang-v1_0`、`lexicon_files: lexicon-us-en.txt`（中英混读时追加 `lexicon-zh.txt`）、`voice: <英文音色 sid>`（实现期从 `voices.bin` 确认并实听）。权重已在仓库、零下载、零密钥、零 provider 代码改动；`routes.en` 指向该配置名。不采用云端 `Qwen3TTS`、不采用仅中文的 v1.1-zh 音色作英文路由。
- **服务端代码内消费**：连接初始化时按 `client_language` 查 `routes`，结果传给既有 `initialize_tts`（签名不变），详见 `xiaozhi-esp32-server-api.md` §1.17。

- DM-CHA-10（20261128_tts-language-route/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 需求→设计 · 变更项：新增 §8（语言路由配置段：`enabled` / `default` / `routes` 三项，非 DB 表、零迁移） · 原因：为「按语言选 TTS 实例」提供配置载体，中文零回归 · 关联 AC-176、AC-177、AC-179 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-27（F-CHA-11）。
- DM-CHA-11（20261128_tts-language-route/7b 裁定回流 · 状态 `pending-impl-sync`） · 方向 澄清/决策回写→设计 · 变更项：DEC-6 定稿「独立配置段 `tts_language_route`」、CHK-12 定稿「`routes` 为开放字典、本期键集 zh/en、未来语种配置增项零改码」（§8 草稿正文已按此口径落定，无需改写） · 原因：用户 2026-11-28「确认」＝全部按推荐 · 关联 AC-176、AC-177 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-12。
- DM-CHA-12（20261128_tts-language-route/DEC-8 推翻重裁 · 状态 `pending-impl-sync`） · 方向 用户纠偏→设计 · 变更项：新增 §8.1（本地 Kokoro v1.0 英文 TTS 配置条目：`sherpa_onnx` + `model_type: kokoro` + 仓库内权重 + 英文词典 + 英文 sid），§8 `routes` 英文项由 `Qwen3TTS` 改指该本地配置 · 原因：用户 2026-11-28「不使用 qwen3tts，使用本地模型」并拍板候选 A · 关联 AC-176、AC-180 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-14。
