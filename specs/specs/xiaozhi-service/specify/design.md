# plan.md — xiaozhi-service 公共·主纲（设计现状）

> 本文是小智会话服务组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（设备侧协议层/服务层/编解码/状态编排契约 + 偏差记录）、`xiaozhi-esp32-server-api.md`（服务端跨仓契约）、`data-model.md`（NVS/配置/报文结构/服务端字段）、`quickstart.md`（端到端验证命令）、`checklists.md`（决策确认区，临时；`20261113_refine-agent-expression` 分节已删空移除、本需求契约已冻结）。
>
> 设计前置门禁：`.speckit/constitution.md`（项目宪法，2026-10-20 已生成）为本组件公共红线基线，其中 §2「spec/plan 职责边界」「文档工程闭环纪律」与本组件直接相关；子工程 `AGENTS.md` 提供更严格条款时以 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、可测性设计优先"能 host 就不 QEMU"、声明/实现分离）+ `xiaozhi-esp32-server/AGENTS.md`（异步优先/配置驱动/数据库命名）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | 设备侧 C++（ESP-IDF v6.0.2）；纯逻辑单元 C++ 零 ESP 依赖（host 可编译）；服务端 Python（asyncio 生态，conda 环境 `esp`） |
| 目标平台 | ESP32-S3；QEMU 虚拟板（`board_qemu`，MMIO `0x6000F000` 系统声音）与真机板共用同一应用层代码 |
| 主要依赖 | 设备侧**不引 JSON 库**（字符串拼接构造 + 字段级轻量提取，见 §4 自研举证）；`espressif/esp_audio_codec`（OPUS 编解码，T31 待引入）；`esp_timer`；框架 `MessageChannel`/`EventBus`/`WebSocketService`；服务端 Python 标准 json + websockets |
| 存储 | 设备 NVS（绑定本地缓存 `bound_flag`、交互记忆 `last_act` / `last_mood` 两键）；服务端 `Device` 表（只读查询绑定事实）、唤醒时设备上报的上次交互时刻（进程内消费、不落库）；**无本组件新建表、无数据库迁移** |
| 测试框架 | 设备侧 host CTest（`test/xiaozhi/`，Unity，秒级主闸）+ `idf.py build` + 启动链路 L2（`test/boot/run_boot_test.sh`）+ QEMU 行为断言；服务端 pytest（`tests/`） |
| 性能目标 | 无独立量化目标（spec SC=N/A）；约束：协商超时默认 10s、空闲超时默认 30s（OTA 下发覆盖）、音频帧 16kHz/60ms/mono |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，业务不下沉框架；② 传输层不含业务语义（websocket2 AC-6）；③ 会话服务不创建/不持有传输（REQ-47，装配归 OTA）；④ 纯逻辑优先 host 编译、验收禁人工目视；⑤ 模块 `.h` 入 `include/`、`.cc` 留模块根 |
| 规模/范围 | 设备侧 `main/xiaozhi/` 模块（协议层单文件对 + 服务层 + 纯逻辑 wire 单元）+ 状态机/OTA/wake 协作点；服务端 3 个改造点（send_emote / OTA binding / payload 拍平）；host 测试 2 可执行；跨 embedded2 / server 两子工程 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20260922_xiaozhi-service/       # 需求台账（REQ-1~49 各轮合并总工单）
│   └── specs/xiaozhi-service/                  # 本组件五件套
├── xiaozhi-esp32-embedded2/                    # 固件工程（会话服务主部署）· 对应 xiaozhi-esp32-embedded2-api.md
│   ├── main/xiaozhi/                           # 协议层（单文件对）+ 服务层（XiaozhiApp/XiaozhiService）+ 纯逻辑 wire
│   ├── main/state/                             # 状态机（WakeTargetState 绑定前置、kXiaozhiIdleTimeout 迁移）
│   ├── main/ota/                               # 超时字段 + binding.bound 解析（装配点归属 transport REQ-10）
│   └── test/xiaozhi/                           # host ctest（模拟服务端 + 纯逻辑断言）
├── xiaozhi-esp32-server/                       # 服务端 · 对应 xiaozhi-esp32-server-api.md
│   ├── core/utils/textUtils.py                 # send_emote / get_emotion
│   ├── core/api/ota_handler.py                 # binding 字段
│   ├── core/handle/textMessageProcessor.py     # payload 拍平
│   ├── core/user/device_handler.py             # 设备角色更新（既有自由文本链路；本需求扩展结构化角色）
│   ├── core/user/models.py                     # t_devices（+role_id）与 t_roles（20261115_xiaozhi-role）
│   ├── sql/migrations/                         # DDL 迁移（t_roles 建表 + t_devices.role_id；20261115_xiaozhi-role）
│   └── tests/                                  # pytest 契约与回归
└── xiaozhi-esp32-mobile/                       # 移动端 · 对应 xiaozhi-esp32-mobile-ui.md（20261115_xiaozhi-role 新增 mobile 份）
    └── src/moecat/screens/role/                # 角色选择屏（归属需求登记：消费 moecat-app 机制层）
```

## 3. 宪法/门禁符合性核对

- 分层：F-1 设计已回流本处（独立模块落位与协议层/应用侧服务层两级职责，spec 侧已删 F-1、仅留非 F 编号职责陈述）；工程约束（REQ-2/9/47/49）全部落 `main/xiaozhi/`，框架零业务语义（AC-5 持续断言）——符合 embedded2 AGENTS 依赖方向红线。
- 可测性：REQ-44 抽取纯逻辑走 host（方案 b），符合"能 host 就不 QEMU"；弃用路线 A 的实测依据留档于 `xiaozhi-esp32-embedded2-api.md` 偏差 D 段。
- 服务端改造沿用既有 handler 零改动模式（拍平在入口统一），符合 server AGENTS 配置驱动/异步优先。
- 冻结后复检：2026-10-18 职责移交回写未引入新违反（hello 组包上移通道层后，本组件契约以 `specs/specs/` 中 transport 组件文档为对端）。

## 3.1 会话内连续多轮聆听（方案之纲）

- **判句归属**：`auto` 监听模式下，一句话何时结束由服务端判定；设备侧对上行语音活动只产出「用户在说话 / 已停止」的呈现信号（AC-50/51 口径不变），不据此结束服务端聆听、不暂停上行。这是消除「本地判停抢在服务端之前、且暂停无解锁」的根本口径，也是老工程（`xiaozhi-esp32-embedded/main/application.cc:866-878`、`afe_audio_engine.cc:416-445`）已验证的语义。
- **一轮如何续上**：每轮播报结束（`tts stop`）在既有下行消费分支内重发 `listen start`（`auto`）、复位本地语音活动判定、排空采集残留；会话内无需再次唤醒。服务端零改动——依赖其既有「`listen start` 复位音频状态」与「auto 由服务端判停」语义，每轮重发顺带清掉上一轮 VAD/ASR 残留。
- **上行门控**：播报期间因无 AEC 仍需抑制上行（保留），播报结束即恢复；上行的暂停/恢复由设备自身状态决定，不存在「必须等某条特定下行消息才能清除」的长生命周期锁。服务端未产生播报时设备保持推流，下一句仍可送达。
- **结束通道不变**：会话仍只由空闲超时回退或服务端请求结束会话两条通道终止；「结束一句话」与「结束会话」是两件事，不耦合。
- **基线符合性**：只动 `main/xiaozhi/` 应用侧，符合 `main → board_<x> → framework` 依赖方向；不引第三方、不自研基础设施；轮次状态机判定抽 host 可测（沿本组件既有可测性纪律）。

## 3.2 交互记忆与久别差异对白（方案之纲）

- **记忆在设备、判断在云端**：设备只在唤醒入口读回「上次成功交互时刻」与「最后一次心情名」两个本机值并随唤醒上报；云端把该时间戳作为上下文告知大模型，由大模型决定打招呼方式。理由：设备无 RTC、校时无同步等待，绝对时间不可靠；云端时钟可信且语气策略改动不必重新烧录固件。
- **记录时机＝成功返回才写（用户 DEC-1/DEC-2）**：设备在唤醒时**读旧值并随 `listen.detect` 上报**，但**仅当本轮对话大模型成功返回后**才写入本次时刻；网络等原因未能抵达服务端 / 未收到成功响应时**不写入**（避免记到无效时间）。心情键仅在下行情绪名变化时写入。
- **一律交由大模型生成（用户 CHK-6）**：唤醒招呼不再走预生成音频快速应答，统一由大模型链路产出；改写用户送聊文本或分档预生成音频均不取。
- **上下文注入而非改写用户输入**：把「上次交互时间」+「上次心情」+ 一句风格指引注入既有动态上下文，用户送聊文本与对话历史保持原样。首次 / 异常以「无上次记录 / 时间异常」上下文让大模型给出默认招呼。
- **无效值一律降级**：首次使用、未校时、上报时刻晚于云端、时间异常 ⇒ 不注入间隔、以「无记录」上下文让大模型给默认招呼。理由：误判抱怨比没有抱怨更伤体验。
- **兼容与边界**：新增字段可选，旧设备不带字段、旧服务端忽略未知字段，单侧升级不断联；心情只本机留档、不上行（守 `moecat-home` INV-6）。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向、模块头实现分离、写 NVS 的任务栈必须片内、L1 纯逻辑优先 host）、`docs/storage.md`、`xiaozhi-esp32-server/AGENTS.md`（异步优先 / 配置驱动 / DDL 前向-only）与宿主工程根 `AGENTS.md`；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款，不阻塞、不新建独立宪法文件。本需求不涉及平台实体 / 视图 / 字典 / 菜单，且工程规则禁用 vp-config，故设计前置查询护栏不触发、不调用 vp-config；不新增数据库表，故无 DDL 迁移链改动。

## 3.3 会话表达与表情节奏（方案之纲）

- **已裁定项（2026-11-13，用户于 `checklists.md` 文件内答复）**：CHK-1「总是一个表情，不丰富」+ DEC-4「不是表情太少，是表情切换太少，总是用微笑这一个表情」。结论：① 主诉是**切换频次不足 / 恒 `smile`**，不是表情种类不足、不是无理由乱跳、不是脸声错位或硬切；② **维持 DEC-4 原推荐，不扩展 23 名表情集合**（不改 `agent-base-prompt.txt` 清单名字与格式、不动 `EMOJI_MAP` / 设备资源表 / 23→12 映射表）；③ 「情绪未变则沿用上一轮表情」的初稿锚点按裁定**收窄**——该锚点会进一步抑制切换，与用户主诉相反，改为「每轮按真实情绪重选、禁止把 `smile` 当默认；仅情绪确实延续且上一轮非默认时才沿用」。原话留档 `../changes/20261113_refine-agent-expression/requirement.md` §5。
- **结论（A 层 · 提示词）**：重写 `agent-base-prompt.txt`，把「规则堆叠」改为「可模仿的样本 + 少数正向触发」。具体：合并互相冲突的指令（直奔主题 vs 先反应再回答 → 「先回应人，再回应事」）；把 `<output_language_directive>` 压缩为 3~4 行但保留单一语言硬约束；给 2 组以上「机器人答法 / 人味答法」对照；**新增「禁止把 `smile` 当默认表情、每轮按真实情绪重新选取」的表情感指引**（不新增表情种类，只调整选取行为）+ 跨轮沿用的限定条件；给出轮内主动性触发条件（接记忆旧事 / 用户卡住先接一句 / 真有话可说时给具体延展）及其三条边界（不无输入发起、不每轮追问、不替用户决定）。依据：否定式祈使句堆叠会把模型推入合规模式，与 F-14 的人格目标相反；而用户主诉是模型偷懒恒选 `🙂`，故指引重点是「按真实情绪选」而非「多换脸」。
- **结论（B 层 · 服务端）**：把 `emotion_flag` 的「一轮一次、取首个非空增量 chunk」改为**按 TTS 播报分句同步下发**：分句入队处以该句文本扫表情并经既有 `send_emote` 下发，使脸与声同源；同表情连续不重复下发、工具调用轮次不扫、轮首表情保留兜底。依据：一轮一次的硬约束使模型即便输出多个表情也只生效第一个，是「切换太少」的机制侧成因；仅在提示词里写「表情多变」无法改变它。**服务端缺省兜底 `smile` 保持不变，但只在模型未输出表情时生效**，不得与「提示词侧禁止默认 `smile`」混为一谈。
- **不可动契约**：表情清单 23 个语义名、段落标题与条目格式、`EMOJI_MAP`、设备资源表、23→12 映射表、`{{base_prompt}}` / `{{language}}` / `{{ dynamic_context }}` 渲染期占位符、`{{current_time}}` 字面量、`<memory>` 空标签、`emoji_enabled` 两分支、`emote` 消息体形状。改动前四者会破坏两个跨仓契约测试。
- **范围排除与升级条件**：固件表情淡入过渡（跨子工程、属画质项；用户裁定主因是切换太少、恒微笑，不是硬切）→ 用户明确要求表情视觉过渡时另起需求；意图分流改造（动一处影响全部工具调用）→ 需要「无输入主动发起」能力时另起需求。两者均已在 `integration-test.md` 本期不做表登记。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先 / 配置驱动 / 数据库命名 / 测试与验证隔离、端口纪律）、`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向与可测性口径）及宿主工程根 `AGENTS.md`；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款，不阻塞。本需求不涉实体 / 字段 / 视图 / 字典 / 菜单，且工作区规则禁用 vp-config，设计前置查询护栏不触发；无新增表，故零 DDL、不调用 vp-config；**不引入第三方，采用 Jinja2 + 标准库零依赖纯函数（DEC-6 已裁定）**。本期只改服务端文件，设备侧仅消费既有 `emote` 消息、零改动。
- **已裁定的实现口径（DEC-1/2/3/5/6 与 CHK-2/3/4 采推荐）**：范围＝A 层提示词改写 + B 层服务端按分句同步下发，固件淡入过渡与意图分流改造本期不做（各留升级条件）；扫描锚点＝TTS 播报分句入队处，不在 LLM 增量 chunk 扫描；去抖＝同表情连续不重复 + 轮首保兜底 + 工具轮次不扫 + 最小下发间隔（间隔值实现期联调确定、走配置驱动、IT-11 留条件项）；提示词契约＝轮首恰好一个表情 + 句子边界可追加 + 只取清单；输出语言单一硬约束保留、压缩至 3~4 行；验收＝机器断言渲染产物与链路行为、语气与主动性走 UAT；主动性只做轮内、不做无输入发起。均已回写 `spec.md` F-14 与 AC、`server-api.md` §1.2、`integration-test.md` IP-11。
- **裁定状态（2026-11-13 全闭环）**：10 条中 CHK-1 / DEC-4 由用户于 `checklists.md` 文件内答复，其余 8 条由用户总括授权「空着的都按推荐进行」采推荐、由 AI 按授权代填并统一回写（留痕见 `../changes/20261113_refine-agent-expression/requirement.md` §5.1，供 ④ 复核）。结论已落入需求份与设计份，`checklists.md` 本需求分节已删空移除。**SPEC 设计出口卡点通过、契约冻结**；`loop-state.json` 含 frozen 批、集成点矩阵缺口 0。用户明确「不要直接进入实现」，本轮**不派生 tasks、不进 ③ IMPLEMENT**。

## 3.4 语音合成的真流式化（方案之纲）

- **目标口径（CHK-1 采推荐，已裁定）**：文本增量到达即开始合成、音频边合成边下发，不再等待整句标点、也不等待整轮文本生成完毕。当前非流式路径＝「增量入队 → 按标点切句 → 整句一次性合成 → 帧级下发」；流式路径＝「增量入队 → 增量直送 → 边合成边回帧 → 帧级下发」。两者下游的帧级下发与设备侧播放链路完全一致，故设备侧零改动。
- **能力模型（三层解耦）**：① 合成接口形态（整句合成 / 单向流 / 双向流）；② 文本消费形态（按标点聚合成句 / 增量直送）；③ 音频下发形态（整段 / 帧级）。当前运行组合＝整句合成 + 按标点聚合成句 + 帧级；本需求只把 ①② 换成流式组合，③ 不动。
- **实现选型（DEC-2 裁定推翻推荐，选 C＝本地流式引擎；子选型 2026-11-13 定稿：主选 Piper、Kokoro 流式化为备选回退路线）**：本期**新增一个本地流式 TTS 引擎 provider（Piper，实现 `SINGLE_STREAM`/`DUAL_STREAM` 契约）**，替代整段输入的本地离线实现（Kokoro `OfflineTts`）成为默认；Kokoro 整句合成保留为配置可手动切回的回退（DEC-4 只做离线），Kokoro 流式化列为备选路线（不主选）。仓库内既有云端流式实现因 DEC-3「只做离线」本期不采用。候选引擎对比与许可/版本/可获取性见 §4（I-8.2）。
- **文本流分叉（本方案核心）**：同一路增量文本被两处消费——**合成侧吃增量**（直送流式实现，边合成边出声），**表情与字幕侧吃分句**（由共享切句能力切出整句，按句扫描表情、按句记录字幕）。若让流式实现自行按标点聚合再合成，则「首帧早于整轮文本结束」不成立；若让表情扫描改到增量 chunk 上做，则表情与声音不同源、且违背在途需求 F-14 已裁定的锚点口径。故必须分叉。
- **分句能力单一真源（与合成实现形态无关）**：把现有整句合成路径里的切句能力从实现内部提取为共享可复用能力，供三条路径共用——整句合成路径（行为零变更）、流式路径的表情/字幕旁路、在途需求 F-14 的表情扫描锚点。切句口径（首句标点集合、后续标点集合、标点剥离规则）不变；F-14 只需把锚点表述从「provider 内部播报分句入队处」细化为「共享分句序列」，不改变其已裁定口径。本需求不实现 F-14 的情绪下发本身，只交付「分句能力单一真源」这条契约，使 F-14 的实现无论跑在哪种合成形态下都成立。
- **打断与收尾**：流式路径收到打断即取消合成会话（既有实现已具备取消入口），取消后不得再有新帧下发；一轮结束时显式结束合成会话并保证尾帧完整；字幕与上报文本的存取契约（按会话标识存取整轮文本）保持不变。
- **配置驱动与凭据卫生（DEC-1 裁定推翻推荐＝切模板；DEC-3 裁定＝只做离线）**：模板 `config.yaml` 默认选中项**切换为本地流式引擎**（`selected_module.TTS` 与 `TTS` 段指向新引擎），运行期配置不入库、不由本需求改动（服务端工程红线）；纯本地引擎**无外部服务凭据、无费用**（DEC-3 只做离线，仓库不写入任何密钥）；整句离线实现（Kokoro）保留为可手动配置切回的回退。
- **降级策略（DEC-4 裁定＝只做离线）**：全本地、无云端依赖，故不存在「流式不可达」类的外部降级场景；本期**不做**跨实现的自动降级，只保留「改配置切回 Kokoro 整句合成」的人工回退（DEC-4 与 DEC-3 一致，均指向纯本地）。
- **可观测**：记录「首个文本增量入队 → 首个音频帧下发」的耗时并落日志；本期只承诺可观测，不承诺阈值达标（CHK-3：阈值判定属运行级条件项，依赖真实外部服务与网络）。
- **不可动契约**：设备侧下行帧格式与播放门控、表情消息体形状与 23 名集合、字幕/上报文本存取契约、大模型增量通道、打断与收尾时机。本期零设备侧改动、零大模型链路改动、零 DDL、零 vp-config；DEC-2=C 引入本地流式引擎依赖（许可/版本/可获取性见 §4，I-8.2），不影响上述对外契约。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先 / 配置驱动 / provider 可插拔 / 测试与验证隔离与端口纪律 / 不提交运行期敏感配置）、`xiaozhi-esp32-server/docs/README.md`（provider 装配与扩展开发口径）、宿主工程根 `AGENTS.md`；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款，不阻塞、不新建独立宪法文件。本需求不涉实体 / 字段 / 视图 / 字典 / 菜单，且工作区规则禁用 vp-config，设计前置查询护栏不触发；无新增表，零 DDL。DEC-2=C 引入新本地引擎，须于 §4 完成 ≥2 候选对比（I-8.2）。

## 3.5 话轮结束判定（EOU）与长句防切断（方案之纲）

- **两级判停替代单一静音布尔**：静音超「评估阈值」（默认 400ms，待 DEC-3）只触发评估而非提交；EOU 语义模型对「说到哪了」的识别中间文本判定说完与否（候选选型 ≥2 项对比见 checklists.md DEC-1，待裁定）；判定说完再经「可撤回提交窗」（默认 200ms，待 DEC-3）确认，窗内任一有声帧撤销、继续累积；超长句兜底强制结束。EOU 不可用回退既有静音阈值路径（CHK-4 推荐），行为不劣于现状。
- **语义判定的输入来自离线增量识别**：基于既有本地 SenseVoice 离线模型对累积音频节流重跑 + 最长公共前缀锁定产出中间文本（载体与代价见 checklists.md DEC-2，待裁定）；静音期不重复推理；推理走判停专用线程、模型进程级共享、单连接串行。运行期零外部联网、零外部云服务调用、零容器。
- **送大模型入口不变**：判定说完后经最终识别走既有 `startToChat → 意图 → 大模型` 链路，意图 / 大模型 / TTS 零改动；判停决策（是否结束、原因、中间文本、最终文本、EOU 概率）只做可观测输出，不进对话（AC-94）。与 F-15（语音合成流式化）无契约交集：本条在上行侧，不触碰下行文本流分叉与切句真源。
- **影响面收敛（待 DEC-4 裁定）**：仅 server 子工程；设备端、设备↔服务端协议、数据库零变更；EOU 模型文件离线分发至 `models/`（二进制不入库），运行配置由用户在 `data/.config.yaml` 切换（模板 `config.yaml` 另增配置段）；`xiaozhi-esp32-server-api.md` 无协议变更、不动。
- **基线符合性门禁（本轮核对）**：沿用 `xiaozhi-esp32-server/AGENTS.md` Provider 可插拔（type 动态装配）与异步优先（推理不阻塞事件循环）；不新增数据库表、不调 vp-config（工程规则禁用）；判停链路保持 `startToChat` 单一入口，既有旁路（手动 / 唤醒词 / 意图 / 退出 / byebye）零回归；测试遵守服务端端口纪律（不占用 8000/8003/8013，优先系统分配端口）。
- **已裁定口径（2026-11-14 全闭环）**：CHK-1~5 / DEC-1~4 共 9 条按用户总括授权「全部按推荐」冻结——① 离线增量识别并入本期同一 F（CHK-1）；② 响应延迟上限 ≤1.5 秒（CHK-2）；③ partial 不下发设备、实时字幕留二期（CHK-3）；④ EOU 失效回退静音阈值路径 + 告警日志（CHK-4）；⑤ 宁可漏判不误判、`eou_threshold` 可配（CHK-5）；⑥ EOU 模型＝FireRedChat-turn-detector（DEC-1）；⑦ 增量识别＝既有本地 SenseVoice 离线模型节流重跑 + 最长公共前缀锁定（DEC-2）；⑧ 参数默认值 `silence_to_evaluate_ms=400` / `recheck_interval_ms=500` / `commit_delay_ms=200` / `max_utterance_ms=15000` / `eou_threshold=0.5` 全部落配置（DEC-3）；⑨ 影响面仅 server 子工程、协议 / DB / 设备端零变更（DEC-4）。正文「待 DEC-x」字样视为「DEC-x 已裁定采推荐」。

## 3.6 表情与氛围灯联动（方案之纲）

- **目标口径**：设备表情（12 预设，由服务端 `emote` 经 `server_emotion_map` 解析，见 F-10/F-14）切换时，把该表情映射的 RGB 灯色经既有氛围灯仲裁器（`ambient_light` 组件 `AmbientLightController`，2026-11-22 起为两维度模型）按用户亮度幅值**等比缩放**后下发到 WS2812 灯链（`board_moe` 现为 9 颗同色点亮，见 `BOARD_RGB_LED_COUNT`）——表情只定颜色、亮度恒跟随用户设定。联动是「脸与声同源」（F-14）的自然延伸——脸显情绪、灯显同色情绪。
- **映射单一事实源（DEC-2 草案）**：设备侧维护 `12 预设表情 → RGB` 的纯逻辑映射表（初稿见 `checklists.md` DEC-2）：HAPPY 暖黄 / WINK 橙 / HEART_EYES 粉红 / STAR_EYES 蓝紫 / SHY 桃粉 / WRONGED 蓝 / CUTE_ANGRY 红 / DAZE 紫灰 / DROWSY 暗黄 / SLEEP 暗蓝 / LISTENING 青绿（会话态基调）/ LOW_BATTERY 橙红。服务端不持有灯色映射，跨仓零漂移。
- **下发通道**：复用既有 `AmbientLightSink` / `LampDevice::SetRgb`；设备侧表情呈现落点（`PushServerEmotion`，解析出 12 预设表情 id 后）调用仲裁器下发映射色；无灯板（`GetLamp` 未覆写 / QEMU）返回 `kNoLamp` 自然降级、不阻断。
- **共存仲裁（DEC-1 已裁定·方案 A；2026-11-15 依 `20261115_ambient-state-off` 同步修正；2026-11-22 依 `20261122_user-brightness-two-dimensions` 两维度改写）**：`ambient_light` 仲裁 DEC-5 原规定会话态状态色占用、空闲态显示用户氛围色；而表情主要在会话态播放，二者争同一盏灯。裁定（2026-11-14 用户拍板）：优先级 **表情色 > 会话态状态色 > 用户空闲态氛围色**；会话态以表情色为灯色主语义，中性 `LISTENING` 时回落聆听状态色。〔2026-11-15 纠正回流〕ambient-light 组件撤销 DEC-5「空闲态显示氛围色 / 回空闲恢复」语义——**一级状态联动（状态切换 / 启动恢复）不再主动亮灯，空闲态不显示氛围色**；本条优先级中「空闲态回用户氛围色」部分废止，亮灯触发仅剩表情色变化与用户主动写入（会话切出由 ambient-light 仲裁单点主动灭表情色）。〔2026-11-22 两维度改写〕用户澄清**亮灭与亮度是两个独立维度**——亮/灭与颜色由 chat 是否激活决定（表情色驱动口径不变），氛围灯写入只更新亮度幅值系数、不参与亮灭不触发点灯；表情联动色一律按用户亮度幅值等比缩放（峰值对齐），会话中调亮度立即按新亮度重发当前表情色（改亮度不改颜色）；旧「会话态写入暂缓标注不补发」（`kHeldForStatus`）废止、新增 `kNotLit`="not-lit"（灯未点亮零下发）。本条表情色下发的**颜色语义**不变，新增**亮度恒跟随用户设定**约束。备选 B（分级覆盖）/ C（维持现状）未采。
- **不可动契约**：23 名表情集合、12 预设表情名、`server_emotion_map` 映射表、`emote` 消息体形状、氛围灯用户设置 NVS 键（DEC-5 的「空闲态恢复语义」已由 `20261115_ambient-state-off` 撤销，不在不可动范围）。本期不扩展表情集合、不新增 NVS 键、不新增 Kconfig。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、`LampDevice` 抽象经 `Board::GetLamp` 装配、纯逻辑优先 host）、`components/board_moe/`（9 颗 WS2812 同色下发，已修复）、`main/ambient_light/`（仲裁器与 `LampDevice::SetRgb` 通道）；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款。本需求不涉实体 / 字段 / 视图 / 字典 / 菜单，工作区规则禁用 vp-config，设计前置查询护栏不触发；零 DDL、不调用 vp-config。联动改动收敛在 `main/ambient_light/` 与表情呈现落点，不引入第三方依赖。
- **待裁定项**：DEC-1（联动机制）、DEC-2（灯色映射取值）均见 `checklists.md` 本需求分节，待用户拍板后回写并冻结。

## 3.7 全双工语音输入（播放期可打断 barge-in）（方案之纲）

现状根因：`main/xiaozhi/xiaozhi_app.cc` 的 `OnTtsMessage` 收到 TTS 起播即置 `speaking_=true` 并暂停上行（QEMU 无 AEC 防回声自激），`AudioInputTask` 播放期把采集帧读入 dump 后丢弃、不编码不上行——服务端 abort 管道被动依赖设备发 abort，故播放期无法打断。

方案（D-CHA-01，按 CHK-1/2/3、DEC-1/2/3 已裁定口径）：

- 设备侧（embedded2）：复用老项目 `xiaozhi-esp32-embedded` 的 esp-sr **AFE 声学前端（`AFE_TYPE_FD` 全双工类型，含 AEC+NS+VAD）** 跑在板载 ESP32-S3 上；AEC 参考信号由 codec 的 `input_reference()`（播放 PCM 回环）提供，`afe_config->aec_init = codec_->input_reference()`；QEMU codec 无 `input_reference` → `aec_init=false` → 维持既有半双工（F-18/AC-103）。〔20261116_qemu-afe 修订〕QEMU 虚拟板经 QEMU 侧 AEC 参考通道（`../qemu/specify/` F-9：play PCM 写宿主时刻旁路 + `[mic,ref]` 交织帧 + CTRL `ref_en`）后 `input_reference()` 返回 true、`aec_init=true`，与真机 AEC 板同口径全双工；旧 QEMU 缺参考能力时探测退化 `aec_init=false` 半双工（AC-103 条件性口径）。
- 上行抑制条件化：`OnTtsMessage` 起播分支的「暂停上行」由无条件改为 **AEC 可用门控**——真机 AEC 可用 → 播放期不暂停上行，采集经 AFE 消回声后持续 OPUS 编码上送；无 AEC 能力（含缺参考能力的旧 QEMU）→ 维持既有抑制（AC-100/AC-103）。
- barge-in 触发：播放期（AEC 可用板：真机 AEC 板与具备参考通道的 QEMU，20261116_qemu-afe 口径）由 AFE 输出的 VAD 检出用户起音（消回声后，非回声自激）即走既有 `SendAbortSpeaking()` 发 `abort`（CHK-3：零新增帧类型）；服务端既有 `handleAbortMessage` 置 `client_abort`、下发 `tts stop` 并清空下发队列（AC-101）。
- 服务端即时增强：播放 TTS 下行期间收到音频帧即过既有 VAD，命中即中断 TTS 下发，不等整段识别文本提交（DEC-2 已裁定，降低打断延迟）（AC-102）。
- 呈现侧不变：播放期语音活动信号（AC-50「用户在说话」）正常产出，但呈现驱动仍只由下行播出能量（AC-51）产生（DEC-3）。
- 不回归：F-6 双出口信号、F-10/F-11 续听、F-15 流式 TTS、F-16 EOU 判停零退化（AC-104）。

实现落点（后续 ③ IMPLEMENT）：embedded2 `main/xiaozhi/xiaozhi_app.cc`（暂停上行分支条件化 + 播放期 VAD→abort）与 AFE 装配（复用 embedded 老项目集成方式）；server `core/handle/` 音频接收路径（播放中即时 VAD abort）。协议零新增帧、零 DDL。

## 3.8 小智角色能力（定义 / 绑定选角色 / TTS 音色映射 / 提示词三段式）（方案之纲）

- **扩展而非另起**：服务端已有「自由文本角色」链路（`t_devices.role_name/role_description` → `connection._resolve_device_role` 直写 `config["prompt"]`、`device_handler.handle_update_role` 更新 + `apply_device_role` 热更）。本需求在其上加**结构化角色**：新表 `t_roles`（名称/性别/年龄档/性格标签/补充描述）+ `t_devices.role_id` 关联；优先级 **role_id > role_description > 全局默认**（CHK-3 推荐），存量自由文本行为零回归。
- **年龄六档与性格建模（用户已拍板）**：六档各带语言风格锚点（幼儿 3-6 奶声奶气叠词短句 / 儿童 7-12 好奇活泼 / 少年 13-17 网感 / 青年 18-39 自然口语 / 中年 40-59 沉稳阅历 / 老年 60+ 慈祥慢节奏），锚点文案进 data-model；性格＝预置标签多选（初稿八枚）+ 自定义补充描述，标签→行为化描述映射为服务端配置数据。
- **TTS 音色映射（本需求核心机制之一）**：每个 TTS provider 声明「性别 × 年龄档 → 音色」映射清单（2×6=12 槽位，不支持项显式缺省）；解析为纯函数（provider, gender, age_tier) → voice 配置，任一环节缺位回退 provider 默认音色；会话建立时按设备角色解析装配（DEC-2 推荐：提示词可热更、音色下次会话生效）。设备侧零改动——音色只影响服务端合成。
- **提示词分段组装（本需求核心机制之二；2026-11-15 裁定后为「角色段 + 固定段」两段）**：`agent-base-prompt.txt` 保留骨架与固定段，角色段经既有 `{{base_prompt}}` 占位符供给（DEC-3 采推荐，单模板保 F-14 渲染契约回归面最小）：① 角色段＝由角色结构生成（性别称呼 + 年龄档锚点 + 标签行为化 + 补充描述）；② 固定段＝工具规则/返回格式/安全/上下文等静态内容与表情清单**维持模板内联现状不动**。**表情段（表情清单配置化渲染）本期移除**（用户拍板：移交 digital-human 组件另立需求；原 CHK-4 表情清单载体决策随移除撤销，载体问题归该需求裁定）。无角色时渲染产物与现状一致。
- **角色自定义提示词（20261116_role-prompt 增量，D-CHA-03；条件 1 修订为目录形态）**：角色定义改**角色目录 `data/roles/`**（索引 `roles.json` 进目录 + 各角色提示词文档）。角色段生成改**两级优先**——角色条目可选属性 `prompt_file`（相对索引目录解析，穿越拒绝）指向文档**存在且内容非空** ⇒ 角色段直接取文档原文 strip（自动生成段不产出、`persona_note` 不融入，CHK-1/CHK-2 采推荐落定）；文档缺失/为空/属性缺省 ⇒ 沿用自动生成（AC-117 口径零回归）。注入链路与模板零改动（仍 `{{base_prompt}}` 占位符）；文档内占位符形态文本按字面量原样注入（CHK-3 采推荐落定）；运行时读盘即时生效 + 绑定热更（CHK-4 采推荐落定，零新增文件监听/管理接口）；移动端载荷不暴露该属性（DEC-1 采推荐落定，接口契约零变化）。落点：`roles_file` 迁目录 + 扩 `prompt_file` 校验（AC-122）+ `role_service.resolve_device_persona` 优先级分支（AC-123）+ pytest 替身文档对拍（AC-124/125）；预置 8 角色提示词文档初版 = 自动生成段等价文案（CHK-6 采推荐）。
- **机器人称呼（20261116_role-prompt 条件 2，D-CHA-04；第二轮裁定修订 D-CHA-05）**：`t_devices` 新列 `bot_name`（V 迁移，DDL）；`POST /xiaozhi/device/bind` 请求体可选 `bot_name`（携带更新 / 缺省不变 / 空串清空，DEC-3 采推荐落定）+ 响应与设备列表回显；下发**双通道（DEC-4 用户裁定推翻推荐）**：OTA 配置响应携带（未设置不携带）+ **bind 即经 WS 下行帧对在线设备实时热更新**（帧形态/拼音串口径实现期取证定稿；设备侧忽略未知帧、OTA 兜底）；服务端会话提示词注入身份句「你的名字是『<称呼>』」（固定于角色段之前，AC-129；未设置 ⇒ 渲染产物零回归）；移动端注册/绑定表单加称呼输入（MOB-CHA-01，可选零填不发）。
- **音频唤醒生效（切片 B，CHK-7 用户选方案 C：esp-sr MultiNet）**：设备端称呼 → 拼音命令词经 esp-sr **MultiNet** 运行时加载（esp-sr 已为板级门控依赖 `espressif__esp-sr`）；常开监听命中称呼命令词 ⇒ 走既有唤醒链路（等价 `wake_word_detected`）；WS 热更新帧触发命令词重载；WakeNet「你好小智」默认唤醒词保留并存；未设置称呼 ⇒ MultiNet 不启用（固件现状零回归）。实现期取证点：esp-sr 版本 MultiNet 模型资产形态、常开监听与 AFE 管线的装配点、下行未知 type 容错（若不容错则热更新帧改走既有帧类型扩展字段）。
- **app 接口与移动端**：角色清单 / 设备绑定角色两端点走统一响应体 `{ok, code?, message?, data?}` + JWT（`moecat-app` server 份已冻结口径，零新增码）；移动端新增「角色选择」屏（`moecat-app` 导航注册表归属登记）：注册完成引导（可跳过）+ 详情页更换入口（DEC-4 推荐），消费 moecat-app 机制层零修改。〔20261117_device-switch-page 改版，D-CHA-06〕移动端选择入口改为**注册表单角色行（注册暂存）+ 编辑设备页角色行（编辑暂存）**（注册成功后引导取消、绑定调用收敛到 moecat-device 两条提交链）；屏内交互改**逐角色卡「选择」按钮**（底部确认/跳过按钮废止）；服务端两端点契约零改动。
- **DDL 与工程规则**：本需求产生 DDL——`t_roles` 建表 + `t_devices.role_id` 列，纯 SQL 迁移落 `xiaozhi-esp32-server/sql/migrations/V<时间戳>__xiaozhi_role.sql` 并同步 `sql/schema.sql` 快照（workspace 数据库规范：自建表、禁用 vp-config、迁移前向-only）。
- **不可动契约**：F-14 全部已冻结口径（23 名集合、条目格式、分句下发机制、`smile` 兜底）——表情清单文本维持模板内联现状、本需求零触碰；渲染两阶段占位符、设备侧协议与播放链路、`EMOJI_MAP` 与 23→12 映射、既有自由文本角色更新端点（旧格式保留）。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先/配置驱动/DDL 前向-only/测试隔离与端口纪律）、`xiaozhi-esp32-mobile/AGENTS.md`（moecat 域机制层契约、零色值字面量、i18n 键集、归属需求登记处）、宿主工程根 `AGENTS.md`；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款，不阻塞。本需求不涉 VP 平台实体/视图/字典/菜单，工作区规则禁用 vp-config，设计前置查询护栏不触发；**新增自建表走工程自有 SQL 迁移链**（非 vp-config 载体）。零新增第三方依赖（角色库用既有 SQLAlchemy/aiohttp 栈、渲染用既有 Jinja2）。

## 3.9 唤醒词能力 WakeNet 化（方案之纲，20261118_wakenet-switch）

- **机器人唤醒词（F-23 整体改写，D-CHA-06；原 bot_name/MultiNet 口径废止）**：绑定/编辑设备选**唤醒词**（`t_devices.wake_word` 列，NULL=默认）；取值＝服务端固化清单（`core/wake_words.py` 模块常量：默认「你好小智」wn9l_nihaoxiaozhi_tts3 + 嗨乐鑫/Hi ESP/小爱同学/你好小鑫/嗨喵喵/你好喵伴/你好东东/小明同学，DEC-6 采推荐；模型文件随仓库 `models/wake_word/<model>/` 携带，md5 对账 esp-sr 2.4.7 原始模型）。bind/update 枚举校验（清单内/空串清空/缺省不变）+ 回显 `wake_word`+`wake_word_text`；下发双通道：OTA 响应**恒携带** `wake_word`（未设置=默认）+`wake_word_text`+`wake_model_url`（按请求绝对地址生成的下载根，DEC-2 采推荐）+ WS 帧 `{"type":"wake_word",...}`（bind/update 即推在线连接；帧不带 URL，设备侧复用 OTA 存值）。`GET /xiaozhi/wake-words` 清单查询与 `GET /xiaozhi/wake-model/...` manifest/文件分发为移动端与固件的取数/下载端点（§1.14）。会话提示词：设置非默认词 ⇒ 注入「你的唤醒词是『<词文本>』，用户会用它呼唤你。」（原称呼身份句废止；DEC-4 采推荐）。`pypinyin`/`bot_name_pinyin.py` 废止删除（AC-138）。固件装载机制归 `specs/specs/wake/` F-7（本组件零固件机制声明）。

## 3.10 播放误打断修复——barge-in 起音门控与 AEC 参考稳定性（方案之纲，20261123_bargein-echo-gate）

根因链（真机两份日志取证，详见 `../changes/20261123_bargein-echo-gate/requirement.md`）：起音先于播放置位即被打断（58ms）→ 回声残留三重叠加（参考时延校准播报中反复改写、feed 超限丢旧破坏 mic/参考对齐、近饱和残留溜过饱和守卫双条件）→ vadnet 在残留上持续报起音 → 误 abort。方案四道闸：

- **起音时效门（AC-144）**：`playing_` false→true 翻转处清 `barge_in_pending_`——起音必须出现在播放开始**之后**才构成打断依据。载体：应用层翻转点调用 + 门控纯函数入参扩展，host 单测同文件纪律（`main/xiaozhi/include/barge_in_gate.h`）。
- **AEC 不可信静默（AC-145/146）**：门控再叠两道——①播放开始后收敛静默窗（常量初值 1500ms，U-1 真机联调可调）内不打断；②监测窗内 AFE feed 超限丢旧计数增长即丢弃当次起音（丢帧=mic/参考错位=AEC 输出不可信）。两者均为门控纯函数判定，宁漏勿误沿 20261122 口径；静默窗内确需打断走唤醒词路径（不受影响）。
- **饱和守卫单条件化（AC-147）**：`BargeInBlockedByMicSaturation` 判据由「峰值≥30000 **且** 削波占比≥30‰」改为「峰值≥30000」单条件——近饱和（未大量削波）残留不再溜过；真人近讲峰值口径 ≈28000 留余量。
- **fetch 消费治本（AC-148）**：AFE fetch 任务优先级/绑核提升（现易被播报期 opus 解码 + dhuman 渲染挤压），治 feed 超限丢旧本因；参数静态断言锁定。
- **board-moe 侧配套（AC-25）**：参考时延校准改写策略收紧（起播冷却窗 + 单次改写限幅 + 相关度门槛维持），机制细节落 `board-moe` 组件（对端：`../board-moe/specify/` AC-25 与其 embedded2-api §8）——两组件同源增量，不越界互改。

不回归（AC-149）：AC-100~104 口径零变更、真人起音路径不退化、既有 host 用例全绿；协议、服务端、无 AEC 板半双工路径零改动。零 DDL、零 vp-config、不引入第三方。

基线符合性门禁（本轮核对）：已读 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、纯逻辑优先 host、声明头入 include/）与宿主工程根 `AGENTS.md`；按 I-5，工程无「跨工程基线」小节时只核对工程特有条款，不阻塞。改动收敛在 `main/xiaozhi/`、`main/audio/`，board-moe 侧落其组件内；工作区规则禁用 vp-config，设计前置查询护栏不触发。

实现落点（后续 ③ IMPLEMENT）：`main/xiaozhi/include/barge_in_gate.h`（门控纯函数扩展）+ `main/xiaozhi/xiaozhi_app.cc`（翻转清 pending、feed 计数喂入门控）+ `main/audio/afe_audio_engine.cc`（fetch 优先级）+ host 单测 `test/xiaozhi/`；board-moe 侧见其组件设计份。

## 3.10 本地 ASR 引擎 FireRedASR 化（方案之纲，20261123_fire-red-asr）

- **载体＝既有 provider 加分支，不另起炉灶**：`core/providers/asr/sherpa_onnx_local.py` 已是「LOCAL 接口形态 + file-based artifacts + 读 wav 整句识别」的完整实现（SenseVoice/paraformer 双分支），FireRedASR 复用同一骨架只加 `fire_red_asr` 模型分支（`sherpa_onnx.OfflineRecognizer.from_fire_red_asr(encoder, decoder, tokens, num_threads)`）——识别入口、返回值语义、artifacts 链路、失败返回 `""` 行为全部沿用，调用方（connection/handle 链路）零改动。理由：改行为面最小、回退零成本（配置切回即恢复）。
- **模型分发与凭据卫生**：模型三件套（encoder/decoder int8 ONNX + tokens.txt，`csukuangfj/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16`，约 2GB）经 ModelScope 拉取落 `models/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16/`，二进制不入 git（与 Piper/EOU 模型同口径）；不内嵌下载逻辑到 provider 构造路径（区别于 SenseVoice 的 modelscope 自动下载——2GB 级模型不应在服务启动时隐式下载，缺失即初始化报错并给出明确指引），模型就位由使用者离线完成（用户已授权 AI 执行下载）。
- **推理参数**：`num_threads=4`（AED 自回归解码 CPU 更重，4 线程较 2 显著提速，用户已拍板）；解码方式由 `from_fire_red_asr` 内部形态决定（AED 无 greedy/beam 选项面）。
- **VAD 切句调参（同批交付）**：模板与运行配置 `VAD.SileroVAD.min_silence_duration_ms` 200→600——说话中换气/思考类短停顿不再触发切句，整句上下文完整送识别；代价是判停等待最长多 ~0.4s（EOU 启用时判停主控在 EOU，600ms 仅作回退路径与 VAD 断句阈值，交互手感影响可控）。用户已拍板。
- **主选切换与回退**：模板 `config.yaml` 新增 `ASR.FireRedASR` 段（`type: sherpa_onnx_local`/`model_type: fire_red_asr`/`model_dir`/`output_dir`/`num_threads`）；`selected_module.ASR` 主选由使用者运行配置切换（运行期配置不入库，工程红线；合并后 AI 协助改 `data/.config.yaml` 不进 git）。`SherpaASR`（SenseVoice）配置段保留为回退。
- **EOU 零回归（关键解耦）**：EOU（FireRedChatEOU）的离线增量识别独立持有 `asr_model_dir`（指向 SenseVoice 模型目录），不读 `selected_module.ASR`——主选换 FireRedASR 后判停链路的增量识别仍走 SenseVoice，行为零退化；两处模型目录互不干扰。
- **影响面收敛**：仅 `xiaozhi-esp32-server` 子工程；协议、DB、设备端、移动端零变更；`xiaozhi-esp32-server-api.md` 无接口变更、不动；`data-model.md` 零 DDL、不动。
- **不可动契约**：ASR provider 基类接口（`speech_to_text`/`requires_file` 等签名语义）、识别结果返回值与 file_path 语义、`startToChat` 送大模型入口、EOU 判停参数与回退静音阈值路径、既有 `SherpaASR` 配置段及其行为、报文与表结构。
- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先/配置驱动/Provider 可插拔/测试与验证隔离与端口纪律/不提交运行期敏感配置）与宿主工程根 `AGENTS.md`（worktree 分支口径）；按 I-5，各工程无「跨工程基线」小节时只核对工程特有条款，不阻塞。本需求不涉实体/字段/视图/字典/菜单，工作区规则禁用 vp-config，设计前置查询护栏不触发；零 DDL；依赖零新增（sherpa_onnx==1.12.29 ≥ FireRedASR 支持起点 1.10.45，已核实）。
- **已裁定口径（2026-11-23 全闭环）**：CHK-1~3 / DEC-1~3 共 6 条按用户「全部按推荐」冻结——① 模型缺失 ⇒ provider 初始化抛错（错误含模型目录与下载指引）、不隐式回退、不做启动期自动下载（CHK-1）；② 模板 `selected_module.ASR` 默认保持 SherpaASR，主选切换走运行配置不入库（CHK-2）；③ VAD 600ms 模板与运行配置都改（CHK-3）；④ provider 载体＝`sherpa_onnx_local.py` 加 `fire_red_asr` 分支、不另起炉灶（DEC-1）；⑤ `num_threads=4`（DEC-2）；⑥ 真实模型在位即实跑非空中文断言、缺失记 `SKIPPED(env)` 不判 FAIL 不伪造 PASS（DEC-3）。正文「待裁定」字样视为「已裁定采推荐」。
## 3.12 会话静默表情回退（方案之纲，20261123_idle-emote-return）

- **结论（CHK-1/DEC-1/CHK-2/DEC-2 全部已裁定，2026-11-23）**：固件会话应用（XiaozhiApp）**单个一次性 esp_timer 走两档续订**——活跃活动复位：表情档未触发则启动 10s（**固件常量，不走 OTA，DEC-2**），已触发则启动剩余 `voice_timeout − 10s`；到点回调按档分流：表情档 → 经表情视图既有门面推送倾听基线 `LISTENING`（直连直播既有入口）并续订退出档；退出档 → `StopChat` + 投既有 `kXiaozhiIdleTimeout`（状态机迁回钟表）。**不投新状态机事件、表情档不退出会话**。边界：`voice_timeout ≤ 10s`（OTA 下发过短）跳过表情档直接退出，天然正确。30s 空闲退出机制零变更（OTA voice_timeout 沿用，CHK-2；本需求仅 AC-157 零回归验证）。
- **理由**：表情回退是呈现层动作、不是会话状态跃迁——挂状态机事件会把「切表情」与「退会话」耦合进同一条迁移链（`kXiaozhiIdleTimeout` 语义唯一性被破坏，服务端结束会话复用口径受牵连）。单定时器两档续订较双定时器少一实例、复位点唯一、天然同基准（CHK-1 基准唯一性由实现保证），续订时长按 `voice_timeout − 10s` 动态计算，30s 值 OTA 可变时两档依然解耦。回退目标固定 LISTENING（用户 2026-11-23 裁定：不做每主题默认表情，主题模型与移动端封面零变更）。
- **落位**：`main/xiaozhi/xiaozhi_app.{h,cc}`（定时器创建 / 同源复位 / 到点回调）+ `main/emote/`（推送经既有 EmoteView 门面，零新契约）；host 单测 `test/xiaozhi/`（纯逻辑：到点回退恰一次 / 活动复位 / 回退后覆盖 / 双计时并存）。`xiaozhi-esp32-embedded2-api` / `xiaozhi-esp32-server-api` / `data-model` 零变更不动。
- **空闲复位"活跃"判定同口径（D-CHA-04，2026-11-24 真机缺陷修复轮）**：上行语音帧是否构成活跃活动，与呈现 VAD（`speech_vad`，RMS 0.07 包络 + attack/release 滞回）**同口径**——`has_voice = speech_vad.speaking`；废弃 QEMU 标定的单帧峰值>500 阈值（真机实测 board_moe 底噪增益后峰值 ≈850~1150 恒超 500，致 `has_voice` 恒真、空闲计时每 60ms 复位、10s 表情档/30s 退出档永不触发）。同口径理由：呈现 VAD 已按真机校准且带滞回抗瞬时噪声，一处校准双处消费；底噪/稳态噪声环境轻声说话可能漏复位属可接受（下行帧 / 唤醒 / 文本复位点不受影响）。
- **本期不做**：每主题默认表情（theme.json / index.json / 固件 RigTheme 均无默认表情字段；升级条件：需按主题差异化待机形象时另立需求走 digital-human 组件）。

基线符合性门禁（本轮核对）：已读 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向、纯逻辑优先 host、声明头入 include/）与宿主工程根 `AGENTS.md`；按 I-5，工程无「跨工程基线」小节时只核对工程特有条款，不阻塞。改动收敛在 `main/xiaozhi/`，工作区规则禁用 vp-config、零 DDL，设计前置查询护栏不触发。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 协议 JSON 解析自研（字符串拼接 + 字段级轻量提取，不引 cJSON） | IDF v6.0.2 **不再自带 cJSON 组件**（v5.5.4 才有 `components/json/cJSON`）；报文为扁平单层结构、提取字段有限 | 候选 `espressif/cjson` 组件需额外引入管理（版本/私服获取），且工程现状（`main/ota`）已确立轻量提取范式；自研面收敛在纯逻辑单元 `xiaozhi_wire`（转义/提取均为可测纯函数）。后续若需结构化解析 TTS/STT/LLM 复杂报文，须重新评估引入 JSON 组件（api 文档风险段留档） |
| OPUS 编解码 | 语音上下行刚需（REQ-28） | **复用第三方**：`espressif/esp_audio_codec`（与原 embedded 同源），无自研（AC-29 依赖清单断言） |
| 交互记忆与时间戳传递（存储读写 / 时间戳透传） | 唤醒需按「距上次交互」差异化招呼（本轮 F-12/F-13） | 候选 A＝第三方时间库（`arrow`/`pendulum`）：需新增依赖与许可 / 版本 / 可获取性核对，对秒级差值无收益；候选 B＝标准库时间函数 + 零依赖纯函数（**采用**）：设备端复用既有统一存储门面与标准时钟、服务端复用标准库与既有模板渲染，时间戳原样透传给大模型，次序与边界可 host / pytest 测（DEC-5 已裁定：不引入第三方） |
| 提示词渲染与表情节奏（模板文本 + 分句扫描纯逻辑） | 需消解规则冲突、把一轮一次表情改为随播报分句同步（本轮 F-14） | 候选 A＝第三方 prompt 管理 / 情绪分析库：新增依赖与许可 / 版本 / 可获取性核对，对固定 23 名映射无收益；候选 B＝Jinja2 + 标准库零依赖纯函数（**采用**，DEC-6 已裁定）：沿用既有渲染与分句路径，产物与下发次数·次序可 pytest 断言 |
| 流式语音合成（增量文本直送、边合成边下发） | 现状为按标点切句后整句一次性合成（Kokoro `OfflineTts` 整段输入），首帧须等整句/整轮文本（本轮 F-15） | DEC-2＝C（**采用**，用户裁定推翻推荐 A）；子选型定稿（2026-11-13）：**主选 Piper**（本地流式原生、MIT/Apache、模型小、CPU 可实时、可由 `piper-tts` 或 sherpa-onnx 的 VITS/Piper 支持加载），**Kokoro 流式化为备选回退路线**（复用现有 Kokoro 模型与音色、Apache-2.0，按音素 chunk 增量推理，风险在韵律边界）；**弃选** XTTS 流式（模型大、许可/商用约束、算力要求高）与云端双向流 A（DEC-3 只做离线否决）、本地准流式 B（非真流式）。纯本地、无外部凭据与费用（DEC-3）、无云端降级（DEC-4）。**风险·升级条件**：Piper 中文模型可用性与音质须 ③ IMPLEMENT POC 实测；若不达标，主选回退至 Kokoro 流式化或 Kokoro 整句。版本/许可/实时率于 POC 核实后定稿；本期引入新本地引擎依赖 |
| 话轮结束判定（EOU 语义判停 + 离线增量识别） | 静音 200ms 即整段提交致长句停顿被切碎（本轮 F-16）；EOU 判停需中间文本输入（本轮 F-16） | EOU 模型候选 A＝FireRedChat-turn-detector（**采用**，DEC-1：Apache-2.0、中文专用 `chinese_best_model_q8.onnx`、输入 transcript 输出 EOU 概率、CPU Q8 ~10-30ms、ModelScope 可得）；候选 B＝pipecat smart-turn v3.1（BSD-2、原生音频、中文需实测）；候选 C＝LiveKit turn-detector（许可非标准）。增量识别**复用既有**本地 SenseVoice 离线模型（DEC-2：节流整段重跑 + 最长公共前缀锁定，零新 ASR 模型资产、零新依赖），**弃选**下载 streaming 模型（违背离线零新资产口径）。模型文件离线分发 `models/`、二进制不入库、运行期零联网（DEC-4 影响面收敛）。**风险·升级条件**：中文 EOU 判停准确率（换气/列举/报数字停顿）与 128 token 窗口充分性须 ③ IMPLEMENT 实测；模型文件由用户离线分发，AI 不自行下载 |
| 角色库 / 音色映射 / 三段式组装（自建表 + provider 内置清单 + 占位符注入，本轮 F-19~F-21） | 结构化角色、按角色切音色与三段式提示词为业务能力本体，非基础设施引入 | **零新增第三方**：角色库复用既有 SQLAlchemy/aiohttp/JWT 栈；渲染复用既有 Jinja2（F-14 已引入）；音色映射清单内置于各 provider（CHK-5 推荐，防双源漂移）；不引入外部角色管理系统 / CMS（无部署必要，角色量级为个位数～数十） |
| 本地 ASR 引擎升级（FireRedASR-AED-Large int8，本轮 F-25） | 现状 SenseVoice int8 小模型中文精度低（用户主诉"识别太差"），识别为语音链路刚需 | 候选 A＝**FireRedASR-AED-Large int8**（**采用**，用户拍板：Apache-2.0、AISHELL-1 CER≈0.57%、sherpa-onnx ≥1.10.45 官方支持、CPU int8 可跑、20+ 方言）；候选 B＝云端 Qwen3-ASR-Flash（效果同源第一梯队，但联网依赖 + 费用，且 `data/.config.yaml` 已有 key 可随时另行切换，未采为主选）；候选 C＝维持 SenseVoice / 换 paraformer（精度提升有限，弃）。模型分发走 ModelScope（国内可达、与既有 modelscope==1.32.0 依赖同源），不引新 Python 依赖。**风险·升级条件**：CPU 单句识别耗时（U-1）实现期以耗时日志留证；若短句延迟超可接受范围，回退 `selected_module.ASR: SherpaASR` 或改切云端（用户已确认该回退路径） |

## 5. 变更记录

- 20261020_spec-migration 自旧 `design.md`（§0~§8.15 + D1~D23）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，接口契约归两份 api 文档，报文结构与 NVS 归 data-model.md，验证命令归 quickstart.md；设计口径零变更。
- 20261108_multi-turn-chat 新增 §3.1 会话内连续多轮聆听方案之纲（受影响 AC-53、AC-54、AC-55、AC-56、AC-57）
- D-CHA-02（20261108_multi-turn-chat/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.1（判句归属 / 每轮续听 / 上行门控 / 结束通道）· 原因：既有规格未覆盖唤醒后多轮对话，设备侧把本地语音结束与上行永久暂停耦合，导致一轮后失声 · 关联 AC-53~AC-57 · batchId `20261108_multi-turn-chat-01` · 对端需求份回写：`spec.md` F-11 与 AC-53~57。
- 20261108_multi-turn-chat 裁定回写（2026-11-08 用户「都按推荐口径定稿」）：CHK-1~3 / DEC-1~3 全部按推荐口径裁定并回写本文件 §3.1 与 `xiaozhi-esp32-embedded2-api.md` §1.12/§1.22；确认区条目已删空移除（历史查 git），契约冻结。
- 20261110_record-interaction-memory 新增 §3.2 交互记忆与久别差异对白方案之纲、技术上下文存储行、复杂度表基础设施选型行（受影响 AC-58~AC-68）；裁定回写（2026-11-10）：记录时机改为成功返回后、不计算间隔、一律大模型生成（CHK-2/4/6、DEC-1/2/4）
- D-CHA-01（20261110_record-interaction-memory/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.2（记忆在设备 / 判断在云端、记录时机＝成功返回才写、不计算间隔、一律大模型生成、上下文注入、无效值降级、基线门禁核对）· 原因：既有规格未覆盖交互记忆与按时间戳的唤醒对白 · 关联 AC-58~AC-68 · batchId `20261110_record-interaction-memory-01` · 对端需求份回写：`spec.md` F-12/F-13、AC-58~68、P-1 主线。
- 20261113_refine-agent-expression 新增 §3.3 会话表达与表情节奏方案之纲、复杂度表基础设施选型行、头部确认区状态修正（受影响 AC-70~AC-78）；CHK/DEC 待裁定，裁定后须逐条回写本节口径
- D-CHA-01（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.3（提示词规则消解 / 按分句同步下发 / 不可动契约 / 范围排除与升级条件 / 基线门禁）、§4 选型行 · 原因：既有规格只覆盖一轮一次情绪下发，未覆盖人格表达与表情节奏 · 关联 AC-70~AC-78 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14、AC-70~78、P-1。
- 20261113_refine-agent-expression 裁定回写（2026-11-13）：CHK-1 / DEC-4 已答，§3.3 增「已裁定项」、A 层沿用锚点收窄、B 层区分链路兜底与模型默认、范围排除主因改写、裁定状态如实登记（受影响 AC-70、AC-72、AC-75、AC-78）
- D-CHA-02（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§3.3 已裁定项 / A 层指引 / B 层兜底口径 / 裁定状态 · 原因：用户明确主诉为「切换太少、恒用微笑」，初稿「情绪未变则沿用」会进一步抑制切换、方向相反 · 关联 AC-70、AC-72、AC-75、AC-78 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14 与 AC-70/72/75/78。
- 20261113_refine-agent-expression 裁定回写（2026-11-13 全闭环）：用户「空着的都按推荐进行」授权 8 条采推荐，§3.3 补已裁定实现口径与全闭环裁定状态、§4 选型行定为采用、头部确认区状态改为分节已移除；**确认区条目逐条删除、分节删空移除，契约冻结**（受影响 AC-70、AC-71、AC-73、AC-74、AC-75、AC-76、AC-77、AC-78）
- D-CHA-03（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.3 已裁定实现口径 / 裁定状态、§4 DEC-6 定稿、§5 冻结留痕 · 原因：8 条采推荐须从待定项转为冻结口径，且 DEC-2/3 涉及实现期时序与去抖策略 · 关联 AC-70~AC-78 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14 与 AC-70~78。
- 出口冻结自检（2026-11-13）：本需求 `data-model.md` 零 DDL / 零报文变更，按「只动触发点∪影响面」不改该文件；接口契约冻结标记落 `xiaozhi-esp32-server-api.md` §1.2；`loop-state.json` 含 frozen 批；集成点矩阵缺口 0；用户「不要直接进入实现」未撤销，未派生 tasks、未进 ③ IMPLEMENT。
- 20261113_tts-stream 新增 §3.4 语音合成的真流式化方案之纲、§4 流式合成基础设施选型行（受影响 AC-79~AC-88）；裁定回写（2026-11-13 用户于 `checklists.md` 文件内答复）：CHK-1/2/3 采推荐、DEC-1 推翻推荐〔切模板默认选中本地流式引擎〕、DEC-2 推翻推荐选 C〔本地流式引擎，非云端〕、DEC-3/DEC-4 采「只做离线」〔无外部凭据/费用、无云端降级〕；契约冻结
- D-CHA-01（20261113_tts-stream/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.4（目标口径 / 三层能力模型 / 复用既有流式实现 / 文本流分叉 / 分句能力单一真源 / 打断与收尾 / 配置与凭据卫生 / 降级策略 / 可观测 / 不可动契约 / 基线门禁）、§4 选型行 · 原因：既有规格未覆盖语音合成的流式形态，现状为整句一次性合成 · 关联 AC-79~AC-88 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15、AC-79~AC-88、P-2。
- D-CHA-02（20261113_tts-stream/SPEC 增量日志）状态 `done` · 方向 设计→需求回写 · 变更项：§3.4 分句能力单一真源（切句规则跨形态共用、表情扫描锚点提升为实现无关口径）· 原因：流式形态下按实现内部锚点扫描会在切换合成形态后失效，表情节奏会退化 · 关联 AC-74、AC-75、AC-76、AC-82 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-14 正文锚点句与 F-14 变更记录。
- 出口自检（2026-11-13，本轮 20261113_tts-stream）：`data-model.md` 零 DDL / 零报文结构变更，按「只动触发点∪影响面」不改该文件；`specs/specs/specs.md` 组件索引不动（不新建组件）；`integration-test.md` 集成点矩阵新增 IP-12、缺口 0；契约已冻结（CHK/DEC 已裁定 2026-11-13），`loop-state.json` 本需求批置 frozen；设备侧 `xiaozhi-esp32-embedded2-api.md` 零改动（本期不改设备侧协议与播放链路）。
- D-CHA-03（20261113_tts-stream/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.4 各口径裁定（CHK-1/2/3 采推荐、DEC-1/2/3/4 用户裁定）、§4 选型行定为本地流式引擎、§5 冻结留痕 · 原因：7 条 CHK/DEC 须从待定项转为冻结口径，且 DEC-1/2 推翻推荐 · 关联 AC-79~AC-88 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15。
- D-CHA-04（20261113_tts-stream/DEC-2 子选型定稿）状态 `done` · 方向 决策回写→设计 · 变更项：§4 与 §3.4 引擎选型定稿为「主选 Piper、Kokoro 流式化为备选回退路线」，弃 XTTS/云端/准流式；补中文可用性风险与升级条件 · 原因：用户于 DEC-2 选 C 后进一步裁定子选型 A（Piper 主选） · 关联 AC-79、AC-86 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15。
- D-CHA-05（20261113_tts-stream/POC 资源准备）状态 `done` · 方向 资源准备→设计留痕 · 变更项：已下载 Piper 中文语音 huayan 至 `models/piper/zh_CN-huayan-medium/`（61MB onnx + onnx.json）与 `models/piper/zh_CN-huayan-x_low/`（20MB onnx + onnx.json），作为 ③ IMPLEMENT POC 用模型；**未进 git、未改实现代码** · 原因：用户授权「先不进实现、但先把模型下到本地」（2026-11-14，经本地 7897 代理从 HuggingFace `rhasspy/piper-voices` 拉取） · 关联 AC-79、AC-86 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15。
- 20261113_asr-eot 新增 §3.5 话轮结束判定（EOU）与长句防切断方案之纲（受影响 AC-89~AC-94）；待裁定项落 `checklists.md`（CHK-1~5 / DEC-1~4）
- D-CHA-01（20261113_asr-eot/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.5（两级判停：静音触发评估 → EOU 语义判定 → 可撤回提交窗；语义输入＝离线增量识别中间文本；送大模型入口不变；与 F-15 下行流式无契约交集；影响面收敛仅 server；基线门禁）· 原因：现状判停仅为静音布尔即整段提交送大模型，不看文本语义、不可撤回，长句中途停顿被切碎、用户未说完被抢话 · 关联 AC-89、AC-90、AC-91、AC-92、AC-93、AC-94 · batchId `20261113_asr-eot-01` · 对端需求份回写：`spec.md` F-16 与 AC-89~94、P-1 主线。
- 20261113_asr-eot 裁定回写（2026-11-14 全闭环）：§3.5 待定项转冻结口径、§4 补 EOU 选型行（受影响 AC-89~AC-94）
- D-CHA-02（20261113_asr-eot/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.5 各口径裁定（CHK-1~5 / DEC-1~4 共 9 条采推荐）、§3.5 追加已裁定口径段、§4 选型行定稿 · 原因：用户总括授权「全部按推荐，先不进入 Implement」，9 条 CHK/DEC 须从待定项转为冻结口径 · 关联 AC-89、AC-90、AC-91、AC-92、AC-93、AC-94 · batchId `20261113_asr-eot-01` · 对端需求份回写：`spec.md` F-16。
- D-CHA-01（20261115_ambient-state-off/跨组件连带同步）状态 `done` · 方向 外部需求回流→设计同步 · 变更项：§3.6 共存仲裁条目「空闲态回用户氛围色」废止（一级状态联动不再主动亮灯）、不可动契约中 DEC-5「空闲态恢复语义」移出 · 原因：ambient-light 组件经需求 `20261115_ambient-state-off` 撤销 DEC-5 空闲态显示 / 回空闲恢复语义，本组件 §3.6 DEC-1 优先级与之冲突，经 CHK-4 用户裁定（2026-11-15「全部按推荐」）同步一句话 · 关联 AC：无（本组件需求份 spec.md 零改动）· batchId `20261115_ambient-state-off` · 对端：`../ambient-light/specify/checklists.md` CHK-4。
- D-CHA-01（20261122_user-brightness-two-dimensions/跨组件连带同步）状态 `done` · 方向 外部需求回流→设计同步 · 变更项：§3.6 目标口径与共存仲裁条目按两维度模型同步（表情色按用户亮度幅值等比缩放下发——表情只定颜色、亮度恒跟随用户设定；旧「会话态暂缓标注」废止、新增 `kNotLit`） · 原因：ambient-light 组件经需求 `20261122_user-brightness-two-dimensions` 改写为亮灭与亮度两独立维度（用户澄清：亮灭由 chat 是否激活决定、氛围灯只管亮度、亮度按设置来），本组件 §3.6 表情下发语义与之衔接 · 关联 AC：无（本组件需求份 spec.md 零改动）· batchId `20261122_user-brightness-two-dimensions` · 对端：`../ambient-light/specify/` `F-CHA-10` / `D-CHA-10`。
- 20261115_xiaozhi-role 新增 §3.8 小智角色能力方案之纲、§2 Project Structure 补 mobile 子工程与 server 新落点、§4 复杂度表补零新增第三方行（受影响 AC-105~AC-123）；CHK-1~6 与 DEC-1~5 待裁定，裁定后须逐条回写本节口径
- D-CHA-01（20261115_xiaozhi-role/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.8（扩展既有角色链路 / 六档与性格建模 / TTS 音色映射 / 提示词三段式 / app 接口与移动端落点 / DDL 与工程规则 / 不可动契约 / 基线门禁）、§2 补 mobile 与 server 落点、§4 选型行 · 原因：既有规格的角色仅自由文本直写 prompt，无结构化角色、无移动端选择、无按角色切音色、提示词单体内联 · 关联 AC-105~AC-123 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-19/F-20/F-21、P-5、AC-105~123。
- D-CHA-02（20261115_xiaozhi-role/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.8 提示词条目改「角色段 + 固定段」两段、表情段移除（移交 digital-human 组件另立需求、原 CHK-4 撤销）、不可动契约补「表情清单维持模板内联零触碰」 · 原因：用户 2026-11-15 拍板「角色提示词中替换表情先不做、移除，在数字人那另加一个需求做；其余按推荐」 · 关联 AC-105、AC-117~AC-121 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-21、P-5、F-CHA-02。
- D-CHA-03（20261116_role-prompt/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：§3.8 新增「角色自定义提示词」条目（角色段生成改两级优先：`prompt` 属性非空 ⇒ 手写提示词原文替代自动生成段；为空 ⇒ 沿用自动生成零回归；原样注入/读盘即时/载荷不暴露） · 原因：用户 2026-11-16 需求「角色定义增加角色提示词属性，运行时动态注入 agent-base-prompt.txt」 · 关联 AC-122~AC-125 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-22、P-5（F-CHA-01）。
- D-CHA-04（20261116_role-prompt/SPEC 增量日志 · 条件新增）状态 `done` · 方向 需求→设计 · 变更项：§3.8 新增「机器人称呼」条目（bind 可选 bot_name + t_devices DDL + OTA 下发 + 提示词身份句 + mobile 表单；音频唤醒路径待 CHK-7、切片 B 本期不做） · 原因：用户条件 2 · 关联 AC-126~AC-129 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。- D-CHA-05（20261116_role-prompt/SPEC 增量日志 · 第二轮裁定回写）状态 `pending-impl-sync` · 方向 澄清/决策回写→设计 · 变更项：§3.8 称呼下发改双通道（OTA + WS 热更新，DEC-4 用户裁定）、新增音频唤醒生效条目（CHK-7 方案 C：esp-sr MultiNet 命令词运行时加载，切片 B 升格交付；实现期取证点三条登记） · 原因：用户第二轮裁定（原话见 requirement.md §6） · 关联 AC-126、AC-127、AC-130 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-04）。
- D-CHA-06（20261117_device-switch-page/SPEC 增量日志）状态 `done` · 方向 新需求输入→设计（跨组件需求，主组件 moecat-device 其 D-CHA-04） · 变更项：§3.8「app 接口与移动端」条目补 20261117 改版口径（选择入口改注册/编辑两暂存入口、注册引导取消、逐项「选择」交互、底部按钮废止；服务端两端点契约零改动） · 原因：用户 2026-11-17 指令——注册页内嵌角色选择、角色选择屏逐项选择按钮（去底部按钮） · 关联 AC-109 · batchId `20261117_switch-page-b1` · 对端需求份回写：`spec.md` F-19（F-CHA-02）；跨组件对端：`specs/specs/moecat-device/`（其 F-CHA-01 / D-CHA-04 / DM-CHA-02 / UI-CHA-02 / TC-CHA-02）。`data-model.md` 本需求零变更声明（服务端契约与 DDL 零改动）。
- D-CHA-06（20261118_wakenet-switch/SPEC 增量日志 · 需求改写回流，状态 `done`） · 方向 需求→设计（全闭环：用户 2026-11-19 批量拍板按推荐，7a/7c 豁免） · 变更项：新增 §3.9 唤醒词能力 WakeNet 化（清单固化/枚举校验/OTA 三键/WS 帧/清单与下载端点/提示词注入；bot_name/MultiNet 口径废止） · 原因：用户两轮指令（F-23 改写） · 关联 AC-131~AC-138 · batchId `20261118_wakenet-switch-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。
- 20261118_wakenet-switch 设计冻结（2026-11-19）：§3.9 口径冻结；`loop-state.json` 批置 frozen、集成点矩阵缺口 0、`changes.md` 置设计冻结。
- D-CHA-01（20261123_bargein-echo-gate/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.10 播放误打断修复方案之纲（起音时效门 / AEC 不可信静默两道 / 饱和守卫单条件化 / fetch 消费治本 / board-moe 配套引用） · 原因：真机实证 barge-in 回声误打断根因链（起音先于播放、参考校准播报中反复改写、feed 超限丢旧、近饱和残留溜过双条件守卫），既有门控只判「vad_speaking && playing && !already_triggered」 · 关联 AC-144~AC-149 · batchId `20261123_bargein-echo-gate-01` · 对端需求份回写：`spec.md` F-18（F-CHA-01）；跨组件对端：`../board-moe/specify/` AC-25（校准改写策略，其 D-CHA/DM 侧登记归 board-moe）。
- D-CHA-01（20261123_fire-red-asr/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.11 本地 ASR 引擎 FireRedASR 化方案之纲（provider 加分支不另起炉灶 / 模型离线分发与缺失显式报错 / num_threads=4 / VAD 200→600ms / 主选切换与回退 / EOU 增量识别解耦零回归 / 影响面收敛 / 不可动契约 / 基线门禁）、§4 选型行（FireRedASR vs 云端 Qwen3-ASR-Flash vs 维持 SenseVoice） · 原因：用户主诉识别差、三轮选型后拍板本地换 FireRedASR-AED-Large int8 · 关联 AC-150~AC-153 · batchId `20261123_fire-red-asr-01` · 对端需求份回写：`spec.md` F-25（F-CHA-01）。
- D-CHA-02（20261123_fire-red-asr/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.11 追加已裁定口径段（CHK-1~3 / DEC-1~3 共 6 条采推荐） · 原因：用户 2026-11-23 拍板「全部按推荐」 · 关联 AC-150~AC-153 · batchId `20261123_fire-red-asr-01` · 对端需求份回写：`spec.md` F-25（F-CHA-02）。
- D-CHA-01（20261123_idle-emote-return/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §3.12 会话静默表情回退方案之纲（独立 10s 定时器 / 同源复位 / 呈现层动作不进状态机迁移链 / 回退目标固定 LISTENING / 双计时并存解耦 / 本期不做每主题默认表情） · 原因：既有规格只覆盖 30s 空闲退出（会话终止），无「会话静默中表情回倾听基线」的呈现层回退口径；用户 2026-11-23 裁定回退统一用 LISTENING、不做每主题默认表情 · 关联 AC-154~AC-157 · batchId `20261123_idle-emote-return-01` · 对端需求份回写：`spec.md` F-7（F-CHA-01）与 P-1 主线；embedded2-api / server-api / data-model 零变更不动。
- D-CHA-02（20261123_idle-emote-return/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§3.12 机制载体按用户裁定「按单定时器改」改写（双定时器 → 单 esp_timer 两档续订：表情档 10s → 续订退出档 voice_timeout−10s；voice_timeout≤10s 边界跳表情档） · 原因：用户质疑双定时器必要性——单定时器少一实例、复位点唯一、天然同基准 · 关联 AC-154、AC-157 · batchId `20261123_idle-emote-return-01` · 对端需求份回写：`spec.md` AC-157 表述去实现词、P-1 时序约束复位语义（F-CHA-02）。
- D-CHA-03（20261123_idle-emote-return/SPEC 增量日志 · 全闭环冻结轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§3.12 结论段定稿（CHK-2：30s 沿用 OTA voice_timeout 既有机制零变更；DEC-2：10s 固件常量不走 OTA，升级条件登记）；确认区分节删空移除、契约冻结（embedded2-api / server-api / data-model 零变更声明） · 原因：用户 2026-11-23「按推荐」授权剩余两项 · 关联 AC-154、AC-157 · batchId `20261123_idle-emote-return-01` · 对端需求份回写：`spec.md` F-7（F-CHA-03）。
- D-CHA-04（20261123_idle-emote-return 真机缺陷修复轮）状态 `done` · 方向 真机缺陷→设计回流（I-4.2 修复轮） · 变更项：§3.12 新增「空闲复位活跃判定同口径」——`has_voice = speech_vad.speaking`，废弃 QEMU 标定的单帧峰值>500 阈值 · 原因：moe 真机底噪击穿旧阈值，10s/30s 两档永不触发（2026-11-24 串口日志取证：底噪增益后峰值 ≈850~1150） · 关联 AC-154 · batchId `20261123_idle-emote-return-02` · 对端需求份回写：`spec.md` AC-154（F-CHA-04）。

## 20261123_interrupt-audio-continuity 设计增量（SPEC 出口冻结）

### §3.13 打断音频流连续性机制（D-CHA-11）

设计原则：**上行音频流连续性**——音频流永不因状态信号断流；有效性由 AEC + VAD + EOU 在连续流上判定，状态信号只改变判定参数，永不销毁数据。

**服务端（xiaozhi-esp32-server）**

- `reset_audio_states` 拆分：`listen start` 场景改调「仅复位设备侧判停状态」（client_have_voice / client_voice_stop / client_voice_window / last_is_voice / vad 判停计时），**不再 `asr_audio.clear()`**；`asr_audio` 生命周期完全由音频驱动（无语音 10 帧预卷滚动淘汰、有语音积累至 EOU/stop 提交）。
- `listen detect` 保留清空 `asr_audio`（废弃唤醒词音频属正确语义，DEC-2）。
- `handleAbortMessage` 追加 EOU arbiter 复位（存在且未 degraded 时 `reset()`）；barge-in 已缓冲语音保留、继续走提交链路（F-18 口径延续闭环）。
- `just_woken_up` 丢帧分支整体移除（receiveAudioHandle），`resume_vad_detection` 机制删除；`just_woken_up` 仅保留招呼上下文标记语义（既有 detect+text 消费点不变）。

**固件（xiaozhi-esp32-embedded2）**

- `tts stop` 的 `input_flush_` 排空与 `afe_engine_->Reset()` 以 AEC 能力门控：具 AEC 能力板（真机 AEC 板 / QEMU 具参考通道）不执行——上行流全程连续、无抑制期回声积累，排空纯属误伤实时帧；非 AEC 板维持既有 flush + Reset。
- 打断路径（本地 barge-in / re-wake）补发 `listen start` 保留（协议零变更），服务端语义修订后不再构成丢音源（AC-162）。

**已裁定口径（DEC-1~5，用户 2026-11-23 显式授权「design 后直接实施」）**

- DEC-1：`listen start` 不清 `asr_audio`（仅复位判停状态）——预卷机制天然淘汰过期静音，状态切换清缓冲属历史遗留冗余；AEC 板音频全程可信不该清、半双工板抑制期无上行无旧音频可清。
- DEC-2：`listen detect` 保留清空——废弃唤醒词音频正确；唤醒后接话由 DEC-3 保护。
- DEC-3：`just_woken_up` 丢帧分支移除（非缩窗）——丢帧即丢数据，与治本原则冲突；误触发风险由 VAD 正常判定 + detect 清缓冲兜底。
- DEC-4：flush / AFE Reset 仅限非 AEC 板——AEC 板上行连续无「过去的噪声」可排，回声由 AEC 消除。
- DEC-5：WS 协议帧格式零变更，仅服务端处置语义修订（`listen start` 聆听声明化）。

风险与回退：DEC-3 移除丢帧窗后若真机出现唤醒词尾音误提交，回流加「唤醒词时段音频本地不上行」固件门控（升级条件登记于 spec.md 本期不做表，本期不做）。

- D-CHA-11 状态 `done` · 方向 需求→设计 · 变更项：新增 §3.13（音频流连续性机制、DEC-1~5 已裁定口径、风险回退） · 原因：打断丢音根因链治本 · 关联 AC-158~163 · batchId `20261123_interrupt-audio-continuity-01` · 对端需求份回写：`spec.md` F-26（F-CHA-01）。
- D-CHA-12 状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：DEC-1~5 落定为已裁定口径段、契约冻结声明 · 原因：用户 2026-11-23 显式授权「design 后直接实施，不需要确认了」 · 关联 AC-158~163 · batchId `20261123_interrupt-audio-continuity-01`。
- 20261123_interrupt-audio-continuity 契约冻结（2026-11-23 ② SPEC 设计出口，用户授权「design 后直接实施」构成 7a/7c 授权）：`xiaozhi-esp32-server-api.md` §1.16、`xiaozhi-esp32-embedded2-api.md` §1.26 冻结（均零协议帧变更、处置语义修订）；后续变更须重走 SPEC 设计出口评审并同步 tasks。

## 3.14 回声自打断死循环治理（方案之纲，20261124_self-echo-loop）

### §3.14.1 根因链与设计目标

真机日志取证（2026-11-24 20:49，检出 `xiaozhi-esp32-moe`，与 master `0a98f148` 同源）死循环两条根因链：

1. **误识别环**：`tts stop` → 静默增益过早恢复 37.5dB（播完 ≈1.1s，board-moe 静默恢复机制）→ 回声尾被放大到饱和（上行原始峰值 32768）→ 服务端 auto 模式 VAD 起音 + ASR 识别出「导致现在有点忙」/「是现在有点忙」→ 服务端同句重播 → 循环。注意：服务端 VAD 在整段会话内常开（AC-102 播放中收帧即过 VAD、AC-158 上行连续），**固件延迟发 `listen start` 拦不住回声尾判句**——断环落点必须在服务端判定侧。
2. **播报期自打断**：AEC 板全双工上行，AEC 残留被 vadnet 判起音；饱和拦截线 30000（AC-147）只拦 ≥30000，实测残留峰值 25984 < 30000 放行 → abort 自己的播报（47.137）；同轮两次被拦（27164/32768）——回声峰值在临界线上下波动，**幅值单判据不稳定**。

目标：同句重播死循环消失（真机播完一条 busy 提示后不再自我触发下一轮）；播报期无人开口零误 abort。

### §3.14.2 四道修复（与 board-moe 对端联动）

1. **服务端回声窗（AC-164，主断环）**：服务端下发 `tts stop` 后回声窗内（时长常量 **1200ms**，DEC-1 已裁定）对上行音频的 VAD 起音**不开新话轮**（不置 client_have_voice、不提交 ASR、不上报 stt）；帧照常进 `asr_audio`（AC-158 连续性口径零变更——窗内用户真开口且持续说话，窗满后 VAD 正常命中，前段由既有预卷保留）。落点＝服务端 VAD 判定入口按 `last tts stop 时刻` 门控；协议帧格式零变更（`server-api.md` 零契约变更）。
2. **barge-in 回声相关守卫（AC-165，第六道闸）**：板级（board-moe，见其 `embedded2-api.md` §9）暴露「近批 mic × 播放参考归一化互相关峰值」——校准逻辑（`CalibrateRefDelay`）已计算该量且「真人说话与播放参考不相关」是其既有判据；应用层 `ShouldTriggerBargeIn` 纯函数扩展第六参数：相关峰值 ≥ 阈值 **0.5**（DEC-3 已裁定）即判回声残留 → 丢弃起音不打断。判据原理：回声残留与参考高度相关（校准实测 0.31~0.76），真人语音不相关——比幅值单判据稳定，对整个播报期有效（AC-145 静默窗只覆盖起播 1.5s）。
3. **校准相关度门槛收紧（board-moe AC-25 修订）**：`kRefCalAcceptCorr` 0.30→0.50（DEC-B1 已裁定；真机实测弱相关改写 0.31/0.54/0.55 造成对齐反复扰动），止住震荡。
4. **静默增益恢复推迟（board-moe 新 AC-26）**：37.5dB 静默恢复须「静默命中 AND **距最近播放写入 ≥ 窗 2000ms**」（DEC-B2 已裁定；判据经句间停顿实证精化——取 last_write 统一覆盖句间停顿与 tts stop 后两场景），恢复前维持播报期 24dB——回声尾在低增益下幅值 ÷4.7（13.5dB），服务端 VAD 大概率不起音，是 1 的物理层前置减量。

### §3.14.3 不可动契约与影响面

- AC-158~163（interrupt-audio-continuity）口径零变更：`listen start` 不清 `asr_audio`、AEC 板 tts stop 零排空、EOU arbiter 复位语义均保持——回声窗只是**判定参数窗**，不销毁数据（沿 §3.13 设计原则）。
- 协议帧格式零变更：回声窗为服务端内部判定逻辑；`xiaozhi-esp32-server-api.md` / `xiaozhi-esp32-embedded2-api.md` 零契约变更。
- 固件 `OnTtsMessage` kRelisten 立即发 `listen start` 逻辑零变更（服务端常开 VAD 下延迟发送无效，且引入延迟决策复杂度）。
- 影响面：服务端 VAD 判定入口 + 固件 `barge_in_gate.h`/`xiaozhi_app.cc` 门控接线 + board-moe `moe_devices.h`/`moe_codec.cc`（门槛常量、增益恢复窗、相关峰值查询接口）。移动端零改动。

### §3.14.4 基线门禁（本轮核对）

已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先/测试与验证隔离/端口纪律）与 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向/纯逻辑优先 host/声明头入 include/）；按 I-5 无跨工程基线小节只核工程特有条款，不阻塞。零 DDL、零 vp-config、零新依赖；服务端改动收敛在 VAD/话轮判定链路，固件门控纯函数扩展 host 可测。

落点（后续 ③ IMPLEMENT）：服务端 VAD 判定入口（回声窗门控）+ pytest；固件 `main/xiaozhi/include/barge_in_gate.h`（第六闸纯函数）+ `main/xiaozhi/xiaozhi_app.cc`（相关峰值查询接线）+ host 单测 `test/xiaozhi/`；board-moe 见其组件设计份（`embedded2-api.md` §9）。

- D-CHA-13 状态 `done` · 方向 需求→设计（裁定回写冻结轮） · 变更项：新增 §3.14（根因链 / 四道修复 / 不可动契约 / 基线门禁）并回写已裁定参数（窗 1200ms / 阈值 0.5 / 门槛 0.50 / 恢复窗 2000ms） · 原因：回声自打断死循环治理，用户拍板 A/B/C/D 四方向并裁定「按原 9 条执行」 · 关联 AC-164、AC-165 · batchId `20261124_self-echo-loop-01` · 对端需求份回写：`spec.md` F-18（F-CHA-01）；跨组件对端：`../board-moe/specify/`（AC-25 修订 / 新 AC-26 / `embedded2-api.md` §9）。

### §3.14.5 打断后上行语音静音（缺陷②，D-CHA-14）

真机取证（2026-11-24 21:10 服务端日志 + 21:11~12 设备端补充日志）：barge-in abort → tts stop → listen start 序列后，服务端 `VAD_HB` 心跳持续但 `rms=0.0` 恒 34s——**上行帧在到、内容全静音/碎片**（心跳仅在收到帧时打印，`silero.py:140`；rms 为帧内容 EMA）。服务端 abort 清理仅下行队列、`asr_audio` 保留（AC-158/159 日志印证），静音源头在设备侧。**设备补充日志已排除两案**（帧计数持续增长、`[MIC]` 统计 L 峰值全程活跃 6708~20232、`当前用L` 未切道；打断后语音曾以碎片「拼的拼？」传上去）——归因排序修正：

1. **AEC 消光/切碎（主案，已被设备日志锁定）**：mic 原始信号响、AFE（消回声后）输出静音。从证三连：`barge-in 拦截（feed 超限丢旧）`——audio_afe 消费跟不上（wdt 实证卡 CPU 0 超 5s），feed 丢旧即 mic/参考错位；校准弱相关震荡改写（0.39/0.31/0.55，AC-25 修订对口）；句间停顿增益抖动——`21:11:59.961 增益恢复 37.5dB` 发生在两句话之间 ~1.2s Write 停顿（判据只看 last_write_us_），下一句回声顶格打进 mic 饱和 32768 → AEC 输入过载（AC-26 恢复窗 2000ms 覆盖：判据=距播报结束，句间停顿不恢复）；
2. **采集热路径 UART 拖死（从证）**：`task_wdt` 抓到 `audio_input` 卡在 `moe_codec.cc:442` 统计日志写 UART（board-moe AC-27 治理）；
3. ~~I2S RX 读零 / mic_slot 切错~~（已被设备日志排除，保留埋点作复测区分）。

修复口径（AC-166）：

- **tts stop 幂等（DEC-4 已裁定）**：`OnTtsMessage` stop 分支幂等化——`output_started_` 已 false 时不重复执行 StopOutput/listen start（一轮双发 stop 只生效一次），消启停瞬态；kRelisten 决策幂等（已发 listen start 的本轮不重发）。
- **采集热路径日志纪律（board-moe AC-27）**：`Read()` 内统计日志降频（5s→30s 或移出热路径）、禁止在采集/AFE 热路径同步打印非诊断级日志；wdt 不复抓为真机条件项。
- **feed 超限丢旧播报期复发治理（调查项）**：AC-148 已提 fetch 优先级但播报期仍复发（21:12:05 实证）——实现期以埋点量化丢旧频次与 audio_afe CPU 占用，优先级/绑核再调或 AEC 参数（NLP/噪声门限）微调，真机复测验证。
- **三案区分埋点**：上行批峰值（batch_peak_ 周期日志）、AFE 输出帧峰值、mic_slot 状态随 [MIC] 统计打印——静音复现时一处日志即可定案。
- 行为判据：打断后用户语音可进入下一话轮提交（真机复测，运行级条件项）。

- D-CHA-14 状态 `done` · 方向 需求→设计（裁定回写冻结轮） · 变更项：新增 §3.14.5（静音三案 / 修复口径 / 埋点）并按设备补充日志修正归因（主案＝AEC 消光；硬件取证确认无参考回环，DEC-B「废弃软件校准」否决） · 原因：用户报「打断后的语音并没有续传上来」，取证帧静音源头在设备侧 · 关联 AC-166 · batchId `20261124_self-echo-loop-01` · 对端需求份回写：`spec.md` F-26（F-CHA-03）；跨组件对端：`../board-moe/specify/` AC-27。
## 3.15 打断触发源改为唤醒词命中（方案之纲，20261125_afe-wake-bargein）

### 基线符合性门禁（本轮核对）

已读 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、纯逻辑优先 host、声明头入 include/、AFE 装配走片内栈载体 `afe_engine_boot`）、宿主工程根 `AGENTS.md`；按 I-5，工程无「跨工程基线」小节时只核对工程特有条款、不阻塞。本需求不涉实体/字段/视图/字典/菜单与 DDL，工作区规则禁用 vp-config，设计前置查询护栏不触发；协议帧、服务端代码、移动端零改动，不引入第三方依赖。

### 方案总纲（D-CHA-15）

用户拍板方案 A 的落地取舍，四处改动均收敛在 `xiaozhi-esp32-embedded2`：

- **会话 AFE 装载 wakenet**：`XiaozhiApp::InitAfeEngine` 的 `AfeEngineBootSync` 参数由 `enable_wakenet=false` 改为 `true`——wakenet 模型同走 esp-sr 全局单例按名取用（`wn` 前缀，boot 期物化），在 AEC 消回声后的信号上检出唤醒词（与音乐态 `music_playback_app.cc` 同构，复用 `AfeAudioEngine` 既有 `WakeCallback` 机制，零新增引擎 API）；未物化时 `cfg->wakenet_init=false`（引擎既有降级分支），本需求**不新增 VAD 回退**（AC-169）。
- **打断触发改走唤醒回调**：`engine->SetWakeCallback([this]{ OnAfeWakeBargeIn(); })` 置 `barge_in_pending_`；**VAD 彻底退出打断链路（20261125_vad-bargein-cleanup 收口，AC-168）**——删除应用层 `SetVadCallback` 订阅与 `OnAfeVadState` 处理函数，VAD 起音/止音都不再触碰 `barge_in_pending_`（止音误清唤醒标志的竞态随之消除）；AFE 引擎内部 VAD 与 `VadEdgeDebouncer` 保留（引擎内部处理 + F-6 上行语音活动信号，非打断用途）。
- **会话语义**：唤醒回调触发的 barge-in 沿用既有打断动作块（`AbortReason::kNone` + 清播放队列 + `playing_=false`），**不调用** `StartChat`/`ReportToCloud`/`GiveLocalAck`（AC-167）；播放开始翻转点清标志（AC-144）与 feed 超限监测（AC-148）保留；AC-145/146/147 三道 VAD 误打断门**实现不喂入**（20261125_wake-bargein-bypass-gates 落地，AC-145~147）——打断判定调用点恒传放行值（静默窗 false / feed 超限 false / 回声相关 0.0f）、饱和守卫调用块移除；纯函数、常量与 host 既有用例全保留资产化（升级条件启用时恢复喂入）。落地动机：真机实证播放期 mic×参考互相关常驻 ≥0.5、静默窗/feed 超限条件亦常在，唤醒语义命中被声学门常驻拦截致播报停不下来；风险与升级条件（播放内容含唤醒词的自打断，`already_triggered` 每轮一次兜底）见 spec AC-145。
- **音乐态收敛**：`MusicPlaybackApp::StartBargeInMonitor` 删除 `SetVadCallback` 的 `OnBargeInDetected()` 调用，仅留 `SetWakeCallback`（回归 `music-playback` F-2 原规格：音乐播放期只由唤醒词打断）；修正日志文案「AFE 通路：wakenet/VAD」→「AFE 通路：wakenet」。
- **服务端零改动**：`AC-102`（播放中收帧即过 VAD 即时 abort）本期保留——端到端仍可能存在服务端侧 VAD 中断路径，作为跨端已知偏差登记（req U-5），升级条件：用户另立服务端需求。

### 打门控入参语义

`ShouldTriggerBargeIn` 的首参由语义 `vad_speaking` 改名为 `wake_detected`（纯函数签名不变、布尔语义变），`barge_in_gate.h` 注释同步；`VadEdgeDebouncer` 保留（VAD 去抖仍供上行活动信号诊断与既有单测，不删）。host 单测 `test_barge_in_abort.cc` 对首参注入唤醒标志，新增/改写断言：VAD 起音不再构成打断、唤醒命中构成打断（AC-168）。

### 风险与回退

- 唤醒词漏检（wakenet 模型未物化/AEC 后信号被音乐或大音量干扰）：退化为无本地打断、播完，不回退 VAD（用户明确诉求）；升级条件另立需求。
- 静默窗内 TTS 播报内容若含唤醒词可能自触发打断：真机验证为条件项，若复现另立需求把门控扩展至唤醒路径（AC-145 升级条件）。
- 服务端 VAD 即时 abort 仍可能在设备唤醒打断前先中断 TTS：本期接受（用户明确服务端不动）。

实现落点（后续 ③ IMPLEMENT）：`main/xiaozhi/xiaozhi_app.cc`（InitAfeEngine 开 wakenet + 注册 WakeCallback + VAD 回调改义）、`main/xiaozhi/include/barge_in_gate.h`（首参语义改名）、`main/music_playback/music_playback_app.cc`（删 VAD 打断回调）、`test/codec/test_barge_in_abort.cc`（断言改写）；服务端/移动端/协议零改动。

- D-CHA-15 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.15（会话 AFE 开 wakenet + 唤醒回调触发打断 + 会话语义 + 音乐态 VAD 回调删除 + 服务端零改动声明） · 原因：用户「修改afe，将打断能力改成通过唤醒才打断」方案 A · 关联 AC-101、AC-144~147、AC-149、AC-167、AC-168、AC-169 · batchId `20261125_afe-wake-bargein-01` · 对端需求份回写：`spec.md` F-18（F-CHA-05）。
- D-CHA-16 状态 `pending-impl-sync` · 方向 澄清/决策回写→设计（全闭环裁定轮） · 变更项：§3.15 四处裁定结论落定为既定事实——①会话语义＝仅中断播报继续会话（CHK-1→AC-167）；②wakenet 未物化不回退 VAD（CHK-2→AC-169）；③AC-145~147 三道 VAD 门对唤醒路径不适用、纯函数与既有单测保留（DEC-1）；④门控首参语义改名 `vad_speaking`→`wake_detected` 走 `barge_in_gate.h` 纯逻辑（DEC-2→AC-168） · 原因：用户 2026-11-25「按推荐」逐条裁定 · 关联 AC-145、AC-146、AC-147、AC-167、AC-168、AC-169 · batchId `20261125_afe-wake-bargein-01` · 对端需求份回写：`spec.md` F-18（F-CHA-06）；`checklists.md` 本需求分节已删空移除。
- D-CHA-17 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：§3.15「打断触发改走唤醒回调」段收口——删应用层 `SetVadCallback` 订阅与 `OnAfeVadState`，VAD 完全不参与打断链路（引擎内部 VAD/去抖器保留） · 原因：用户纠偏确认（VAD 止音清标志竞态 → VAD 不该再参与打断） · 关联 AC-168 · batchId `20261125_vad-bargein-cleanup-01` · 对端需求份回写：`spec.md` F-18（F-CHA-07）；实现落点：`xiaozhi_app.cc`/`xiaozhi_app.h` 删订阅与函数、`barge_in_gate.h` 注释同步；服务端/移动端/协议零改动。
- D-CHA-18 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：§3.15「会话语义」段落地 AC-145~147「实现不喂入」——打断判定调用点恒传放行值（静默窗 false / feed 超限 false / 回声相关 0.0f）、饱和守卫调用块移除；门控纯函数/常量/host 用例资产化保留 · 原因：真机缺陷「播放时喊唤醒词播报不停」，实现未对齐冻结口径 · 关联 AC-145、AC-146、AC-147、AC-149 · batchId `20261125_wake-bargein-bypass-gates-01` · 对端需求份回写：`spec.md` F-18（F-CHA-08）；实现落点：`xiaozhi_app.cc` 打断判定调用点与动作块；`barge_in_gate.h` 纯函数零改动；服务端/移动端/协议零改动。

## §3.16 播报期回退半双工 + 板级唤醒词打断（20261128_speaking-half-duplex-wake，已裁定冻结）

- **新方案之纲**：撤销 §3.15 的「播报期持续上行 + AFE wakenet 消回声信号上检唤醒词」。改为——服务端未返回播报（思考期）持续上行（AC-171），播报期无条件抑制上行（AC-170），播报期唤醒由板级裸麦 `MoeWakeDevice` 承担（AC-172，DEC-4 已裁定取 A），命中走既有唤醒收敛入口（`abort(wake_word_detected)` + `listen.detect` + 本地反馈）而非 AFE barge-in 动作块。回退根因：播报期上行 → 软件参考回环对不齐（互相关 0.5~0.7、校准在 64/80ms 跳）→ AEC 消掉近端唤醒词 → AFE wakenet 检不出；老工程 `xiaozhi-esp32-embedded` 播报期本就半双工，故无此问题。
- **实现落点（DEC-4 取 A，已冻结）**：`main/xiaozhi/xiaozhi_app.cc` 上行抑制门控改按 `speaking_` 无条件抑制（删 `aec_capable` 放行分支）、播报期停喂 AFE 引擎（不销毁）、删唤醒回调 `OnAfeWakeBargeIn` 与 `barge_in_pending_` 消费路径（§3.15 的 barge-in 动作块整体退场）；`main/application.cc` 唤醒检测白名单开 `kAiChatting` 播报态、会话侧播报期不 Read（codec 输入引用计数让位 wake）；`components/board_moe/moe_codec.cc` 播报期停参考回环写入与 mic ducking（AEC 机制资产保留、播报期不参与）；`barge_in_gate.h` 纯函数/常量/host 用例保留资产化（不删、不再喂播报判定）。服务端/移动端/协议零代码改动（AC-102 保留但自然不触发）。
- **基线符合性**：与 §3.15 的 barge-in 语义相反（唤醒命中从「仅中断播报继续会话」改回「重走 StartChat + 上报唤醒词」）；本节声明为 §3.15 的取代口径，§3.15 保留为历史留档不作为实现依据。与 §3.14（self-echo-loop 服务端回声窗）不冲突——设备播报期不上行后回声窗自然无输入，机制保留。
- **机制细化（编码期 2026-11-28 补，AC 零变更）**：① wake 启停钩子——`App` 暴露 public `SetPlaybackWakeDetection(bool)`（内部复用 `SyncDetection`），`XiaozhiApp` 在 `playing_` 边沿（OutputTask 实际出声置 true、tts stop/静默去抖置 false）经 `main_app_` 调用；播报期开板级 wake、其余会话子态关。② mic 单消费者交接——播报期 `AudioInputTask` 完全不 Read（抑制分支仅 `vTaskDelay` 不调 `codec_->Read`），mic 由 `MoeWakeDevice::RunCapture` 独占；tts stop 恢复 Read 后走既有 `input_flush_` 排残留。③ 会话内重入——`EmitWakeRequest` 在 `InSession()`（主轴 kAiChatting 或 `xiaozhi_app_.running()`）时直接调 `xiaozhi_app_.StartChat(display)`（其 `is_wake && running_` 分支已实现 abort + 反馈 + 上报，REQ-13/AC-13），不依赖主轴态迁移；非会话态仍走状态机。④ 交接时序：tts start → playing_ 真出声 → 停上行 Read + 开 wake；wake 命中 → StartChat(abort) → playing_=false → 关 wake + 恢复上行 Read + flush。机制缺口与规范回流建议见 `../../feedback/20261128-design-secondary-state-mechanism.md`。
- D-CHA-19 状态 `frozen` · 方向 需求→设计 · 变更项：新增 §3.16（撤销全双工播报期上行、板级裸麦唤醒打断、思考期上行保留、服务端零改动） · 原因：用户 2026-11-28 澄清真实口径 · 关联 AC-100~104、AC-170~174 · batchId `20261128_speaking-half-duplex-wake-01` · 2026-11-28 用户「确认」＝CHK-8~11 / DEC-4 全取 A，已定稿冻结。

## 3.17 TTS 按语言自动路由（方案之纲，20261128_tts-language-route）

- **基线符合性**：通过——服务端子工程既有 `AGENTS.md` 约束（配置驱动、Provider 可插拔、异步优先）全部满足；未引入数据库表（workspace 规则：自建表才走 `sql/migrations`，本需求零表）、未调用 vp-config（无实体/视图/字典/菜单变更）、未新增第三方依赖（复用既有 `create_instance` 与既有 provider）。
- **总体取向（结论 + 理由）**：在**会话初始化**这一既有 TTS 装配点，插入一层「按会话语言选 TTS 配置名」的纯映射，再把选出的配置名交给既有 `initialize_tts` 装配流水线。理由：① LLM 输出语言链路（F-24 的 `client_language` → prompt）已是会话级确定性输入，复用它做路由避免引入第二份语言真源；② 角色音色映射（F-20）在选中的 TTS 配置内照常叠加，顺序为「语言选 provider → 角色映射覆盖 voice」，两者正交；③ 会话级选一次而非逐句检测，避免中英混说时音色频繁跳变；④ 映射未命中/配置失效一律回落既有 `selected_module.TTS`，中文路径行为逐字节不变。
- **数据流主干**：设备 hello 帧 `language`（F-24 已上报）→ 会话对象持有 `client_language` → 连接初始化时读取语言路由配置段 → 查 `routes[language]` 得 TTS 配置名 → 若缺失/失效则用 `default` 回落到既有配置 → 既有 `initialize_tts(config)` 按配置名实例化 provider → 角色 VOICE_MAP 在该 provider 内覆盖 voice（既有链路零改）→ 播报使用该实例至连接结束。
- **失败传播**：路由配置缺段/关闭 → 直接走既有路径（零判断开销）；映射名不存在 → 回落默认 + warning 日志；provider 实例化异常 → 既有初始化异常处理路径兜底，不使会话建立失败（AC-179）。
- **跨子工程协作**：仅 `xiaozhi-esp32-server` 改动——配置段新增（模板 `config.yaml` 与运行配置 `data/.config.yaml`）、TTS 装配点按语言选配置名、对应 pytest；设备固件 `xiaozhi-esp32-embedded2` 与移动端 `xiaozhi-esp32-mobile` 零改动（协议帧零变更、语言上报字段复用 F-24 既有能力）。
- **技术上下文**：Python 3.10 / asyncio；无新存储（路由配置为内存态启动期读取的本地 yaml 段）；无新依赖；性能目标＝会话初始化额外一次字典查表（可忽略）；规模＝配置段 + 装配点 + 单测，三处。
- **Project Structure（本需求落点）**：
  ```
  xiaozhi-esp32-server/
  ├── config.yaml                         # 新增 tts_language_route 配置模板段（DEFAULT 关闭）
  ├── data/.config.yaml                   # 运行配置：启用段落 + en→本地 Kokoro 英文配置映射
  ├── core/connection.py                  # 会话初始化：按 client_language 查路由 → 选 TTS 配置名（装配点唯一）
  ├── core/utils/modules_initialize.py    # initialize_tts 既有入口不改签名，接收已选定的配置名
  └── tests/                              # 新增语言路由单测（AC-176~181 带号）
  ```
- **复杂度/自研举证**：本需求为既有可插拔 provider 机制上的一层配置映射，无新基础设施、无自研组件；英文 provider 由 DEC-8（用户 2026-11-28 纠偏后定稿）取**本地 Kokoro v1.0 多语言**（`sherpa_onnx` provider 的 kokoro 分支，权重 `models/kokoro-multi-lang-v1_0/` 已在仓库），零新增下载、零密钥、零 provider 代码改动、无新依赖。
- **英文音色选型依据（DEC-8 终稿）**：现有默认 `KokoroMisakiTTS` 为 v1.1-zh 中文前端，英文靠 espeak IPA 塞进中文 171 音素表（表外音素替换/丢弃）——正是用户报「英文不标准」的根因，不作英文路由目标。改用仓库内 `models/kokoro-multi-lang-v1_0/`（含 `lexicon-us-en.txt` + `espeak-ng-data`，原生英文音色），经既有 `sherpa_onnx` provider 的 `model_type: kokoro` 分支配置级加载；`voice` 为英文音色 sid，实现期从 `voices.bin` 确认具体 sid 并实测 RTF。已知风险：310 MB ONNX CPU 冷加载（连接初始化期，需实测）；sid 无文本映射表需实听确认——这两项在 ③ IMPLEMENT 的 AC-180 实跑中收口，不阻断 SPEC 冻结。
- D-CHA-20 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.17（会话级语言→TTS 配置路由、失败回落、角色音色叠加顺序、端侧零改动） · 原因：用户实测英文 TTS 发音不标准，根因为输出语言与 TTS 音色解耦，用户拍板方案 B · 关联 AC-176~181 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-27（F-CHA-11）。
- D-CHA-21 状态 `pending-impl-sync` · 方向 澄清/决策回写→设计（7b 裁定回流轮） · 变更项：DEC-7 定稿「会话初始化选一次 TTS 实例（会话级）」、DEC-8 定稿「英文 provider 取 Qwen3TTS（复用既有百炼凭证、英文 voice Katerina/Jennifer）」、CHK-12 定稿「映射开放字典、本期只认 zh/en 未来配置增项零改码」——§3.17 草稿正文已按此口径落定，无需改写；DEC-6 独立配置段、CHK-13 warning 日志、CHK-14 SKIPPED(env) 分别回写 data-model §8 / server-api §1.17 / integration-test IT-26 · 原因：用户 2026-11-28「确认」＝全部按推荐 · 关联 AC-176、AC-177、AC-178、AC-180 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-12 · **其中 DEC-8「Qwen3TTS」与 CHK-14「SKIPPED(env)」已被用户纠偏推翻，见 D-CHA-22**。
- D-CHA-22 状态 `pending-impl-sync` · 方向 用户纠偏（DEC-8 推翻重裁）→设计 · 变更项：DEC-8 由「Qwen3TTS 云端」**推翻**为「本地 Kokoro v1.0 多语言 + sherpa_onnx provider（仓库内权重、零下载、零密钥）」；§3.17 复杂度举证与 Project Structure 注释改写、新增英文音色选型依据段；连带 CHK-14 的 `SKIPPED(env)` 口径作废——本地模型不依赖凭证，AC-180 改为本地真实合成断言（见 spec F-CHA-14 / integration-test TC-CHA-17） · 原因：用户 2026-11-28 纠偏「不使用 qwen3tts，使用本地模型」并拍板候选 A · 关联 AC-180、AC-177 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-14。

## 3.18 流式单模型 ASR 话轮结束判定（方案之纲，20261129_single-asr-turn-end）

- **基线符合性**：通过——服务端 `AGENTS.md` 的 Provider 可插拔（`create_instance` 动态装配）、异步优先（识别不阻塞事件循环）均满足；不新增数据库表（workspace 规则：自建表才走 `sql/migrations`，本需求零表）、不调 vp-config、不引入 pip 第三方依赖（复用既有 `sherpa_onnx` 1.12.29 的 `OnlineRecognizer`）；模型权离线分发至 `models/`，不入库；运行期零联网、零云端调用。
- **总体取向（结论 + 理由）**：把话轮判停从「两段识别」收敛为「**ASR 输出文本 → EOU 判停 → 说完直送大模型**」统一链路，**适用面限定为具备流式文本输出能力（`current_text()`）的 ASR provider**（本地流式 `sherpa_streaming`、云端流式 ASR）：逐帧 state 增量产出累计文本交 EOU 判停，判定说完后把**同一份文本**直接送既有 `startToChat` 入口，不再发起第二次识别。本地流式 provider 不做全量重识别（用户明确「能不能用流式这样就不用每次都全量」）。**不具备流式文本输出能力的 provider（本地离线 `sherpa_onnx_local`、`qwen3_asr_flash` 等一次性整段识别）不接 EOU，退化到既有固定静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat`（2026-11-29 用户裁定「1+2，不支持流式的退化到通过停顿阈值上传就行」，AC-189）**——装配门禁以 `current_text()` 存在性为唯一判据，杜绝调用 provider 上不存在的 `recognize()`。理由：① 链路对流式 provider 形态解耦、判停逻辑单点收敛；② 本地流式增量复用消除全量重识别；③ 判停后零二次识别延迟最低；④ 非流式 provider 保持其既有识别时机与语义，零行为退化、零虚假降级。
- **provider 覆盖矩阵（DEC-1/DEC-2 裁定 + 2026-11-29 纠偏）**：① **原 provider 保留**——既有 `sherpa_onnx_local`（离线/FireRedASR）、`qwen3_asr_flash` 等配置段与装配不删改；其中**非流式者退化为既有停顿阈值上传**（AC-189），不接 EOU、不装配文本源；② **本地流式新增**——`sherpa_streaming` 为新 provider（`OnlineRecognizer.from_transducer` + `OnlineStream`），模型 `sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30`；③ **云端流式 ASR 纳入**——具备流式文本输出能力者按与本地同样的「输出文本 → EOU → 直送」链路处理，不另起服务端断句路径；无流式文本输出的云端 provider 按①退化；④ **云端 S2S（语音到语音直连）本期排除**——保持既有链路不动、不接 EOU（DEC-2）。
- **模型选型（用户确认）**：`sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30`（中文、Zipformer **transducer**、int8、sherpa-onnx 官方在线模型），SDK 走 `OnlineRecognizer.from_transducer` + `OnlineStream`，逐帧 `accept_waveform` + `decode_stream`；备选 `sherpa-onnx-streaming-zipformer-ctc-zh-int8-2025-06-30`（CTC 分支）。模型不入库、离线分发到 `models/`。
- **数据流主干**：上行帧（既有 `conn.asr_audio` 逐帧路径）→ 每帧喂入本话轮的 `OnlineStream`（`accept_waveform`）→ `decode_stream` 取当前累计文本（流式 state 常驻，跨帧不重置）→ 累计文本 → `TurnTakingArbiter` 调 EOU `predict(text)` 判停 → 未说完/撤回窗内有声帧则撤销本次判定结论、**继续逐帧喂入同一 stream**（state 与已喂音频不丢弃、不重识别）→ 说完且撤回窗（`commit_delay_ms`）无新帧 → 把当前累计文本交 `startToChat`（**跳过二次识别**）→ 意图 → 大模型；说完提交后 reset stream 开新话轮。
- **与既有判停的差异（关键改写点）**：① `incremental_asr`（本地 SenseVoice 节流重跑 + `stable_prefix_lock`）及其调用**删除**（用户 CHK-3 裁定=删除）；② 判停决策的 `middle_text` 语义改为「当前流式累计文本」，`final_text` 引用同一份文本而非二次识别结果；③ 提交路径从「先判停再识别」改为「随帧识别、判停即直送」；④ 音频不再靠每轮全量缓冲重跑，改由 `OnlineStream` state 承载增量上下文。
- **失败传播**：EOU 加载/推理异常 → 回退既有固定静音阈值判停（AC-92）；流式 ASR 初始化/推理异常、判停时文本为空 → 不送空文本、走既有识别失败路径并留可观测日志（AC-186）；撤回窗内新帧 → 撤销本次判定结论、继续喂帧，不进对话（AC-185）。**非流式 provider 装配门禁**：`current_text()` 缺席即不装配 `TurnTakingArbiter`、其音频帧不经 EOU，直接走既有 VAD 静音阈值提交；该路径属正常退化、不打 `EOU_FALLBACK` 告警（AC-189，2026-11-29 纠偏）。
- **判停文本源判据（2026-11-29 纠偏）**：`TurnTakingArbiter` 的 `recognizer` 必须是具备 `current_text()` 的 ASR provider；`_evaluate` 只走 `current_text()` 单通道，删除历史 `recognize([])` 兼容分支（该分支对只有 `speech_to_text` 的非流式 provider 必然抛 `AttributeError`，实测 qwen3_asr_flash 触发）。判据＝接口存在性，provider 形态（本地/云端）不作为装配条件。
- **延迟口径**：AC-91 维持「判定说完 ≤1.5 秒送大模型」；识别随帧增量完成，判停后只剩直送；判停及时性由 `silence_to_evaluate_ms` / `recheck_interval_ms` / `commit_delay_ms` 控制——用户 CHK-4 裁定「可适当优化这些参数」，具体值在 ③ IMPLEMENT 以实测收敛，SPEC 不锁死。
- **跨子工程协作**：仅 `xiaozhi-esp32-server` 改动——新增流式 ASR provider、判停仲裁器输入改流式累计文本、提交路径直送、对应 pytest；设备固件 `xiaozhi-esp32-embedded2` 与移动端 `xiaozhi-esp32-mobile` 零改动（协议帧零变更、中间文本仍不下发设备）。
- **技术上下文**：Python 3.10 / asyncio；无新存储、无新 pip 依赖（复用 `sherpa_onnx`）；性能目标＝相对既有两段方案消除全量重识别与二次识别，单帧增量解码开销恒定。
- **Project Structure（本需求落点）**：
  ```
  xiaozhi-esp32-server/
  ├── core/providers/asr/sherpa_streaming.py  # 新增：本地流式 ASR provider（OnlineRecognizer.from_transducer，逐帧 feed/取累计文本）
  ├── core/providers/asr/{既有 provider}      # 保留：离线/云端流式 ASR 输出文本接入统一判停链路（DEC-1/DEC-2）
  ├── core/handle/turn_taking.py              # 判停仲裁：EOU 输入改 ASR 输出文本（provider 无关）、决策文字来源标识
  ├── core/handle/receiveAudioHandle.py       # 提交路径：判停通过直送 ASR 文本、跳过二次识别、reset stream
  ├── core/providers/eou/incremental_asr.py   # 删除（CHK-3）
  ├── config.yaml / data/.config.yaml         # ASR 增流式配置段 + 判停参数可优化（CHK-4）
  ├── models/                                 # 流式模型权重（离线分发，不入库）
  └── tests/                                  # 新增统一链路判停单测与 IT-27（AC-182~188 带号）
  ```
- **复杂度/自研举证**：新增一个基于既有 `sherpa_onnx` `OnlineRecognizer` 的流式 provider（复用 SDK 能力、非自研识别引擎），删去增量识别组件，判停与提交链路重接线；无第三方新依赖、无新基础设施。
- D-CHA-23 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §3.18（provider 无关统一链路「ASR 输出文本 → EOU 判停 → 直送大模型」；本地流式增量、原 provider 保留、云端流式纳入同链路、云端 S2S 排除；模型选型、失败传播、延迟口径、影响面收敛） · 原因：用户「不需要边说边出字…判断说完就把 ASR 内容发大模型」+「流式输出文本直接喂 EOU、说完直送，不要双模型」+ DEC-1「原 provider 保留但路径统一」+ DEC-2「云端流式 ASR 同链路、S2S 暂不处理」 · 关联 AC-89、AC-91、AC-94、AC-182~188 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-15。
- D-CHA-24 状态 `pending-impl-sync` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：CHK-1 定稿「判停当刻取最新累计文本、与 EOU 同源」与 CHK-2 定稿「判停用原始文本、送大模型走既有封装」均已在 §3.18 数据流主干落定无需改写；CHK-4 参数可优化口径已在延迟段落落定；契约冻结 · 原因：用户 2026-11-29「确认」＝剩余 CHK-1/CHK-2 按推荐，6 条全闭环 · 关联 AC-183、AC-94、AC-187、AC-188 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-16。
- D-CHA-25 状态 `pending-impl-sync` · 方向 用户纠偏回流→设计（20261129_nonstream-eou-fallback） · 变更项：§3.18 总取向/provider 覆盖矩阵收敛「统一链路」适用面为具备 `current_text()` 的流式 provider，非流式退化既有停顿阈值上传；新增「非流式 provider 装配门禁」与「判停文本源判据」（删 `recognize([])` 兼容分支） · 原因：qwen3_asr_flash 实测 `AttributeError: recognize` → EOU 降级 → 二次识别；用户裁定「1+2，不支持流式的退化到通过停顿阈值上传就行」 · 关联 AC-182、AC-189 · batchId `20261129_nonstream-eou-fallback-01` · 对端需求份回写：`spec.md` F-CHA-17。

## 3.19 唤醒回应分档（方案之纲，20261129_wake-response-policy）

- **基线符合性门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先 / 配置驱动 / Provider 可插拔 / DDL 前向-only）与宿主工程根 `AGENTS.md`；按 I-5，无「跨工程基线」小节时只核工程特有条款、不阻塞、不新建独立宪法文件。本需求不涉及任何实体/字段/视图/字典/菜单，工程规则禁用 vp-config 且所有表自建 → 设计前置查询护栏不触发、不调用 vp-config；不新增表、无 DDL 迁移链改动、不引入第三方依赖。
- **总体取向（结论 + 理由）**：把唤醒招呼从「一律调大模型」收敛为**按距上次成功交互间隔分两档**——非久别档（含播放中打断、频繁短间隔 wake、正常 wake）走服务端**实时 TTS 合成固定"我在"**、零大模型调用；久别档（≥ 4 小时或跨自然日）沿用大模型招呼并追加简短约束。理由：① 用户主诉播放中打断不该走大模型、正常 wake 回应太多；② "我在"须服务端实时生成（复用既有文本直播路径、非预生成 wav）；③ 分档阈值用常量承载、改档不改协议、固件零改动。原 F-13 冻结口径「一律大模型、不计算间隔（旧 DEC-2/CHK-6）」显式作废。
- **判定点与快照（DEC-1 采推荐）**：服务端在 `handleAbortMessage` 受理点、**清 `client_is_speaking` 之前**记录 `was_speaking` 快照挂到连接上下文；`listen.detect` 受理时读取该快照——播放中被唤醒打断时即使间隔已超阈值也强制走非久别档（实时"我在"）。理由：abort 先于 detect 到达、会清 speaking 标志，若不在 abort 点留快照就丢失"播放中被打断"事实。快照为连接内瞬时态、读取后即清、不落库、不进协议。
- **分档判据（DEC-2 / CHK-2 采推荐）**：间隔 = 服务端当前时刻 − `conn.last_interaction`（设备上报、服务端时钟为准）；≥ 4 小时或 `now.date() != last.date()` ⇒ 久别；否则非久别。首次 / 字段缺失 / 非整数 / 未来时刻（旧 `normalize_last_interaction` 返回 None）⇒ 非久别档。阈值以常量承载（可配），SPEC 不锁死具体键名。
- **"我在"实时合成路径（CHK-4 / DEC-2 采推荐）**：非久别档复用既有文本直播路径（`speak_txt` 语义：`store_tts_text → FIRST/ACTION → tts_one_sentence("我在") → LAST/ACTION`），服务端按当前会话 TTS provider 实时合成，不调用 wav 预生成缓存、不发新帧类型、不写对话历史；文本固定"我在"（本期不做多候选，保留扩展位）。播报结束复用 F-11 既有 `tts stop → listen start(auto)` 续听，用户可直接说话。
- **久别档路径（CHK-3 采推荐）**：沿用既有 `_build_wake_greeting` 上下文注入 + `startToChat` 大模型链路，注入文本追加"简短（一两句）"指引；时间戳原样注入、不换算间隔；预生成 wav 快速应答在本路径仍禁用；大模型对白恰一次。
- **失败传播**：TTS 合成异常时不使唤醒失败——记告警并回落既有 `tts stop`（静默），不调用大模型兜底（避免违背"非久别零 LLM"）；快照缺失（非播放中唤醒）按间隔正常分档。
- **跨子工程协作**：仅 `xiaozhi-esp32-server` 改动（`listenMessageHandler.py` 分档判定、`abortHandle.py` 快照、既有 `speak_txt`/TTS 路径复用、对应 pytest）；设备固件 `xiaozhi-esp32-embedded2`（abort/listen 帧格式与唤醒检测）与移动端 `xiaozhi-esp32-mobile` 零改动；协议帧零变更。
- **Project Structure（本需求落点）**：
  ```
  xiaozhi-esp32-server/
  ├── core/handle/abortHandle.py            # 清 client_is_speaking 前记录 was_speaking 快照
  ├── core/handle/textHandler/listenMessageHandler.py  # detect 受理读快照+按间隔分档；非久别→speak_txt("我在")，久别→_build_wake_greeting+startToChat
  ├── core/handle/intentHandler.py          # 复用既有 speak_txt（不改其既有协议）
  ├── config.yaml / data/.config.yaml       # 久别阈值常量（可选配置段）
  └── tests/test_wake_response_policy.py    # 本需求 AC-190~195 带号单测 + IP-28/IT-28
  ```
- **复杂度/自研举证**：纯服务端分支改造 + 既有路径复用，无新增 provider、无新基础设施、无第三方依赖；阈值常量化、零自研调度/缓存/时间库。
- D-CHA-26 状态 `pending-impl-sync` · 方向 需求→设计 同步 · 变更项：新增 §3.19（唤醒回应分档方案：abort 点 was_speaking 快照 + listen.detect 分档、非久别实时 TTS"我在"零 LLM、久别大模型简短约束、失败传播、仅 server 改动） · 原因：用户两轮需求反转 F-13「一律大模型」冻结口径；CHK-1~4/DEC-1~2 按「确认」全取推荐 · 关联 AC-64、AC-65、AC-66、AC-190、AC-191、AC-192、AC-193、AC-194、AC-195 · batchId `20261129_wake-response-policy-01` · 对端需求份回写：`spec.md` F-CHA-18。
- D-CHA-27 状态 `done` · 方向 实现暴露缺陷修复→设计（§3.18 增量，纯 Bug 修复豁免不改 AC） · 变更项：§3.18 本地流式 provider 输入前置**慢速 AGC 归一**——`sherpa_streaming.feed_frame` 喂模型前做只放大不衰减的自动增益（目标 rms 2000、增益上限 200、快攻慢放、底噪门限 50 以下不推增益、`agc_enabled` 可关、话轮 reset 复位），并给 stream 操作统一互斥锁（feed 在事件循环线程、current_text 在 EOU 判停线程并发，OnlineStream 非 C++ 线程安全） · 原因：真机复盘——设备低增益上行整句 rms≈40~300，Silero VAD 对弱音鲁棒照常触发，但流式 zipformer transducer 对增益敏感整句吐空文本，EOU 判停全程 `eou_no_text_fallback` 空提交丢弃（用户实测「说话没反应」）；离线实验（真实模型+真实语音）证实 -20dB/-30dB 衰减复现、经 AGC 后识别文本与原音量一致 · 关联 AC-182、AC-184 · batchId `20261129_stream-asr-agc-01` · 对端需求份回写：无（AC 口径不变，纯实现层归一，回链本条）。

## 3.20 离线唤起本地播报与定时回钟表（方案之纲，20261130_offline-wake-prompt）

- **基线门禁（本轮核对）**：已读 `xiaozhi-esp32-embedded2/AGENTS.md` 与宿主工程根 `AGENTS.md`；按 I-5，无「跨工程基线」小节时只核工程特有条款、不阻塞、不新建独立宪法文件。工程规则禁用 vp-config、所有表自建 → 本需求不涉及实体/视图/字典/菜单、零 DDL、零 vp-config、零运行时第三方依赖。

- **总体取向（结论 + 理由）**：只改 `StartChat` 的 `kCloudDown && !OpenSession() && is_wake` 失效分支（`xiaozhi_app.cc:918-928` 现状）——把 `PlayPrompt(kNetworkUnavailable)` 从日志端口升级为**本地预置 Opus 播报**，播完装载独立 10s 一次性定时器，到点 `StopChat()` + 投 `kAppEventBase::kXiaozhiIdleTimeout` 复用既有回钟表链路。理由：① 状态机 `kAiChatting + kXiaozhiIdleTimeout → kClock`（`app_state_machine.cc:137-142`）、AppManager `Resume(clock)`、钟表呈现全部现成、零改动；② 独立定时器与既有两档会话空闲计时（`idle_two_stage_gate`）解耦，离线分支本就不装载 idle timer，避免污染在线语义；③ 10s 从播报结束起算，避免播报时长挤占回退窗口。

- **音频资产（构建期离线预生成，运行时零联网）**：中文语音「网络不可用，请稍后再试」由 `edge-tts`（zh-CN-XiaoxiaoNeural，构建机 CLI 7.4.1，一次性离线生成）产出 mp3 → `ffmpeg` 转 **24kbps** / 16kHz / mono / 60ms 帧的 `.ogg`（保留 Ogg 容器与 `OpusHead.pre_skip`，裁剪尾部 DTX 静音帧使收尾 ≤100ms，约 6.8KB）→ 落 `main/assets/xiaozhi/network_unavailable.ogg`，随 `assets.bin` 烤进 littlefs 分区，设备端路径 `/assets/xiaozhi/network_unavailable.ogg`。**DEC-9→20261201 变更**：初稿裸 PCM 90KB → DEC-9 裸 Opus 帧 4.6KB → 本轮用户反馈"拖音、不清晰"后改为 assets ogg 文件（可独立替换、无需重编 C 源码、码率 16→24kbps）；运行时解码复用组件自带 `esp_opus_decoder` / OGG simple decoder（`CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT=y` 三块板均已开），零新增第三方运行时依赖。设备运行时不联网、不解密。
- **预读与解码路径（20261201）**：播报触发时在**片内栈上下文**用 `Storage::file().Open(path,"rb")` + `Read()` 把整段 ogg（<8KB）预读入 `std::vector`/静态缓冲（现成范例 `sleep_dial.cc:101-136`），再交 PSRAM 栈的独立播报任务做纯内存 Ogg 解析 + Opus 解码。**禁止在 PSRAM 栈任务内直接读 flash/NVS**（`esp_task_stack_is_sane_cache_disabled()` 断言复位；`xiaozhi_app.cc:360-363/1562-1566` 历史红线）。解码得 16kHz PCM 后沿用既有 `EnsureCodec()` → `StartOutput()`（幂等）→ `framework::DeliverPcm()` 背压循环（**不得加 60ms pacing**，20261130 卡顿教训）→ `StopOutput()`；Ogg 容器解析优先用组件自带 `esp_audio_simple_dec`（`raw.consumed` 分块喂入），避免自写跨页 lacing 重组。`pre_skip` 若在 simple decoder 内部未跳过，则在首帧解码输出上丢弃对应样本（16kHz 域 = `pre_skip ÷ 3`）。

- **播放与互斥**：`PlayPrompt()` 按 `PromptId` 查表，`kNetworkUnavailable` 走本地播放 helper；helper 在**独立充裕栈播放任务**内（解码栈开销大，禁止在 WS 回调/事件任务解码——`xiaozhi_app.cc:1521-1523` 历史 panic 教训）用独立 `esp_opus_decoder` 实例逐帧 `esp_opus_dec_decode()` 解成 16kHz PCM → `EnsureCodec()` → `codec->StartOutput()`（幂等）→ `framework::DeliverPcm()` 分块投递 → 播完 `StopOutput()` 并关闭解码器；播放期间置本地播报占用标志，与服务端下行 TTS 的 `OnTtsMessage` 播放互斥（同一时刻 codec 输出只归一路，且不共用会话解码器实例/解码任务），播报结束回调内装载 10s 定时器。其余 `PromptId` 维持日志实现（本期不做，留升级条件）。

- **计时与到点动作**：独立 `esp_timer`（一次性，10s 固件常量、不走 OTA），播报结束回调内启动；到点回调先 `StopChat()` 再投 `kXiaozhiIdleTimeout`。播报期间用户再次唤醒 / 主动 exit（say/abort）→ 停播 + `esp_timer_stop()` 取消；资源不可读 / 播放失败 → 降级日志 + `ShowEmote("WRONGED")` 表情，定时器仍按 10s 装载（保证一定回钟表）。

- **解码器生命周期互斥（20261201_opus-dec-lifecycle 增量，bugfix；用户裁定方案 X）**：真机日志 `ESP_OPUS_DEC: Invalid parameter, handle(0)` 复盘出两处并发缺陷，修复口径：
  1. **离线提示任务重启竞态**：`StartOfflineHint()` 不得在旧播报任务未退出时复用成员 `offline_decoder_` / `offline_hint_cancel_`——启动新任务前置 cancel 并**有界等待 `offline_hint_exited_` 为 true**（超时未退出则跳过本轮播报、仅装载 10s 定时器降级，AC-197 降级支语义不变）；`offline_decoder_` 的 open/decode/close 收敛在播报任务栈内完成（成员仅作收尾对账与空判），杜绝跨任务 close 置空与 decode 并行的 `handle(0)`。
  2. **会话解码器 TOCTOU**：`opus_decoder_` 的 `ReopenDecoder()` / `OpenAudioCodec()` 关闭-重建动作与 `DecodePacketToPlayback` 的空指针检查 + `esp_opus_dec_decode` 调用收敛到**同一专用互斥**（不复用 `playback_mutex_`——其语义是播放队列，混用会造成队列长持锁；新增轻量专用互斥）——检查与调用在锁内一次性完成，`EnsureAudioReady()` 的触发判定仍在两音频任务各自循环内，但 open/close 动作必须持锁。
  **不可动契约**：解码统一在充裕栈任务内（PSRAM 栈纪律）、下行回调只入队不解码（历史 panic 教训）、codec 输出互斥门控（AC-199）语义不变。

- **不可动契约**：协议帧格式零变更、C 轴三态语义零变更、`idle_two_stage_gate` 两档计时零变更、状态机迁移表零变更（复用既有 `kXiaozhiIdleTimeout` case）、server/mobile 子工程零改动。

- **Project Structure（本需求落点）**：
  ```
  xiaozhi-esp32-embedded2/
  ├── main/assets/xiaozhi/
  │   └── network_unavailable.ogg            # 新增：24kbps/16kHz/mono/60ms 提示音（可独立替换）
  ├── main/xiaozhi/
  │   ├── include/xiaozhi_app.h              # PromptId 端口说明升级（本地播报）
  │   ├── include/offline_prompt_asset.h     # 新增：ogg 路径常量 + 预读/解码 helper 声明
  │   ├── xiaozhi_app.cc                     # PlayPrompt 本地分支 + 片内栈预读 + 播报结束装定时器 + 互斥/取消
  │   └── offline_prompt_asset.cc            # 新增：预读/解析/解码 helper（替代原裸帧常量数组）
  ├── xiaozhi-esp32-scripts/make_clock_assets/  # make_offline_prompt.py 增量：直接输出 ogg（24kbps、裁尾 DTX、pre-skip 元数据）
  ├── main/CMakeLists.txt                   # 移除 network_unavailable_prompt.cc，纳入 offline_prompt_asset.cc
  └── test/xiaozhi/                          # host 纯逻辑用例（AC-197/199/201）
  ```

- **复杂度/自研举证**：复用既有 `esp_opus_decoder` 与 `esp_timer`，无新增基础设施、无第三方运行时依赖、无自研调度；音频生成为构建期一次性 CLI 动作（`edge-tts` + `ffmpeg`，均环境已有 / 升级可得），裸帧提取与 bin2c 为构建期脚本，不属于设备运行时依赖，按 I-8.2 不构成第三方引入决策。

- D-CHA-28 状态 `pending-impl-sync` · 方向 需求→设计 同步 · 变更项：新增 §3.20（离线唤起本地 Opus 播报 + 播报结束起算 10s 独立定时器 + 复用 kXiaozhiIdleTimeout 回钟表 + 播报/TTS 互斥与打断取消 + 构建期音频资产） · 原因：用户「提示完 10s 回钟表」+ 拍板 B 本地语音 + 10s 播报后起算 · 关联 AC-196、AC-197、AC-198、AC-199、AC-200 · batchId `20261130_offline-wake-prompt-01` · 对端需求份回写：`spec.md` F-CHA-19。
- D-CHA-29 状态 `pending-impl-sync` · 方向 用户纠偏→设计（DEC-9 推翻重裁） · 变更项：§3.20 音频资产由裸 PCM 90KB 改为 **Opus 裸帧约 4.6KB**（mp3→ffmpeg 转 Opus 16kbps/60ms→剥 ogg 提裸帧→bin2c 常量），播放链路增加独立解码器实例与充裕栈播放任务（不与会话解码共用，规避 `esp_opus_dec_decode` 栈溢出历史 panic），AC-196 体积/解码口径同步改写；其余 AC 口径不变 · 原因：用户纠偏「90KB 声音太大了，不是 ogg 么，怎么是 mp3」→ 裁定改 Opus 方案 · 关联 AC-196 · batchId `20261130_offline-wake-prompt-01` · 对端需求份回写：`spec.md` F-CHA-20、`embedded2-api.md` API-CHA-16、`integration-test.md` TC-CHA-23、`quickstart.md` QS-CHA-03。
- D-CHA-30 状态 `pending-impl-sync` · 方向 用户纠偏→设计 · 变更项：§3.20 音频资产由**内嵌 Opus 裸帧 4.6KB** 改为 **assets 分区 `.ogg` 文件 24kbps/16kHz/mono/60ms（约 6.8KB）**、新增片内栈预读 + 内存解码路径（禁 PSRAM 栈读 flash）、Ogg 容器解析优先复用组件自带 OGG simple decoder、pre-skip 处理与尾部 DTX 裁剪、Project Structure 换为新 helper 文件（移除裸帧常量数组）；F-28 触发/计时/互斥/降级口径零改，新增 F-29/AC-201 · 原因：用户真机反馈「拖音、不清晰」+ 拍板「放到 assets 作为 ogg 文件」 · 关联 AC-196、AC-201 · batchId `20261201_offline-prompt-asset-ogg-01` · 对端回写：`spec.md` F-CHA-21、`xiaozhi-esp32-embedded2-api.md` API-CHA-17、`integration-test.md` TC-CHA-24、`quickstart.md` QS-CHA-04。
- 归因：本条属用户对已交付特性的机制与质量纠正（非规范漏洞、非纯实现偏差），按 I-4.6 不登记 feedback，按 I-4.4.1 在此留归因。
- 裁定状态（2026-12-01 用户「全部按推荐」）：CHK-18＝是（ogg 读取/解析/解码失败沿用 F-28 降级支、定时器仍 10s 装载，见 §3.20 计时与到点动作段）；DEC-11＝A（Ogg 容器解析复用组件自带 `esp_audio_simple_dec`，见 §3.20 预读与解码路径段）；DEC-12＝A（片内栈预读在 `StartOfflineHint()` 事件任务调用点、PSRAM 栈播报任务纯内存解码，同上段）；三条结论已回流设计份核验到位。待 7c 二次确认后冻结批次。

- D-CHA-31 状态 `done` · 方向 实现暴露缺陷→设计（bugfix 边界补全，AC 口径零变更、追加 AC-202） · 变更项：§3.20 新增「解码器生命周期互斥」段——① `StartOfflineHint()` 启动新播报任务前有界等待 `offline_hint_exited_`、超时仅装定时器降级；`offline_decoder_` open/decode/close 收敛播报任务栈内；② 会话解码器 `ReopenDecoder`/`OpenAudioCodec` 的 close-重建与 `DecodePacketToPlayback` 检查+decode 收敛同一专用互斥（不复用 `playback_mutex_`） · 原因：真机日志 `ESP_OPUS_DEC: Invalid parameter, handle(0)` 两帧连续，定位任务重启竞态 + TOCTOU；用户裁定方案 X（备选 Y 引用计数封装覆盖 4 调用点过度设计、Z 仅加空判竞态仍在，均不采纳） · 关联 AC-199、AC-202 · batchId `20261201_opus-dec-lifecycle-01` · 对端需求份回写：`spec.md` F-CHA-22、`xiaozhi-esp32-embedded2-api.md` API-CHA-18、`integration-test.md` TC-CHA-25。
- 归因：属纯 Bug 修复暴露的既有 AC 未显式约束的并发边界（I-8.1 须回五件套追加 AC），非规范漏洞；按 I-4.6 不登记 feedback，按 I-4.4.1 在此留归因。
- 裁定状态（2026-12-01 用户「A + 推荐X，按此执行」）：DEC-13＝X 已回流 §3.20 解码器生命周期互斥段并核验到位。

## 3.21 会话上行关闭 AEC/NS（方案之纲，20261203_disable-aec）

- **基线门禁（本轮核对）**：已读 `xiaozhi-esp32-embedded2/AGENTS.md` 与宿主工程根 `AGENTS.md`；无「跨工程基线」小节，只核工程特有条款，不阻塞、不新建独立宪法文件。本需求不涉及实体/字段/视图/字典/菜单、零 DDL、零 vp-config、零运行时第三方依赖。
- **总体取向（结论 + 理由）**：`AfeAudioEngine::Init`（`main/audio/afe_audio_engine.cc`）装配段把 AEC 与 NS 以**关闭常量**承载——`kAecEnabled=false`、`kNsEnabled=false`，`cfg->aec_init = kAecEnabled && has_reference`（恒 false）、`cfg->ns_init = kNsEnabled`（恒 false），不再随 `has_reference` 开启；vadnet（VAD）、60ms 组帧、feed/fetch 任务链全部保留。理由：① 真机诊断实证非线性压制削近端弱音节（"请关机"→"关"，mic 峰值 19456 → AFE 输出 1200~3000 的历史同源证据）；② moe 板软件参考时延校准 64/80ms 跳变、对齐不稳，AEC 有效性前提不成立；③ 老固件探索实证其运行期上行期 `disable_aec` + `ns_init=false` 直通不丢字；④ 20261128 半双工回退后聆听期无回声可消，AEC 只剩副作用。
- **改动面（最小化）**：仅 `afe_audio_engine.cc` 装配段两处布尔 + 常量定义与中文注释（记录裁定与老固件对齐依据）；`agc_init` 维持 false 不动；`AEC_MODE_FD_LOW_COST` 等死代码随 aec_init=false 不再生效（保留代码结构便于回退，仅布尔翻转即恢复）。
- **零改动声明**：参考通道软件回环（Write 存环 + Read 取延迟样本 + `CalibrateRefDelay` 时延校准）、`LastEchoCorrPeak()` 互相关诊断（AC-165 信号，后续 wake 回声防御复用）、wake 裸麦通路（`moe_wake.cc` 降混取 ch0）、播报期增益降档（`mic_gain_gate` AC-26）、喇叭播放路径（`codec Write` → ES8311 → PA）、服务端/移动端/协议帧——全部零改动。QEMU 板 AFE 装配同参数（其无回声场景，行为不变）。
- **行为影响评估**：播报期回声不再被 AFE 消除——但播报期上行已暂停（AC-170/172 半双工），服务端不受影响；music 播放态 AFE 打断通路在回声下误触发风险回归（真机注意项，本期登记不处理——music 态 AFE wakenet 通路的回声防御属后续独立需求）。
- **Project Structure（本需求落点）**：
  ```
  xiaozhi-esp32-embedded2/
  ├── main/audio/afe_audio_engine.cc   # Init 装配段：kAecEnabled/kNsEnabled 常量 + 布尔接线 + 裁定注释
  └── test/audio/                      # host 纯逻辑用例（AC-203 装配参数 / AC-204 零回归）
  ```
- **复杂度/自研举证**：纯配置布尔翻转，零新增机制、零第三方依赖、零自研；回退方式＝两常量翻回 true。
- D-CHA-32 状态 `done` · 方向 需求→设计 同步 · 变更项：新增 §3.21（AFE 装配 AEC/NS 关闭常量方案：改动面、零改动声明、行为影响评估） · 原因：用户裁定「彻底关掉 AEC」+「含 NS 一并关闭」（老固件直通实证对齐） · 关联 AC-203、AC-204 · batchId `20261203_disable-aec-01` · 对端需求份回写：`spec.md` F-CHA-23。

## 3.22 唤醒词文本识别匹配集合统一（方案之纲，20261203_wakeword-match-source）

> 编号顺延说明（2026-12-03 合并主干后）：本轮与并行需求 `20261203_disable-aec` 同日落盘、撞用 AC-203/204、D-CHA-32、§3.21 等编号；合并时主干需求保留原编号，本轮整体顺延为 AC-205/206、D-CHA-33、§3.22（需求份 F-CHA-24、集成点 IP-32/IT-32、TC-CHA-27 同步顺延）。

- **基线门禁（本轮核对）**：已读 `xiaozhi-esp32-server/AGENTS.md`（配置驱动 / 异步优先 / loguru 统一日志 / DDL 前向-only）与宿主工程根 `AGENTS.md`；按 I-5，无「跨工程基线」小节时只核工程特有条款、不阻塞。本需求零 DDL、零 vp-config、零第三方依赖、零协议帧变更。
- **总体取向（结论 + 理由）**：服务端唤醒词文本匹配集合改由**动态真源派生**——`core/wake_words.py` 模块级常量 `WAKE_WORD_TEXTS`（清单词文本集合），`listenMessageHandler`（detect 受理判定）与 `helloHandle`（唤醒词回复缓存判定）两处消费点统一替换；静态配置键 `wakeup_words`（config.yaml 模板与 `data/.config.yaml`）废止删除。理由：① 动态词表（wakenet.json）已是唯一真源，静态键是第二份会漂移的事实源（9 词仅 3 词重合）；② 集合派生零成本、词表演进重启生效口径与清单模块既有约定一致；③ 判定语义收敛——任何清单词文本命中即唤醒，未命中走对话，与 F-13 分档逻辑正交。
- **影响面收敛**：`core/wake_words.py`（新增 `WAKE_WORD_TEXTS`，纯派生、读既有模块级单例）、`core/handle/textHandler/listenMessageHandler.py`（`conn.config.get("wakeup_words") or []` 替换为派生集合）、`core/handle/helloHandle.py`（同口径替换）、`config.yaml` / `data/.config.yaml`（`wakeup_words` 段废止）、`tests/`（唤醒相关用例的词文本来源适配）；不改协议帧、不改 F-13 分档、不新增 provider/端点。
- **边界与兜底**：清单真源 `wakenet.json` 缺失/损坏时 `core/wake_words.py` 模块既有内置兜底清单生效 ⇒ 派生集合恒非空，原「键缺失回退空列表」防御分支随静态键废止一并移除；判定输入仍经 `remove_punctuation_and_length` 归一，口径不变。
- **设备端对端（跨组件，机制归 `specs/specs/wake/` F-7/AC-34）**：设备把服务端下发词文本（WS `wake_word` 帧 `text` / OTA `wake_word_text`）在**装载成功后**持久化 NVS；唤醒上报 `listen.detect.text` 一律携带当前装载模型的词文本（缺省回退默认词文本；原始词值仅经 `WakeWordDisplayText` 做日志展示）；等效输入源（按键/控制台 wake）同口径上报当前词文本。服务端匹配集合已含全部清单词文本 ⇒ 非 default 词端到端闭环。
- **不可动契约**：`listen.detect` / `listen start/stop` / `tts start/stop` / abort 帧格式零变更；F-13 分档判定（`was_speaking` 快照 / 间隔阈值 / 双路径互斥）零改动；`GET /xiaozhi/wake-words`、bind/update、OTA 三键、WS 热更新帧契约零改动。
- **复杂度/自研举证**：纯服务端判定来源替换 + 固件纯逻辑扩展，零新增第三方、零新基础设施、零 DDL。
- D-CHA-33 状态 `pending-impl-sync` · 方向 设计缺口回流→设计 · 变更项：新增 §3.22（匹配集合真源统一：`WAKE_WORD_TEXTS` 派生 + 两消费点替换 + 静态键废止 + 设备端上报文本持久化对端口径） · 原因：动态词表落地后服务端识别路径漏改、清单漂移致非默认词唤醒误进大模型；用户拍板口径 A + 固件段一并做 · 关联 AC-205、AC-206 · batchId `20261203_wakeword-match-source-01` · 对端需求份回写：`spec.md` F-23（F-CHA-24）。
