# tasks.md — transport 任务清单（按需求 ID 分节）

> **测试追溯指针**：本清单验收点中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_transport/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。**T1~T20 / V1~V20 保留旧工单原号原样**（六元素压缩为一行，勾态校正处显式标注）；迁移轮新任务自 T21 起前向编号。

## 历史轮归档（2026-09-22 ~ 2026-10-18，旧四文件时代的已闭环工作）[converged]

> 证据细节见 `specs/changes/20261020_transport/20261020_transport_report.md` 与 `review/review.md`；含命令的 AC 原文留档在同台账 `requirement.md`。

### 2026-09-22 回补轮（REQ-1~7 → F-1/F-2/AC-1~7）
- [x] 无独立 T/V 编号（回补类：`framework/transport/` 与 `framework/mqtt/` 先码后 spec，本轮仅反向补写三分文件并核对结构断言 AC-1~7 全绿，D1 留痕）。

### 20261016_envelope 固定信封消息通道（REQ-8~12）
> 勾态校正：旧工单本区 T1~T9/V1~V8 **全部漏勾 `- [ ]`**，但该轮 changelog VERIFY 实录全 PASS 且台账/联动产物均交付——迁移轮按闭环校正为 `[x]` 留痕（非伪装：勾态与轮记录矛盾属旧文件自相矛盾点之一，登记 `.loop-state.json` migration_note）。

- [x] **T1** `message_envelope.{h,cc}`：BuildEnvelope/ParseEnvelope/IncomingMessage 纯逻辑（零 ESP；空格容忍；括号配对；双模回退；最小转义）[← REQ-8/9/12 → AC-8/9/13]
- [x] **T2** `message_channel.{h,cc}`：MessageChannel 单例（Start 幂等/Stop/SetSessionId/Send/SendBinary/Subscribe/Unsubscribe/SetOnBinary/SetOnStateChange；mutex、锁外回调；未装配 false）[← REQ-8~11 → AC-10/12，幂等补录见 AC-29]
- [x] **T3** 构建接入：framework CMake SRCS + INCLUDE_DIRS [← REQ-7/12]
- [x] **T4** OTA 装配点（联动 ota REQ-14/AC-15）：交棒点**先** `MessageChannel::Start(WebsocketTransport)` **后** `ws.Start(net_if,cfg)` [← REQ-10 → AC-11]
- [x] **T5~T7** 小智侧适配（主册 xiaozhi-service REQ-45~47）：protocol 基类删 SendText/session_id_ 拼接/全量回调；xiaozhi_protocol 只注册回调；xiaozhi_app 拆按 type 订阅（6 订阅 + ResetIdleTimer）[← 联动 AC-45~47]
- [x] **T8** clock 订阅（联动 clock-theme F-11/AC-16）：`Subscribe("clock_theme")` + 字段提取纯函数 [← REQ-9]
- [x] **T9** 服务端 payload 拍平（联动 xiaozhi-service REQ-48）：textMessageProcessor dict 拍平、旧路径不变 [← REQ-9 横向兼容]
- [x] **V1~V7** host 门禁（首立 2 ctest 程序）/ clock 门禁 / `idf.py build` / grep 结构断言（AC-11/12）/ 服务端 pytest / L2 boot / 既有回归（xiaozhi 2/2、digital_human 13/13）——**轮结果 2026-10-16：全 PASS**；L2 11 项中断言 9 PASS/2 数字人渲染 FAIL（git diff 核证既有遗留，非本轮回归）。
- [ ] **V8** 运行端到端（AC-15，条件项）：`SKIPPED(server-unreachable)` 留档，转未闭环节 V-a。

### 20261018_audio-multicast 下行语音按类型多播（REQ-13~16）
- [x] **T10** `audio_route.{h,cc}`：帧头解析纯逻辑（v3/v2/裸流按协商版本；畸形安全拒绝）[← REQ-14/15 → AC-17③/19②③]
- [x] **T11** 通道路由化：SubscribeAudio/UnsubscribeAudio + 路由表多播；OnData binary 分支「取 route→查表→分发」；SetOnBinary 收敛为 route 0 默认 [← REQ-13/14 → AC-16/17/19①]
- [x] **T12** 构建接入 audio_route.cc [← REQ-13]
- [x] **T13** 协议层注册 route 0 默认监听、解封逻辑不变（联动 xiaozhi-service）[← REQ-13/14 → AC-17②]
- [x] **T14** 服务端 `build_audio_frame` 纯函数 + `_do_send_audio` 门控 + 未协商裸流 [← REQ-16 → AC-20]
- [x] **T15** 诊断日志（tag 沿用 FW-MSG，偏差 D5；debug 级不作判据）[← 可测性 §5.7 归档口径]
- [x] **V9~V13** host 用例（+audio_route/dispatch 两程序）/ pytest 帧头布局 / 构建 / grep（AC-18/19③）/ 回归+boot（10/12 同两项既有遗留）——**轮结果 2026-10-18：结构/构建/host/pytest 全 PASS**。
- [ ] **V14** 运行验证（条件项）：`SKIPPED(server-unreachable)` 留档，转 V-a。（勾态校正：旧文件 V14 未勾、V20 已勾同为 SKIPPED——两态不一致，统一为「未闭环留档项不勾、SKIPPED 如实」，登记 migration_note。）

### 20261018_hello-handover 会话协商握手下沉（REQ-17~22，与上增量并行同轮）
- [x] **T16** host 用例先行（红）：握手用例组入 test_message_channel（连接即发/恰好一条/双 provider/平铺+新格式 ack）；实现期修正 D6-A（禁异常⇒「非法片段容错」）[← REQ-17~22 → AC-22~25]
- [x] **T17** 通道握手承载：HelloConfig/SetHelloConfig/AddHelloProvider/RemoveHelloProvider/SetOnHelloAck/SendHello + `kReservedHelloType` + OnState 先转发后组包 + OnData 保留类型内部消化 + hello_sent_ 复位 + HasTransport（D6-B）[← REQ-17~21]
- [x] **T18** 协议层交出 hello：SetHelloConfig + features provider + ack 消费（停表/提取 audio_params/kCloudUp）；驱动点迁 kConnected；OpenAudioChannel 改可达性+按需重协商（D6-D）；删 BuildHelloMessage 与 Subscribe("hello") [← REQ-17~20]
- [x] **T19** xiaozhi_app 核对：Activate 先于 SendHello（D6.1 时序前提）、OpenSession 语义保持 [← REQ-18/19]
- [x] **T20** artifact 固化：hello-envelope-example.json（AC-26 基线）[← REQ-21]
- [x] **V15~V19** host 4 程序 13 用例全绿 / 构建 PASS / grep 四判据（AC-12 修订三条 + 协议层零残留）/ pytest 141 passed / 回归全绿 + boot 10/12 同两项既有遗留——**轮结果 2026-10-18：闭环**（AC-26① artifact 比对含）。
- [x] **V20** 运行验证（条件项）：`SKIPPED(server-unreachable)`——旧文件已勾并注 SKIPPED，转 V-a 补跑（与 V14 勾态不一致问题见上校正）。

### 「咔咔声」修复轮（在码无册 · 20261020_transport 核实补录，无原 T/V 号）
- [x] **（无工单留档）修复轮事实**：`json_util.{h,cc}` 字段类型精确提取（JsonGetBool 只认布尔字面量）+ 协商响应 `audio_route` **布尔声明**成为 v3 启用唯一依据（数值误判致帧头当音频解码产生噪声的缺陷修复）+ 第 5 host 程序 `json_and_frame`（6 用例回归链）+ 服务端 welcome_msg 布尔声明。旧 requirements/spec/tasks/loop-state **均无本轮记载**（grep 全 spec 无命中，2026-10-20 核实）；修复日期以 git 史为准。迁移轮以 **AC-28/UT-12/偏差⑨** 补录承载，不虚构轮次 VERIFY 数字。

## 20261020_transport 结构迁移 + 实现对齐 [converged]

- [x] **T21 五件套落位**：`spec/`（spec.md F-1~F-6+基线/约束、unittest.md TP-1~22、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、embedded2-api.md、xiaozhi-esp32-server-api.md、quickstart.md、checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json` + `artifacts/hello-envelope-example.json`（自旧目录复制，存在性已核实）。
- [x] **T22 实现对齐核实**（代码为事实源）：grep 结构断言**全复跑 PASS**（AC-1~5、AC-6 替代判据、AC-11 两条、AC-12 三条含常量唯一命中、AC-13/18/19③、协议层残留）；AC-6 口径漂移按现码改写（偏差⑦）；REQ-2 四态 vs 适配器两态翻译登记交裁定（偏差⑧）；在码无册补录 AC-28（修复轮）与 AC-29（装配幂等/显式停止）；`Stop()` 生产无调用点核实（偏差⑩）；`transport:"websocket"` 组包硬编码观察项核实（embedded2-api §4.3）。`idf.py build`/ctest/pytest **未由迁移轮重跑**（声明见 quickstart 顶部），历史按轮归档。
- [x] **T23 迁移自检**：REQ-1~22 映射表全覆盖（spec.md 开头）；AC-1~27 编号零变更 + 前向新增 AC-28/29；符号三分（F 正文零符号/AC 判据可观测/符号与命令归 plan）；status 统一 done 且旧文件三处自相矛盾（引言 review 残留、AC-14「12 项」vs 同轮「11 项」、T/V 首工单漏勾、V14/V20 勾态不一）核实校正留档；跨组件引用一律新路径（ota / xiaozhi-service / mcp / websocket2——后两者迁移并行中，路径已核实在位）。
- [x] **T24 收口（主会话执行，非本组件迁移 agent 权限范围）**：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径；旧 `specs/transport/` 四文件 + `.loop-state.json` + artifacts 从工作区移除（git 历史可溯）。**完成证据（2026-10-20 主会话）**：三处索引已改指 `specs/specs/transport/` 并登记 `20261020_transport` 台账行；旧目录已删除（删前 `git ls-files` 确认全部处于 git 历史）。

## 未闭环与下轮目标

- **V-a 运行级条件项补跑（AC-15 / AC-21 运行面 / AC-27-C 轴 ← 旧V8/V14/V20）**：服务端可达环境按 quickstart §3 观察链执行（QEMU 端口纪律 5590–5599，禁占 5555/5557）；结果记 `.loop-state.json`。宪法 §4：不可达永远记 SKIPPED、不判 FAIL。
- **V-b 四态上送裁定（REQ-2 观察项 ← 偏差⑧/DEC-4）**：人工裁定二选一——① 适配器补齐 kConnecting/kError 翻译（新增 AC 号前向追加，UT-21 落用例）；② 维持两态现状并修订 REQ-2 口径（变更日志留痕）。迁移轮不动 REQ/AC。
- **V-c `MessageChannel::Stop()` 生产挂接（AC-29 生产面 / UT-20 ← 偏差⑩）**：依赖 ota F-5 生命周期门控改动集（ota 台账 V1；其前置 websocket2 显式停止 REQ-19 未落地）；落地时 OTA 销毁路径统一调 Stop，并同步 ota/xiaozhi-service 两册口径。
- **V-d MQTT 真实实现（AC-4 占位升级 / UT-22 ← D2）**：待 4G/ML307 板，同源增量回本组件（含 `transport` 字段供值改装配方注入的联动，embedded2-api §4.3 观察项）。
- **V-e 数字人渲染遗留 2 项（不属本组件）**：L2 启动链路「数字人接管画面」「渲染循环首帧」两项 FAIL 两轮同项、git diff 核证与 transport 改动零交集——归 `specs/specs/digital-human` 另开 spec 修复（关联已知 QEMU 渲染异常 + 堆损坏）；本组件每轮 VERIFY 继续按「既有遗留」口径记录。

## 20261028_specs-rewrite
- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md（自 embedded2-api.md 改名）/ xiaozhi-esp32-server-api.md）；unittest.md 按 IP/IT 改写；api/ui 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- 说明：artifacts/ 原样保留。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
