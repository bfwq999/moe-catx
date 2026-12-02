# review.md — xiaozhi-service 代码审核与验证留档（按需求 ID 分节）

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史 spec.md 各「验证结论」段归档于此；组件现状以 `spec/` 与 `plan/` 为准。

## 20260922_migration / 20260922_downlink-split / 20260925_run-loop（T10~T19 后，2026-09-25）
- **AI 初审**：`idf.py build` 退出码 0（QEMU 板，IDF v6.0.2）；AC-1~12 grep 结构断言全 PASS；AC-16/17/19/20/21/22/23/24 实现与文档一致（运行态状态机、自动监听、OTA 超时取用、空闲超时迁移、上行、下行消费、MCP 预取均落码）。
- **遗留/风险**：AC-13/18/19/21/22/24 运行级断言依赖服务端可达（`192.168.1.3:8003` 不可达），记 SKIPPED 条件项；QEMU 音频当时为虚拟源（后由 D16/D19 换代）。
- **偏差回写**：D12 启停命名；实现修正 ①`app_` 指针类型 ②EventBus 公共单例（D13）。

## 20260925_binding-recovery（REQ-27 轮，2026-09-25 第三轮）
- **AI 初审**：AC-1~12 PASS；AC-13 SKIPPED（服务端不可达）；根因定位获用户复测证实（绑定桩不写缓存⇒反复弹绑定态打断会话）。
- **建议**：运行时项（T30）由用户 5557 实例复核。

## 20260926_binding-gate（REQ-30 轮 VERIFY，2026-09-26）
- **AI 初审**：`idf.py build` 退出码 0、`py_compile ota_handler.py` 通过、AC-32/33/34/35 grep 判据全命中 ⇒ PASS；AC-35 运行项留用户 QEMU 5557 复核（条件项）。
- **遗留**：D22 开发期模拟注入桩（用户指定）在真实绑定服务落地后须移除。

## 20261014_server-emotion（AC-36~39，2026-10-14）
- **AI 初审**：AC-36 PASS（3 用例：JSON 结构/默认值/异常不抛）；AC-37 PASS（7 用例：5 组参数化 + 端到端 payload + 失败不抛）；AC-38 PASS（4 用例：23 名全解析、命令字合法、名字集一致）；AC-39 PASS（静态断言 6 项）。
- **回归**：server 全量 pytest **101 passed**（原 87 + 新增 14，无破坏）。

## 20261016_envelope（REQ-45~48 实现后，2026-10-16）
- **AI 初审**：AC-45/46/47/48 全 PASS（AC-48：`test_text_message_processor.py` 8 passed，server 全量不回归）；`idf.py build` 0；既有 `test/xiaozhi`、`test/digital_human` host ctest 不回归。
- **运行验证**：QEMU 日志 9 订阅成功、主题加载、零 abort；服务端 hello 旧平铺被设备双模解析（会话就绪）；纯 QEMU 日志类断言记条件项 SKIPPED。
- **偏差回写**：D23 判据口径修正（`xiaozhi::Transport` 宽判据误伤 `TransportState`），记 transport design D3。
- **boot L2**：PARTIAL（9/11；2 项失败为数字人渲染既有遗留，非本组件回归——如实记录不伪装）。

## 20261017_single-file（REQ-49 / AC-49 实现后，2026-10-17）
- **AI 初审**：AC-49 ①~⑤ 全 PASS；AC-1/AC-45/AC-10 修订判据全命中；构建 0（1413/1413，bin 0x1d4b00）；`test/xiaozhi` ctest 2/2；`XiaozhiApp` 调用点零改动。
- **结论**：与 D21 设计一致、无实现偏差；本轮 VERIFY PASS。

## 20261018_hello-handover（移交回写轮复跑，2026-10-18）
- **AI 初审**：AC-6 PASS（解析/注入符号 8 处 ≥6；`BuildHelloMessage`=0 为移交预期）；AC-12 PASS（`Subscribe("hello"`=0、`Subscribe("ping"`=1）；AC-45/46 PASS（修订判据）；AC-43/41 按修订口径复跑；构建 0；`test/xiaozhi` 2/2、`test/message`、`test/mcp`、`test/digital_human` 13/13 不回归。
- **说明**：仅职责移交判据回写，不改 REQ 编号与状态机。

## 20261020_spec-migration（结构迁移自检）
- **AI 初审**：REQ-1~49 全量映射入 F-1~F-10 + 基线/工程约束（映射表见 spec.md 开头）；AC-1~49 编号零变更；D1~D23 全部保留在 embedded2-api §4；命令归 quickstart、结构断言目标归 api（spec 无技术符号残留主体）。
- **发现**：① 旧 design 引用 `artifacts/xiaozhi-downlink-example.json` **文件不存在**（悬空引用，已在 data-model §3.2 标注，待补样例或改指 server 夹具）；② `design.md` 存在两个 "D21" 编号（2026-09-26 绑定注入桩 vs 2026-10-17 单文件化）——迁移时将前者改号 D22 消歧，git 历史中的旧文按此表读取；③ 本仓尚无 `.speckit/constitution.md`，门禁以子工程 AGENTS.md 为基准（plan.md 头部声明）。
- **人工终审**：待用户复核本迁移（结构变更，需求口径零变更）。

## 20261020_listen-on-uplink（⑦ AI 初审，待人工逐条裁定）
- 覆盖：本组件 AC-50（语音活动信号区分来源）/ AC-51（下行按实际播出能量）；冻结契约 `../specify/xiaozhi-esp32-embedded2-api.md` §1.21；宪法 §2/§3/§5。
- **AI 初审问题清单（只列有问题项；已核验通过项不单列，末尾覆盖声明）**：
  | # | 维度 | 问题 | 关联 | 证据(文件:行) | 严重级 | 建议 |
  | --- | --- | --- | --- | --- | --- | --- |
  | Q2 | 需求符合度 | 上行收尾防悬挂：补发 `false` 仅于 `StopChat`，`Stop/Pause/空闲超时` 全汇聚 `StopChat`（619-627、488）⇒ 无悬挂路径；**极端路径待确认**：协议层断连若绕过 `StopChat` 是否可能漏发上行停止（低概率） | AC-50 | xiaozhi_app.cc:431-433、619-627、488 | P3 | 待人确认极端路径是否需补强 |
  | Q5 | unrequested | 多做了 `test/digital_human/CMakeLists.txt` 的 fixtures 路径修正（改指 `xiaozhi-esp32-scripts`），与本次需求无关（修既有 CI 失效） | — | test/digital_human/CMakeLists.txt（DH_FIXTURES_DIR） | P3 | 交人裁定：保留（修真实 CI）或回退 |
  | Q8 | 缺陷（评审中发现已修复）| 下行出口对每块有声 PCM 都发 `talk:start`，rig 的 talk 序列被每块重置回头部，嘴型钉在序列开口段（实测[0,3]）表现为"张开不动"；已修复为仅**上升沿**发一次 start，序列完整循环（[0,12]）；host 引擎测试 `test_digital_human_downlink.cc` 复现并验证 | AC-51 | xiaozhi_app.cc:1018（已改为上升沿判断）| P2 | 已修复，待确认合入 |
  - **覆盖声明**：其余 AC-50（出口区分）/ AC-51（下行按实际播出能量）/ AC-67 互斥（靠 `speaking_` 暂停上行采集，xiaozhi_app.cc:281、839-842，已核验通过）/ 既有 AC-1/16/20/55 已逐项核验通过、无问题。
- **四验证动作（AI 侧已做）**：
  - 跟踪代码执行：host ctest xiaozhi **2/2** 不回归；固件 `idf.py build` 0 错误
  - 合规检查：§5 无凭据泄露 ✓；§3 分层（出口在应用层、未沉框架/传输层）✓
  - converge 复核：AC-50/51 实现+单测齐；缺口仅 LOW 环境项；交付闸门未满足（缺本节点人工签 + ⑧）→ 未置已交付，属实 ✓
  - 功能验证（界面按规范）：待真机/虚拟板人工（上行聆听/下行口型的真实对话日志序列）
- **待人工裁决**：Q2/Q5/Q8 逐条 accept/打回/记录；Q8 为评审中发现并修复的下行口型缺陷（P2，已修复待确认）；人工终审判定后合入并进入 ⑧ 集成测试。
- 宪法沉淀：本节未暴露需回流的跨子工程公共红线。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md（头部 status 行沿用）；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并重写为门禁+闭环汇总格式）；plan/plan.md → specify/design.md（原文迁入+路径改写）；plan/data-model.md → specify/data-model.md；plan/quickstart.md → specify/quickstart.md（命令一字未改）；plan/unittest.md → specify/integration-test.md（按 IP-1~IP-9 改写，TP/UT 映射见文末表）；plan/xiaozhi-esp32-embedded2-api.md / plan/xiaozhi-esp32-server-api.md → 同名迁入（已全名）；spec/20261020_listen-on-uplink_report.md、spec/20261021_sleep-mode_report.md → 与 changes 台账同名文件比对不一致 → review/appendix_* 留档。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 207 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：spec.md 头部 status 沿用 implementing；白名单 2 处：specify/design.md 与 specify/xiaozhi-esp32-embedded2-api.md 中「spec/plan 职责边界」为 .speckit/constitution.md 章节名引用（非文件路径）。

## 20261128_tts-language-route（④ 代码审核 · 待人工裁定）
- 需求/分支：20261128_tts-language-route TTS 按语言自动路由 · 分支 xiaozhi-esp32-xiaozhi-service（已随 ③ 交付闸门合并主干，提交 5d7c7240/b3e3c1d6，合并提交 86523c97，worktree 已清理）
- 覆盖：`specify/spec.md` F-27 / AC-176~181 [← 20261128_tts-language-route] · 冻结契约 `specify/xiaozhi-esp32-server-api.md` §1.17、`specify/data-model.md` §8/§8.1、`specify/design.md` §3.17 · `specify/integration-test.md` IP-26/IT-26 · 服务端 `AGENTS.md` 测试/凭据纪律
- **评审人**：
- **日期**：

### 1. AI 初审问题与人工裁决（逐条块，只列有问题项）

#### Q1 [P1·联调一致性/需求符合度] TTS 装配早于 hello 写入语言且无重建，英文路由在真实运行链路中可能不生效
- 关联：AC-177（按会话语言选实例）、AC-178（会话级稳定）· `specify/xiaozhi-esp32-server-api.md` §1.17「会话初始化按语言选 TTS 配置名」· `design.md` §3.17「client_language 为路由真源」
- 证据：`core/connection.py:908` 后台 `executor.submit(self._initialize_components)` → `:565-566` `if self.tts is None: self.tts = self._initialize_tts()` → `:778` 读取 `getattr(self, "client_language", None)`；赋值点在 `core/handle/helloHandle.py:69` `conn.client_language = reported_language`，发生在 `_route_message` 收到 hello 之后（`connection.py:314-319/431-434`），二者无同步屏障；`self.tts` 全程只装配一次。
- 背景：spec 假设「设备 hello 上报语言 → 会话初始化时按语言选 TTS」，语言上报与 prompt 注入（F-24）已走通，TTS 路由复用同一语言真源。
- 代码现状：TTS 在后台初始化线程一次性装配，hello 帧处理在消息循环里异步到达；常见无远程配置路径下后台线程先完成装配，此时 `client_language` 尚未赋值（`getattr` 返回 `None`），路由回落默认中文 TTS；hello 写入语言后既无 TTS 重建、也无 prompt 补渲染。
- 为何是问题：用户报的正是"英文文本用中文音色合成"——本需求若按时序缺陷运行，英文会话仍会用默认中文 TTS，核心功能未修复；AC-177/178 在测试里靠直接注入语言通过，掩盖了真实时序。
- AI 建议：二选一——① hello 写完 `client_language` 后触发 TTS 重建（`self.tts = self._initialize_tts()`，注意 `open_audio_channels` 重开与并发安全）；② 把 TTS 装配推迟到 hello 之后（语言就绪事件/屏障），并把 prompt 补渲染一并纳入（参考 `xiaozhiThemeStateMessageHandler.py:58-61` 的主题状态补渲染做法）。同时补一条走真实消息循环的 IT 用例（先发 hello(en)、再断言 TTS 实例为英文配置），替换当前直接注入属性的假绿用例。
- **评审结论**：

#### Q2 [P2·性能/需求符合度] 本地 Kokoro 英文合成 RTF≈1.03~1.49 慢于实时，300MB 权重冷加载在会话初始化热路径
- 关联：AC-180（本地真实合成可用）· `design.md` §3.17 风险段「310MB ONNX CPU 冷加载（连接初始化期，需实测）」
- 证据：`core/providers/tts/sherpa_onnx.py:103` 按 `model_dir+参数` 共享 `OfflineTts` 实例（冷加载一次约 2.6s）；实测 sid 0/1/2 合成 3 秒英文文本 RTF 1.49/1.19/1.03（`review/20261128-delivery-evidence.md` 记录了 load 2.6s / synth 4.61s）；`connection.py:566` TTS 装配在 `_initialize_components` 内，阻塞该连接的组件就绪。
- 背景：DEC-8 用户指定本地模型（不用云端 Qwen3TTS），接受零密钥与零下载；spec 未设 RTF 硬门禁，仅要求"记录实测"。
- 代码现状：冷加载与合成都在连接初始化/CPU 同步路径；首个英文会话用户可能等待数秒才听到首句，且低配设备上 RTF>1 会导致播报延迟累积。
- 为何是问题：不是 bug，但属上线前必须让人知悉的体验取舍；中文路径不受影响（默认 KokoroMisakiTTS），但英文路由一旦启用即承担此代价。
- AI 建议：记录在案并在 ⑤ 用户验收实听确认可接受度；若不可接受，降级方案为调低 `num_threads` 或改 `sid=2`（RTF 最低），或回退到 Piper 英文模型（需新下载，另立需求）；不阻断当前交付。
- **评审结论**：

- 覆盖声明：其余 AC-176（配置解析/关闭回落）、AC-179（失效回落 + warning 日志）、AC-181（无副作用/零回归）已逐项核验通过、无问题；`role_voice_it.py` 回归修复已核（20 passed）。
- 覆盖度小结（只列缺口）：
  - IP-26 / IT-26 有 7 组断言且回填测试类，但断言③走"直接注入 client_language → 手工调 _initialize_tts"，未覆盖真实 hello → TTS 装配时序（见 Q1）；非"未覆盖"，判 `partial`。

### 2. 功能验证（开发负责人）
- 英文会话实听：设备 hello 上报 `language=en` 后，实际播报是否为英语音色而非中文音色（对照 Q1 时序）：
  - **评审结论**：
- 中文零回归：默认配置（路由关闭/缺段）下中文音色与改动前一致：
  - **评审结论**：

### 3. 跟踪代码执行（动态核查 · AI 能跑的先跑并落结论+证据）
- **[AI ✓] 本轮定向测试已跑**：`pytest tests/test_tts_language_route.py tests/it/test_tts_language_route_it.py -q` → 14 passed；`test_role_voice_it.py` 回归修复后 20 passed；AC-180 本地 Kokoro 实跑产出 172,740 B wav。
- **[AI ✓] 全量回归**：940 passed，1 skipped；18 failed + 26 errors 均为基线既有（模板断言 PiperStream/EOU 与 master 不符、真机 IT 环境项、`test_clock_package_import.py` 模块缺失），逐项已核与本需求 diff 无关。
- **[AI ✓] 真实时序静态取证**：`connection.py:908/565-566` 与 `helloHandle.py:69` 的先后关系见 Q1 证据；测试直接注入语言见 Q1。
- 人工异议（仅当不认同上述执行结果时填）：

### 4. 合规检查（客观可判定项 AI 已实跑并落 `[AI ✓]`）
- **[AI ✓] 凭据未硬编码**：本需求新增代码/测试 `grep 'sk-|api_key|password|token'` 仅命中 `test_tts_language_route_it.py:170` 的反向断言（assert `"api_key" not in en_conf`）；英文 provider 配置零密钥。
- **[AI ✓] 配置模板默认关闭**：`config.yaml:884-893` `tts_language_route.enabled: false`，中文零回归开关成立。
- **[AI ✓] 零 DDL / 零 vp-config**：本需求 diff 无 `sql/migrations/`、无实体/字典/菜单配置变更。
- **[AI ✓] 测试端口纪律**：本需求测试无端口监听/起服务（纯逻辑 + 本地文件合成），未占 8000/8003/8013。
- **[需人判断]** 运行配置 `data/.config.yaml` 已启用 `enabled: true`（本需求改动）——是否接受该默认启用（模板仍 false）：
  - **评审结论**：
- 人工异议（仅当不认同某条 AI 判定时填，附 文件:行）：

### 5. 阶段 C 结果复核（AI 给推荐结论+证据+「怎么查」，人工独立核验后确认/否决）
#### C1 AC 全覆盖 + 集成点全覆盖判定
- AI 推荐：`partial`——AC-176~181 均有带号测试（`grep 'AC-17[6-9]\|AC-180\|AC-181' tests/` 双文件命中），IP-26/IT-26 七组断言与回填测试类齐备；但 AC-177/178 的真实时序未覆盖（Q1）。
- 证据：`tests/test_tts_language_route.py`（7 例）、`tests/it/test_tts_language_route_it.py`（7 例）、`integration-test.md` IT-26 回填行。
- 怎么查：`grep -rn 'AC-177' tests/test_tts_language_route.py tests/it/test_tts_language_route_it.py` 看用例断言是否走真实消息循环；若只直接设属性调纯函数，即为 partial。
- **评审结论**：

#### C2 缺口四分类（含 unrequested 判定）
- AI 推荐：Q1 归 `partial`（有实现、测试通过但真实链路不满足 AC-177），非 `missing`；无 `unrequested`（本需求 diff 17 文件均可回链任务/AC）。
- 怎么查：`git diff --stat 82d9ed50..HEAD` 列本轮文件，逐个回链 AC/T 任务；回链不到即 unrequested。
- **评审结论**：

#### C3 交付闸门/交付物
- AI 推荐：成立（`changes.md` 已交付、证据快照落 `review/20261128-delivery-evidence.md`、测试全绿）；但 Q1 未关闭前 ⑤ 验收需带条件。
- 怎么查：打开 `changes.md` 该行状态 + `review/` 证据快照 + 跑定向测试确认 14 passed。
- **评审结论**：

#### C4 归档动作
- AI 推荐：一致（`changes.md` 状态已交付、tasks 本需求分节已清、loop-state codeLocation=merged、worktree 已清理）。
- 怎么查：`grep '20261128_tts-language-route' specs/changes/changes.md` 看状态；`grep '20261128_tts-language-route' specs/specs/xiaozhi-service/tasks/tasks.md`（本需求分节已清故无）；`git worktree list`（无该 worktree）。
- **评审结论**：

### 6. 评审结论与关闭状态
- P0–P2 关闭：Q1(P1) 待关闭、Q2(P2) 待关闭 → 全部关闭后方可进入用户验收测试。
- **评审结论**（总结论由人签，AI 不给"通过"）：

### 7. 规则回补（每条 P0–P2 关闭必附"是否沉淀"判定）
- Q1 → 待裁定：若确认是规范漏洞（"动态赋值属性 + 后台一次性装配缺同步"属跨需求通用反模式），回补进 `implement` SKILL.md 阶段 A 拆任务纪律（动态会话属性的消费任务必须含时序验证/真实链路 IT）；若属一次性，记理由不补。
- Q2 → 待裁定：若为单工程性能记录习惯问题，回补进服务端 `AGENTS.md`（本地 TTS provider 选型的 RTF 实测记录要求）；若仅本需求一次性，记理由不补。
- 回补失效复查：已读同组件 review.md 历史分节（20260922~20261028），均为迁移快照类、无规则回补块，本轮未再踩历史已补规范。
