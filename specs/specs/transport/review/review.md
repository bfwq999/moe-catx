# review.md — transport 逐轮评审留档

> **测试追溯指针**：本留档中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 按时间分节归档各实现/裁定/迁移轮的评审判定与证据；每轮 VERIFY 机器明细见 `.loop-state.json`，需求原文与含命令 AC 原文见 `specs/changes/20261020_transport/requirement.md`。

## 2026-09-22 · 回补轮（REQ-1~7 / AC-1~7）

- 性质：**先码后 spec**（D1）——`framework/transport/` + `framework/mqtt/` 已落地，本轮回补需求与判据；归属判定成立（非 framework 既有域、非 websocket2、非 ota ⇒ 新建 transport spec）。
- 评审要点：结构断言 AC-1~7 当轮全绿；`MqttTransport` 占位被接受为显式决策（D2）而非遗漏；引言「置 review 待复盘核验」为回补类流程语——**后续各轮 VERIFY 事实已将其核验闭环**，该残留文案成为与新 front-matter `done` 的自相矛盾点（迁移轮 DEC-1 校正）。
- 结论：REQ-1~7 落地属实；顺序铁律违反已留痕，约定「后续改本层先改 spec 再改码」。

## 2026-10-16 · 固定信封消息通道轮（REQ-8~12 / AC-8~15）

- 用户拍板报文格式重规划（上行固定信封、下行双模、装配点上移、多应用按 type 订阅），同源追加不新建 feature——**与 ota REQ-14、xiaozhi-service REQ-45~48、clock-theme F-11 同轮联动交付**。
- VERIFY 实录（当轮，全 PASS）：host 门禁首立（信封/通道 2 程序）退出 0；clock 门禁全绿；`idf.py build` 退出 0；grep 结构断言 AC-11/AC-12 全绿；L2 启动链路 **11 项中断言 9 PASS / 2 FAIL**——两项数字人渲染断言经 `git diff --stat` 核证本轮未触碰任何渲染代码、日志零崩溃 ⇒ **既有遗留**（关联已知 QEMU 渲染异常+堆损坏），判非本轮回归、另开 spec；既有 xiaozhi 2/2、digital_human 13/13 不回归。AC-15 运行项 `SKIPPED(server-unreachable)`。
- 实现期修正 D3：AC-11/AC-47 grep 判据过宽（TransportState 误判）⇒ 精确化「是否创建/持有传输实例」；AC-46 判据改匹配声明/调用形态防注释误伤——**判据精确化留痕，非放宽**。
- 记载不一致：本轮 AC-14 文本后写「12 项断言」，同轮 changelog VERIFY 实录「11 项中 9 PASS」；「12 项」口径实际出现于 2026-10-18 轮。迁移轮按各轮实录归档，spec 基线条目显式加注（不追改历史原文）。
- 工单记载不一致：本轮 tasks T1~T9/V1~V8 **全部漏勾**，但轮 VERIFY 全 PASS——迁移轮按闭环校正勾态并留痕（见 tasks 校注），佐证链为 changelog VERIFY + 联动产物在码。

## 2026-10-17 · 语音通道「分发+仲裁」立项后撤销轮（拟 REQ-13~19，无代码改动）

- 评审撤销（用户拍板）：**互斥由应用端承担，底层不引入通道/令牌/仲裁机制**；`framework::CodecDevice` 保持纯粹能力抽象。评审理由四条完整归档台账：① 回调冗余（调用者自悉起止，唯一不可自察的是写入权丧失）；② 纯串行不可行（队首阻塞 + 语音时效性：晚播即错播；紧急语音不可排队）；③ 过度设计（为尚不存在的第二个使用者提前固化抢占表/队列/过期清理）；④ 落点争议未收敛（framework/voice vs device 层「设备只表达硬件事实」两难）。
- 结论：三分文件增量全部回撤、无代码改动；本轮曾宣布「spec 恢复 2026-10-16 的 done」——随后 2026-10-18 重新立项使状态走出 done→implementing→done，属**连贯轨迹**而非矛盾（迁移核实注明）。
- 遗留裁定效力：撤销的仅仲裁/令牌/回调；「下行语音该给谁」的分发问题独立存续 ⇒ 次日仅分发部分重新立项（REQ-13~16 显式承接该边界，非目标清单复述撤销项）。

## 2026-10-18 · 双增量并行轮（A：REQ-13~16 语音多播；B：REQ-17~22 握手下沉）

- 排期裁定：两增量**同轮并行**、tasks 分区编号、验证分别出报告、共用 host/构建门禁——评审认可（编号与判定链未互相污染）。
- A 增量评审：事实核查修正前一版误判——WS 路径服务端**当前直发裸 Opus**（`sendAudioHandle.py`；带时间戳封装仅 MQTT 网关路径），设备端 v2/v3 帧头解析**已在码未启用** ⇒ 「帧内带类型」是启用既有 reserved 字节承载 route_id，非发明新格式；「只做分发不做仲裁」边界守住（非目标清单逐条对照撤销裁定）。V9~V14：host 两新程序、pytest 帧头布局、grep 空、回归+boot **10/12（同两项既有遗留）**；V14 运行 `SKIPPED(server-unreachable)`。偏差 D4（交付整帧不剥净荷——防协议层二次解析损坏音频）与 D5（FW-MSG 单 tag）评审接受。
- B 增量评审：用户裁定 **hello 属连接握手不属应用会话**——显式修订 REQ-6/REQ-11「不含 hello」条款并**同步改写失效判据**（AC-5 不适用本层的说明 + AC-12 保留类型例外与常量唯一命中），不留自相矛盾门禁；MCP 工具清单随握手一条报文上报（多源注入机制），内容归属划清（归 mcp 组件）。V15~V20：ctest 4 程序 13 用例全绿（含 4 新握手用例）、构建 PASS、grep 四判据 PASS、**pytest 141 passed**、回归全绿 + boot 10/12 同两项；V20 运行 `SKIPPED(server-unreachable)`。
- 实现期偏差组 D6-A~E 评审：固件 `-fno-exceptions` 实证（编译诊断）⇒ 异常契约改值防御（AC-24④ 判据改写留痕，非弱化——非法片段注入用例仍锚定「报文成立且不阻塞」）；D6-C 将 REQ-18「每条连接恰好一次」精确化为「**一次协商发起恰好一条**」（StopChat 再唤醒场景服务端只对新协商回 hello 的事实驱动）；D6-B/D6-D/D6-E 均为可达性语义与判据必然误伤的修正。全部回写设计偏差节并经迁移轮复核。
- 本轮结论：REQ-13~22 落地闭环，status implementing → **done**。

## 「咔咔声」修复轮（在码无册 · 迁移核实轮追认，无原工单评审）

- 2026-10-20 迁移对齐核实发现：`json_util.{h,cc}`（字段类型精确提取）+ `audio_route` **布尔字面量**协商门控 + 第 5 host 程序 `json_and_frame`（6 用例回归链）+ 服务端 `welcome_msg["audio_route"]=True` 布尔化在码在测，但**旧 requirements/spec/tasks/design/loop-state 均无该轮记载**（全 spec grep「咔咔/JsonGetBool/json_util」零命中）——典型「先码后册」缺口。
- 缺陷机理归档：曾以数值意图探测布尔声明（数值 1 亦判真）⇒ 未协商设备把 v3 帧头当 Opus 净荷解码、音频首字节被误读为帧头 ⇒ 播放噪声（「咔咔声」）。修复口径=类型精确提取+仅显式布尔真启用，与 spec 既有不变量「格式判定只依据协商声明」同向补强。
- 处置：迁移轮**新增 AC-28/UT-12/偏差⑨** 补录承载；修复日期与归因以 **git 史**为准，不虚构该轮 VERIFY 数字。评审状态：待人工终审复核本补录口径。

## 20261020_transport · 结构迁移 + 实现对齐轮

- 交付：旧四文件 → 聚合根五件套（11 件 + `.loop-state.json` + artifacts 复制）；需求台账 `specs/changes/20261020_transport/`（requirement.md 原文留档 + report.md）。组织重切 REQ→F-1~F-6 + 基线；命令/符号全部下沉 plan（宪法 §2 文档纪律执行实例）。
- 对齐核实（代码为事实源）：① AC-6 原「应用侧服务类装配」判据已被装配点上移取代且判据文件不在现树——编号保留、正文现状化、判定并 AC-11（偏差⑦）；② REQ-2 四态目标口径 vs WS 适配器两态翻译现状（偏差⑧，交裁定不擅改）；③ 补录 AC-28（修复轮）/AC-29（装配幂等+显式停止）；④ `Stop()` 生产无调用点（偏差⑩，挂 ota F-5 门控改动集）；⑤ `transport:"websocket"` 组包硬编码观察项（P-2/MQTT 增量联动处理）。
- 验证：grep 结构断言全复跑 **PASS**（含 AC-12 常量唯一命中、AC-18/19③ 空、装配链两条）；build/ctest/pytest **未重跑**（迁移不执行构建纪律）；artifacts 引用存在性核实；跨组件新路径引用在位性核实（websocket2/mcp 迁移并行中）。
- 状态裁定：**done**（REQ-1~22 全落地）；旧文件四处自相矛盾（引言 review 残留 / AC-14 项数 / 首工单漏勾 / V14-V20 勾态不一）全部核实、校正、留痕，不抹除运行条件项 SKIPPED 事实。
- 待人工终审：本迁移轮 findings 与补录口径复核签收；V-b 四态裁定；V-a 补跑窗口。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并）；plan/plan.md → specify/design.md（Project Structure 树同步新结构）；plan/data-model.md → specify/data-model.md；plan/embedded2-api.md → specify/xiaozhi-esp32-embedded2-api.md（改名）；plan/xiaozhi-esp32-server-api.md → 同名迁入；plan/quickstart.md → specify/quickstart.md；plan/unittest.md → specify/integration-test.md（IP-1~IP-6）；artifacts/ 原样保留。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 172 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：无
