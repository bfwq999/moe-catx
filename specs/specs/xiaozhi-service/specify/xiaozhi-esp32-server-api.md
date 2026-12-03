# 接口设计：xiaozhi-esp32-server 子工程（现状）

- 契约来源：本文件即服务端小智会话侧跨仓契约的定义处（设备侧只引用；DDL 看 `../data-model.md` §4）
- 分层：对外契约（设备/前端消费的 HTTP/WS 行为）见 §1；跨接口流程见 §2；内部模块边界见 §3

## 1. 对外契约接口

### 1.1 `textUtils.send_emote(conn, emotion, emoji=None)`（`core/utils/textUtils.py`）—— 情绪独立下发  [覆盖 AC-36、AC-39]  [稳定性：契约不变（消息体形状）]

- 入参：`conn`（连接上下文，取 `websocket` 与 `session_id`）、`emotion`（情绪名，默认 `"smile"`）、`emoji`（保留默认值语义 `🙂` 但**不进消息体**）。
- 出参：无（async 发送）。
- 发送体：`{"type":"emote","emotion":<emotion>,"session_id":<conn.session_id>}`——无 `text` 字段（设备侧只取 emotion）。
- 失败语义：`websocket.send` 异常⇒记告警（文案「发送情绪表情失败，错误:{e}」）**不向上传播**（会话不中断）。
- 兼容策略：`emote` 为服务端→设备下行 type，与 `llm`/`tts`/`stt` 并列；老设备忽略未知 type，无副作用。
- 处理逻辑：组装 JSON → send → 异常捕获告警。
- 变更记录：
  - 20261014_server-emotion 新增该函数（REQ-43.1/43.4），`get_emotion` 改经此函数（REQ-43.2）

### 1.2 `textUtils.get_emotion(...)`（LLM 表情提取与下发）  [覆盖 AC-37、AC-73、AC-74、AC-75、AC-76]  [稳定性：消息体形状不变、下发时机扩展]

- 现有口径（截至 20261110）：逐字符扫 `EMOJI_MAP` 取首个命中、默认 `🙂`/`smile`、`features.emoji` 开关门控；一轮对话只在首个非空增量 chunk 触发一次。
- 本需求口径：改为**随播报分句同步下发**——按 TTS 分句边界取该句文本内的表情，经 §1.1 下发 `emote`；一轮可有多次，次序与句子顺序一致。同表情连续出现不重复下发；每轮开头仍须有清单内表情，缺失时兜底 `smile` 不变；工具调用轮次不扫描；`features.emoji=false` 分支不下发。表情在交 TTS 前从朗读文本剥离，消息体形状与 23 名映射不变。
- **裁定回写（DEC-4，2026-11-13）**：用户明确「不是表情太少，是表情切换太少，总是用微笑这一个表情」→ 23 名集合**不扩展**；本接口的缺省兜底 `smile` **保持不变，但只在模型未输出表情时生效**。提示词侧须另行禁止把 `smile` 当默认表情（见 `../design.md` §3.3 与 `spec.md` F-14/AC-70），两者不得混为一谈——否则「恒微笑」会从模型侧继续产生。
- 时序（DEC-2 已裁定）：以 TTS 播报分句入队为唯一扫描锚点，脸与该句语音同源；不得在 LLM 增量 chunk 处提前下发（与分句边界错位、脸会抢在声音前）。
- 去抖（DEC-3 已裁定）：同表情连续不重复下发 + 每轮首字符仍须有表情保兜底 + 工具调用轮次不扫 + 相邻下发设最小间隔；具体间隔值由设备联调在实现期确定、走既有配置驱动口径、不在代码硬编码，IT-11 留运行级条件项。
- 提示词契约（CHK-3 已裁定）：每轮回复首字符恰好一个表情、句子边界可追加、且只能取自 23 名清单；表情在交 TTS 前剥离（见 §2 情绪链）。
- 契约冻结（2026-11-13）：本节 §1.2 与 §2 情绪链口径已随 SPEC 设计出口冻结，后续变更须走新一轮需求。
- 变更记录：
  - 20261014_server-emotion 修改——改经 `send_emote`（REQ-43.2）
  - 20261113_refine-agent-expression 修改——一轮一次扩展为按分句同步下发，补去抖与三类兼容边界（受影响 AC-73、AC-74、AC-75、AC-76、AC-77）

### 1.3 OTA `POST /xiaozhi/ota/`（`core/api/ota_handler.py` `handle_post`）—— 绑定事实下发  [覆盖 AC-34]  [稳定性：新增字段向后兼容]

- 出参增量：响应体顶层 `"binding": {"bound": <bool>}`——按请求头 `Device-Id` 查 `Device` 表（`core/user/models.Device` + `core/user/database.get_session`，与 clock/emoji API 同进程同 DB）：存在绑定记录⇒`true`，否则 `false`；查询异常⇒`false` 并记日志（设备侧口径：拿不到⇒按未绑定）。
- 出参增量（20261118_wakenet-switch，API-CHA-06 整体改写；20261122 缺陷修复改措辞）：响应体顶层**恒携带**三键——`"wake_word"`（设备所选唤醒词模型名；未设置/已清空 ⇒ 默认 `wn9l_nihaoxiaozhi_tts3`）、`"wake_word_text"`（词展示文本，取自固化清单）、`"wake_model_url"`（模型分发**下载根**绝对地址，按本请求 `scheme://host` 生成，形如 `http://<host>:<port>/xiaozhi/wake-model/`——**不含模型段**：设备侧按 `base + <model>/manifest.json` 拼接，WS 热更新帧不带 URL、复用本键存值，base 携带模型段会使换词后拼出 `<旧词>/<新词>` 双段 404，真机实证后修正）。OTA 为开机兜底通道；在线实时热更新走 WS 下行帧（见 §1.13）。原 `bot_name`/`bot_name_pinyin` 键废止（MultiNet 称呼链路移除，AC-138）。
- 兼容策略：设备侧字段缺失不动作（旧服务端行为不变）；不改动其余响应字段。
- 变更记录：
  - 20260926_binding-gate 新增 binding 字段（REQ-30/D20）
  - 20261116_role-prompt OTA 响应新增 bot_name 下发（API-CHA-04，受影响 AC-127；DEC-4 用户裁定：OTA 启动兜底 + WS 热更新双通道）
- 20261118_wakenet-switch OTA 响应改写为唤醒词三键（API-CHA-06，受影响 AC-134；DEC-2 采推荐：恒携带 wake_word/wake_word_text/wake_model_url，bot_name(_pinyin) 废止）

### 1.4 文本消息入口 payload 拍平（`core/handle/textMessageProcessor.py` `process_message`）  [覆盖 AC-48]  [稳定性：契约不变（旧格式路径冻结）]

- 逻辑：`json.loads` 后、按 type 取 handler 前，若 `msg_json.get("payload")` 为 dict⇒`msg_json = {**msg_json, **payload}`（payload 键优先）；旧平铺格式（无 payload 键）路径不变；非 dict / `JSONDecodeError` 路径不变。
- 效果：所有既有 handler 零改动即兼容设备新信封 `{session_id, type, payload}`。
- 变更记录：
  - 20261016_envelope 新增拍平合并（REQ-48）

### 1.5 `listen.detect` 受理上次交互时刻  [覆盖 AC-64、AC-66、AC-68]  [稳定性：新增可选字段向后兼容]

- 用途：唤醒词上报时，受理设备携带的上次交互时刻时间戳，供招呼对白使用。
- 入参：唤醒报文载荷含可选 `last_interaction`（秒级整数时间戳）；经 `core/handle/textMessageProcessor.py` 既有拍平后由 listen handler 读取。
- 出参：连接上下文持有该时间戳（原始值，不做间隔换算），供 §1.6 构造上下文使用；**不落库、不改 `Device` 表**。
- 错误·失败语义：字段缺失 / 非整数 / 值为未来时刻（晚于服务端当前时刻）⇒ 判为「无有效记录」，不抛异常、不记失败、不影响既有唤醒链路。
- 兼容策略：旧设备不带该字段⇒与既有路径完全一致；新增字段为可选，服务端不因缺字段拒绝报文；服务端侧升级不影响未升级设备。
- 处理逻辑：读字段 → 校验 → 原始时间戳挂到连接上下文（不计算间隔，依据用户 DEC-2）。
- 变更记录：
  - 20261110_record-interaction-memory 新增（受影响 AC-64、AC-66、AC-68）；裁定回写（2026-11-10）：直接传时间戳、不计算间隔（DEC-2/CHK-4）

### 1.6 唤醒招呼上下文构造与大模型路由  [覆盖 AC-64、AC-65、AC-66、AC-67]  [稳定性：既有默认路径变更]

- 用途：把上次交互时间 + 上次心情 + 风格指引注入动态上下文，交由大模型生成唤醒招呼；禁用预生成音频快速应答抢占。
- 入参：连接上下文中的 `last_interaction`（或「无记录」）、下行情绪名（可选）、既有唤醒词配置与 `enable_greeting` / `enable_wakeup_words_response_cache` 开关。
- 出参：恰有一条路径生效——**统一由大模型链路产出招呼**；上下文含「上次交互时间」字段与风格指引。
- 错误·失败语义：大模型链路不可用时回退既有默认招呼（仍走大模型入口的兜底话术），不重复播报、不中断会话；注入失败不得使唤醒失败。
- 兼容策略：旧设备不带字段时以「无上次记录」上下文让大模型给默认招呼；既有情绪下发（§1.1/§1.2）与 payload 拍平（§1.4）零改动。
- 处理逻辑：有效 / 无效时间戳均构造上下文（无效置「无记录」）→ 注入动态上下文 → 走既有大模型入口；**唤醒招呼路径禁用预生成 wav 快速应答**（用户 CHK-6：都交给大模型，不预设音频回答）。两条路径调用次数之和恒为 1。
- 动态上下文（系统提示词节选，待实现落地）：
  ```
  上下文：
  - 当前时间：{now}
  - 用户上一次与小智成功交互的时间：{last_interaction}（若首次交互则写「无记录」）
  - 上一次交互时小智的心情：{last_mood}（若有则填，否则空）

  唤醒招呼指令：用户刚刚唤醒了你。请根据「上一次交互时间」自然地打招呼：
  · 若很久没聊（例如超过数天），可以带一点久别重逢的抱怨或撒娇语气，但保持亲切、不生硬；
  · 若不久前刚聊过，用平常、轻松的打招呼方式即可；
  · 若是首次交互，用热情欢迎的语气。
  不要生硬报出时间，像真人寒暄一样自然；不要重复用户刚说的唤醒词。
  ```
- 变更记录：
  - 20261110_record-interaction-memory 新增（受影响 AC-64、AC-65、AC-66、AC-67）；裁定回写（2026-11-10）：不计算间隔、一律大模型生成、给出招呼提示词模板（CHK-4/CHK-6/DEC-2/DEC-4）

### 1.7 唤醒受理联动终止聊天态音乐流 [覆盖 AC-69] [稳定性：既有受理行为不变、追加联动]

- 用途：设备在聊天态音乐流播放中唤醒时，唤醒受理（`listen.detect` 受理点，即 §1.5/§1.6 所在受理链路）在既有招呼上下文行为之外**追加**一次停泵联动，使音乐流随唤醒终止、会话可正常进行。
- 入参：唤醒受理消息（既有形态零变更，含可选 `last_interaction` 等）。
- 出参：既有招呼上下文行为输出零变更；新增副作用——当前连接存在活跃聊天音乐泵时调用其终止入口（泵侧下发 `music_playback stop` 信令，字段契约真源 `specs/specs/music-playback/specify/data-model.md` §1）。
- 错误·失败语义：无活跃泵时联动为空操作；泵终止失败只记日志、不阻断招呼链路。
- 兼容策略：不改动既有受理行为与消息形态；停泵触发器集合（打断受理 / 唤醒受理 / 连接关闭 / 播完 / 替换点歌）的单点契约真源在 `specs/specs/music-playback/specify/xiaozhi-esp32-server-api.md` §3 C-2，本条只登记本受理点的联动与可观测结果（不重复定义触发器集合）。
- 处理逻辑：受理入口既有逻辑 → 追加一次「活跃聊天音乐泵存在则终止」联动 → 继续既有招呼上下文构造。
- 覆盖 AC：AC-69（对端 music-playback AC-9）。
- 变更记录：
  - 20261111_music-wakeup 新增 §1.7（API-CHA-01，受影响 AC-69）

### 1.8 语音合成的流式接口形态与文本流分叉 [覆盖 AC-79、AC-80、AC-81、AC-82、AC-84、AC-85、AC-86] [稳定性：新增可选能力，既有默认路径零变更]

- 用途：让语音合成以「文本增量直送、音频边合成边下发」的**本地流式**形态运行，同时保持既有按句切分、表情下发、字幕存取、打断与收尾契约不回归；DEC-2=C＝新增本地流式引擎、DEC-3 只做离线（无外部凭据/费用）、DEC-1 切模板默认选中；Kokoro 整句合成保留为可手动配置回退。
- 入参：既有大模型增量文本（连接层文本通道，不新增对外报文）；配置项「选择的合成实现」及其参数段（DEC-3 只做离线：纯本地引擎，无外部服务凭据、无费用，不入库）。
- 出参：既有下行音频帧序列（格式不变、帧长与采样率协商结果不变）；既有字幕/上报文本存取；既有表情消息体形状。
- 错误·失败语义：合成实现加载或推理失败 ⇒ 走既有失败路径并告警，不静默吞掉；打断 ⇒ 取消合成会话且此后不再下发新帧；一轮结束 ⇒ 结束合成会话且尾帧完整。DEC-4 裁定「只做离线」：全本地、无云端降级；Kokoro 整句合成保留为可手动配置回退。
- 兼容策略：默认合成实现选择**切换为本地流式引擎**（DEC-1 裁定推翻推荐），模板登记新引擎段、无外部凭据；设备侧协议与播放链路零改动；既有字幕、表情、打断契约零变更。
- 处理逻辑：增量文本入队 → 分两路消费（合成路：增量直送流式实现；表情/字幕路：共享切句能力切出整句）→ 流式实现边合成边回帧 → 既有帧级下发通道下发 → 收到打断取消会话、收到结束信号收尾。
- 覆盖 AC：AC-79、AC-80、AC-81、AC-82、AC-84、AC-85、AC-86。
- 变更记录：
  - 20261113_tts-stream 新增 §1.8（API-CHA-01，受影响 AC-79~AC-86）
  - 20261113_tts-stream 裁定回写（2026-11-13）：DEC-1 推翻推荐〔切模板默认选中本地流式引擎〕、DEC-2 选 C〔本地流式引擎〕、DEC-3/DEC-4 采「只做离线」；§1.8 形态口径与降级口径按裁定落定（API-CHA-02，受影响 AC-79~AC-86）

### 1.9 播放中音频帧即时 VAD abort 增强（`core/handle/` 音频接收路径）  [覆盖 AC-102]  [稳定性：既有「提交整段文本才 abort」路径保留，新增即时中断]

- 服务端在 TTS 播放下行期间收到音频帧即过既有 VAD：命中即走既有 `handleAbortMessage`（置 `client_abort`、下发 `tts stop`、清空下发队列），不等整段 ASR 文本提交（DEC-2 已裁定，降低打断延迟）（AC-102）。
- 协议零新增帧（CHK-3）、无新存储；既有 abort 语义与时序不变。
- 验证：服务端 pytest（播放中注入含语音音频帧，断言即时 `client_abort` 置位、中断早于整段提交；无语音帧不误中断）。

### 1.10 角色清单接口 `GET /xiaozhi/app/roles`  [覆盖 AC-105、AC-111]  [稳定性：新增端点]

- 用途：返回可选小智角色清单（移动端角色选择屏数据源）。
- 出参：统一响应体 `{ok:true, data:{roles:[{id,name,gender,age_tier,personality_tags,persona_note}]}}`；仅返回 `enabled=1`。
- 失败语义：未携带有效凭据 401 `UNAUTHORIZED`；服务端异常 500 `SERVER_ERROR`。
- 兼容策略：新端点，无旧消费者。
- 处理逻辑：JWT 校验 → 查 `t_roles`（enabled=1）→ 组统一响应体。
- 覆盖 AC：AC-105、AC-111。
- 变更记录：
  - 20261115_xiaozhi-role 新增 §1.10（API-CHA-01，受影响 AC-105、AC-111）

### 1.11 设备绑定角色接口 `POST /xiaozhi/app/roles/bind`  [覆盖 AC-106、AC-107、AC-111]  [稳定性：新增端点]

- 用途：把设备绑定到某小智角色（绑定/更换共用；解绑传 `role_id: null`）。
- 入参：`{"device_id": str, "role_id": int|null}`；`device_id` 须属当前登录用户（`t_devices.user_id` 校验，复用 moecat-app server 份按用户取设备的取数口径）。
- 出参：统一响应体 `{ok:true, data:{device_id, role_id}}`。
- 错误·失败语义：参数缺失/非法（`role_id` 不存在、gender/age_tier 越界经角色库校验不可达）⇒ 400 `INVALID_PARAM`；设备不存在或不属当前用户 ⇒ 404 `NOT_FOUND`；未登录 ⇒ 401 `UNAUTHORIZED`。
- 兼容策略：不改动既有 `handle_update_role`（自由文本角色端点，旧格式保留）；本端点仅写 `role_id` 列。
- 处理逻辑：JWT 校验 → 校验设备归属与角色存在 → 写 `t_devices.role_id` → 在线连接热更新提示词（既有 `_push_role_to_live` 链路扩展，见 §1.12）→ 组统一响应体。
- 覆盖 AC：AC-106、AC-107、AC-111。
- 变更记录：
  - 20261115_xiaozhi-role 新增 §1.11（API-CHA-01，受影响 AC-106、AC-107、AC-111）

### 1.12 提示词分段组装与角色音色解析（服务端内部契约）  [覆盖 AC-108、AC-112~AC-115、AC-117~AC-125]  [稳定性：F-14 渲染契约零回归约束]

- 用途：会话建立时按设备角色装配分段系统提示词（角色段 + 固定段）并解析 TTS 音色；在线更换角色经既有热更新链路生效。
- 组装链（优先级 AC-108）：设备 `role_id` → 角色结构（`data/roles.json`，文件模式）→ **角色段生成（两级，AC-123 / D-CHA-03）**：① 角色 `prompt_file` 指向的提示词文档（角色目录 `data/roles/`，DM-CHA-05）**存在且内容非空** ⇒ 角色段**直接取文档原文 strip**（自动生成段不产出、`persona_note` 不融入，CHK-1/CHK-2 采推荐落定）；② 文档缺失/为空/属性缺省/非法 ⇒ 沿用自动生成（性别称呼 + 年龄档语言风格锚点 + 性格标签行为化 + `persona_note` 原样融入）→ 经既有 `{{base_prompt}}` 占位符进入 `agent-base-prompt.txt` 渲染；固定段与表情清单维持模板内联现状（表情段本期移除，载体决策移交 digital-human 组件表情需求）；`role_id` 为空且 `role_description` 非空 → 既有自由文本路径（现状零回归）；皆空 → 全局默认。
- 运行时动态性（AC-124，CHK-4 采推荐待裁定）：角色文件单点每次读盘——`prompt` 改动无需重启，新连接 / 下次人设解析即时生效；已在线设备经既有绑定热更新链路刷新；不新增文件监听与管理接口。
- `prompt` 原样注入（AC-123 / CHK-3 采推荐待裁定）：手写提示词内若出现 `{{x}}` 等占位符形态文本，按字面量原样进入渲染（不做模板变量展开）；`{{base_prompt}}` 等既有占位符集合与两阶段分工不变（AC-118）。
- 接口契约零变化（AC-125 / DEC-1 采推荐待裁定）：`GET /xiaozhi/app/roles` 响应载荷不含 `prompt`（服务端内部消费），绑定接口请求/响应体不变，移动端零改动。
- 音色解析（纯函数）：`(provider, gender, age_tier) → voice 配置`；映射清单由各 provider 声明（CHK-5 采推荐）；未绑定角色/缺项/provider 无清单 ⇒ provider 默认音色；会话建立时装配（DEC-2 采推荐：音色下次会话生效、提示词可热更）。
- 错误·失败语义：解析任一环节异常回退默认（不中断会话），不破坏既有渲染链路。
- 覆盖 AC：AC-108、AC-112、AC-113、AC-114、AC-115、AC-117、AC-118、AC-119、AC-120、AC-121、AC-122、AC-123、AC-124、AC-125。
- 变更记录：
  - 20261115_xiaozhi-role 新增 §1.12（API-CHA-01，初稿三段式；受影响 AC-108、AC-112~115、AC-117~123）
  - 20261115_xiaozhi-role 裁定回写（2026-11-15）：表情段移除（维持模板内联、载体决策移交 digital-human 组件表情需求）、CHK-5/DEC-2 采推荐落定、覆盖 AC 重编（API-CHA-02，受影响 AC-108、AC-112~115、AC-117~121）
  - 20261116_role-prompt §1.12 组装链改两级角色段（prompt_file 文档非空优先 + 自动生成兜底）、补运行时动态性与原样注入口径、覆盖 AC 扩至 AC-125（API-CHA-03，受影响 AC-122~125；CHK-1~4 / DEC-1 已按用户裁定落定）

### 1.13 设备绑定/更新接口唤醒词扩展 `POST /xiaozhi/device/bind`、`POST /xiaozhi/device/update`（增量）  [覆盖 AC-132]  [稳定性：既有端点字段替换（bot_name → wake_word），请求/响应形状不变]

- 用途：绑定/编辑设备时**选择唤醒词**（`wake_word`，20261118_wakenet-switch / F-23）。
- 入参增量：请求体可选 `wake_word`（string）——**清单内**（`core/wake_words.py` 固化清单）⇒ 更新 `t_devices.wake_word`；**空串** ⇒ 清空回 NULL（默认词）；**缺省** ⇒ 不变；**清单外/非法类型** ⇒ 既有 INVALID_PARAM 口径。原可选 `bot_name` 字段废止（设备侧忽略未知字段；两端同步发版）。
- 出参增量：响应体回显 `wake_word`（string|null）+ `wake_word_text`（已设置时为清单词文本、未设置 null）；`GET /xiaozhi/app/devices` 设备列表载荷同步携带两字段（移动端显示）。
- WS 热更新（AC-135）：bind/update 设置/清空唤醒词成功后，对该设备**在线连接**即时推送下行帧 `{"type":"wake_word","wake_word":"<model>","text":"<词文本>"}`（清空回默认同样推送；**帧不带 URL**——设备侧下载根复用 OTA 既有 `wake_model_url` 存值）；复用既有热更新推送模式（遍历设备在线连接）；设备侧旧固件/未知帧忽略。
- 失败语义：沿用该端点既有统一响应体口径（零新增码）；DDL 变更（`t_devices.wake_word` 列 + `bot_name` 列删除，V 迁移）见 data-model §7.2（DM-CHA-07）。
- 接口基线：本小节仅登记**唤醒词扩展增量**；绑定/更新接口既有契约（鉴权 / force / 设备列表形状）不重定义。

### 1.14 唤醒词清单与模型文件分发接口（新增）  [覆盖 AC-131, AC-133]  [稳定性：新增端点]

- `GET /xiaozhi/wake-words`：返回固化唤醒词清单 `{ "wake_words": [ {"model":"...","text":"...","is_default":true|false}, ... ] }`（含默认词共 9 项，DEC-6 采推荐；清单固化于服务端模块常量 `core/wake_words.py`，模型文件随仓库 `models/wake_word/<model>/` 携带）。consumer：移动端注册/编辑屏选词下拉。
- `GET /xiaozhi/wake-model/<model>/manifest.json`：返回该模型文件清单 `{ "model":"<model>", "files": [ {"name":"wn9_data","size":N,"sha256":"<64hex>"}, ... ] }`（manifest 按磁盘实算缓存；`_MODEL_INFO_`/`wn9_data`/`wn9_index` 等）。consumer：固件 `WakeModelUpdate` 下载前取清单。
- `GET /xiaozhi/wake-model/<model>/<filename>`：返回模型文件字节流（application/octet-stream）；`<model>` 必须在清单内、`<filename>` 必须命中该模型 manifest 文件名白名单——非法模型名 / 路径穿越（含 `..`、`/`、非法字符）/ 清单外文件名 ⇒ 404。consumer：固件逐文件下载（sha256 校验后写盘）。
- 接口基线：三端点均为只读公开端点（设备侧无鉴权头，与 OTA 同口径）；响应体走既有统一 `{ok,data}` 形状（文件端点为原始字节流）。

### 1.15 唤醒回应分档受理（非久别→实时"我在" / 久别→大模型）  [覆盖 AC-64、AC-65、AC-66、AC-190~195]  [稳定性：既有唤醒受理路径改写，帧格式不变]

- 用途：服务端收到唤醒受理（`listen.detect`）时，按距上次成功交互间隔分档决定回应路径——非久别档（含播放中打断）直接实时合成"我在"、零大模型；久别档沿用大模型招呼并加简短约束。
- 入参：既有 `listen.detect` 报文（含可选 `last_interaction`，语义同 §1.5）；连接上下文快照 `was_speaking`（abort 受理点写入，见下）；服务端自身时钟。
- 出参：恰有一条路径生效——非久别档：合成队列提交固定文本"我在"（走既有文本直播路径），大模型调用次数 = 0、wav 快速应答 = 0、对话历史不增；久别档：大模型链路调用 1 次、上下文含时间戳 + 简短指引、wav 快速应答 = 0。两路径调用次数之和恒为 1。
- `was_speaking` 快照写入点（abort 受理）：`handleAbortMessage` 在清 `client_is_speaking` **之前**把其当前值写入连接上下文 `was_speaking`；`listen.detect` 读取后即清。快照为连接内瞬时态，不落库、不进协议帧、不随报文下发。
- 分档判据：`now - last_interaction` ≥ 4 小时或跨自然日 ⇒ 久别档；`was_speaking=true` ⇒ 强制非久别（播放中打断优先，即使间隔超阈值）；首次 / 字段缺失 / 非整数 / 未来时刻 ⇒ 非久别档。阈值以常量承载可配。
- 错误·失败语义：TTS 合成异常 ⇒ 记告警并回落 `tts stop`（静默），不调用大模型兜底（守"非久别零 LLM"）；快照缺失时按间隔正常分档；任一异常不使唤醒受理失败、不中断会话。
- 兼容策略：`listen.detect` / `abort` 帧格式零变更，设备端与移动端零改动；旧设备行为经既有默认路径不退化。
- 处理逻辑：abort 点写快照 → detect 点读快照并按分档判据选路 → 非久别：`speak_txt("我在")`（store→FIRST/ACTION→tts_one_sentence→LAST/ACTION，实时 TTS 生成、预生成 wav 缓存禁用）→ 播后复用既有 `tts stop → listen start(auto)` 续听；久别：`_build_wake_greeting`（追加简短指引）→ `startToChat`。
- 变更记录：
  - 20261129_wake-response-policy 新增（受影响 AC-64、AC-65、AC-66、AC-190、AC-191、AC-192、AC-193、AC-194、AC-195）；反转 §1.6「一律大模型」口径（非久别档不再适用），§1.6 久别档部分与本条并用。

## 2. 跨接口/全局流程

- 上行信封链：设备经通道封 `{session_id,type,payload}`→服务端 §1.4 拍平→既有按 type handler（listen/mcp 等）消费——与 `specs/specs/transport/` 信封契约同轮落地（默认不分期回退，联调实测为准）。
- 情绪链（本需求口径）：LLM 流式文本 → TTS 播报分句 → 以该句文本按 §1.2 提取 → §1.1 下发 `emote` → 设备 F-10 应用层消费；一轮可多次，同表情连续不重复，次序与句子顺序一致。表情在交 TTS 前从朗读文本剥离。主动切换场景（MCP 工具/HTTP 接口）仍直接调 §1.1，不经过分句扫描。
- 提示词渲染链：`PromptManager.build_enhanced_prompt` 消费 `{{base_prompt}}` / `{{language}}` / `{{ dynamic_context }}` 并保留 `{{current_time}}` 字面量与 `<memory>` 空标签；请求期由 `get_llm_dialogue_with_memory` 替换后者。本需求只改模板文本，不改占位符集合与两阶段分工（AC-71）。
- 交互记忆链：设备唤醒时读旧值→`listen.detect` 带 `last_interaction`→写本次值 →服务端 §1.5 受理并以自身时钟算间隔→§1.6 仲裁招呼路径→有效间隔注入动态上下文由大模型产出对白。间隔信息只在本次连接上下文消费，**不落库、不进对话历史**。

## 3. 内部模块边界（非对外契约）

- `EMOJI_MAP`（emoji→情绪名表，23 名）：单一事实源为**设备侧** `xiaozhi-esp32-embedded2/main/digital_human/include/server_emotion_map.h`（23 情绪名→12 预设命令字）；`tests/test_server_emotion_sync.py` 直读该头文件做跨仓契约断言（REQ-43.3/AC-38）——设备侧新增/改名未同步时测试 FAIL，防协议漂移。
- 本轮新增的流式合成能力（§1.8）以「同一路增量文本双消费」为内部边界：合成路与表情/字幕路各自消费同一份增量文本，切句规则为跨形态单一真源（供整句合成路径、本地流式路径与表情扫描锚点共用）；DEC-2=C 新增本地流式引擎 provider 只经既有配置装配口径生效，不新增对外报文、不新增硬编码配置项。
- 测试替身纪律：pytest 以 `SimpleNamespace(websocket=AsyncMock(), session_id=…, logger=MagicMock())` mock 连接（仿 `tests/test_websocket_keepalive.py` 先例）；契约测试为纯文本解析、不依赖编译环境。
- 本轮新增的间隔判定与招呼路径仲裁为纯逻辑 / 既有链路组合，不新增 provider、不新增配置项硬编码（阈值如需可调走既有配置驱动口径）。
- 本需求的分句扫描与去抖为纯逻辑 / 既有分句与下发链路组合，同样不新增 provider；最小下发间隔走既有配置驱动口径、不在代码里硬编码，具体值由设备联调在实现期确定并在 IT-11 留运行级条件项（DEC-3 已裁定）。

## 变更记录（本文件）

- 20261020_spec-migration 自旧 `design.md` §8.13/§8.12.1/§8.15.3 拆分迁入，契约零变更。
- 20261110_record-interaction-memory 新增 §1.5 / §1.6、§2 交互记忆链、§3 边界说明（受影响 AC-64、AC-65、AC-66、AC-67、AC-68）
- API-CHA-02（20261110_record-interaction-memory/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §1.5 `listen.detect` 受理上次交互时刻、§1.6 招呼路径仲裁 · 原因：既有服务端唤醒链路无间隔字段与大模型差异对白入口，且预生成快速应答会抢答 · 关联 AC-64~AC-68 · batchId `20261110_record-interaction-memory-01` · 对端需求份回写：`spec.md` F-13。
- API-CHA-01（20261111_music-wakeup/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §1.7 唤醒受理联动终止聊天态音乐流 · 原因：聊天点歌音乐流（music-playback 泵）须随唤醒受理终止，否则播放全程无法语音唤起 · 关联 AC-69 · batchId `20261111_music-wakeup-01` · 对端需求份回写：`spec.md` F-13 正文专项句 + AC-69（F-CHA-01）。
- 20261113_refine-agent-expression 修改 §1.2 下发时机、§2 情绪链与渲染链、§3 内部模块边界（受影响 AC-70~AC-77）；CHK/DEC 待裁定，裁定后须回写 §1.2 的时序与去抖口径
- API-CHA-01（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：§1.2 由一轮一次改为按播报分句同步下发、补去抖与三类兼容边界；§2 补情绪链与模板渲染链 · 原因：现状每轮独立采样且恒兜底 `smile`，表情无法随语气移动 · 关联 AC-70~AC-77 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14。
- 20261113_refine-agent-expression 裁定回写（2026-11-13）：§1.2 明确 23 名集合不扩展、兜底 `smile` 只在模型未输出表情时生效，提示词侧另行禁止默认 `smile`（DEC-4，受影响 AC-72、AC-73）
- API-CHA-02（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§1.2 裁定回写句 · 原因：DEC-4 明确不扩展集合，且须区分链路兜底与模型默认行为，否则恒微笑仍从模型侧产生 · 关联 AC-72、AC-73 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14。
- 20261113_refine-agent-expression 裁定回写（2026-11-13 全闭环）：§1.2 补 DEC-2 时序锚点、DEC-3 去抖与最小间隔、CHK-3 提示词契约，并落契约冻结标记（受影响 AC-73、AC-74、AC-75、AC-76、AC-77）
- API-CHA-03（20261113_refine-agent-expression/SPEC 增量日志）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§1.2 时序 / 去抖 / 提示词契约 / 冻结标记 · 原因：用户总括授权空项采推荐，8 条口径须从「待裁定」转为冻结契约 · 关联 AC-73~AC-77 · batchId `20261113_refine-agent-expression-01` · 对端需求份回写：`spec.md` F-14。
- 20261113_tts-stream 新增 §1.8 语音合成的流式接口形态与文本流分叉、§3 内部模块边界补充流式合成路径（受影响 AC-79~AC-86）；裁定回写（2026-11-13）：DEC-1 切模板 / DEC-2=C 本地流式引擎 / DEC-3/4 只做离线 已落定 §1.8 形态口径与降级口径（API-CHA-02）
- API-CHA-01（20261113_tts-stream/SPEC 增量日志）状态 `done` · 方向 需求→设计 · 变更项：新增 §1.8（用途 / 入参 / 出参 / 失败语义 / 兼容策略 / 处理逻辑）、§3 内部模块边界补「同一路增量文本双消费、切句规则单一真源」 · 原因：既有服务端契约只覆盖整句合成路径，未定义流式形态下文本分叉、打断取消与收尾的边界 · 关联 AC-79~AC-86 · batchId `20261113_tts-stream-01` · 对端需求份回写：`spec.md` F-15。
- 20261114_full-duplex-voice 新增 §1.9 播放中音频帧即时 VAD abort 增强（AC-102）；既有「提交整段文本才 abort」路径保留、协议零新增帧、零 DDL。
- API-CHA-01（20261115_xiaozhi-role/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 §1.10 角色清单接口、§1.11 设备绑定角色接口、§1.12 三段式组装与音色解析内部契约 · 原因：既有契约无结构化角色端点与按角色装配提示词/音色的口径 · 关联 AC-105~AC-123 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-19/F-20/F-21。错误码全部复用 `moecat-app` server 份 §4.1 既有码表（零新增码）；DDL 见 `../data-model.md` §7。
- API-CHA-02（20261115_xiaozhi-role/SPEC 增量日志 · 裁定回写轮）状态 `done` · 方向 澄清/决策回写→设计（全闭环冻结轮） · 变更项：§1.12 改「分段组装（角色段+固定段）」、表情段移除（表情清单维持模板内联、载体决策移交 digital-human 组件表情需求）、CHK-5/DEC-2 采推荐落定、覆盖 AC 重编为 AC-108、AC-112~115、AC-117~121 · 原因：用户 2026-11-15 拍板表情段移除、其余按推荐 · 关联 AC-105~AC-121 · batchId `20261115_xiaozhi-role-01` · 对端需求份回写：`spec.md` F-21/F-CHA-02。本份契约冻结。
- API-CHA-03（20261116_role-prompt/SPEC 增量日志；条件回写轮修订）状态 `done` · 方向 需求→设计 · 变更项：§1.12 组装链改两级角色段（角色 `prompt_file` 指向文档非空 ⇒ 手写提示词原文 strip 替代自动生成段；缺失/为空 ⇒ 沿用自动生成零回归；内联 `prompt` 改 `prompt_file` 为用户条件 1）、补运行时动态性（读盘即时 + 绑定热更、零新增接口）与原样注入口径、覆盖 AC 扩至 AC-125 · 原因：既有角色段仅自动生成（模板化），角色维护者无法为角色直接撰写提示词 · 关联 AC-122~AC-125 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-22（F-CHA-01/F-CHA-02）。
- API-CHA-04（20261116_role-prompt/SPEC 增量日志 · 条件新增）状态 `done` · 方向 需求→设计 · 变更项：§1.3 OTA 响应新增 `bot_name` 下发；新增 §1.13 设备绑定接口 `POST /xiaozhi/device/bind` 称呼扩展（可选 bot_name、空串清空、响应回显） · 原因：用户条件 2「绑定设备时增加机器人称呼」 · 关联 AC-126、AC-127 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。
- API-CHA-05（20261116_role-prompt/SPEC 增量日志 · 第二轮裁定回写）状态 `done` · 方向 澄清/决策回写→设计 · 变更项：§1.3 OTA 保留为启动兜底通道；§1.13 新增 WS 热更新口径（bind 即对在线连接推送称呼下行帧，帧形态实现期取证定稿） · 原因：DEC-4 用户裁定推翻推荐（原「复用 OTA 通道、无 WS 热更新」） · 关联 AC-126、AC-127 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-04）。
- 20261116_role-prompt 契约冻结（2026-11-16 ② SPEC 设计出口收口，用户指令「进入 xiaozhi-service 实现阶段」构成 7c 显式确认）：§1.3 OTA 称呼下发（启动兜底通道，未设置不携带）、§1.12 两级角色段（`prompt_file` 文档非空优先 + 自动生成兜底、原样注入）、§1.13 bind 称呼扩展（可选 bot_name / 空串清空 / WS 热更新帧）口径冻结；后续变更须重走 SPEC 设计出口评审并同步 tasks。
- API-CHA-06（20261118_wakenet-switch/SPEC 增量日志 · 需求改写回流，状态 `done`） · 方向 需求→设计 · 变更项：§1.3 OTA 出参改写（bot_name/bot_name_pinyin 废止 → 恒携带 wake_word/wake_word_text/wake_model_url 三键）；§1.13 整体改写（bind/update 称呼扩展 → 唤醒词枚举校验 + WS 帧改 type=wake_word）；新增 §1.14 唤醒词清单与模型文件分发三端点 · 原因：用户两轮指令（MultiNet 称呼链废止、WakeNet 内置词 + 服务端固化清单 + 模型下发） · 关联 AC-131、AC-132、AC-133、AC-134、AC-135 · batchId `20261118_wakenet-switch-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03）。
- 20261118_wakenet-switch 契约冻结（2026-11-19 ② SPEC 设计出口，用户批量拍板「checklist 按推荐 + 直接进入实现」构成 7a/7c 授权）：§1.3 三键口径、§1.13 wake_word 枚举校验与 WS 帧、§1.14 三端点冻结；后续变更须重走 SPEC 设计出口评审并同步 tasks。

## 20261121_ai-settings-relocate 接口设计增量（SPEC 步骤 4 · CHK 待裁定）

### §1.15 聊天输出语言清单与方言端点废止

- **语言清单**：`GET /xiaozhi/ai/languages` 返回服务端 `data/ai_languages`（语言定义目录/索引）中声明的语言清单，每项 `{ id, name, icon }` 三字段——`id` 为语言标识（本期 `zh`/`en`），`name` 为展示名称，`icon` 为移动端 asset id。鉴权沿用既有 Bearer；响应体统一 `{ok, data}`。清单为**静态定义文件读取**，服务端不缓存业务态。
- **方言端点废止**：`POST /xiaozhi/ai/settings/dialect` 端点**删除**（原 7 枚举校验 + 受理回显骨架，零持久化、不下发设备），对应 handler / 路由 / 测试一并移除；方言能力由语言能力替代。不做向后兼容（CHK-5 落定：骨架端点无真实设备效果、无客户端依赖其返回值）。
- **语言值上报（设备→服务端）**：语言值随 hello 协商帧携带（CHK-1 落定，字段契约见 `xiaozhi-esp32-embedded2-api.md` §1.25）；服务端从连接上下文取该值供 prompt 渲染，不写库、不回写设备。
- **prompt 渲染**：`prompt_manager.py` 的 `{{language}}` 占位符取值来源由"全局 TTS 配置 `language`"改为"设备上报语言值优先，全局配置兜底"（AC-139~141）。

- API-CHA-07（20261121_ai-settings-relocate/SPEC 增量日志 · 状态 `pending-sync`） · 方向 需求→设计 · 变更项：新增 §1.15（语言清单端点、方言端点废止、语言上报承载、prompt 渲染取值改写） · 原因：用户多轮指令（原话见 requirement.md §1） · 关联 AC-139~143 · batchId `20261121_ai-settings-relocate-01` · 对端需求份：`spec.md` F-24（F-CHA-04）。

## 20261123_interrupt-audio-continuity 接口设计增量（SPEC 出口冻结）

### §1.16 listen 消息处置语义修订（API-CHA-08）

- `listen start`：语义修订为「设备侧聆听状态声明」——服务端仅复位设备侧判停状态，**不清空上行音频缓冲**；打断期间已上行语音保留并参与 ASR 提交。帧格式零变更（`{"type":"listen","state":"start"}`）。
- `abort`：处置追加 EOU arbiter 复位；已缓冲语音保留（F-18「打断不丢新语音」口径延续闭环）。
- 协议帧类型、字段、时序零变更（AC-162）。

- API-CHA-08（20261123_interrupt-audio-continuity/SPEC 增量日志 · 状态 `done`（实现已同步：listen start 复位语义 + abort arbiter 复位落地，协议帧零变更经回归验证）） · 方向 需求→设计 · 变更项：新增 §1.16（listen start 处置语义修订、abort 追加 arbiter 复位、协议帧零变更声明） · 原因：打断丢音根因链治本 · 关联 AC-158、AC-159、AC-162 · batchId `20261123_interrupt-audio-continuity-01` · 对端需求份回写：`spec.md` F-26（F-CHA-01）。

## 20261128_tts-language-route 接口设计增量（SPEC 步骤 5 · DEC 待裁定）

### §1.17 会话初始化按语言选 TTS 配置名（内部契约，非对外 HTTP 接口）  [覆盖 AC-176、AC-177、AC-178、AC-179、AC-180、AC-181]  [稳定性：既有 `initialize_tts` 签名与 provider 机制零变更；协议帧零变更]

- 用途：在连接初始化装配 TTS 实例时，按当前会话语言选择配置名，使英文会话使用英文音色 provider、中文与未命中场景保持既有音色。
- 输入（内部）：`client_language`（会话对象既有字段，来自 hello 帧，F-24 已消费）；语言路由配置段（`tts_language_route`，见 `data-model.md` §8）。无新增对外接口、无 HTTP 端点。
- 输出（内部）：传给 `initialize_tts` 的 TTS 配置名（字符串）；该函数签名、provider 创建机制、角色音色叠加链路（F-20）均不改变。
- 处理逻辑（五段）：
  1. **开关判定**：配置缺段或 `enabled=false` → 直接返回既有 `selected_module.TTS`，零额外行为。
  2. **映射查询**：`enabled=true` → 以 `client_language` 查 `routes`；命中得配置名；未上报/非法值/`zh` 无映射时按 `default` 回落（缺省为既有 `selected_module.TTS`）。
  3. **有效性校验**：命中配置名在 `TTS` 配置段不存在 → warning 日志（含语言 id 与失效名）+ 回落 `default`。
  4. **实例化**：选定配置名交既有 `initialize_tts(config)`，配置内部按既有 `create_instance` 创建 provider；provider 实例化异常走既有初始化异常路径，不使会话建立失败。
  5. **角色叠加**：选中 provider 后既有角色 VOICE_MAP 覆盖逻辑照常执行，顺序为「语言选 provider → 角色映射覆盖音色」，两者互不覆盖。
- 错误·失败语义：路由层不抛新异常；所有失败路径回落默认配置并留可观察日志，会话可正常建立（AC-179）。
- 兼容策略：关闭路由或缺失字段时行为与既有逐字节一致（AC-176/AC-181）；英文映射项音色必须为英语可用音色，未配置时保留中文音色并给提示（AC-180）。
- 变更记录：`20261128_tts-language-route` 新增 §1.17（会话初始化语言→TTS 配置名选择链，非对外接口，协议帧零变更）（API-CHA-09）。

- API-CHA-09（20261128_tts-language-route/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 需求→设计 · 变更项：新增 §1.17（五段处理逻辑：开关判定/映射查询/有效性校验/实例化/角色叠加；零对外接口、协议帧零变更） · 原因：英文会话使用英文 TTS 音色，中文零回归 · 关联 AC-176~181 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-27（F-CHA-11）。
- API-CHA-10（20261128_tts-language-route/7b 裁定回流 · 状态 `pending-impl-sync`） · 方向 澄清/决策回写→设计 · 变更项：CHK-13 定稿「有效性校验分支输出 warning 日志（含语言 id 与失效配置名）」——§1.17 草稿正文已按此口径落定，无需改写；DEC-6/7/8 分别回写 data-model §8 / design §3.17 / 配置模板 · 原因：用户 2026-11-28「确认」＝全部按推荐 · 关联 AC-179、AC-176、AC-178、AC-180 · batchId `20261128_tts-language-route-01` · 对端需求份回写：`spec.md` F-CHA-12。

## 20261129_single-asr-turn-end 接口设计增量（SPEC 步骤 5 · CHK 待裁定）

### §1.18 ASR 文本判停与直送出口（内部契约，非对外接口）  [覆盖 AC-182、AC-183、AC-184、AC-186、AC-187、AC-188]  [稳定性：协议帧零变更、送大模型入口 `startToChat` 签名零变更]

- 用途：定义「ASR 输出文本 → EOU 判停 → 说完直送同一份文本」的内部文字流转契约，消除判停文字与送大模型文字不一致、判停后二次识别。**适用面＝具备流式文本输出能力（`current_text()`）的 provider**（本地流式 `sherpa_streaming` / 云端流式 ASR）；非流式 provider（本地离线 `sherpa_onnx_local`、`qwen3_asr_flash` 等）不走本契约、退化既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat`（AC-189，2026-11-29 用户裁定）；**云端 S2S 本期排除、保持既有链路**。
- 输入（内部）：具备 `current_text()` 的 ASR provider 输出的文本（本地流式来自 `OnlineStream` 逐帧累计文本，云端流式来自其既有增量输出）；判停参数 `silence_to_evaluate_ms` / `recheck_interval_ms` / `commit_delay_ms` / `eou_threshold`（可优化）。非流式 provider 无文本源输入、不装配仲裁器。
- 输出（内部）：判停决策对象（是否结束、原因、流式累计文本、EOU 概率、文字来源标识）+ 交 `startToChat` 的文本；无新增对外 HTTP 端点、无新增 WS 消息类型、无设备下发字段。
- 处理逻辑（五段）：
  1. **ASR 产出文本**：本地流式逐帧 `accept_waveform` 到本话轮 `OnlineStream`、`decode_stream` 得累计文本（state 跨帧复用、不重识别）；云端流式按各自既有增量方式产出文本。仅具备 `current_text()` 的 provider 文本进入下一步 EOU 判停；**非流式 provider 不在此契约内**——其上行音频按既有 VAD 静音阈值触发 `handle_voice_stop` → `speech_to_text` → `startToChat`，不经 EOU、零 `recognize`/`current_text` 调用（AC-189）。
  2. **语义判定**：EOU 以该累计文本调 `predict(text)` 得说完概率；结合撤回窗与超时兜底决策是否结束。
  3. **撤回续喂**：撤回窗内出现新有声帧 → 撤销本次判定结论、**继续喂帧到同一 stream**（文本随新帧自然增长），不丢弃已喂音频、不重置 state。
  4. **直送提交**：判定说完 → 把当前累计文本直接交 `startToChat`，跳过二次 `speech_to_text`；送大模型文本与判停文本逐字一致；提交后 reset stream 开新话轮。
  5. **失败路径**：流式 ASR 初始化/推理异常、文本为空 → 不送空文本，走既有识别失败路径 + 日志；EOU 异常 → 回退固定静音阈值判停。
- 错误·失败语义：本层不抛新异常到协议层；所有失败路径均可用观测且不中断会话生命周期。
- 兼容策略：判停链路对设备端完全透明——`stt`/`tts` 消息类型与字段零变更、中间文本不下发；既有手动/唤醒/意图/byebye 旁路零回归（AC-93）。
- 变更记录：`20261129_single-asr-turn-end` 新增 §1.18（ASR 文本判停与直送内部契约，协议帧零变更；云端 S2S 排除）（API-CHA-11）；`20261129_nonstream-eou-fallback` 收窄适用面为具备 `current_text()` 的流式 provider、非流式退化既有停顿阈值上传（API-CHA-13）。

- API-CHA-11（20261129_single-asr-turn-end/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 需求→设计 · 变更项：新增 §1.18（五段处理逻辑：ASR 产文本/语义判定/撤回续喂/直送提交/失败路径；provider 无关统一链路、云端 S2S 排除；零对外接口、协议帧零变更） · 原因：用户要求流式输出文本直接喂 EOU、说完直送大模型、不要双模型；DEC-1/DEC-2 裁定原 provider 保留但路径统一、云端流式同链路、S2S 暂不处理 · 关联 AC-182~188 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-15。
- API-CHA-12（20261129_single-asr-turn-end/全闭环裁定回写 · 状态 `pending-impl-sync`） · 方向 澄清/决策回写→设计 · 变更项：CHK-1/CHK-2 定稿「直送文本取判停当刻最新累计文本、与 EOU 同源；判停用原始文本、送大模型走既有说话人封装」已在 §1.18「直送提交」段落落定无需改写；契约冻结 · 原因：用户 2026-11-29「确认」＝6 条 CHK/DEC 全闭环 · 关联 AC-183、AC-94 · batchId `20261129_single-asr-turn-end-01` · 对端需求份回写：`spec.md` F-CHA-16。
- API-CHA-13（20261129_nonstream-eou-fallback/用户纠偏回流 · 状态 `pending-impl-sync`） · 方向 用户纠偏→设计 · 变更项：§1.18 用途/输入/处理逻辑①收窄为具备 `current_text()` 的流式 provider，非流式退化既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat`，不调 `recognize()`；协议帧/端点零变更 · 原因：qwen3_asr_flash 实测 `AttributeError: recognize` 触发 EOU 降级与二次识别，用户裁定「不支持流式的退化到通过停顿阈值上传就行」 · 关联 AC-182、AC-189 · batchId `20261129_nonstream-eou-fallback-01` · 对端需求份回写：`spec.md` F-CHA-17。

## 20261203_wakeword-match-source 接口设计增量（SPEC 回流 · 用户已裁定）

### §1.19 唤醒词文本识别匹配集合（内部契约，非对外接口）  [覆盖 AC-203、AC-204]  [稳定性：协议帧/端点零变更，判定集合来源变更]

- 用途：服务端判定 `listen.detect` 上报文本（去标点归一后）是否为唤醒词——命中走既有唤醒受理（F-13 分档），未命中走普通对话链路。
- 输入（内部）：detect 归一文本；匹配集合＝`core/wake_words.py` 词文本集合（`all_texts()`，由 `data/wakenet/wakenet.json` 词表派生，随词表演进重启生效）。
- 处理逻辑（三段）：
  1. **集合派生**：`core/wake_words.py` 模块级词表单例派生词文本集合；清单真源缺失/损坏时模块既有内置兜底清单生效 ⇒ 集合恒非空。
  2. **命中判定**：归一文本（既有 `remove_punctuation_and_length` 口径不变）`in` 集合。
  3. **分流**：命中 ⇒ 既有唤醒受理（`helloHandle` 缓存回复 / `listenMessageHandler` F-13 分档，两消费点**同集合**）；未命中 ⇒ 既有对话链路。
- 边界与废止：静态 config 键 `wakeup_words` 废止——`config.yaml` 模板与 `data/.config.yaml` 删除该段、运行时代码读取点清零（原「键缺失回退空列表」防御随之移除）；`GET /xiaozhi/wake-words`、bind/update、OTA 三键、WS 热更新帧契约零改动。
- 变更记录：`20261203_wakeword-match-source` 新增 §1.19（识别匹配集合内部契约，协议帧/端点零变更）（API-CHA-15）。

- API-CHA-15（20261203_wakeword-match-source/SPEC 增量日志 · 状态 `pending-impl-sync`） · 方向 设计缺口回流→设计 · 变更项：新增 §1.19（三段处理逻辑：集合派生/命中判定/双消费点同集合；静态键废止声明） · 原因：动态词表落地后识别路径漏改、静态清单漂移（动态 9 词仅 3 词重合，非默认词唤醒误进大模型）；用户拍板口径 A（唯一真源）+ 固件段一并做 · 关联 AC-203、AC-204 · batchId `20261203_wakeword-match-source-01` · 对端需求份回写：`spec.md` F-23（F-CHA-23）。
