# 接口设计：xiaozhi-esp32-server 子工程 · voiceprint 组件（现状）

- 契约来源：本文件定义声纹组件的服务侧内部契约（加载策略、自动登记链路、与主对话 LLM 请求的复用点、运行时管理端点）；会话协议整体（WS 消息形、chat 主流程、function_call 意图）真源在 `specs/specs/xiaozhi-service/specify/xiaozhi-esp32-server-api.md`，本文件只声明挂接点、不重复其契约。
- 分层：对外 HTTP 面见 §1；跨接口流程见 §2；内部模块边界与符号表见 §3。

## 1. 对外契约（HTTP 运行时管理面，F-6/AC-13/14）【20261020_voiceprint 迁移对齐补录】

前缀 `/xiaozhi/voiceprint`（`core/http_server.py` 装配，`core/api/voiceprint_handler.py` 处理）：

| 端点 | 方法 | 入参 | 出参/语义 |
| --- | --- | --- | --- |
| `/enroll` | POST（multipart）| `speaker_id` + `file`（WAV 或 16k/16bit/mono PCM）| `enroll_speaker(sid, bytes)`；成功 `{success:true, client_id}`；sid 不在配置/音频无效 ⇒ false/400 |
| `/delete` | POST（表单/JSON）| `speaker_id` | `delete_speaker(sid)`；未注册 ⇒ false/400 |
| `/{speaker_id}` | DELETE | 路径参数 | 同上两形兼容 |
| `/list` | GET | — | `list_speakers()`：`{speaker_id,name,enrolled,freq,description?}`（freq 为 F-5 契约项）|
| 各端点 | OPTIONS | — | CORS 预检 |

- **客户端定位**：请求头 `device-id` 优先、回退 `client-id` ⇒ 进程级注册表 `get_voiceprint_provider(client_id)`；缺头/未注册 ⇒ 400「缺少 device-id/client-id 请求头」。**该头值须与连接装配时的 `client_id`（`device_id or session_id`）同形**（净化由 provider 注册时完成）。
- 模式约束：仅 local 模式支持运行时管理；http 模式经 `NotImplementedError` 捕获返回「当前声纹模式（http）不支持运行时管理，请使用 local 模式」/400。
- 鉴权现状：与服务端其余 `/xiaozhi/*` 管理端点同口径（内网信任、无独立鉴权）——风险与整改不属本组件 AC，登记于 integration-test.md IP-2 注记。
- 变更记录：
  - 20261020_voiceprint 迁移对齐补录（端点早已落码、旧清单未承载，本契约首次成文；语义零变更）

## 2. 跨接口流程：自动登记链路与主对话 LLM 请求的复用点（F-2/F-4）

### 2.1 复用点（唯一挂接面）  [覆盖 AC-5/7/9]  [稳定性：冻结契约——搭车通道不得换代为独立请求]

- **装配**：`Connection` 初始化时 `VoiceprintProvider(voiceprint_config, client_id=self.device_id or self.session_id)` 工厂选 local/http 实现；enabled ⇒ 挂 `conn.voiceprint_provider` 并 `register_voiceprint_provider(client_id, provider)`；连接关闭路径 `unregister`（`core/connection.py` close 段）。
- **标记**：`core/providers/asr/base.py` `handle_voice_stop`——整句 PCM⇒WAV 与 ASR `asyncio.gather` 并发识别；`speaker_name` 有效且 ≠「未知说话人」⇒ `conn._speaker_unknown=False`，否则 ⇒ `= bool(wav_data)`。**无任何音频上 conn 的语句**（AC-10 判据）。
- **注入**：`conn.chat` 构造 functions（`intent_type=="function_call"` ∧ `depth==0` ∧ 非 force_final_answer）时，在 `DIRECT_ANSWER_TOOL` 之后追加 `REPORT_SPEAKER_IDENTITY_TOOL`，条件 = **本轮有识别结果**（`conn._speaker_unknown` ∨ `conn.current_speaker` 为已知说话人名）∧ `provider.auto_enroll_enabled`〔20261112_voiceprint-rename 修订：原「仅未知注入」放宽，支持识别命中后改名上报〕；未知分支**追加即复位标记**（一次性消费）。同一次 LLM 请求（`response_with_functions`）内完成回答 + 身份返回——零额外调用（AC-5/7）。
- **收尾**：`tool_calls_list` 定型后先挑 `report_speaker_identity` 调用 ⇒ `handle_speaker_identity_report(conn, tc)` 直接 enroll（异常仅 log），再与 direct_answer 一并**从 real_tool_calls 剔除**（不进 func_handler）。
- 变更记录：
  - 20261020_voiceprint 迁入并按现码核实成文（行位以现码为准：注入段 chat functions 构造处、剔除段 tool_calls 收尾处）
  - 20261112_voiceprint-rename 注入条件放宽为「未知 ∨ 已知说话人」，改名场景依赖此入口

### 2.2 登记与复用语义  [覆盖 AC-6/10/11/12]

- `handle_speaker_identity_report`：解析 `arguments.name`（空/非法 JSON ⇒ 跳过）⇒ `provider.enroll_speaker_by_name(name)`（**不传音频**）。
- `enroll_speaker_by_name`：`_resolve_or_register_speaker`（命中既有说话人姓名⇒原 sid；未命中且 provider 记忆的**本轮识别命中的 speaker_id**（`_last_speaker_id`）非空 ⇒ **更名既有记录**——speaker_map 该 sid 的 name 更新（`auto_` 者持久化 roster，预配置者仅运行期生效、重启回配置名），speaker_id/向量/频率全保留，**不插入**；未命中且本轮为未知 ⇒ `auto_<slug>` 入 speaker_map + roster 持久化〔20261112_voiceprint-rename：改名判定依据=本轮识别结果，不做相似度比对〕）⇒ `enroll_speaker(sid, None)`：优先 `_last_embedding`（识别阶段已算，零重复提取），缺失回退 `_last_audio` 重提，皆无 ⇒ 告警 False；成功 ⇒ 写向量缓存 + `_bump_freq` + `_maybe_prune_speakers`（Top-N 伐 `auto_` 最低频、预配置保护）。
- 失败面：enabled=false / 无音频 / 缓存写失败 ⇒ 仅日志，返回值不被主对话链路消费（AC-7 不伤回复）。
- 变更记录：
  - 20261112_voiceprint-rename `_resolve_or_register_speaker` 增「本轮命中 ⇒ 更名既有记录」分支；`_identify_blocking` 增记 `_last_speaker_id`

## 3. 内部模块边界与符号表（实现符号单点真源）

| 符号 | 位置 | 职责 | 归属 |
| --- | --- | --- | --- |
| `LocalVoiceprintProvider._load_model` | `core/utils/voiceprint_provider.py` | 本地优先加载：`<local_model_dir>/<model_id末段>/<model_pt>` 存在且非空⇒直用；缺失⇒FileNotFoundError（含路径+获取指引），**无联网调用点** | F-1 |
| `SUPPORTS` / `DEFAULT_MODEL_ID` | 同上 | 三模型表（campplus 中英/voxceleb）；不在表⇒禁用 | F-1 |
| `_identify_blocking`（run_in_executor 包裹） | 同上 | 线程池推理；置 `_last_audio`/`_last_embedding`；命中⇒`_bump_freq`；未知⇒返「未知说话人」 | F-4/F-5 |
| `enroll_speaker` / `enroll_speaker_by_name` / `_resolve_or_register_speaker` / `_persist_dynamic_speakers` / `_load_dynamic_speakers` | 同上 | 登记/名册持久化重载 | F-2/F-3 |
| `_bump_freq`/`_load_freq`/`_persist_freq`/`_maybe_prune_speakers`/`_delete_speaker_internal` | 同上 | 频率账本与 Top-N 裁剪 | F-5 |
| `register/unregister/get_voiceprint_provider` | 同上（模块级） | 进程级客户端注册表 | F-6 |
| `REPORT_SPEAKER_IDENTITY_TOOL` / `handle_speaker_identity_report` | `core/utils/voiceprint_auto_enroll.py` | 虚拟工具定义（name 必填；描述含「仅亮明自身身份、说他人不调用」约束）与回调 | F-2 |
| `_speaker_unknown` 置位/消费 | `asr/base.py` / `connection.py` | 未知标记跨模块协议（唯一写点两处、读点一处） | F-2 |
| `VoiceprintHandler` + 路由装配 | `core/api/voiceprint_handler.py` / `core/http_server.py` | §1 HTTP 面 | F-6 |
| 配置段 `voiceprint` | `data/.config.yaml`（键表见 data-model §1） | 全开关/路径/阈值 | 各 F |

- 依赖方向纪律：`auto_enroll` 模块不 import connection（conn 作参数入）；provider 不 import handler（注册表反向被消费）；判定语义零关键词规则（REQ-4 红线，全仓无身份关键词匹配代码）。
- 已知注释漂移（不改码，tasks N2）：provider 类 docstring 仍述「modelscope 下载模型权重」，行为以本契约为准。

## 变更记录

- 20261020_voiceprint 迁移新建：自旧 `design.md` 三段「接口契约」合并成文（重复小节归并，DEC-3）+ 补录 §1 管理端点（DEC-1）；与现码逐项 grep 核实（本文件所有符号为 2026-10-20 事实）。
