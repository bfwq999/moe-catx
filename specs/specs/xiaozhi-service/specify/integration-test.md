# 跨单元集成测试设计：xiaozhi-service（小智云端会话服务）

> **20261028_specs-rewrite 注记**：自 plan/unittest.md 改写为跨单元集成测试设计（IP-n/IT-n）；旧 TP-F1~F26 / TP-B1~B11 / TP-S1~S3 / TP-X1~X2 与 UT-1~UT-42 编号全保留，映射见文末。UT 用例清单不复制（单元测试从 AC 派生、以代码为准），UT 承载的跨单元断言要点已吸收进各 IP 小节。
> 宪法符合性：沿袭 design.md 门禁结论（通过）。

## 分工与边界

- **单元测试**：从 `./spec.md` 每条 AC 就地派生，测试名带 AC 号；静态/结构断言组（模块落位、报文构造、信封、状态机、绑定前置、转义、host 纯逻辑等，原 TP-F1~F16/F20/F24/F25、TP-B1~B5/B7/B8、TP-S1 大部）归此，判据命令唯一落点 `./quickstart.md`。
- **本份测什么**：跨单元耦合——hello 协商链路、收数分发与下行消费、三入口归一与运行态编排、会话主流程端到端（P-1）、音频双向通路端到端（P-2）、跨仓契约（server 侧）、语音活动双出口驱动。
- **不测什么**：业务可用性与界面操作（归 ⑧ 用户验收）；单单元内部分支（归 AC 派生单测）；交互时延（属服务端链路整体指标，不在本组件 AC——原补充维度）。
- **谁跑**：静态断言与 host 纯逻辑由 ③ IMPLEMENT / ④ CONVERGE 执行（命令见 `./quickstart.md`）；虚拟板/服务端集成项按环境条件执行，不满足记 `SKIPPED(env)`。
- **子工程分节**：xiaozhi-esp32-embedded2（IP-1~IP-5、IP-7、IP-8）；xiaozhi-esp32-server（IP-6；IP-8 跨子工程契约侧）；跨子工程契约（IP-6/IP-8 两侧各自落地，主责端以层级列为准）。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | transport 消息通道 ↔ 协议层 hello 协商 ↔ 会话状态机 | 连接就绪自动发起协商 → 解析回应 → 就绪/回落三态投递；协商超时（服务端不应答）⇒ 回落事件投递 | 已落地，静态断言承载（原 TP-F2/TP-B7） | IT-1（静态断言，quickstart 判据；运行级并入 IT-4） |
| IP-2 | 收数分发（二进制解封/握手回调消费/探活消化）↔ 按 type 订阅 ↔ tts/llm/emote/mcp 消费 | 收数四类覆盖 + 下行分类消费；报文纯逻辑模拟服务端驱动产出值断言 | 已落地：静态断言（原 TP-F6/TP-F16）+ host 纯逻辑（原 TP-F19） | IT-2 |
| IP-3 | wake/语音事件/REPL 三入口 ↔ 运行态状态机启停编排 ↔ OTA 超时与绑定前置 | 三入口归一进入会话态；进入/离开统一启停、wake 不直接拉起；超时值 OTA 获取 + 超时回退钟表态；未绑定不开会话/上报、绑定事实流（OTA 下发→缓存→同步事件→重判） | 已落地，静态断言承载（原 TP-F9/F10/F11/F13/F14、TP-S1） | IT-3（静态断言组） |
| IP-4 | 会话主流程端到端（wake→绑定→会话→监听→超时回退）↔ 服务端真实链路 | 虚拟板全链路时序（含首轮 wake 早于 OTA 响应⇒提示先绑定） | 已具备手段；运行级条件项（原 TP-F22/TP-B9，环境受限） | IT-4（虚拟板，`SKIPPED(env)` 不判 FAIL） |
| IP-5 | 上行音频封装（v2/v3/裸流）↔ OPUS 编解码双任务 ↔ 下行音频实际输出交付 | 真实 PCM 上行、TTS 下行可听、输出端样本交付计数、缺失告警不静默丢弃；未就绪/停止态上行安全失败 | 部分可跑（mock 下发真实 OPUS 帧 + 输出投递 host 单测 + 虚拟板集成断言已具备，原 TP-F23/F26/TP-B6）；**编解码双任务阻塞：T31~T35 未实现**（原 TP-F21） | IT-5 |
| IP-6 | 服务端情绪下发/payload 拍平/绑定字段 ↔ 设备侧解析（跨仓契约） | 情绪独立函数 + LLM 链路改经不回归；新格式合并、旧格式与非法输入不变；情绪名集两侧一致漂移即失败；OTA 绑定字段缺失⇒不动作；非法/畸形报文落既有失败分支 | 已落地（原 TP-F17/F18/B8/S2/S3，服务端 pytest + 静态） | IT-6 |
| IP-7 | 上行/下行语音活动双出口 ↔ 实际播出能量 ↔ 会话收尾补发停止 | 上行采集产出「用户在说话」、下行播出产出「正在出声」两出口可区分；播报消息分支内无呈现驱动调用点、播出侧能量判定点在位；静音/极短能量不产生事件、停止态与会话结束补发停止不悬挂 | 已落地：静态断言（原 TP-F24/F25）+ 虚拟板边界（原 TP-B11） | IT-7 |
| IP-8 | 每轮播报结束续听 ↔ 上行语音活动判定 ↔ 上行音频门控 ↔ 服务端 listen/VAD 链路（跨子工程） | 一轮 `tts stop` → 重发 `listen start` + 复位语音活动判定 + 恢复上行；本地语音结束不发 stop、不锁上行；服务端无播报时上行仍可送达；播报期间上行抑制不退化 | 本轮新增：host 轮次状态机 + 静态断言；运行级联调并入 IT-4 条件项 | IT-8 |
| IP-9 | 设备交互记忆（读旧值 / 成功返回后写新值 / 心情键）↔ 唤醒上报报文 ↔ 服务端受理时间戳（跨子工程） | 唤醒读旧 → `listen.detect` 带 `last_interaction` → 成功返回后才写新值；服务端校验挂上下文（不计算间隔）；网络不可达 / 未成功响应不写 | 本轮新增：host 纯逻辑时序 + 服务端 pytest；运行级联调归 IT-9 条件项 | IT-9 |
| IP-10 | 服务端时间戳上下文注入 ↔ 预生成快速应答禁用 ↔ 大模型对白链路 | 时间戳原样进动态上下文（不计算间隔）、唤醒招呼路径禁用 wav 快速应答、统一由大模型产出；旧设备不带字段以「无记录」上下文默认招呼 | 本轮新增：服务端 pytest（mock 连接与替身链路） | IT-10 |
| IP-11 | 系统提示词模板渲染 ↔ LLM 流式输出 ↔ TTS 播报分句 ↔ 情绪下发 ↔ 设备侧消费（跨子工程） | 提示词渲染产物契约（占位符/冲突指令/表情清单格式）；分句扫描与下发次数·次序·去抖；表情不进朗读文本；23 名映射与消息体形状不变 | 本轮新增：服务端 pytest（替身 LLM + 生产同源分句路径）；运行级设备联动为条件项 | IT-11 |
| IP-12 | 大模型增量文本 ↔ 连接层文本流分叉（增量直送 / 共享切句旁路）↔ 本地流式合成实现 ↔ 帧级下发 ↔ 设备播放门控 | 同一路增量文本双消费：合成路增量直送、表情/字幕路按句切分；本地流式引擎边合成边回帧、首帧早于整轮文本结束；打断取消会话且此后不再下发新帧；一轮结束尾帧完整；默认合成实现选择与设备侧协议零变更 | 本轮新增：服务端 pytest（本地引擎以 fixture 加载或本地模型 + 真实装配路径，不拉起外部服务、不真连云端、不产生费用）；运行级本地真模型联调为条件项 | IT-12 |
| IP-13 | 离线增量识别 ↔ EOU 语义判停 ↔ 可撤回提交窗 ↔ 送大模型入口（服务端内部链路） | 分段音频帧注入 → 中间文本产出且前缀稳定 → 静音触发 EOU 评估 → 撤回窗内新帧撤销、确认后整句一次提交送大模型 | 历史交付留档；20261129_single-asr-turn-end 改写后本点由 IP-27 取代（判停文字来源改为 ASR 识别文字），旧链路不再为现状 | IT-13（历史）/ IT-27（现状） |
| IP-14 | 表情呈现落点 ↔ 氛围灯仲裁器 ↔ WS2812 灯链（含无灯板降级） | 表情 id→RGB 映射（DEC-2 定稿）+ 仲裁器 DEC-5 / DEC-1-A 优先级 + 既有 `LampDevice::SetRgb` 通道 | 本轮新增：host 纯逻辑（映射）+ 静态断言（单写入点）+ 虚拟板边界（无灯板 `kNoLamp`） | IT-14 |
| IP-15 | 播放期全双工上行门控 ↔ AFE 软件消回声 ↔ barge-in abort ↔ 服务端即时中断 TTS（跨子工程） | AEC 可用门控（codec `input_reference`）+ 既有 `SendAbortSpeaking` / `handleAbortMessage` 通道 + 播放中收帧即 VAD | 本轮新增：host 纯逻辑（门控分支）+ 服务端 pytest（即时 abort）+ QEMU 边界（无 AEC 半双工回归） | IT-15 |
| IP-16 | 角色绑定数据 ↔ 分段提示词组装 ↔ TTS 音色解析 ↔ 会话装配（服务端内部链路） | 设备 `role_id` → 角色结构 → 角色段/固定段渲染（表情清单维持内联、F-14 契约零回归）+ provider 音色映射解析与回退 | 本轮新增：服务端 pytest（临时库 + 替身 provider + 渲染产物断言） | IT-16 |
| IP-17 | 移动端角色选择屏 ↔ 角色清单/绑定端点 ↔ 设备角色关联落库（跨子工程 HTTP） | 移动端经统一请求封装调 §1.10/§1.11（统一响应体 + JWT）；服务端校验归属与枚举、写 `role_id` | 本轮新增：服务端 pytest（端点契约）+ 移动端 jest（api 封装与屏编排，接口替身）；真机联调为条件项 | IT-17 |
| IP-18 | 设备端唤醒词下发与热更新装载链（OTA 三键 / WS 帧 ↔ 固件模型下载+sha256 校验+热装载切换 ↔ WakeNet 单检测器命中走既有唤醒链路） | 服务端固化清单 + manifest/文件端点 ↔ 固件 `WakeModelUpdate`（名称门控→在位判定→下载/校验→`SetWakeWordModel` 切换）+ wake 组件 `EspWakeWord::SetModel`（srmodel 单例 deinit→重扫）；失败回退默认词（你好小智）不崩 | 本轮改写（20261118_wakenet-switch，原 MultiNet 链废止）：server pytest + embedded2 host/qemu UT；esp-sr detect 运行级仍按 qemu F-CHA-06 条件项 | IT-18 |
| IP-27 | 流式 ASR 累计文本 ↔ EOU 语义判停 ↔ 撤回窗 ↔ 送大模型入口（服务端内部链路，单模型流式直送） | 音频帧逐帧喂流式 ASR（state 增量）→ 累计文本喂 EOU 判停 → 说完直送同一份文本（零二次识别、零全量重识别）；撤回窗内新帧撤销判定结论、续喂同一 stream；识别/EOU 失败走既有回退路径 | 本轮新增（20261129_single-asr-turn-end）：pytest（替身流式 ASR + 替身 EOU，不加载真实模型权重、不联网、不占默认端口） | IT-27 |
| IP-28 | abort 受理点 `was_speaking` 快照 ↔ `listen.detect` 分档判定 ↔ 实时 TTS"我在"/大模型招呼双路径 ↔ 播后续听（服务端内部链路 + 既有下行续听） | abort 清 speaking 前写快照 → detect 读快照 + 按上次交互间隔分档 → 非久别（含播放中打断）走实时"我在"（零 LLM/零 wav）、久别走大模型简短招呼 → `tts stop` 后既有 `listen start(auto)` 续听（F-11）；两路径调用和恒 1 | 本轮新增（20261129_wake-response-policy）：pytest（替身 LLM/TTS 合成队列，不联网、不起服务、不占 8000/8003/8013）；设备端/移动端零改动 | IT-28 |
| IP-29 | 离线唤起分支（C 轴 `kCloudDown`+`OpenSession()` 失败）↔ 本地 PCM 播报端口 ↔ 独立 10s 定时器 ↔ 既有 `kXiaozhiIdleTimeout` 回钟表链路（设备端内部链路） | 失效分支播本地预置语音（结束后装 10s 一次性定时器）→ 到点 `StopChat()`+投既有空闲超时事件 → 状态机 `kAiChatting→kClock`+AppManager `Resume(clock)`；播报与 TTS 互斥、打断/退出取消定时器 | 本轮新增（20261130_offline-wake-prompt）：host 纯逻辑（定时器装载口径/互斥门控）+ QEMU 离线场景运行级条件项（`SKIPPED(env)` 不判 FAIL）；server/mobile 零改动 | IT-29 |
| IP-30 | 离线提示任务重启 / 服务端 TTS 交错 ↔ OPUS 解码器生命周期（设备端内部链路，bugfix 回归锁） | 重复唤起：旧播报任务先确认退出（`offline_hint_exited_`）再拉新任务、`offline_decoder_` 不被跨任务 close 置空；会话解码器 `ReopenDecoder`/`OpenAudioCodec` 与 `DecodePacketToPlayback` decode 同一互斥串行；两场景日志零 `handle(0)` | 本轮新增（20261201_opus-dec-lifecycle）：host 纯逻辑（等待旧任务退出 + 锁内检查-调用原子性）+ QEMU 交错场景日志断言；server/mobile 零改动 | IT-30 |
| IP-31 | 会话上行 AFE 装配 ↔ AEC/NS 关闭 ↔ 上行直通（设备端内部链路） | `AfeAudioEngine::Init` 装配 `kAecEnabled=false`/`kNsEnabled=false` → `aec_init` 恒 false（不随 has_reference）+ `ns_init` 恒 false → 上行帧不经非线性压制；参考回环/校准/`LastEchoCorrPeak`/wake 通路/播报降档零改动 | 本轮新增（20261203_disable-aec）：host 纯逻辑（常量与接线断言）+ 真机弱音复测（人工，`SKIPPED(env)` 不判 FAIL）；server/mobile 零改动 | IT-31 |
| IP-32 | 设备唤醒上报文本 ↔ 服务端词文本匹配集合 ↔ 唤醒受理/普通对话分流（跨设备端与服务端） | 设备按当前装载模型上报词文本（wake 组件 AC-34：装载成功持久化 NVS、上报取持久化值）→ 服务端以 `core/wake_words.py`（wakenet.json 词表）派生集合匹配（AC-205）→ 命中走唤醒受理（不调大模型）、未命中走对话 | 本轮新增（20261203_wakeword-match-source；合并主干后由 IP-31 顺延）：server pytest（替身 LLM/TTS，不联网不占 8000/8003/8013）+ embedded2 host 纯逻辑（上报文本解析）；QEMU 端到端为运行级条件项 | IT-32 |

### IP-1 hello 协商与会话就绪 ｜ P1 ｜ 静态断言（已覆盖）
- 链路：消息通道连接就绪 → 协议层自动组包发起协商 → 解析回应 → 就绪/回落三态投递；协商超时 ⇒ 回落 ｜ [→ 20260922_xiaozhi-service / 20261020_transport hello 移交]
- 真实依赖：真实消息通道订阅流（hello 移交后通道层自动组包，本层不重复发起）
- 断言：① 协商链路连接就绪自动发起→解析回应→三态投递（原 UT-2/TP-F2）② 协商超时⇒回落事件投递（原 UT-37/TP-B7）——断言 2 条
- 为什么单元测试抓不到：通道层触发与本层解析/投递的接续跨两单元，静态断言只能证符号在位；运行级时序由 IT-4 全链路承载
- 装配同构声明：走生产通道订阅回调，不直调解析函数替代事件驱动

### IP-2 收数分发与下行消费 ｜ P1 ｜ host 纯逻辑 + 静态（已覆盖）
- 链路：通道收数 → 二进制解封/握手回调消费/探活消化/按 type 订阅分发 → tts 开关/llm 表情/emote 主动通道/mcp 透传 ｜ [→ 20260922_xiaozhi-service]
- 真实依赖：生产同源分发路径；模拟服务端驱动报文（不出桩替代解析）
- 断言：① 收数分发四类覆盖（原 UT-6/TP-F6）② 下行分类消费 tts/llm/emote/mcp（原 UT-15/TP-F16）③ 报文纯逻辑：模拟服务端驱动、产出值断言（协商三情形/上行字段/转义，原 UT-36/TP-F19）——断言 3 组
- 为什么单元测试抓不到：分发→订阅→消费的接续跨接收与业务两单元；纯逻辑驱动可复现全序
- 装配同构声明：模拟服务端按线上报文形驱动，与生产字节流同构

### IP-3 入口归一与运行态编排 ｜ P1 ｜ 静态断言组（已覆盖）
- 链路：唤醒词/语音事件/REPL 三入口 → `EmitWakeRequest` 收敛 → 状态机进入/离开会话态统一启停 → OTA 超时值与绑定前置把关 ｜ [→ 20261020_listen-on-uplink / 20261020_wake 协同]
- 真实依赖：真实状态机事件流与 OTA 配置缓存
- 断言：① 三入口归一（原 UT-9/TP-F9）② 统一启停编排、wake 模块不直接拉起（原 UT-10/TP-F10）③ 超时值 OTA 获取 + 超时回退钟表态（原 UT-11/TP-F11）④ 绑定前置与绑定事实流（原 UT-13/TP-F13、UT-35/TP-F14、UT-31/TP-S1）——断言 4 组
- 为什么单元测试抓不到：入口收敛→编排→前置把关跨应用/服务/OTA 三单元
- 装配同构声明：状态机为生产单例事件流，不私建测试状态机

### IP-4 会话主流程端到端（P-1） ｜ P1 ｜ 虚拟板（条件项）
- 链路：wake → 绑定校验 → 会话建立 → 监听上行 → 空闲超时回退钟表态；首轮 wake 早于 OTA 响应（无缓存⇒视为未绑定）⇒ 提示先绑定 ｜ [→ 20260922_xiaozhi-service]
- 真实依赖：真实 QEMU 虚拟板 + 服务端可达（端口纪律 5590–5599）
- 断言：① wake→绑定→会话→监听→超时回退全序（原 UT-18/TP-F22）② 首轮 wake 早于 OTA 响应⇒提示先绑定（原 UT-29/TP-B9）③ 订阅回调在接收任务上下文的执行约束——重活转自有任务，回归以虚拟板无异常复位覆盖（原 UT-32/TP-X2 设计约束）——断言 3 条
- 为什么单元测试抓不到：全链路时序与跨组件状态迁移只有真实串起来才可见
- 装配同构声明：全真链路（生产 REPL 注入 wake），不出桩冒充服务端

### IP-5 音频双向通路端到端（P-2） ｜ P1 ｜ host 单测 + 虚拟板（部分阻塞）
- 链路：上行 PCM 采集 → 封装（v2/v3/裸流）→ 通道发送；下行 OPUS 帧 → 解码双任务 → 输出通路样本交付 ｜ [→ 20260922_xiaozhi-service / 20261025]
- 真实依赖：真实音频设备接口（虚拟板可计数）；mock 下发真实 OPUS 帧
- 断言：① 音频双向通路端到端：真实 PCM 上行、TTS 下行可听（原 UT-19/TP-F23）② 下行音频实际写出到输出通路（样本交付计数可观测）、缺失告警不静默丢弃（原 UT-22/TP-F26）③ 会话未就绪/停止态上行⇒安全失败（原 UT-28/TP-B6）④ 编解码双任务 + 下行回调注册（原 UT-17/TP-F21，**阻塞：T31~T35 未实现**）——断言 4 组
- 为什么单元测试抓不到：采集→封装→发送与解码→输出的管线接续跨采集/编解码/输出三单元，且样本是否真被写出只有输出端计数可见
- 装配同构声明：输出端以生产音频接口投递计数，不 mock 掉输出

### IP-6 跨仓契约（server 侧） ｜ P1 ｜ 服务端 pytest + 静态（已覆盖）
- 链路：服务端 LLM 情绪下发 → payload 拍平 → 设备侧解析；OTA 绑定字段下发 → 设备绑定缓存 ｜ [→ 20260922_xiaozhi-service]
- 真实依赖：真实服务端函数与报文构造（pytest 集成）
- 断言：① 服务端情绪下发独立函数 + LLM 链路改经不回归（原 UT-33/TP-F17）② payload 拍平：新格式合并、旧格式与非法输入不变（原 UT-34/TP-F18）③ 情绪名集两侧一致，漂移即失败（原 UT-41/TP-S3）④ OTA 绑定字段缺失⇒不动作（原 UT-38/TP-B8）⑤ 非法/畸形报文（非 JSON、非 dict、超长 payload）⇒既有失败分支（原 UT-40/TP-S2）——断言 5 组
- 为什么单元测试抓不到：两侧名集/格式契约只有跨仓对拍才暴露漂移
- 装配同构声明：契约面用例两侧各自落地，主责端以层级列为准

### IP-7 语音活动双出口与呈现驱动 ｜ P1 ｜ 静态 + 虚拟板（已覆盖）
- 链路：上行采集 → `SetUplinkSpeechListener`；下行实际播出能量 → `SetDownlinkSpeechListener`；会话结束/停止态补发停止 ｜ [→ 20261020_listen-on-uplink]
- 真实依赖：真实采集与播放通路能量源
- 断言：① 上行采集产出「用户在说话」、下行播出产出「正在出声」，两出口可区分（原 UT-20/TP-F24）② 播报消息分支内无呈现驱动调用点、播出侧能量判定点在位（原 UT-21/TP-F25）③ 静音与极短能量不产生事件、停止态与会话结束补发停止不悬挂（原 UT-30/TP-B11）——断言 3 组
- 为什么单元测试抓不到：出口区分与"实际播出能量"驱动跨采集/播放/呈现三单元
- 装配同构声明：能量判定锚真实播放投递点，不以播放消息替代实际播出

### IP-8 会话内连续多轮聆听 ｜ P1 ｜ host 轮次状态机 + 静态断言（本轮新增）
- 链路：唤醒首次 `listen start` → 上行推流 → 服务端判停并播报 → `tts stop` → 重发 `listen start` + 复位语音活动判定 + 恢复上行 → 第二轮语音可送达 ｜ [→ 20261108_multi-turn-chat]
- 真实依赖：生产同源的轮次状态机与报文构造纯逻辑；服务端既有 `listen start` 复位语义（跨子工程契约，服务端零改动）
- 断言：① 连续两轮：每轮 `tts stop` 后恰有一次 `listen start` 且上行处于使能态（AC-53/AC-55）② 本地语音结束跃变后 `listen stop` 调用次数 = 0、上行暂停标志置位次数 = 0（AC-54）③ 构造服务端无播报轮次后上行仍使能、音频帧未被丢弃（AC-56）④ 播报期间上行抑制与语音活动双出口产出不退化（AC-57）——断言 4 组
- 为什么单元测试抓不到：轮次切换跨「下行消费 → 报文发送 → 采集门控 → 服务端判停」四个单元，单测只能证单个分支符号在位；轮次间状态是否复位、上行是否被锁只有串起来才可判定
- 装配同构声明：以生产同源的轮次状态机与报文构造驱动，不私建替身状态机；运行级联调并入 IT-4（QEMU + 服务端可达），不以静态断言顶替
- 测试类：`test_xiaozhi_multi_turn`（host，`test/xiaozhi/test_multi_turn.cc`，断言①③④决策表层）+ 静态 grep 证据（断言②：`uplink_had_voice_` 零残留、`SendStopListening` 调用点归零、`uplink_paused_.store(true)` 仅剩告别路径，提交留痕）；4/4 host ctest 全绿（2026-11-08）
- 变更记录：TC-CHA-04（20261108_multi-turn-chat/SPEC 增量日志）状态 `done` · 关联 AC-53~AC-57 · batchId `20261108_multi-turn-chat-01` · 对端需求份回写：`spec.md` F-11。

### IP-9 交互记忆读旧上报 ↔ 成功返回后写新 ↔ 唤醒上报报文 ↔ 服务端受理（跨子工程） ｜ P1 ｜ host 纯逻辑 + 服务端 pytest（本轮新增）
- 链路：设备唤醒读 `last_act` 旧值 → `listen.detect` 追加 `last_interaction` → 大模型成功返回后写本次值 → 服务端受理时间戳并挂上下文 ｜ [→ 20261110_record-interaction-memory]
- 真实依赖：生产同源的报文构造纯逻辑与服务端既有拍平入口；目标端 NVS 写穿透归 IT-9 条件项
- 断言：① 构造已知旧值时上报值 = 唤醒前读到的旧值（AC-60）② 网络不可达 / 未收到成功响应两种情形 `last_act` 不变、写入次数 = 0（AC-61）③ 重启后读回值 = 写入值（AC-58）、心情名读回 = 下发名且空值/未知名不写（AC-59）④ 同心情重复下发不增写入、单次成功交互恰好一次时间写入（AC-62）⑤ 服务端三类无效值（缺字段 / 未来时刻 / 非整数）均判「无记录」、既有唤醒链路不中断（AC-66）——断言 5 组
- 为什么单元测试抓不到：读旧 → 组包 → 成功后才写 → 跨进程受理 跨设备与服务端两侧，单测只能证单侧分支；次序颠倒与字段缺席只有串起来才可见
- 装配同构声明：以生产同源报文构造与既有消息入口拍平驱动，不私造替身报文格式；目标端 NVS 读回须真实存储，不以内存桩顶替
- 测试类：`test/interaction_memory/test_interaction_memory.cc`（host，CTest，`./test/run_all_host_tests.sh interaction_memory` 全绿）与 `tests/test_wake_interaction_memory.py`（server，pytest 12 例全绿）；已回填（2026-11-11 ③ IMPLEMENT）。目标端 NVS 写穿透：`main/test/test_dh_render_preview_qemu.cc::interaction_memory_nvs_roundtrip_on_qemu` 真实 QEMU PASS（last_act/last_mood 写入读回一致）
- 变更记录：TC-CHA-01（20261110_record-interaction-memory/SPEC 增量日志）状态 `done` · 关联 AC-58~AC-63、AC-64、AC-66 · batchId `20261110_record-interaction-memory-01` · 对端需求份回写：`spec.md` F-12/F-13。

### IP-10 时间戳上下文注入 ↔ 预生成快速应答禁用 ↔ 大模型对白 ｜ P1 ｜ 服务端 pytest（本轮新增）
- 链路：服务端受理时间戳 → 注入动态上下文（不计算间隔）→ 禁用 wav 快速应答 → 大模型链路产出招呼 ｜ [→ 20261110_record-interaction-memory]
- 真实依赖：真实服务端唤醒 handler 与既有大模型入口；外部 LLM 以替身（L1 纪律），不真连外部服务
- 断言：① 有效时间戳原样进入上下文（AC-64）② wav 快速应答在唤醒招呼路径调用次数 = 0、大模型链路调用次数 = 1、上下文含上次交互时间（AC-65）③ 两路径调用次数之和恒为 1、对话历史写入条数 = 1（AC-67）④ 旧设备不带字段时以「无记录」上下文让大模型默认招呼、既有情绪下发与 payload 拍平用例复跑全绿（AC-66、AC-68）——断言 4 组
- 为什么单元测试抓不到：上下文注入跨「报文受理 → 时间戳挂接 → 快速应答禁用 → 大模型入口 → 模板渲染」五单元；单测无法证明快速应答是否被禁用、对白是否重复播报
- 装配同构声明：走生产 handler 与既有模板渲染路径，LLM 以 fixture 替身但不得桩掉上下文注入与快速应答禁用两段
- 测试类：`tests/test_wake_interaction_memory.py`（server，pytest 12 例，IP-10 断言①~④ 全绿，2026-11-11 已回填）
- 变更记录：TC-CHA-01（同上，IP-10 部分）· 关联 AC-64、AC-65、AC-67、AC-68。

### IP-11 提示词渲染 ↔ 分句 ↔ 情绪下发 ↔ 设备消费 ｜ P1 ｜ 服务端 pytest（本轮新增）

- 链路：模板渲染产出 system prompt → 替身 LLM 按句产出带表情文本 → TTS 播报分句入队 → 按句扫描并经 `send_emote` 下发 → 设备侧按既有 23→12 映射消费 ｜ [→ 20261113_refine-agent-expression]
- 真实依赖：生产同源的模板渲染与分句路径；LLM 以 fixture 替身（L1 纪律，不真连外部服务），但不得桩掉分句扫描与下发两段；设备侧契约由既有 `test_emote_name_sync.py` / `test_server_emotion_sync.py` 对拍
- 断言：① 渲染产物无冲突指令对、含「禁止把 `smile` 当默认、按真实情绪重选」指引与跨轮沿用限定条件、含主动性触发与输出语言硬约束（AC-70）② 两阶段占位符契约与 `emoji_enabled` 两分支成立（AC-71）③ 表情清单三方一致、条目格式未漂移且恰 23 条、本期不扩展（AC-72）④ 首 chunk 有表情时入参正确、缺失时兜底 `smile`（AC-73）⑤ 三句三种表情 ⇒ 下发 3 次、次序与句子一致、情绪名一一对应，且 emotion 集合不全为 `smile`（AC-74/AC-75，用户主诉「总是微笑」的机器锚点）⑥ 相邻同表情只下发一次、整轮无表情恰一次兜底（AC-75）⑦ 交 TTS 的文本零表情（AC-76）⑧ 工具调用轮次 / `emoji_enabled=false` / 旧设备缺省三类边界零多余下发，AC-36~39 与 AC-64~68 派生用例复跑全绿（AC-77）——断言 8 组
- 为什么单元测试抓不到：渲染 → 分句 → 下发 → 设备消费跨四个单元与两个子工程；单测只能证单侧分支，无法证明「脸与这句话的语音同源」的次序，也无法证明替换提示词后两阶段占位符仍被正确消费
- 装配同构声明：走生产模板渲染与生产分句入口，替身只替换 LLM 输出；不以「读模板文件关键词」或内存桩替代渲染/分句产物
- 测试类：`tests/test_emote_rhythm_it.py`（IP-11 断言①~⑧：断言①②③走真实 `PromptManager.build_enhanced_prompt` 渲染产物、④~⑧走生产 `tts_text_priority_thread`+`_get_segment_text` 分句链与 `send_emote_for_sentence` 扫描，替身只桩合成/下行两缝）；单测档另见 `tests/test_emote_per_sentence.py`（AC-73~77）与 `tests/test_agent_prompt_render.py`（AC-70~72）；状态 `已回填（2026-11-14）`。运行级「多条 `emote` 与设备会话接管定时器的节奏」为条件项，未联调前 `SKIPPED(env)`、不判 FAIL、不以静态断言顶替
- 变更记录：TC-CHA-01（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 关联 AC-70~AC-77 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14。
- 变更记录：TC-CHA-02（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：IP-11 断言①③⑤ 补「禁止默认 `smile`」「恰 23 条不扩展」「emotion 集合不全为 smile」 · 原因：用户主诉恒微笑、切换太少，需机器可判定锚点 · 关联 AC-70、AC-72、AC-74、AC-75 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` AC-70/72/75。
- 实施留痕（2026-11-14 ③ IMPLEMENT）：装配同构 IT 实测抓到残段分支表情泄漏进 TTS 文本（AC-76 真实缺陷）——`_get_segment_text` stop 残段分支与 `_process_remaining_text_stream` 残段冲刷已补剥离与扫描锚点，交付前已修复并回归全绿。
- 变更记录：TC-CHA-03（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：本期不做表 IT-11 条件项承接 DEC-3 最小下发间隔定值；集成点矩阵缺口复核为 0 · 原因：8 条采推荐后须锁定运行级条件项与出口门禁 · 关联 AC-75、AC-77 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14。

### IP-12 增量文本双消费 ↔ 流式合成 ↔ 帧级下发 ｜ P1 ｜ 服务端 pytest（本轮新增）

- 链路：大模型增量文本入队 → 连接层分两路消费（合成路：增量直送流式实现；表情/字幕路：共享切句能力切出整句）→ 流式实现边合成边回帧 → 既有帧级下发通道下发 → 设备播放门控与打断处理 ｜ [→ 20261113_tts-stream]
- 真实依赖：生产同源的连接层文本分发与帧级下发路径；本地流式引擎以 fixture 加载或本地模型（L1 纪律：不拉起外部服务、不真连云端、不产生费用），但不得桩掉「文本分叉」与「帧级下发」两段；装配走既有 provider 装配口径（由配置选择实现），不得以直调合成函数替代装配
- 断言：① 流式形态下合成侧收到的入参为逐段增量原文、三段增量对应三次合成调用（AC-80）② 只投递首段增量时已有音频帧下发、首帧早于末段增量到达（AC-81）③ 流式与整句两形态对同一文本序列切出的句序列逐句相等（AC-82）④ 打断后合成会话被取消且此后帧数为零（AC-84）⑤ 一轮结束时合成会话结束恰一次、末帧后无残留待发帧（AC-85）⑥ 能力声明随配置切换而变、默认选中本地流式引擎（AC-79）⑦ 模板默认选中本地流式引擎、无外部凭据字段、运行期配置未被跟踪（AC-86）⑧ 字幕存取整轮文本与投递文本一致（AC-83）——断言 8 组
- 为什么单元测试抓不到：文本分叉、流式合成会话与帧级下发跨三个单元（连接层 / 合成实现 / 下发通道），单侧单测只能证各自分支，无法证明「首帧早于整轮文本结束」与「打断后不再出声」这类跨单元时序
- 装配同构声明：走生产装配口径与生产文本分发入口，替身只替换本地引擎加载或外部模型输出；不以「读源文件关键词」或内存桩替代分叉 / 下发两段
- 测试类：`tests/test_tts_stream_it.py`（IP-12 断言①~⑧：既有 `create_instance` 装配口径、生产流式线程双消费、真实双形态切句对拍；⑦ 运行期配置未跟踪为 strict xfail——`data/.config.yaml` 主干即被跟踪属既有仓库卫生问题待用户裁定，本需求改动集不含该文件）；单测档另见 `tests/test_piper_stream_provider.py`（8 例）、`tests/test_tts_stream_fork_it.py`（3 例）、`tests/test_sentence_split.py`（9 例）、`tests/test_tts_stream_config.py`（5 例）；状态 `已回填（2026-11-14）`。运行级本地真模型联调（真实首帧时延观察与尾音完整）为条件项，未联调前 `SKIPPED(env)`、不判 FAIL、不以静态断言顶替——真实引擎冒烟已通过（medium 39 帧 2.34s）
- 变更记录：TC-CHA-01（20261113_tts-stream/SPEC 增量日志）状态 `done` · 关联 AC-79~AC-86 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15。
- 变更记录：TC-CHA-02（20261113_tts-stream/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：IP-12 断言⑥⑦改为「默认选中本地流式引擎、无外部凭据」、真实依赖与运行级表述去掉云端措辞 · 原因：DEC-1/2/3 裁定本地流式引擎 + 只做离线 · 关联 AC-79、AC-86 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15 / `server-api.md` §1.8。

### IP-13 离线增量识别 ↔ EOU 语义判停 ↔ 可撤回提交 ↔ 送大模型入口 ｜ P1 ｜ 服务端 pytest（本轮新增）｜ [→ 20261113_asr-eot]
- 链路：音频帧缓存 → 离线增量识别产中间文本（最长公共前缀锁定）→ 静音超评估阈值触发 EOU 语义判定 → 可撤回提交窗（窗内新帧撤销）→ 确认后最终识别经既有 `startToChat` 送大模型 ｜ [→ 20261113_asr-eot]
- 真实依赖：真实判停链路与既有送大模型入口装配；增量识别与 EOU 模型以替身（L1 纪律——不加载真实模型权重、不联网、不占用 8000/8003/8013）
- 断言：① 长句含 ≥2 次中途停顿被完整识别为一次输入（AC-89）② 中途停顿窗内零送大模型调用、零 TTS 起播（AC-90）③ 判定说完后 ≤1.5 秒内完成提交（AC-91，CHK-2 已裁定）④ EOU 故障注入回退静音阈值路径且判停仍成立（AC-92）⑤ 判停决策对象字段齐全且不进对话（AC-94）——断言 5 组
- 为什么单元测试抓不到：判停跨「帧缓存 → 增量识别 → EOU 评估 → 撤回窗 → 提交 → 送大模型入口」多环节的状态机与时序；单元测试无法证明停顿窗内确实零提交、撤回后确实续说累积
- 装配同构声明：走生产判停链路与既有 `startToChat` 入口路径；增量识别 / EOU 以 fixture 替身，但不得桩掉撤回窗计时与提交去重逻辑；与 IP-11/IP-12 无下行契约交集，不桩切句真源
- 测试类：`tests/test_turn_end_eou_it.py::test_IT13_long_sentence_two_pauses_single_commit`（断言①②③⑤：生产 receive_audio→真实 TurnTakingArbiter→真实 handle_voice_stop→真实 startToChat→conn.chat 缝，真实时钟窗计时）+ `tests/test_turn_end_eou_it.py::test_IT13_eou_failure_falls_back_to_silence_path`（断言④故障注入回退）+ `tests/test_turn_end_eou_it.py::test_IT13_real_weights_tier`（真实权重档：模型文件已由用户离线分发，实测极性完整句≫未完句、推理 7~17ms；模型缺失时 SKIPPED(env)）。状态机/前缀锁定/加载降级的 AC 号单测另见 `tests/test_turn_taking.py`（AC-89/90/91/92/94）、`tests/test_turn_prefix_lock.py`、`tests/test_eou_provider.py`（AC-92 加载段）
- 变更记录：TC-CHA-01（20261113_asr-eot/SPEC 增量日志）状态 `done` · 关联 AC-89~AC-94 · batchId `20261113_asr-eot-01` · 对端需求份回写：`spec.md` F-16 与 AC-89~94、P-1 主线；测试类待 ③ IMPLEMENT 按 AC 号回填
- 变更记录：TC-CHA-02（20261113_asr-eot/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：IP-13 断言③延迟上限定值 ≤1.5 秒 · 原因：CHK-2 按用户「全部按推荐」裁定 · 关联 AC-91 · batchId `20261113_asr-eot-01` · 对端需求份回写：`spec.md` AC-91。
- 变更记录：本集成点于 20261129_single-asr-turn-end 被 IP-27 取代（F-16 正文已改写为单模型文字复用判停，增量识别中间文本不再是 EOU 输入）；此处保留历史交付留档，现状断言见 IP-27。

### IP-14 表情呈现 ↔ 氛围灯仲裁器 ↔ WS2812 灯链 ｜ P1 ｜ host 纯逻辑 + 静态断言（本轮新增）｜ [→ 20261114_emoji-ambient-link]
- 链路：服务端 `emote` → 设备 `server_emotion_map` 解析为 12 预设表情 → 表情呈现落点（`PushServerEmotion`）→ 氛围灯仲裁器（`AmbientLightController`，DEC-5 共存 + DEC-1-A 优先级）下发该表情映射 RGB → `LampDevice::SetRgb` → WS2812（board_moe 9 颗同色）｜ [→ 20261114_emoji-ambient-link]
- 真实依赖：生产同源的表情 id→RGB 映射（DEC-2 定稿）与 `AmbientLightController` 仲裁入口、既有 `LampDevice::SetRgb` 通道；无灯板（`GetLamp` 未覆写 / QEMU）返回 `kNoLamp` 自然降级
- 断言：① 表情→灯色映射纯函数：12 预设 → RGB 值等于定稿表（HAPPY 暖黄 / WINK 橙 / HEART_EYES 粉红 / STAR_EYES 蓝紫 / SHY 桃粉 / WRONGED 蓝 / CUTE_ANGRY 红 / DAZE 紫灰 / DROWSY 暗黄 / SLEEP 暗蓝 / LISTENING 青绿 / LOW_BATTERY 橙红）（AC-95）② 表情切换驱动灯色：给定表情 id 经仲裁器下发的 `SetRgb` 入参 = 映射色、构建退出码 0（AC-96）③ 无灯板降级：未覆写 `GetLamp` 时返回 `kNoLamp`、不阻断、不报错（AC-96）④ 不破坏用户氛围色：会话态下发表情色、会话退出 / 空闲态补发用户持久化氛围色或默认灭（AC-97）⑤ 与状态色不双写竞争：灯色写入点单一入口（grep 证据）+ 构建（AC-98）⑥ 不新增持久化键 / Kconfig：grep 无新增 NVS 键 + 构建（AC-99）——断言 6 组
- 为什么单元测试抓不到：表情呈现 → 仲裁器 → LampDevice 跨应用 / 板级 / 框架三单元；单测只能证单侧分支符号，无法证明「表情切换即时映射到灯色」与「会话退出回落用户色」的跨单元时序
- 装配同构声明：走生产 `PushServerEmotion` 与 `AmbientLightController` 仲裁入口、既有 `SetRgb` 通道；替身只替换 LampDevice 输出（host LampSink 替身），不桩掉映射与仲裁两段；与既有氛围灯用户设置 / 状态色语义（DEC-5）共用同一仲裁器，不私建第二条灯色通路
- 测试类：`test/ambient_light/test_emoji_ambient_link.cc`（host，CTest，断言①②——映射纯函数 + 替身 LampSink 断言 `SetRgb` 入参）与静态 grep 证据（断言④⑤⑥：仲裁器状态机回落用户色、写入点单一、无新增持久化键）；6/6 host ctest 全绿（待 ③ IMPLEMENT 回填）。运行级「真实 9 颗灯同色点亮」为条件项，未烧板前 `SKIPPED(env)`、不判 FAIL、不以静态断言顶替
- 变更记录：TC-CHA-01（20261114_emoji-ambient-link/SPEC 增量日志）状态 `done` · 关联 AC-95~AC-99 · batchId `20261114_emoji-ambient-link-01` · 对端需求份回写：`spec.md` F-17、DEC-1/DEC-2；设计份回写：`design.md` §3.6

### IP-15 播放期全双工上行门控 ↔ barge-in abort ↔ 服务端即时中断 TTS ｜ P1 ｜ host 纯逻辑 + 服务端 pytest（本轮新增）｜ [→ 20261114_full-duplex-voice]

- 集成点：`OnTtsMessage` 起播分支（暂停上行门控）↔ AFE（`AFE_TYPE_FD` + `input_reference`）↔ `AudioInputTask` 播放期上行分支 ↔ 本地 VAD → `SendAbortSpeaking`（设备侧）；server 音频接收路径 ↔ 即时 VAD ↔ `handleAbortMessage`（服务端）。
- IT-15（host）：AEC 可用/不可用两分支门控断言（QEMU 路径维持半双工）+ `SendAbortSpeaking` 播放期调用点断言；IT-15（server pytest）：播放中注入含语音音频帧 → 即时 `client_abort` 置位、下发 `tts stop`、早于整段提交；无语音帧不误中断。
- 真机 AFE 上板与播放期打断 E2E 为运行级条件项，归 ⑤ 人工验收；QEMU 维持半双工由既有 AC-31 用例回归。

### IP-16 角色绑定数据 ↔ 分段提示词组装 ↔ TTS 音色解析 ↔ 会话装配 ｜ P1 ｜ 服务端 pytest（本轮新增）｜ [→ 20261115_xiaozhi-role / 20261116_role-prompt]

- 链路：设备 `role_id` → 角色结构读取（`data/roles.json` 文件模式）→ **角色段生成（两级优先：`prompt` 非空 ⇒ 手写提示词原文；为空 ⇒ 自动生成：性别称呼 + 年龄档锚点 + 标签行为化 + 补充描述）**→ 分段渲染（角色段经 `{{base_prompt}}` 注入；固定段与表情清单维持模板内联现状）→ TTS 音色解析纯函数 → 会话建立时装配（含无角色回退）｜ [→ 20261115_xiaozhi-role / 20261116_role-prompt]
- 真实依赖：生产同源渲染路径（`PromptManager.build_enhanced_prompt`）与音色解析函数；`t_roles`/`role_id` 走干净临时库；TTS provider 以替身记录装配入参（L1 纪律，不加载真实模型、不联网、不占默认端口）
- 断言：① 绑定角色后渲染产物角色段含性别称呼/年龄档锚点/性格行为化/补充文本（AC-117）② 占位符契约与固定段内容不破坏、表情清单保持模板内联现状（AC-118）③ 无角色渲染产物与现状一致（AC-119）④ 未知/空性格标签安全忽略（AC-120）⑤ 音色解析对拍 12 槽位映射、三类缺位回退默认音色（AC-113/AC-114）⑥ 会话建立按角色装配音色、更换角色新会话生效（AC-115）⑦ 既有 AC-70~77 渲染产物与跨仓契约用例复跑全绿（F-14 既有契约回归，不新增 AC）⑧ **角色 `prompt_file` 双分支**：文档存在且非空 ⇒ 渲染产物角色段等于文档原文 strip（自动生成要素不出现、persona_note 不融入）；文档缺失/为空/属性缺省 ⇒ 与 AC-117 自动生成口径逐字一致（零回归对拍）；改提示词文档后二次解析即时取新值、无需重启（AC-122/AC-123/AC-124）⑨ **唤醒词链路（20261118_wakenet-switch 改写）**：bind/update 携带 wake_word（枚举校验，AC-132）→ 设备列表/响应回显 wake_word+wake_word_text → OTA 响应**恒携带** wake_word（未设置=默认）/wake_word_text/wake_model_url（AC-134）→ **bind/update 即对在线连接推送 `{"type":"wake_word",...}` WS 下行帧（AC-135）** → 会话渲染产物：设置非默认词 ⇒ 注入唤醒词句且置于角色段之前（AC-136）；默认/未设置 ⇒ 渲染产物与现状逐字一致（AC-136 零回归对拍）——断言 9 组
- 为什么单元测试抓不到：角色数据 → 渲染 → 音色装配跨「数据访问 / 模板渲染 / provider 装配」三单元，单测只能证单侧分支；「无角色回退与现状一致」「更换角色后新会话生效」这类跨会话状态只有串起来才可判定
- 装配同构声明：走生产渲染路径与 provider 装配口径，替身只替换 TTS 实现与外部 LLM；临时库以生产模型定义建表，不桩掉数据访问层
- 测试类：`tests/test_role_prompt_it.py`（断言①~④）+ `tests/test_role_voice_it.py`（断言⑤⑥）——已回填（③ IMPLEMENT T-30）：断言⑦既有 AC-70~77 渲染契约回归由全量回归中 `tests/test_agent_prompt_render.py` 复跑承载（零新增失败）；单测 `tests/test_role_voice.py`（AC-112/113/114 纯函数+provider 结构）、`tests/test_role_prompt.py`（AC-117/120/121 渲染产物）、`tests/test_xiaozhi_role_service.py`（AC-105/106/107/108 服务层）随 T-30 落地并跑绿；**断言⑧ `tests/test_role_prompt_file.py`**（12 例：AC-122 校验四分支×5 / AC-123 双分支逐字对拍×4 含预置文档等价 / AC-124 动态生效×2）+ **断言⑨ 唤醒词链路测试类（20261118_wakenet-switch 改写，原 bot_name 三测试类随链路废止删除；已回填 2026-11-19 实落全绿）**：`tests/test_device_wake_word.py`（10 例）+ `tests/test_wake_model_api.py`（6 例）+ `tests/test_wake_word_ota.py`（5 例）+ `tests/test_role_prompt_file.py::TestWakeWordSentence_AC136`（4 例）+ `tests/test_wake_word_migration.py`（AC-137 迁移实跑）
- 变更记录：TC-CHA-01（20261115_xiaozhi-role/SPEC 增量日志）状态 `done` · 关联 AC-108、AC-112~AC-123 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-20/F-21。
- 变更记录：TC-CHA-02（20261115_xiaozhi-role/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：IP-16 标题与链路改「分段组装（角色段+固定段）」、断言 8 组→7 组（删表情段断言②、原 AC-123 回归断言并入⑦）、断言编号重排、测试类断言归属同步 · 原因：用户 2026-11-15 拍板表情段移除 · 关联 AC-117~AC-121 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-21/F-CHA-02。
- 变更记录：TC-CHA-03（20261116_role-prompt/SPEC 增量日志；条件回写轮修订）状态 `done` · 方向 需求→设计 · 变更项：IP-16 链路改两级角色段（`prompt_file` 目录形态）、断言 7 组→8 组（新增⑧ 文档双分支与动态生效，AC-122~124）、真实依赖改角色目录替身 · 原因：F-22 角色自定义提示词 + 用户条件 1 · 关联 AC-122、AC-123、AC-124 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-22（F-CHA-01/F-CHA-02）。断言⑧测试类落点（并入 `tests/test_role_prompt_it.py` 或新文件）由 ③ IMPLEMENT 派生任务时定并回填本行。
- 变更记录：TC-CHA-04（20261116_role-prompt/SPEC 增量日志 · 条件新增）状态 `done` · 方向 需求→设计 · 变更项：IP-16 断言 8 组→9 组（新增⑨ 机器人称呼链路 bind→回显→OTA→渲染身份句，AC-126~129） · 原因：F-23 条件 2 · 关联 AC-126~AC-129 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。断言⑨测试类落点由 ③ IMPLEMENT 派生任务时定并回填本行。
- 变更记录：TC-CHA-05（20261116_role-prompt/SPEC 增量日志 · 第二轮裁定回写）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：断言⑨补 WS 热更新环节（DEC-4 用户裁定）；新增 IP-18 设备端称呼唤醒集成点（embedded2，esp-sr MultiNet 命令词运行时加载 + WS 热更新重载 + WakeNet 并存，AC-130） · 原因：用户第二轮裁定（CHK-7 方案 C / DEC-4 WS 热更新） · 关联 AC-126、AC-127、AC-130 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-04）。
- 变更记录：TC-CHA-06（20261118_wakenet-switch/SPEC 增量日志 · 需求改写回流）状态 `done` · 方向 需求→设计 · 变更项：IP-16 断言⑨改写为唤醒词链路（原 bot_name 断言废止）；IP-18/IT-18 整体改写为「下发与固件热更新装载链」（原 esp-sr MultiNet 命令词链废止）；测试类注记改写（bot_name 三测试类删除、新测试类待回填） · 原因：F-23 改写（F-CHA-03，用户两轮指令） · 关联 AC-131、AC-132、AC-133、AC-134、AC-135、AC-136 · batchId `20261118_wakenet-switch-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。

### IP-18 设备端唤醒词下发与热更新装载链（OTA/WS ↔ 下载校验 ↔ SetModel 热切换）｜P1｜server pytest + embedded2 host/qemu UT【真实链路档】｜ [→ 20261118_wakenet-switch]

- 链路：bind/update 携带 `wake_word`（枚举校验）→ `t_devices.wake_word` 存储 → ① OTA 响应恒携带 `wake_word`/`wake_word_text`/`wake_model_url` 三键（开机兜底）；② WS 帧 `{"type":"wake_word","wake_word","text"}`（在线热更新）→ 固件 `WakeModelUpdate`：名称门控（非法名拒绝）→ 本地 `/assets/wake_word/<model>` 在位判定 → 缺失则 `manifest.json` → 逐文件下载（流式写 `.part`）→ sha256 校验 → rename 落盘 → `SetWakeWordModel` 热装载切换（wake 组件 `EspWakeWord::SetModel`：销毁句柄 → `esp_srmodel_deinit` → 重扫 → 按名装载）；下载/校验失败或模型缺失 ⇒ 保持/回退默认词「你好小智」不崩；命中走既有唤醒链路（检测开关/事件出口语义零变更）。
- 真实依赖：真实 aiohttp 路由（清单/manifest/文件端点，pytest 真实请求）+ 真实固件 `EspWakeWord` 装载（esp-sr 链接，qemu UT 16M 探针口径）；下载-装载时序的固件侧以纯函数（名称门控/manifest 解析/路径拼装）host UT + qemu UT 装载/降级锚点承载；真机在线热更端到端归 ⑤ 用户验收。
- 断言：① bind/update 枚举校验与回显（AC-132）② manifest 与文件下载 sha256 一致、穿越/非法名 404（AC-133）③ OTA 三键恒携带、未设置=默认（AC-134）④ WS 帧形态与清空回默认推送（AC-135）⑤ 提示词注入与零回归（AC-136）⑥ 固件名称门控/manifest 解析/半成品清理（wake AC-32）⑦ qemu UT 装载切换锚点与缺失降级（wake AC-30/31 + qemu AC-24）⑧ bot_name/pinyin/MultiNet 残留清零静态断言（AC-138 + wake AC-33）——断言 8 组
- 为什么单元测试抓不到：跨 server↔固件两仓的字段契约、下载-校验-装载时序与降级合流只有跨单元链路可见
- 装配同构声明：server 侧走真实路由与临时库（同构生产方言）；固件侧 EspWakeWord 真实装载、下载链路以纯函数+桩 HTTP 断言（真机联调归 ⑤），不得桩掉 `SetModel` 装载锚点
- 测试类：**已回填（③ IMPLEMENT 2026-11-19 实落全绿）**——server：`tests/test_device_wake_word.py`（10 例：AC-131/132/135）、`tests/test_wake_model_api.py`（6 例：AC-131/133）、`tests/test_wake_word_ota.py`（5 例：AC-134）、`tests/test_role_prompt_file.py::TestWakeWordSentence_AC136`（4 例）、`tests/test_wake_word_migration.py`（AC-137）——38 例带号全绿，全量回归与 master 基线同集零新增；embedded2：`test/wake_model_gate/`（host ctest 5 用例）+ `components/board_qemu/test/test_wake.cc`（qemu UT 5 用例实跑绿，AC-30/31 + qemu AC-24）+ AC-138/AC-33 静态 grep 零命中

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
| --- | --- | --- |
| IT-13 真实模型档（真实 SenseVoice + 真实 EOU 权重推理） | EOU 模型文件需人工离线分发且真实推理性能 / 中文判停准确率无机器可判定阈值 | 模型就绪后补跑真实权重推理档（记 `SKIPPED(env)` 不判 FAIL）；中文 EOU 效果评测归 ⑤ 人工验收 |
| IT-8 虚拟板两轮联调段 | 运行级条件项：需 QEMU 与服务端可达，与 IT-4 同环境 | 环境可用时按 `./quickstart.md` 期望序列补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不得以静态断言顶替 |
| IT-4 虚拟板全链路 / IT-5 虚拟板段 | 运行级条件项：需 QEMU 与服务端可达（端口纪律 5590–5599） | 环境可用时按 `./quickstart.md` 期望序列补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不得以静态断言顶替 |
| IT-5 编解码双任务段（原 TP-F21） | **阻塞：REQ-28/29 T31~T35 未实现**（如实登记，非豁免） | T31~T35 落地后先补该段静态断言再进虚拟板回归 |
| IT-6 服务端可达段（原 TP-B10：服务端异常/不可达⇒会话不就绪、应用不崩溃） | 服务端不可达环境受限 | 服务端可停起时补跑；不满足记 `SKIPPED(env)` |
| IT-9 目标端 NVS 写穿透与真实唤醒联调段 | 运行级条件项：需 QEMU 与服务端可达；host 纯逻辑与 pytest 已覆盖机制侧 | 环境可用时按 `./quickstart.md` §7 补跑，不满足记 `SKIPPED(env)`，不以内存桩顶替真实读回 |
| 真实 LLM 生成抱怨语气的语义评测 | 外部 LLM 不可达 / 语气无机器可判定标准；本期只断言间隔注入与路径仲裁（AC-64/65） | 用户验收阶段由人工试听；若后续定义可量化语气判据再补 IP |
| 长跑泄漏护栏（原 TP-X1：重复启停 ≥10 次堆不持续下降） | 长跑项、非单轮判定；AC-44 已含单轮判定 | 每轮 converge 抽做一次长跑；纳入 ⑧ 人工验收可替代 |
| IT-11 运行级「多条 `emote` 与设备会话接管定时器的节奏」联调（含 DEC-3 最小下发间隔定值） | 条件项：需真服务端 + 真设备且设备接管定时器可观测；pytest 已覆盖机制侧 | 设备联调环境可用时按 `./quickstart.md` §8 补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替 |
| 真实 LLM 输出多表情的稳定性与语气自然度（AC-78） | 外部 LLM 不可达 / 语气与采样稳定性无机器可判定标准；本期只断言渲染产物与分句下发机制 | ⑤ 用户验收人工试听；若定义可量化语气判据或引入录制输出快照回归，再补 IP |
| 固件表情淡入过渡 | 属画质项、跨子工程；按 CHK-1 / DEC-4 裁定，用户主因是「切换太少、恒用微笑」而非硬切，本期按 DEC-1 推荐排除 | 用户明确要求表情视觉过渡时另起需求，走 embedded2 组件 SPEC |
| 意图分流改造（无输入主动发起） | 动一处影响全部工具调用；「更自主」已由提示词正向触发 + 记忆接话覆盖 | 需要「无输入主动开口」能力时另起需求，单独评估通道与分流 |
| 量化性能目标 | 本组件无建设期量化性能目标（交互时延属服务端链路整体指标——原补充维度） | 若后续定性能 AC 再补 IP |

| IT-12 运行级本地真模型联调（真实首帧时延观察、尾音完整） | 条件项：需本地流式引擎模型就绪（磁盘/内存）；pytest 已覆盖机制侧 | 引擎模型就绪后按 `./quickstart.md` §9 补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替 |
| IT-15 真机 AFE 软件消回声与播放期打断 E2E | 条件项：需真机（Waveshare 1.75C）+ esp-sr AFE 上板；host 门控分支与 server pytest 已覆盖机制侧 | 真机环境可用时补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替 |
| 首帧延迟阈值达标（AC-88 的阈值部分） | 依赖真实外部服务与网络，无稳定机器判据；本期只断言可观测（计时字段存在且非负） | 定义可量化阈值或引入端到端时延采样回归后另起 AC / IP |
| 跨合成形态的自动降级（流式不可达自动切回整句合成） | 本期不做（DEC-4）：自动降级需连接层同时装配两套实现并迁移字幕 / 表情 / 收尾状态，代价高于本期收益 | 需要「流式不可达自动切回」能力时另起需求，评估双装配与状态迁移 |
| IT-17 真机/真服务端角色链路 E2E（移动端选角色 → 设备下次会话新音色与新人格） | 条件项：需真服务端 + 真设备 + 移动端运行环境；pytest 与 jest 已覆盖机制侧契约 | 联调环境可用时补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替 |
| 表情段（表情清单配置化渲染、按 `emoji_enabled` 注入） | 本期不做（用户 2026-11-15 拍板移除）：移交 digital-human 组件另立需求；本需求表情清单维持模板内联现状、F-14 契约零触碰 | digital-human 组件的表情段需求落地后，本模板再接入配置化表情段（载体与清单决策归该需求裁定） |
| IT-20 三段真机运行级观测（校准不跳变 / feed 无持续超限 / 播报期零误打断） | 条件项：需 moe 真机 + 播放环境；机制侧判定由 host 单测（门控纯函数逐 AC）+ 静态断言承载 | 真机环境可用时按 IT-20 三段补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替 |

## 旧 TP/UT → 新落点映射

| 旧 | 新落点 |
| --- | --- |
| TP-F1 → UT-1（模块落位） | AC-1/AC-2 派生单元测试（静态断言） |
| TP-F2 → UT-2、TP-B7 → UT-37 | IP-1（IT-1） |
| TP-F3 → UT-3、TP-F4 → UT-4、TP-F5 → UT-5 | AC-9/AC-10/AC-45 派生单元测试（静态断言） |
| TP-F6 → UT-6、TP-F16 → UT-15、TP-F19 → UT-36 | IP-2（IT-2） |
| TP-F7 → UT-7、TP-B6 → UT-28 | TP-F7：AC-11 派生单元测试；TP-B6：IP-5（IT-5 安全失败段） |
| TP-F8 → UT-8、TP-F9 → UT-9、TP-F10 → UT-10、TP-F11 → UT-11、TP-F12 → UT-12 | TP-F8/F12：AC 派生单元测试；TP-F9/F10/F11：IP-3（IT-3） |
| TP-F13 → UT-13、TP-F14 → UT-35、TP-S1 → UT-31、TP-B9 → UT-29 | IP-3（IT-3；TP-B9 运行级段归 IT-4） |
| TP-F15 → UT-14（MCP 预取） | AC-24 派生单元测试（静态断言） |
| TP-F17 → UT-33、TP-F18 → UT-34、TP-B8 → UT-38、TP-S2 → UT-40、TP-S3 → UT-41 | IP-6（IT-6） |
| TP-F20 → UT-16（协议层单文件化） | AC-49 派生单元测试（静态断言） |
| TP-F21 → UT-17（编解码双任务） | IP-5（IT-5，阻塞 T31~T35） |
| TP-F22 → UT-18 | IP-4（IT-4，条件项） |
| TP-F23 → UT-19、TP-F26 → UT-22 | IP-5（IT-5） |
| TP-F24 → UT-20、TP-F25 → UT-21、TP-B11 → UT-30 | IP-7（IT-7） |
| TP-B1 → UT-23、TP-B2 → UT-24、TP-B3 → UT-25、TP-B4 → UT-26、TP-B5 → UT-27 | AC-41/AC-42 派生单元测试（host 单元测试） |
| TP-B10 → UT-39 | 本期不做（服务端不可达条件项，见「本期不做」） |
| TP-X1 → UT-42、TP-X2 → UT-32 | TP-X1：本期不做（长跑护栏）；TP-X2：IP-4 附带约束（虚拟板无异常复位） |

> 承接版缺口说明（原覆盖对账表）：UT 清单中标注「待回填/待细化」的静态断言项按新规范归 AC 派生单元测试承载，不再立独立清单；下次触碰 ③ SPEC 节点时按设计份细化判据并核到 0。

## 20261121_ai-settings-relocate 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- **IP-19 语言全链路**：移动端 AI 页选语言 → 服务端语言清单校验 → 设备 `device.set_language` 工具调用 → 设备 NVS 写入 + 确认值响应回填 → 设备上行帧携带 language → 服务端按设备渲染 `{{language}}` → 大模型按指定语言回答。
- **IT-19**（待 TASKS 阶段派生具体测试类）：四段——① 清单端点返回 `data/ai_languages` 的两项三字段（AC-139 前置）；② 设置语言链路写入设备 NVS 且响应回填（AC-143）；③ 按设备语言渲染 prompt 的 zh/en/缺失/非法四态（AC-139~141）；④ 服务端零存储静态断言（AC-142）。
- TC-CHA-07（20261121_ai-settings-relocate · 状态 `pending-sync`）· 关联 AC-139~143 · batchId `20261121_ai-settings-relocate-01`。

> 缺口 0（2026-11-22 CHK-1~5 全部按推荐裁定）：上报承载帧＝hello 协商帧、读取端点＝`GET /xiaozhi/ai/settings` 增 `language` 字段、语言定义＝单文件 `data/ai_languages.json`、回退策略＝非法/缺失回退中文、方言端点直接删除不做兼容。

## 20261123_bargein-echo-gate 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- **IP-20 播报期回声残留抑制链路**：板级参考时延校准改写（board-moe `moe_codec`，AC-25）→ AEC 消回声质量（`AfeAudioEngine`，feed 超限丢旧治理 AC-148）→ barge-in 门控三道闸（起音时效 / 静默窗 / feed 禁打断，AC-144~146）→ 饱和守卫单条件（AC-147）→ 是否发 abort。跨单元耦合点＝board-moe 校准参数 × xiaozhi-service 门控判定，共同决定播报期误打断率。
- **IT-20**（真机运行级条件项；机制侧承载已回填）：①单次播报内「参考时延校准」日志不再连续大幅跳变（AC-25）；②播报期无持续性「feed 缓冲超限丢旧」告警（AC-148）；③播报期无人说话不再出现「barge-in：播放期检测到用户起音」+ abort（AC-144~147 综合观测）。机制侧判定承载：host 单测 `test/codec/test_barge_in_abort.cc`（AC-144~147 逐条用例）+ 静态断言 grep（AC-148 裸 xTaskCreate 清零 / AC-25 冷却窗与限幅常量守卫分支，见 xiaozhi-service `review/20261123_bargein-echo-gate-delivery.md`）；真机运行级三段不满足环境即记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替。
- TC-CHA-01（20261123_bargein-echo-gate · 状态 `pending-sync`）· 关联 AC-144~AC-149 + board-moe AC-25 · batchId `20261123_bargein-echo-gate-01`。

> 缺口 0（2026-11-23）：IP-20 为本需求唯一新增跨单元集成点，IT-20 三段断言已定；真机运行级属执行策略条件项（见「本期不做与执行策略」），机制侧零缺口。

## 20261123_fire-red-asr 集成点增量（SPEC 步骤 5）

- **IP-21 本地识别引擎替换链路**：设备上行 opus → 既有解码/累积出 wav（artifacts）→ VAD 切句（600ms 档）→ `selected_module.ASR=FireRedASR` 装配 fire_red_asr provider → 整句识别 → 文本经既有返回值语义交回 → `startToChat` 送大模型；并行约束：EOU 判停增量识别仍装配 SenseVoice 模型目录（与主选解耦）。
- **IT-20**（待 TASKS 阶段派生具体测试类）四段：
  - ① 配置装配段：`selected_module.ASR=FireRedASR` ⇒ 装配出 fire_red_asr provider；切回 `SherpaASR` ⇒ SenseVoice provider、行为零回归；非法 `model_type` 装配报错（AC-151）。
  - ② VAD 参数段：`min_silence_duration_ms=600` 装配生效；含 <600ms 短停顿的合成音频不切句、与 200ms 档行为可区分（AC-146）。
  - ③ 真实模型推理段（条件项）：模型三件套在位 ⇒ 给定 16k 中文 wav 识别产出非空中文文本；模型缺失 ⇒ 初始化显式报错、pytest 记 `SKIPPED(env)` 不判 FAIL（AC-144）。
  - ④ EOU 解耦段：主选切换后 EOU 增量识别仍装配 SenseVoice 模型目录，既有 EOU 测试基线零新增失败（AC-147）。
- TC-CHA-08（20261123_fire-red-asr · 状态 `pending-verify`）· 关联 AC-150~153 · batchId `20261123_fire-red-asr-01`。
- **落地回填（2026-11-23 IMPLEMENT）**：IT-21 四段统一落地 `xiaozhi-esp32-server/tests/test_fire_red_asr.py`（12 例全绿）——① 装配段 `TestAssembly_AC151`（三态装配）② VAD 参数段 `TestVadSilence_AC152`（600ms 装配 + 合成音频 <600ms 不切句 / ≥600ms 切句，替身 ORT 能量驱动 + 真实 opus 编解码）③ 真实模型推理段 `TestRealModelInference_AC150`（模型在位实跑 16k wav 非空中文断言 + U-1 耗时留证；缺失 SKIPPED(env)，环境变量 `XIAOZHI_FIRE_RED_ASR_MODEL_DIR` 指向）④ EOU 解耦段 `TestEouDecoupling_AC153`（增量识别装配 EOU 配置的 SenseVoice 目录、不触 FireRedASR）+ `TestMissingModel_AC150`（缺失抛错含指引）。全量回归：新增 12 例全绿，既有失败/错误集合与主干基线逐条一致（39 项均为主干既有，本需求零新增回归）。

> 缺口 0（2026-11-23 CHK-1~3 / DEC-1~3 全部按推荐裁定）：模型缺失 ⇒ 初始化抛错不隐式回退；模板默认保持 SherpaASR（真实模型推理档本机运行配置切换）；VAD 600ms 模板与运行配置都改；真实模型在位实跑 / 缺失 `SKIPPED(env)`。
## 20261123_idle-emote-return 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- **IP-22 单定时器两档续订时序链路**：会话活跃活动（上行语音帧 / 文本 / 任一下行帧）→ 复位（表情档未触发启动 10s；已触发启动剩余 voice_timeout−10s）→ 静默 10s 到点推送倾听基线 LISTENING（会话保持运行、监听不停止）并续订退出档 → 持续静默至 voice_timeout → 投空闲超时 → 退出回钟表态。跨单元耦合点＝固件会话应用单定时器两档机制 × 状态机空闲超时迁移 × 表情视图推送门面，共同决定「先回表情、后退出」时序正确性与回退后新表情覆盖。
- **IT-22**（host 纯逻辑 + 静态断言；embedded2；**测试类已回填**：`xiaozhi-esp32-embedded2/test/xiaozhi/test_idle_two_stage.cc`（ctest 条目 `xiaozhi_idle_two_stage`，7 用例全绿，run_all_host_tests.sh xiaozhi））：①最后活跃活动 +10s 断言表情档装载与到点动作 = 表情回退、会话不退出（AC-154、AC-155，用例 test_ac154_emote_stage_armed_at_10s）；②活跃活动复位回表情档、到点不回退（AC-154 复位支，test_ac154_activity_resets_fired_flag）；③回退 → 复位 → 再回退档位序列可重复、无残留状态（AC-156，test_ac156_recover_then_fallback_again）；④两档并存：续订退出档时长 = voice_timeout−10s、到点动作 = 既有退出语义、表情档不重复触发（AC-157，test_ac157_two_stage_series_exit_after_emote / test_ac157_exit_stage_no_rearm_of_emote / test_ac157_exit_remainder_tracks_voice_timeout）；⑤voice_timeout ≤ 10s 边界跳过表情档直接退出档（AC-157 边界支，test_ac157_boundary_voice_timeout_le_emote_silence）+ 复位点唯一静态断言（`esp_timer_create` 中 idle 定时器实例唯一 `xiaozhi_idle`（xiaozhi_app.cc:259，另一 revert_timer_ 为既有暂态表情机制）、`ResetIdleTimer` 定义唯一（:1086）、gate 装载调用仅复位与续订两处——grep 取证 2026-11-23）。
- **IT-22⑥**（20261124 真机缺陷修复轮）：底噪不构成活跃活动——moe 真机底噪画像（增益后峰值 ≈850~1150、RMS ≈0.006）连续序列喂 speech_vad 断言恒不 speaking（即上行语音帧门控不复位空闲计时）；真语音 RMS（包络过 0.07）在 attack 窗内转 speaking（即照常复位）、静音释放后滞回不悬挂。验证手段：host 用例（`test_idle_two_stage.cc` `test_ac154_noise_floor_never_resets_idle`，speech_vad 纯逻辑直喂，speech_vad.c 并入测试目标）。
- TC-CHA-01（20261123_idle-emote-return · 状态 `done`）· 关联 AC-154~AC-157 · batchId `20261123_idle-emote-return-01` · 测试类 `test_idle_two_stage.cc`（host 机制侧全部承载，无真机运行级条件项）。
- TC-CHA-02（20261123_idle-emote-return 真机缺陷修复轮 · 状态 `done`）· 关联 AC-154 · batchId `20261123_idle-emote-return-02` · 测试类 `test_idle_two_stage.cc` 追加 IT-22⑥ 用例（speech_vad.c 并入 host 测试目标）；真机复验（10s 出 `emote=LISTENING`、30s 退出回钟表）为运行级条件项，交用户 ⑤ 验收执行。

> 缺口 0（2026-11-23 CHK/DEC 全裁定后冻结）：IP-22 为本需求唯一新增跨单元集成点，IT-22 五段断言已定且已按「单定时器两档续订」裁定口径回写；voice_timeout ≤ 10s 边界支与复点位唯一静态断言属机制侧判定，真机观测不涉及（本期不做项无新增）。

## 20261123_interrupt-audio-continuity 集成点增量（SPEC 出口冻结）

- **IP-23 打断音频流连续性（server ↔ embedded2）**：设备播报中用户开口 → 语音帧持续上行（服务端缓冲积累）→ barge-in abort 往返 → tts stop → listen start → 用户继续/完成话轮 → ASR 提交。断言：打断期语音与打断后语音全部出现在提交文本/音频中，无一段被状态信号清空或排空。
- **IT-23**（服务端 pytest 为主 + 固件 host 单测；测试类已回填：①②③ `xiaozhi-esp32-server/tests/test_interrupt_audio_continuity.py`（6 用例全绿），④ `xiaozhi-esp32-embedded2/test/xiaozhi/test_uplink_flush_gate.cc`（3 用例全绿））：① `listen start` 前注入语音帧 → `listen start` → stop 提交含该语音（AC-158）；② barge-in 中断 TTS 后继续注入语音 → 提交正常、EOU arbiter 已复位（AC-159）；③ 唤醒后 2s 内注入语音 → 照常积累可提交（AC-160）；④ host 单测：AEC 板 tts stop 无 flush/Reset 调用、非 AEC 板保留（AC-161）。
- TC-CHA-09（20261123_interrupt-audio-continuity · 状态 `done`（测试类已回填实跑全绿））· 关联 AC-158~163 · batchId `20261123_interrupt-audio-continuity-01` · 对端需求份回写：`spec.md` F-26（F-CHA-01）。

## 20261124_self-echo-loop 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- **IP-24 回声自打断死循环抑制链路（board-moe ↔ xiaozhi-service 固件 ↔ server）**：板级参考校准与增益时序（board-moe AC-25 修订 / AC-26）→ AEC 消回声质量 → 回声相关守卫第六道闸（AC-165，板级互相关峰值跨层查询）→ 服务端 tts stop 后回声窗（AC-164）——四道共同决定「tts stop 后回声尾是否被识别成新话轮」与「播报期残留是否误 abort」。跨单元耦合点＝board-moe 校准/增益参数 × 固件门控判定 × 服务端 VAD 话轮判定。
- **IT-24**（服务端 pytest + 固件 host 单测 + 静态断言；测试类已回填：① `xiaozhi-esp32-server/tests/test_echo_window.py`（8 用例全绿），② `xiaozhi-esp32-embedded2/test/codec/test_barge_in_abort.cc::test_barge_in_echo_corr_guard`（0.6 拦截 / 0.5 边界拦截 / 0.3 放行 / 0.0 放行 + 既有五道门用例零回归），③④ `xiaozhi-esp32-embedded2/test/codec/test_mic_gain_gate.cc`（T44，`ShouldRecoverMicGain` 五组）+ `xiaozhi-esp32-embedded2/test/xiaozhi/test_tts_stop_gate.cc`（4 用例全绿）+ 静态 grep（`kRefCalAcceptCorr=0.50f`、`LastEchoCorrPeak` 接线、`kStatWindowSamples=16000*30`、mic_slot 统计行）+ `XIAOZHI_BOARD=moe idf.py -B build_moe build` 退出码 0 已实跑）：① 服务端：tts stop 后回声窗内注入含语音音频帧 → 断言不置 client_have_voice、不提交 stt；窗满后注入 → 正常起话轮提交（AC-164）；② 固件 host 单测：起音批次相关峰值 0.6 注入断言拦截、0.3 断言放行、既有五道门用例零回归（AC-165）；③ 静态断言：board-moe `kRefCalAcceptCorr`=0.50、增益恢复窗常量与守卫分支在位、`ShouldTriggerBargeIn` 第六参数接线（AC-165 + board-moe AC-25/AC-26）；④ **tts stop 幂等（AC-166）**：host 单测（重复 stop 第二次不再执行 StopOutput/listen start）+ 静态断言（幂等守卫分支、采集热路径日志降频常量、三案区分埋点在位，board-moe AC-27）；⑤ 真机运行级观测（回声尾不再触发同句重播、播报期零误 abort、**打断后语音可提交**）为条件项，归真机验收（不满足记 `SKIPPED(env)`，不判 FAIL、不以静态断言顶替）。
- TC-CHA-10（20261124_self-echo-loop · 状态 `done`（测试类已回填实跑全绿：服务端回声窗 8 例 + 固件第六闸/恢复窗/stop 幂等 host 用例 + moe 构建 EXIT=0；服务端全量回归 13 failed + 26 errors 与主干基线逐字一致零新增；⑤ 真机三项条件项待用户复测））· 关联 AC-164、AC-165、AC-166 + board-moe AC-25/AC-26/AC-27 · batchId `20261124_self-echo-loop-01`。

> 缺口 0（已裁定冻结，2026-11-24 用户「按原 9 条执行」）：IP-24 为本需求唯一新增跨单元集成点，IT-24 五段断言已定；真机运行级属执行策略条件项。
## 20261125_afe-wake-bargein 集成点增量（SPEC 出口）

- **IP-25 唤醒词检测 → 播放期打断 → 服务端 abort（embedded2 ↔ server）**：TTS 播报中 AFE 内置 wakenet 在 AEC 后信号检出唤醒词 → `WakeCallback` 置 barge-in 标志 → 采集任务门控判定（playing / 播放期命中 / 每轮一次）→ `SendAbortSpeaking(kNone)` → 服务端 `handleAbortMessage` 置 `client_abort` + `tts stop` + 清队列；同时 VAD 起音路径不再发 abort、上行语音活动信号照常产出（F-6）。跨单元耦合点＝AFE wakenet 回调 × xiaozhi_app 打断动作 × 服务端 abort 受理。
- **IT-25**（host 纯逻辑 + 静态断言 + 服务端 pytest；③ IMPLEMENT 已回填测试载体与实跑结论）：① host 门控 `embedded2/test/codec/test_barge_in_abort.cc::test_barge_in_trigger_by_wake`（唤醒标志 + 播放中 ⇒ 打断，AC-101/AC-168；CTest 名 `barge_in_abort`，统一入口 `./test/run_all_host_tests.sh codec` 实跑 OK）；② 静态断言（`grep`；20261125_vad-bargein-cleanup 更新 + 20261125_wake-bargein-bypass-gates 补充）：`xiaozhi_app.cc` `enable_wakenet=true` + `SetWakeCallback` + `OnAfeWakeBargeIn` 在位、**应用层无 VAD 边沿回调订阅/处理函数**（AC-168）、**打断判定调用点恒传放行值**——`in_aec_distrust_window` 传 false 且无静默窗计算、`afe_feed_overflow_recent` 传 false、`echo_corr_peak` 传 0.0f（无 `LastEchoCorrPeak` 喂入）、打断动作块无 `BargeInBlockedByMicSaturation` 调用（AC-145/146/147/149 落地不喂入）；引擎内部 `afe_audio_engine.cc` 的 `vad_debouncer_` 与门控纯函数/常量仍在（资产化）、`music_playback_app.cc` 无 VAD→打断直连（AC-101/AC-168/AC-169）；③ 服务端 `tests/test_full_duplex_abort_it.py` + `tests/test_interrupt_audio_continuity.py`（esp 环境实跑 8 passed，abort 语义零回归，AC-167）；④ 静态断言：`afe_audio_engine.cc` wakenet 未物化仅 `cfg->wakenet_init=false`、无 VAD→打断回退分支（AC-169）。真机播报中喊唤醒词打断为运行级条件项（`SKIPPED(env)`，不判 FAIL）。
- TC-CHA-11（20261125_afe-wake-bargein · 状态 `pending-impl-sync`）· 关联 AC-101、AC-144~147、AC-149、AC-167~169 · batchId `20261125_afe-wake-bargein-01` · 对端需求份回写：`spec.md` F-18（F-CHA-05）。
- TC-CHA-12（20261125_vad-bargein-cleanup · 状态 `pending-impl-sync`）· 关联 AC-168 · batchId `20261125_vad-bargein-cleanup-01` · 对端需求份回写：`spec.md` F-18（F-CHA-07）；IT-25 断言②更新（应用层无 VAD 回调、引擎内部保留）。

> 缺口 0：IP-25 为本需求唯一新增跨单元集成点，IT-25 四段断言已定（机制侧 host/静态/服务端 pytest 全覆盖）；真机唤醒打运行级属执行策略条件项。服务端 AC-102 即时 abort 口径本期零变更（IT-25③ 复用既有用例）。
- TC-CHA-13（20261125_wake-bargein-bypass-gates · 状态 `pending-impl-sync`）· 关联 AC-145、AC-146、AC-147、AC-149 · batchId `20261125_wake-bargein-bypass-gates-01` · 对端需求份回写：`spec.md` F-18（F-CHA-08）；IT-25 断言②补充调用点放行值静态断言；host 门控既有用例零改动零回归（纯函数资产化）。

## 20261128_speaking-half-duplex-wake 集成点增量（SPEC 草稿，待裁定）

- **IP-25 播报期半双工 + 唤醒打断全链路（embedded2 ↔ server）**：服务端下发 `tts start`/音频 → 设备停止上行（AC-170）→ 板级裸麦 wake 检出唤醒词 → `abort(wake_word_detected)` + `listen.detect` 上送 → 服务端 `handleAbortMessage` 置 `client_abort`、下发 `tts stop` → 设备恢复上行续听（AC-171）。跨单元耦合点＝板级 wake 命中时机 × 设备上行抑制门控 × 服务端 abort 处理 × 续听恢复。
- **IT-25**（待实现回填）：① 设备日志断言播报期上行帧计数 = 0、`tts stop` 后 > 0（AC-170/171）；② 播报期注入唤醒词音频 → 设备 `[wake] detected` + 上行 abort(reason=wake_word_detected) + 服务端 `client_abort` 置位 + `tts stop`（AC-172）；③ 静态 grep 上行抑制分支无 `aec_capable` 放行、唤醒检测白名单含播报态（AC-170/173）；④ 既有 host ctest + 服务端 pytest 全绿（AC-174）；⑤ QEMU 连带断言（CHK-11 取 A 后填）。
- TC-CHA-10（20261128_speaking-half-duplex-wake · 状态 `draft` · 关联 AC-170~174 · batchId `20261128_speaking-half-duplex-wake-01`）· 对端需求份回写：`spec.md` F-18（F-CHA-09）。

> 缺口 0（2026-11-28 CHK-8~11 / DEC-4 全取 A 裁定后冻结）：IP-25 为本需求唯一新增跨单元集成点，IT-25 五段断言已定（待 ③ 回填测试类与实跑）；qemu 连带断言随 CHK-11 取 A 纳入 IT-25 ⑤。

### IT-25 回填（2026-11-28 阶段 B 实跑）
- ① 播报期上行帧计数 = 0：静态断言通过（`audio_uplink_gate.h` 播报期无条件抑制、`xiaozhi_app.cc` 抑制分支不 Read）；真机日志锚点待 ⑤ 补跑。
- ② 唤醒命中帧序列（abort(wake_word_detected) + tts stop + 重走 StartChat）：服务端 `tests/test_full_duplex_abort_it.py` + `test_interrupt_audio_continuity.py` 定向 9 passed（AC-102 零回归）；设备侧 `[wake] detected` / `EmitWakeRequest → StartChat` 静态断言通过。
- ③ 静态 grep：上行抑制无 AEC 放行分支、无 AFE 唤醒回调注册点、wake 播报态开检测钩子在位、moe 播报期不 duck——全通过。
- ④ host 全量：25 模块绿；`clock_pack_roundtrip` SKIPPED(env)（`ModuleNotFoundError: build_clock_theme`，既有环境问题、clock 文件未改动）；moe 构建 EXIT=0。
- ⑤ QEMU：qemu 板构建 EXIT=0；真机运行级（设备实际播报期喊唤醒词）条件项登记待补（需真机 + 声卡注入，环境不可得）。
- TC-CHA-10 状态：`implemented`（T69~T74 + wake/T60/61 + board-moe/T45/46 + qemu/T16 全勾选；真机 ⑤ 条件项待补）。

## 20261128_tts-language-route 集成点增量（SPEC 步骤 5 · 待裁定）

> 缺口 0：本需求唯一新增跨单元集成点为 IP-26（配置段 → 会话语言 → TTS 装配 → 角色音色叠加），IT-26 断言已定；路由为服务端内部链路，设备端/移动端零改动，无跨设备集成点。

### IP-26 语言路由配置 → 会话语言 → TTS 实例装配 → 角色音色叠加 ｜ P1 ｜ 服务端 pytest【装配链档】｜ [← 20261128_tts-language-route]
- 链路：本地配置 `tts_language_route` 段 → hello 帧 `client_language`（F-24 既有）→ 连接初始化装配点查 `routes[language]` → 选定 TTS 配置名 → `initialize_tts` 创建 provider → 角色 VOICE_MAP 覆盖音色 → 会话播报使用该实例 ｜ [← 20261128_tts-language-route]
- 真实依赖：真实配置字典注入（内存 fixture，不写运行配置）；真实 `initialize_tts` 装配函数；provider 创建用替身工厂记录被选配置名（不发起真实网络合成）；角色映射用既有 `resolve_voice` 纯函数。
- 断言：① 开关关闭/缺段时被选配置名 == 既有 `selected_module.TTS`（AC-176）② `language=en` + 映射命中时被选名 == `en` 映射值、`zh`/缺字段/非法值/无映射时被选名 == `default`（AC-177，四组）③ 同连接多轮播报实例对象同一、新连接按新语言重选（AC-178）④ 失效映射名回落默认且 warning 日志含语言 id 与失效名（AC-179）⑤ 角色映射在选中 provider 内覆盖音色、与语言选路正交（AC-179/F-20）⑥ 英文映射项配置静态断言指向本地 Kokoro v1.0 配置（`sherpa_onnx` + `model_type: kokoro` + 仓库内权重）、非云端 provider、非中文音色标识（AC-180）⑦ 协议帧格式与设备侧零改动 grep（AC-181）。断言共 7 组。
- 为什么单元测试抓不到：`initialize_tts` 单测只验「给定配置名能创建 provider」，语言路由单测只验「给定语言与映射得配置名」；两者接起来「查表结果是否真被装配点消费、角色叠加是否在选中 provider 内生效、失效回落是否真走到默认实例」各侧单测各自绿也可能断链。
- 装配同构声明：本 IT 跨「配置字典 → 会话对象 → 装配函数 → provider 工厂 → 角色映射」多跳，测试装配须走真实连接初始化调用路径（不直接调 `routes[language]` 后手工喂给 `initialize_tts`），provider 工厂替身只替换最终创建动作、记录入参，其余各跳与生产同构；配置用本地内存 fixture 而非改运行配置文件（生产读同一结构字典，读文件不是本 IT 的被测行为）。
- 档位说明：【装配链档】断言的是服务端**内部装配链**消费行为的正确性（给定配置与语言是否选出并装配正确实例），不涉及外部系统产出义务；英文音色真实合成的产出义务由 AC-180 用**仓库内本地 Kokoro v1.0 权重实跑**收口（完全离线、零凭证依赖，无 `SKIPPED(env)` 豁免），作为 AC-180 派生的单元测试/本地实跑脚本验证，不在本 IT 范围。
- 真实依赖补充：AC-180 的本地实跑使用 `models/kokoro-multi-lang-v1_0/` 现成权重（310 MB ONNX + `lexicon-us-en.txt` + `espeak-ng-data`），断言英文文本产出音频非空 + 英文 sid 生效 + RTF 实测记录；冷加载与 sid 确认在 ③ IMPLEMENT 收口。

- 测试类：`tests/it/test_tts_language_route_it.py`（IP-26 断言①~⑦：装配走真实 `ConnectionHandler._initialize_tts` / `_tts_config_for_role` 路径，provider 工厂替身只记录被选配置名；断言③复刻生产 `self.tts is None` 守卫验证会话级实例稳定；断言⑤验角色音色在选中 provider 内正交叠加）；单测档另见 `tests/test_tts_language_route.py`（AC-176~181，含 AC-180 本地 Kokoro 真实合成实跑）；状态 `已回填（2026-11-28）`。
- TC-CHA-14 状态：`implemented`（IT-26 七组断言已回填测试类并实跑 7 passed；AC-180 本地 Kokoro 英文合成实跑通过，172,740 B wav，load 2.6s / synth 4.61s，sid=0；无凭证依赖、无 `SKIPPED(env)` 豁免）。
- TC-CHA-15（20261128_tts-language-route/7b 裁定回流 · 状态 `pending-impl-sync`） · 方向 澄清/决策回写→设计 · 变更项：CHK-14 定稿「英文真实合成无凭证 `SKIPPED(env)`、配置静态断言为机器必过项」——IT-26 断言⑥与档位说明草稿已按此口径落定，无需改写；DEC-7 定稿会话级路由，IT-26 断言③「同实例不变/新连接重选」与之一致 · 原因：用户 2026-11-28「确认」＝全部按推荐 · 关联 AC-178、AC-180 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-12 · **CHK-14 口径已被 TC-CHA-17 推翻**。
- TC-CHA-17（20261128_tts-language-route/DEC-8 推翻重裁 · 状态 `pending-impl-sync`） · 方向 用户纠偏→设计 · 变更项：IT-26 断言⑥改指本地 Kokoro v1.0 配置静态断言、档位说明改为「本地实跑收口 AC-180、无 SKIPPED(env) 豁免」、新增真实依赖补足段（仓库内权重）· 原因：用户 2026-11-28「不使用 qwen3tts，使用本地模型」并拍板候选 A · 关联 AC-180 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-14。

## 20261129_single-asr-turn-end 集成点增量（SPEC 步骤 5 · CHK 待裁定）

> 缺口 0：本需求唯一新增跨单元集成点为 IP-27（ASR 输出文本 → EOU 判停 → 撤回窗 → 送大模型入口，provider 无关），IT-27 断言已定；判停与识别均为服务端内部链路，设备端/移动端零改动，无跨设备集成点。IP-13（两段判停）保留历史交付留档并被 IP-27 取代，不作为现状断言来源。

### IP-27 ASR 输出文本 ↔ EOU 判停 ↔ 撤回窗 ↔ 送大模型入口 ｜ P1 ｜ 服务端 pytest【provider 无关统一链路直送】｜ [← 20261129_single-asr-turn-end]

- 链路：ASR provider 输出文本（本地流式逐帧 state 增量 / 本地离线 / 云端流式均为替身）→ 文本喂 EOU 判停（替身）→ 撤回窗确认 → 同一份文本直送 `startToChat`（跳过二次识别）；撤回窗内新帧撤销判定结论、续喂同一 stream（不重置 state、不丢已喂音频）；云端 S2S 不走本链路 ｜ [← 20261129_single-asr-turn-end]
- 真实依赖：真实判停仲裁器与既有 `startToChat` 装配；流式 ASR 与 EOU 以替身（L1 纪律——不加载真实模型权重、不联网、不占 8000/8003/8013）。
- 断言：① 长句含 ≥2 次中途停顿被完整识别为一次输入（AC-89）② 停顿窗内零送大模型调用、零 TTS 起播（AC-90）③ 判停通过时送大模型文本与判停所用 ASR 文本逐字一致、判停后零二次识别调用（AC-182/AC-183）④ 每帧只喂入一次、中途停顿不触发全量重识别（本地流式档，AC-184）⑤ 撤回窗内新帧撤销判定结论、续喂同一 stream 且 state 不重置、旧文本不进对话（AC-185）⑥ EOU 故障注入回退静音阈值、ASR 空文本不送大模型（AC-92/AC-186）⑦ 无 `incremental_asr` 调用点与文件、判停决策含文字来源标识（AC-187/AC-94）⑧ 流式 provider（本地流式/云端流式）走「输出文本 → EOU → 直送」链路、原 provider 在位、云端 S2S 不经过 EOU 判停（AC-188/DEC-1/DEC-2）⑨ **非流式 provider（无 `current_text()`，如 `qwen3_asr_flash`/本地离线）不装配 `TurnTakingArbiter`、零 `recognize`/`current_text` 调用、零 `AttributeError` 降级，上行音频走既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat` 提交一次（AC-189，2026-11-29 纠偏回流）**——断言 9 组
- 为什么单元测试抓不到：判停跨「逐帧喂入 → state 增量解码 → EOU 评估 → 撤回窗 → 文本直送 → 送大模型入口」多环节状态机与时序；单元测试无法证明停顿窗内确实零提交、每帧确实只喂一次、撤回后 state 确实不重置、送大模型文本确实与判停文本同源。
- 装配同构声明：走生产判停链路与既有 `startToChat` 入口路径；流式 ASR / EOU 以 fixture 替身，但不得桩掉撤回窗计时、逐帧喂入计数与提交去重逻辑；与 IP-11/IP-12 无下行契约交集，不桩切句真源。
- 测试类：`tests/test_single_asr_turn_end_it.py`（4 例全绿：断言①~⑦统一链路 + ⑤撤回续喂 + ⑥失败路径 + ⑧provider 矩阵/S2S 排除；落 tests/ 根级而非 tests/it/——本点为替身装配、不占端口/不起服务，与 tests/it/ 全栈真实进程 fixture 不同构；合成时钟 60ms/帧驱动判停阈值与撤回窗）；单测档另见 `tests/test_turn_taking.py`（AC-89~94/182~187/183/185 改写与新增）、`tests/test_eou_provider.py`（AC-92 故障注入）、`tests/test_sherpa_streaming.py`（流式 provider 逐帧喂入/累计文本 4 passed 1 skipped，真实模型权重档 `SKIPPED(env)`）；断言⑨非流式退化由 `tests/test_nonstream_eou_fallback.py` 落地（3 例：装配门禁 + 流式回归 + 既有静音阈值提交计数），本轮实测全绿。状态 `③ IMPLEMENT 已回填，原 4 passed + 断言⑨ 3 passed`。
- 变更记录：TC-CHA-18（`20261129_single-asr-turn-end`/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 需求→设计 · 变更项：新增 IP-27/IT-27（provider 无关统一链路直送，8 组断言）、IP-13 断言按 F-16 改写同步更新 · 原因：用户要求流式输出文本直接喂 EOU、说完直送、不要双模型；DEC-1/DEC-2 裁定原 provider 保留但路径统一、云端流式同链路、S2S 暂不处理 · 关联 AC-89、AC-90、AC-92、AC-94、AC-182~188 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-15。
- TC-CHA-19（20261129_single-asr-turn-end/全闭环裁定回写 · 状态 `pending-impl-sync`） · 方向 澄清/决策回写→设计 · 变更项：CHK-1/CHK-2 定稿「直送文本取判停当刻最新累计文本、与 EOU 同源；判停用原始文本、送大模型走既有封装」——IT-27 断言③（送大模型文本与判停文本逐字一致）已覆盖该口径无需改写；契约冻结 · 原因：用户 2026-11-29「确认」＝6 条全闭环 · 关联 AC-183、AC-94 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-16。
- TC-CHA-20（20261129_nonstream-eou-fallback/用户纠偏回流 · 状态 `pending-impl-sync`） · 方向 用户纠偏→设计 · 变更项：IP-27 断言⑧收窄为流式 provider、新增断言⑨非流式 provider 不装配仲裁器 + 退化既有静音阈值上传 + 零 `recognize`/`AttributeError`；测试类落 `tests/test_nonstream_eou_fallback.py` · 原因：qwen3_asr_flash 实测 `AttributeError: recognize` 触发降级与二次识别，用户裁定不支持流式的退化停顿阈值上传 · 关联 AC-182、AC-189 · batchId `20261129_nonstream-eou-fallback-01` · 对端需求份回写：`spec.md` F-CHA-17。

## 20261129_wake-response-policy 集成点增量（SPEC 出口冻结）

> 缺口 0：本需求唯一新增跨单元集成点为 IP-28（abort 快照 → detect 分档 → 双路径 → 续听）；分档与合成均为服务端内部链路，设备端/移动端零改动、协议帧零变更，无跨设备集成点。

### IP-28 abort 快照 ↔ 唤醒分档 ↔ 实时"我在"/大模型双路径 ↔ 播后续听 ｜ P1 ｜ 服务端 pytest【分档路由档】｜ [← 20261129_wake-response-policy]

- 链路：播放中 `abort` 受理（清 `client_is_speaking` 前写 `was_speaking` 快照）→ `listen.detect` 受理（读快照 + 按 `now - last_interaction` 分档）→ 非久别档（含 `was_speaking=true` 强制）走实时 TTS"我在"（零 LLM/零 wav、不写对话历史）/ 久别档走大模型简短招呼 → `tts stop` 后既有 `listen start(auto)` 续听 ｜ [← 20261129_wake-response-policy]
- 真实依赖：真实 `handleAbortMessage` / `ListenTextMessageHandler.handle` 装配与既有 TTS 文本直播路径（`speak_txt` 语义）；LLM 与合成 provider 以替身（L1 纪律——不联网、不占 8000/8003/8013、不起外部服务）；续听分支以静态断言核既有逻辑在场。
- 断言：① 播放中→abort→detect 序列：`was_speaking` 快照写入值 = abort 前 `client_is_speaking`、detect 读到后即清、大模型调用 0、合成文本"我在"提交 1（AC-190）② 非久别档短间隔/正常 wake：大模型调用 0、wav 快速应答 0、对话历史条数不增、合成文本恒"我在"（AC-191/AC-65）③ 阈值边界：3h59m/同日/字段缺失/非整数/未来时刻走非久别（TTS"我在"、LLM=0），4h01m/跨日走久别（LLM=1、wav=0）（AC-192/AC-66）④ 久别档上下文含时间戳原样值 + "简短"指引句 + 保留既有语气约束、大模型对白恰 1 次（AC-64/AC-193/AC-67）⑤ `tts stop` 后续听分支静态断言在场、零新增下行帧类型、F-11 派生用例复跑全绿（AC-194）⑥ TTS 合成异常注入：告警 + 静默 `tts stop`、不调大模型兜底、唤醒受理不失败（AC-195 失败语义）⑦ 全量 pytest 失败集合与主干基线一致零新增、设备端/移动端零改动静态确认（AC-195）——断言 7 组。
- 为什么单元测试抓不到：快照跨 abort/detect 两个 handler 的连接上下文传递、分档判定跨时钟与多来源字段、双路径调用次数互斥与续听复用跨服务端下行与设备消费；单测只能证单 handler 分支，串起来才可见"播放中打断是否因快照丢失而误走大模型"与"两路径是否恰好一条生效"。
- 装配同构声明：走生产 `handleAbortMessage` → `ListenTextMessageHandler.handle` 调用序列与既有 `speak_txt`/`_build_wake_greeting` 路径；LLM/TTS provider 替身只替换最终外部调用并记录入参，不桩掉快照读写、分档判据与路径互斥逻辑；时钟以 fixture 注入固定 now，不依赖真实时间流逝。
- 测试类（已 ③ IMPLEMENT 回填 2026-11-29）：`tests/test_wake_response_policy.py`（IP-28 断言①~⑦ + AC-190~195 带号，13 passed）；断言⑦基线对账——全量 pytest 失败集合与合并后主干 `d88c352c` 逐条一致（45 条既有失败/错误两边完全相同、零新增零消失），同步改写两处旧口径残留：`test_wake_interaction_memory.py`（AC-64~68 招呼档断言落久别场景 VALID_TS=2 天前、无记录⇒非久别"我在"）与 `test_chat_music_pump_it.py` 两用例（久别场景复验大模型招呼链路）。本点为替身装配、不占端口/不起服务，落 `tests/` 根级。
- 变更记录：TC-CHA-21（`20261129_wake-response-policy`/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 需求→设计 · 变更项：新增 IP-28/IT-28（七组断言）、矩阵行；IP-10（时间戳注入↔预生成禁用↔大模型）在久别档仍有效、非久别档由 IP-28 取代其"一律大模型"口径 · 原因：用户两轮需求反转 F-13 冻结口径；CHK-1~4/DEC-1~2 按「确认」全取推荐 · 关联 AC-64、AC-65、AC-66、AC-190~195 · batchId `20261129_wake-response-policy-01` · 对端需求份回写：`spec.md` F-CHA-18。

### IP-29 离线唤起本地播报 ↔ 10s 定时器 ↔ 既有回钟表事件 ｜ P1 ｜ host 纯逻辑 + QEMU 运行级条件项 ｜ [← 20261130_offline-wake-prompt]

- 链路：唤起 → `StartChat` 判 `kCloudDown && !OpenSession() && is_wake` → `PlayPrompt(kNetworkUnavailable)` 本地 Opus 播报（资源形态经 20261201 改为 assets ogg 文件，播完回调装 10s 一次性定时器）→ 到点 `StopChat()` + 投 `kAppEventBase::kXiaozhiIdleTimeout` → 既有状态机 `kAiChatting→kClock` + AppManager `Resume(clock)` ｜ [← 20261130_offline-wake-prompt / 20261201_offline-prompt-asset-ogg]
- 真实依赖：真实 `PlayPrompt` 端口分派、真实 `Storage::file()` 从 `/assets` 读 ogg（片内栈整段预读 <8KB）、真实 OGG 容器解析与 `esp_opus_decoder`/OGG simple decoder 解码（独立 PSRAM 栈播放任务、纯内存解码不读 flash）、真实 `esp_timer` 一次性装载、真实 `framework::DeliverPcm()` 输出链路、真实状态机 `kXiaozhiIdleTimeout` case 与 AppManager 生命周期；本地语音资源为 `assets` 分区内构建期预置的 24kbps `.ogg` 文件（约 6.8KB，非运行时生成、可独立替换）；QEMU 运行级以无服务端离线场景实跑（不联网、不占 8000/8003/8013）。
- 断言：① 离线失效分支触发本地播报调用、codec 输出非空（AC-196）② 定时器装载发生在播报结束回调、超时固定 10000ms、播报中未启动（AC-197）③ 到点 `StopChat()` + 投 `kXiaozhiIdleTimeout`、状态机迁 `kClock`、`Resume(clock)`（AC-198）④ 播报期 TTS 到达 / 用户退出 → 停播 + 取消定时器、无双路叠加（AC-199）⑤ 在线分支与两档 idle 计时零回归、全量 host/pytest 零新增失败（AC-200）⑥ ogg 资源码率/帧长/尾部≤100ms、codec 波形收尾、代码无裸帧常量、预读不在 PSRAM 栈（AC-201）——断言 6 组。
- 为什么单元测试抓不到：播报结束→定时器装载的时序、播报与 TTS 两路 codec 占用互斥、到点事件跨应用/状态机/AppManager 三层接续；单测只能证单环分支，串起来才可见"10s 是否从播报结束起算"与"到点是否真回钟表而非卡在会话态"。
- 装配同构声明：host 用例走生产 `PlayPrompt` 分派 + 定时器纯逻辑（超时值/装载时刻断言）；QEMU 走真实离线唤起全链路，不桩掉状态机与 AppManager；资源不可读 / 播放失败的降级分支以注入桩验证定时器仍装载。
- 测试类（③ IMPLEMENT 已回填）：
  - `xiaozhi-esp32-embedded2/test/xiaozhi/test_offline_prompt_gate.cc`：host 纯逻辑（AC-196 资源体积/元数据 → ogg 容器断言、AC-197 超时 10s 常量 + 仅播报结束装载、AC-199 互斥/抢占、AC-196 降级仍装载、AC-201 ogg 资产 + 零裸帧引用），CMake `xiaozhi_offline_prompt_gate` 注册；实测 2026-12-02 `xiaozhi` 模块 ctest 11/11 PASS（T103）。
  - `xiaozhi-esp32-embedded2/test/boot/run_offline_prompt_e2e.sh`：QEMU 离线场景运行级（BUILD_DIR=build_qemu_idf、QEMU_NET=user 无 hostfwd、REPL 5598），断言 AC-196/197/198 行为锚点 + AC-201 ogg 资产锚点 + AC-202 交错重复唤起零 handle(0)。本环境 2026-12-02 实跑：REPL 就绪、应用与主轴 Clock 均就绪、wake 已触发，但设备未绑定（`ws_token` 空）走绑定/OTA 分支而未进 `kCloudDown` 离线播报 → 行为锚点超时按 `SKIPPED(env)` 退出码 77，不虚报 FAIL；真机复现待人工执行。脚本修正：默认网络由 `-nic none` 改 `-nic user`（none 不创建 openeth 设备致 `emac_opencores_init()` abort，已修）；端口 5598 合规。
  - 本点为设备端内部链路、不占 8000/8003/8013/5557（REPL 用 5598，5590–5599 纪律段）。
- 变更记录：TC-CHA-22（`20261130_offline-wake-prompt`/SPEC 增量日志 · 状态 `done`） · 方向 需求→设计 · 变更项：新增 IP-29/IT-29（五组断言）、矩阵行 · 原因：用户「离线唤起提示、提示完 10s 回钟表」拍板 B 本地语音 + 播报后起算 · 关联 AC-196~200 · batchId `20261130_offline-wake-prompt-01` · 对端需求份回写：`spec.md` F-CHA-19。
- 变更记录：TC-CHA-23（`20261130_offline-wake-prompt`/DEC-9 纠偏轮 · 状态 `done`） · 方向 用户纠偏→设计 · 变更项：IP-29 真实依赖补 Opus 逐帧解码（独立实例/充裕栈），断言①加资源体积静态断言 ≤8KB（AC-196）；其余断言不变 · 原因：用户纠偏裸 PCM 90KB 太大、裁定改 Opus 方案 · 关联 AC-196 · batchId `20261130_offline-wake-prompt-01` · 对端回写：`spec.md` F-CHA-20、`design.md` D-CHA-29。
- 变更记录：TC-CHA-24（`20261201_offline-prompt-asset-ogg` · 状态 `done`） · 方向 用户纠偏→设计 · 变更项：IP-29 链路/真实依赖改为 assets ogg 文件 + 片内栈预读 + 内存 Ogg 解析/Opus 解码；断言①资源形态改为 `/assets/xiaozhi/network_unavailable.ogg`（24kbps/16kHz/mono/60ms、≤8KB、codec 输出非空），**新增断言⑥**（AC-201）：构建期脚本断言码率/帧长/尾部 DTX≤100ms、codec 波形尾部收尾 ≤100ms、host 断言代码无裸帧常量数组引用、预读不在 PSRAM 栈（静态/动态断言）；其余断言②③④⑤不变 · 原因：用户真机反馈"拖音、不清晰"+ 拍板 assets ogg 方案 · 关联 AC-196、AC-201 · batchId `20261201_offline-prompt-asset-ogg-01` · 对端回写：`spec.md` F-CHA-21、`design.md` D-CHA-30、`xiaozhi-esp32-embedded2-api.md` API-CHA-17。

### IP-30 离线提示任务重启 / 服务端 TTS 交错 ↔ OPUS 解码器生命周期 ｜ P1 ｜ 设备端 host 纯逻辑 + QEMU 交错场景【bugfix 回归锁】｜ [← 20261201_opus-dec-lifecycle]

- 链路：离线提示重复唤起（旧播报任务在途再触发 `StartOfflineHint`）→ 新任务前置 cancel 并有界等待 `offline_hint_exited_` → 旧任务确认退出后再拉新任务、独占 `offline_decoder_`；服务端 TTS 到达抢占（`CancelOfflineHint`）→ 播报任务栈内收尾 close；会话侧 AudioInput/AudioOutput 并发 `EnsureAudioReady → ReopenDecoder` 与 `DecodePacketToPlayback` decode 同一专用互斥串行 ｜ [← 20261201_opus-dec-lifecycle]
- 真实依赖：生产 `StartOfflineHint` / `OfflineHintTask` / `ReopenDecoder` / `DecodePacketToPlayback` 装配路径与等待标志、专用互斥本体；host 档以状态机/时序纯逻辑断言（不加载真实解码组件），QEMU 档走真实 OGG simple decoder 播报 + `esp_opus_dec` 下行会话解码全链路；不占 8000/8003/8013/5557。
- 断言：① 旧任务未退出前新任务不拉起（有界等待超时则跳过本轮播报、仅装 10s 定时器，AC-202 + AC-197 降级支）② `offline_decoder_` 的 open/decode/close 不再跨任务并行（收尾 close 在播报任务栈内，AC-202）③ 会话解码器 close-重建与 decode 不并发（同锁串行，AC-202）④ QEMU 离线重复唤起 + TTS 交错场景日志零 `Invalid parameter, handle(0)`（AC-202）⑤ 既有 AC-196~201 行为零回归（含 IT-29 断言组不变）——断言 5 组。
- 为什么单元测试抓不到：竞态窗口在两任务生命周期交错的时序缝隙里（cancel 置位 → 任务收尾 → 成员置空 → 新任务 open）；单线程顺序单测踩不到 TOCTOU，必须并发/交错场景才可见 `handle(0)`。
- 装配同构声明：host 用例直接调生产 `StartOfflineHint`（真实任务门面 Launch、真实等待标志检查、真实互斥锁本体），不桩掉 `offline_hint_exited_` 与专用互斥；QEMU 走真实离线唤起全链路 + 人为重复唤起/TTS 交错注入。
- 测试类（③ IMPLEMENT 已回填 2026-12-02）：
  - `xiaozhi-esp32-embedded2/test/xiaozhi/test_opus_dec_lifecycle.cc`：host 纯逻辑 6 用例（AC-202 ① 重启等待门控 / ② 句柄收敛任务栈 / ③ 同锁守卫），CMake `xiaozhi_opus_dec_lifecycle` 注册；实测 xiaozhi 模块 11/11 PASS（含本组 + offline_prompt_gate）。
  - `xiaozhi-esp32-embedded2/test/boot/run_offline_prompt_e2e.sh`：QEMU 交错场景（REPL 5598，连续两次 wake）断言④零 handle(0)；本环境 2026-12-02 设备未绑定（ws_token 空）wake 未进离线分支，按 `SKIPPED(env)`（同 IP-29）不虚报 FAIL。
- 变更记录：TC-CHA-25（`20261201_opus-dec-lifecycle` · 状态 `done`） · 方向 缺陷修复→设计 · 变更项：新增 IP-30/IT-30（5 组断言）与矩阵行 · 原因：真机 `handle(0)` 竞态复盘，既有 IT-29 单线程时序踩不到并发窗口 · 关联 AC-199、AC-202 · batchId `20261201_opus-dec-lifecycle-01` · 对端回写：`spec.md` F-CHA-22、`design.md` D-CHA-31、`xiaozhi-esp32-embedded2-api.md` API-CHA-18。

## 20261203_wakeword-match-source 集成点增量（SPEC 出口冻结）

> 编号顺延说明（合并主干 `20261203_disable-aec` 后）：本轮 IP-31/IT-31、TC-CHA-26 让与主干需求，整体顺延为 IP-32/IT-32、TC-CHA-27，AC 用 AC-205/206。

> 缺口 0：本需求新增跨单元集成点为 IP-32（设备上报文本 ↔ 服务端匹配集合 ↔ 分流）；匹配集合派生为服务端内部链路（pytest 单测档覆盖），设备端上报文本解析为 wake 组件 host 纯逻辑档，无其它跨设备集成点。

### IP-32 设备唤醒上报文本 ↔ 服务端词文本匹配集合 ↔ 唤醒受理/对话分流 ｜ P1 ｜ server pytest + embedded2 host 纯逻辑【跨组件闭环档】｜ [← 20261203_wakeword-match-source]

- 链路：设备唤醒 → `listen.detect{text=<当前装载模型词文本>}` 上报（wake AC-34）→ 服务端归一后匹配 `core/wake_words.py` 派生集合（AC-205）→ 命中 ⇒ 既有唤醒受理（F-13 分档、零 LLM 路径按档生效）/ 未命中 ⇒ 既有对话链路 ｜ [← 20261203_wakeword-match-source]
- 真实依赖：真实 `ListenTextMessageHandler.handle` 与 `helloHandle.checkWakeupWords` 装配、真实 `core/wake_words.py` 词表派生（wakenet.json 真源）；LLM/TTS 以替身（L1 纪律——不联网、不起服务、不占 8000/8003/8013）。
- 断言：① 派生集合含 wakenet.json 清单全部词文本且随词表加载（AC-205）② 非默认词文本（如「嗨喵喵」）detect 命中：唤醒受理路径 1、大模型调用 0（AC-206）③ 默认词「你好小智」命中零回归（F-13 派生用例复跑）（AC-206）④ 清单外文本走对话链路（LLM 收到该文本）（AC-206）⑤ 运行时 config `wakeup_words` 读取点静态断言为 0（AC-205）⑥ 设备端上报文本解析纯逻辑：持久化值优先 → 默认词文本兜底（原始词值仅日志展示）→ 空串不持久化（wake AC-34，host 档）——断言 6 组。
- 为什么单元测试抓不到：匹配集合真源在 `core/wake_words.py` 模块单例、消费点横跨两个 handler，静态清单漂移类缺陷只在「集合来源 vs 判定消费」串起来时可见；设备端持久化-上报链与 server 匹配集合同源性同理。
- 装配同构声明：走生产 detect 受理调用序列与真实词表派生，不桩掉集合派生与命中判定；仅替换 LLM/TTS 外部调用。
- 测试类（③ IMPLEMENT 已回填 2026-12-03）：
  - `xiaozhi-esp32-server/tests/test_wake_word_match_source.py`（断言①~⑤，AC-205/206 带号；5 passed；随受影响唤醒用例集合复跑 33 passed / 1 skipped，替身装配不联网不占默认端口）；
  - `xiaozhi-esp32-embedded2/test/xiaozhi/test_wake_word_report.cc`（断言⑥，AC-34 带号；CMake `xiaozhi_wake_word_report` 注册；实测 xiaozhi 模块 ctest 12/12 PASS）；
  - 构建回归：qemu 板 `idf.py -B build_qemu_idf build` 退出码 0（application.cc / wake_model_update.cc 改动编译验证）。
- 变更记录：TC-CHA-27（`20261203_wakeword-match-source`/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 设计缺口回流→设计 · 变更项：新增 IP-32/IT-32（6 组断言）与矩阵行 · 原因：动态词表落地后识别路径漏改、静态清单漂移；用户拍板口径 A + 固件段一并做 · 关联 AC-205、AC-206、AC-34（wake） · batchId `20261203_wakeword-match-source-01` · 对端回写：`spec.md` F-CHA-24、`design.md` D-CHA-33、`xiaozhi-esp32-server-api.md` API-CHA-15、wake 组件 F-CHA-10。
### IP-31 会话上行 AFE 装配 ↔ AEC/NS 关闭零回归 ｜ P1 ｜ 设备端 host 纯逻辑 + 真机弱音场景（人工）【← 20261203_disable-aec】

- 链路：`AfeAudioEngine::Init` 装配段（`main/audio/afe_audio_engine.cc`）→ `cfg->aec_init` 恒 false（`kAecEnabled=false && has_reference`）+ `cfg->ns_init` 恒 false（`kNsEnabled=false`）→ 上行帧不经 AEC/NS 非线性处理，mic 直通 + VAD 旁挂 → opus 上行 ｜ [← 20261203_disable-aec]
- 真实依赖：生产 `AfeAudioEngine::Init` 装配路径与关闭常量本体；host 档断言常量值与接线组合（aec_init 恒 false、不随 has_reference 变化、ns_init 恒 false、agc/vad 不变位）；真机档由用户烧录后弱音场景复测（"请关机"类弱音节识别恢复）。
- 断言：
  1. （AC-203）装配常量 `kAecEnabled == false`、`kNsEnabled == false`；`aec_init` 接线含 `&& has_reference` 组合但常量恒 false、`ns_init` 直接取常量——host 纯逻辑断言（编译期常量 + 装配函数最小可测片段）；
  2. （AC-203）真机弱音复测：烧录后说"请关机"，EOU 诊断落盘 wav 中"请/机"类弱音节不再贴底噪消失、识别恢复完整——人工执行，环境不满足按 `SKIPPED(env)`（77）登记、不虚报 FAIL；
  3. （AC-204）零回归：git diff 范围仅 `afe_audio_engine.cc` 装配段；既有 host 全量 ctest 零新增失败；两板（moe/qemu）`idf.py build` EXIT=0；
  4. （AC-204）设施在位：参考回环/`CalibrateRefDelay`/`LastEchoCorrPeak`/wake 通路/播报降档代码零改动（diff 断言 + 既有 codec/wake 用例回归）。
- 测试类（③ IMPLEMENT 已回填 2026-12-03）：
  - `xiaozhi-esp32-embedded2/test/xiaozhi/test_afe_assembly.cc`：host 纯逻辑 4 用例（AC-203 AEC/NS 常量关闭 + 接线语义锁定、AC-204 constexpr 回退口径），CMake `test_xiaozhi_afe_assembly` 注册；生产装配行以同常量接线（`cfg->aec_init = app::kAfeAecEnabled && has_reference` / `cfg->ns_init = app::kAfeNsEnabled`，grep 可核）。实测 xiaozhi 模块 12/12 PASS。
  - AC-203 断言②真机弱音复测：人工执行（烧录 build_moe_aec 固件），环境不满足按 `SKIPPED(env)` 登记不判 FAIL。
  - 全量回归证据（2026-12-03）：host 25 模块全绿（alarm 模块编译失败为 master 既存基线 `alarm_loop.h:73` 主工作区同错复现，非本轮引入）；`xiaozhi_opus_dec_lifecycle` 偶发时序抖动（连跑 5/5 通过，改动范围不涉解码器）；moe/qemu 两板 `idf.py build` EXIT=0（build_moe_aec / build_qemu_aec）。
- 变更记录：TC-CHA-26（`20261203_disable-aec` · 状态 `done`） · 方向 需求→设计 · 变更项：新增 IP-31/IT-31（4 组断言） · 原因：用户裁定关 AEC/NS 对齐老固件直通 · 关联 AC-203、AC-204 · batchId `20261203_disable-aec-01` · 对端回写：`spec.md` F-CHA-23、`design.md` D-CHA-32。
