# 逻辑网络层（Transport）/ 消息通道完成报告（合并总工单 20261020_transport）

> 本文件聚合 6 个需求/增轮 + 1 个在码无册修复轮（追认）+ 迁移对齐轮的完成报告（需求原文与 AC 含命令原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/transport/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260922_transport-backfill

#### [specify-backfill] 2026-09-22 回补轮（结构断言 AC-1~7 全绿；先码后 spec，D1 留痕）

- **规格**：反查已落地的 `components/framework/transport/`（`Transport` 抽象 + `WebsocketTransport` + `MqttTransport`）与 `framework/mqtt/`，提取 REQ-1~7（统一接口/状态与数据上送/不负责连接生命周期/WS 适配器/MQTT 预留/框架归属/可构建不破坏边界）与 AC-1~7 判据；归属判定（非 framework/websocket2/ota ⇒ 新建 transport spec）。
- **验证**：grep 结构断言当轮全绿 + `idf.py build` 0；偏差 D1（违反顺序铁律，约定后续先改 spec 再改码）、D2（MQTT 占位决策）。
- **状态注记**：引言「置 review 待复盘核验」与 front-matter `done` 的矛盾由迁移轮核实裁定 done（后续各轮 VERIFY 事实核验闭环；见组件 checklist DEC-1）。

## 20261016_envelope

#### [implement] 2026-10-16 实现轮（VERIFY 全 PASS）

- **实现**：新建框架消息通道 `components/framework/message/`——`message_envelope.{h,cc}`（`BuildEnvelope` 固定三字段信封/最小转义/载荷原样嵌入；`ParseEnvelope` 双模解析：新格式载荷括号配对提取、旧平铺整条透传、空格容忍、不可解析拒绝）+ `message_channel.{h,cc}`（`MessageChannel` 单例：`Start` 幂等装配/`SetSessionId` 自动携带/`Send`/`SendBinary`/`Subscribe`/`Unsubscribe` 同 type 多订阅者值拷贝分发/`SetOnBinary`/`SetOnStateChange`；mutex 锁内快照锁外回调；未装配恒 false）。装配点上移：`main/ota/ota_service.cc` 交棒点**先** `MessageChannel::Start(make_unique<WebsocketTransport>())` **后** `ws.Start(net_if, cfg)`（顺序约束，防早期事件丢失）；小智侧删传输持有（联动 xiaozhi-service REQ-45~47）；`xiaozhi_app.cc` 拆按 type 订阅 6 业务类型；clock 订阅 `clock_theme`（联动 clock-theme F-11）；服务端 `textMessageProcessor.py` payload 拍平（联动 xiaozhi-service REQ-48）。
- **验证**：host 门禁首立（信封/通道 2 ctest 程序）退出 0；`test/clock` 退出 0；`idf.py build` 0；grep AC-11（装配唯一）/AC-12（零小智语义）全绿；L2 启动链路 11 项中断言 9 PASS / 2 数字人渲染 FAIL——`git diff --stat` 核证本轮未触碰渲染代码、日志零崩溃 ⇒ **既有遗留**非本轮回归（另开 spec）；回归 `test/xiaozhi` 2/2、`test/digital_human` 13/13；AC-15 运行 `SKIPPED(server-unreachable)`。跨组件同源：ota AC-15、xiaozhi-service AC-47 同轮 PASS。
- **偏差**：D3 判据精确化（AC-11/AC-47「不持有传输」不能宽到 `xiaozhi::Transport`——TransportState 枚举引用合法；AC-46 改匹配声明/调用形态防注释误伤）。工单注：本轮 T1~T9/V1~V8 旧文件全部漏勾，迁移轮按轮记录闭环校正（勾态校正留痕）。

## 20261017_voice-channel-retraction

#### [specify-retraction] 2026-10-17 立项后撤销轮（评审撤销，无代码改动）

- **过程**：提出「语音通道按类型分发/监听+仲裁」（拟 REQ-13~19），当日经评审**撤销**。用户拍板：互斥由应用端承担，底层不引入通道/令牌/仲裁机制（`CodecDevice` 保持纯粹能力抽象；`AppManager` 前台唯一性已提供互斥基础）。撤销理由四条（回调冗余/纯串行不可行——语音时效晚播即错/过度设计为不存在的使用者固化/落点争议未收敛）完整归档 `requirement.md`。
- **效力边界**：撤销仅约束**仲裁类机制**；「下行语音该给谁」的分发问题独立存续（次日 REQ-13~16 仅分发部分重新立项承接），本结论作为 2026-10-18 A 增量非目标清单的依据。

## 20261018_audio-multicast

#### [implement] 2026-10-18 实现轮 A（REQ-13~16；V9~V13 PASS、V14 SKIPPED）

- **实现**：`audio_route.{h,cc}` 帧头解析纯逻辑（v3：`type(1B)|route_id(1B)|payload_size(2B,BE)|payload`，route_id 复用 reserved；v2：4B reserved 低位字节；kRaw 裸流 route 0；畸形/短帧安全拒绝不越界读）；`MessageChannel` 增 `SubscribeAudio/UnsubscribeAudio` 路由表多播，`OnData` binary 分支「取 route→查表→分发整帧+route」（偏差 D4：不剥净荷，防协议层二次解析损坏音频），`SetOnBinary` 收敛为 route 0 兼容回落；协议层注册 route 0、解封逻辑不变（联动 xiaozhi-service）；服务端 `build_audio_frame` 纯函数 + `_do_send_audio` 仅 `audio_route_enabled` 时带头、否则裸流（单侧升级不断联）；诊断日志沿用 FW-MSG（偏差 D5）。事实核查修正：WS 路径此前服务端直发裸 Opus、设备 v2/v3 解析在码未启用 ⇒ 本增量是「启用带类型标识格式」非改既有格式。
- **验证**：host 增 2 ctest 程序（audio_route / audio_route_dispatch）全绿；pytest 帧头布局/裸流回退/双向同契约 PASS；构建 0；grep AC-18（路由业务名词空，判据不含 xiaozhi 词）/AC-19③（零 ESP）PASS；回归全绿；L2 boot 10/12（同两项既有遗留）；V14 运行 `SKIPPED(server-unreachable)`。

## 20261018_hello-handover

#### [implement] 2026-10-18 实现轮 B（REQ-17~22，与 A 并行同轮；V15~V19 PASS、V20 SKIPPED）

- **规格裁定**：用户裁定 hello 属连接握手不属应用会话 ⇒ 触发/承载/封装下沉 `framework/message`，**显式修订** REQ-6/REQ-11「不含 hello」条款并同步改写 AC-5/AC-11/AC-12 判据（不留自相矛盾门禁）；落点、并行排期、服务端内存缓存（归 mcp）三项子裁定归档台账。
- **实现**：`kReservedHelloType` 保留类型（通道唯一业务字面量，内部消化不再向业务分发）；`HelloConfig`/`SetHelloConfig`（基础字段由协议层注入、通道不读 NVS）；`AddHelloProvider/RemoveHelloProvider`（多源注入，逐字段合并非裸拼）+ `SetOnHelloAck` + `SendHello`；`OnState(kConnected)` **先状态转发后组包发出**（provider 注册先于组包，D6.1）；`hello_sent_` 幂等——非连接态与 `Stop()` 复位（重连即重协商，D6-C「一次协商发起恰好一条」）；下行平铺/新格式双模提取 session_id 先行持有。协议层交出 hello：`Subscribe("hello")`/`BuildHelloMessage` 删除，协商驱动点迁 kConnected，`OpenAudioChannel` 改「可达性判定（`HasTransport`，D6-B）+ 按需重协商」（D6-D），ack 消费提取 audio_params、超时回落 kCloudDown 语义保留（联动 xiaozhi-service AC-6/12/45/46 回写）。MCP 侧 `McpServer::Activate` 注册 tools provider（内容归 `specs/specs/mcp/`）。服务端 `helloHandle` 受理 + `welcome_msg`（含 `audio_route: True` 声明、audio_params 采纳）。
- **验证**：ctest 4 程序 13 用例全绿（含 4 握手用例：连接即发/恰好一次/多源注入与容错/ack 闭环）；`idf.py build` 0；grep 四判据 PASS（AC-12 修订三条 + 协议层零残留）；pytest **141 passed**（AC-26② 拍平取值路径不变）；artifact 基线比对（T20 固化 `hello-envelope-example.json`，键名零增删、mcp_tools 唯一新增可选键）；回归全绿；boot 10/12 同两项既有遗留；V20 运行 `SKIPPED(server-unreachable)`。偏差 D6-A~-E 回写设计并迁入 plan（禁异常改值防御、AC-24④ 判据改写、audio_params 豁免、注释类名清理）。status implementing → done。

## 「咔咔声」修复轮（在码无册 · 追认，无原工单）

#### [unlogged-fix → backfill] 修复日期以 git 史为准（20261020_transport 核实追认）

- **实现**：`json_util.{h,cc}` 字段**类型精确**提取纯逻辑（`JsonGetBool` 只认布尔字面量——注释显式登记服务端 hello `audio_route` 为布尔声明、`JsonGetInt` 会把布尔误判缺失 ⇒ 回落 kRaw ⇒ v3 帧头被当音频解码产生「咔咔」噪声的缺陷机理）；设备端启用带类型头格式的**唯一依据**改为协商响应布尔字面量真声明（`SetAudioFrameVersion(kV3|kRaw)` 门控、停止复位）；服务端声明布尔化对齐；新增第 5 host 程序 `json_and_frame`（6 用例回归链：json_get_bool_literal / json_get_bool_number / json_get_int_boolean_misclassified / negotiate_from_real_hello / strip_v3_header_yields_clean_opus / onbinary_negotiated_vs_raw）。
- **台账缺口**：旧 requirements/spec/design/tasks/loop-state 均无本轮记载（全 spec grep 零命中核实）；本轮不虚构 VERIFY 数字，历史 ctest 程序数 2→4→5、用例数 13→42 演进归因于此轮与 2026-10-18 双增量。

## 20261020_transport

#### [migration+realignment] 2026-10-20 结构迁移 + 实现对齐（VERIFY：迁移自检 PASS）

- **交付**：旧四文件（`specs/transport/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/transport/`（spec.md：REQ→F 映射表 + 契约不变量 + F-1~F-6 + AC-1~29 + P-1/P-2 + SC/基线/约束/验收原则/状态汇总；unittest TP-1~22；checklists；plan 六份：plan.md / data-model.md / embedded2-api.md / xiaozhi-esp32-server-api.md / quickstart.md / checklist.md；tasks T1~T24 + V-a~V-e；review 七节；`.loop-state.json`；artifacts 复制）+ 本合并总工单（含 AC-1~27 含命令原文留档）。
- **对齐核实**（代码为事实源）：AC-6 装配点口径漂移按现码改写、判定并 AC-11 同源链（偏差⑦）；REQ-2 四态 vs WS 适配器两态翻译现状登记交裁定（偏差⑧/V-b）；补录 AC-28（修复轮在码无册，偏差⑨）与 AC-29（装配幂等 + `Stop()` 显式停止在码在测、**生产无调用点**——挂 ota F-5 门控改动集，偏差⑩/V-c，如实标注）；`transport:"websocket"` 组包硬编码观察项（P-2/MQTT 增量联动）；status 统一 **done**，旧文件四处自相矛盾（引言 review 残留/AC-14 项数 12 vs 11/首工单漏勾/V14-V20 勾态不一）核实校正留痕。
- **验证**：grep 结构断言**全复跑 PASS**（AC-1~5、AC-6 替代判据、AC-11 两条、AC-12 三条含 `"hello"` 常量唯一命中、AC-13/18/19③、协议层零残留）；`idf.py build`/ctest/pytest/boot **不由迁移轮执行**（不伪造结果），各轮历史 PASS/SKIPPED 数字归档原样；AC-15/21 运行面/27-C 轴维持 `SKIPPED(server-unreachable)`（V-a 待补跑）；artifacts 与跨组件新路径（ota/xiaozhi-service/mcp/websocket2/clock-theme）存在性核实。
- **遗留（转 tasks 未闭环）**：V-a 运行条件项补跑（旧 V8/V14/V20）、V-b 四态裁定、V-c Stop 生产挂接（依赖 ota V1 / websocket2 REQ-19）、V-d MQTT 真实实现（待 4G 板）、V-e 数字人渲染 2 项遗留（归 digital-human 另开 spec）；T24 收口（索引 `specs/specs/specs.md`/`changes.md`/`README.md` + 旧 `specs/transport/` 移除）由主会话执行。
