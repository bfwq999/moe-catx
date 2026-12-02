# plan.md — transport 公共·主纲（设计现状）

> 本文是逻辑网络层 / 消息通道 / 语音路由 / 握手承载组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（设备侧接口契约 + 装配/时序/线程模型 + 偏差与对齐记录）、`xiaozhi-esp32-server-api.md`（服务端帧构造与协商受理契约）、`data-model.md`（线上契约与内存态）、`quickstart.md`（验证命令唯一真源）、`checklist.md`（决策确认区，临时，当前无未闭环 DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **已生成**（v1.0.0，批准 2026-10-20），本迁移轮已读取并逐条核对；同时核对 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、可测性"能 host 就不 QEMU"、QEMU 端口纪律 5590–5599、注释中文纪律）。
> 口径说明：ota 组件 plan.md 曾记「宪法尚未生成（2026-10-20 迁移时点核实）」——宪法批准日期即 2026-10-20，两者为同日不同时点快照，非矛盾；按宪法治理条款（修订只对此后新建规格生效），本组件按已生成宪法执行，不回改 ota 存量。
>
> **宪法符合性：通过**（§1 技术栈基线、§2 spec/plan 职责边界与文档工程闭环纪律——本迁移正是该条红线的执行实例：旧 spec 正文中的命令与实现符号全部下沉 `plan/` 单点真源，skill 回流动作已于 2026-10-20 前完成补强；§3 单向依赖与框架零业务——hello 保留类型例外经 2026-10-18 用户裁定为**连接层握手机制**而非业务语义，显式登记于接口头注释与 AC-12 判据，非隐默违约；§4 结构断言+构建+自动化第一事实源、运行级不伪造——本组件全部 AC 遵循）

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），框架命名空间 `framework::message`（消息通道）与 `framework::xiaozhi`（传输抽象）；服务端 Python 3.10（帧构造纯函数与 hello 受理） |
| 目标平台 | ESP32-S3（QEMU 虚拟板与真机共用同一框架代码，板级无关） |
| 关键编译约束 | 固件默认 **`-fno-exceptions`**——provider/回调契约**不得抛异常**，只做值防御（偏差 D6-A）；host 构建经 `MSG_CHANNEL_HOST_BUILD` 开关隔离 ESP 依赖（仅日志宏），同一实现源文件宿主可编译 |
| 主要依赖 | 框架内部：`framework/transport`（抽象）→ `framework/ws`（真实层事件基，经 `framework::Subscriber` 订阅）；`framework/mqtt`（占位服务骨架）；消息通道只依赖传输抽象接口 + `std::mutex/vector/function` + 可控日志——**不依赖 main/、不经事件总线、不读 NVS** |
| 存储 | **无 NVS、无数据库**：会话标识、协商配置、路由表、订阅表全部为进程内内存态（见 data-model） |
| 测试框架 | host：IDF Unity 体系，`test/message/` 现 **5 个 ctest 程序 42 用例**（envelope 9 / channel 13 / audio_route 8 / audio_route_dispatch 6 / json_and_frame 6——程序数由首轮 2 → 4 → 5 演进，历史轮数字按轮归档于 review）；服务端：pytest（帧头布局 + 报文拍平 + hello 受理）；固件：`idf.py build` + L2 启动链路 + grep 结构断言 |
| 性能/规模约束 | 分发在 WS 接收任务上下文**串行**执行、回调只入队（解码在监听者自有大栈任务）；锁序恒为 通道 mtx_ → ws mtx_；路由标识 1 字节（v3 帧头 reserved），上限 255、实际用量个位数，不足时升 v4；协商基础报文 snprintf 底缓冲 192B 量级（真源见 embedded2-api）；无 JSON 库进入框架收发热路径（自研轻量提取，见 §4） |
| 约束（宪法/AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，禁止业务语义下沉框架/传输层；② 真实连接生命周期归 websocket2，本组件不建连/不保活/不重连；③ 纯逻辑优先 host 编译判定；④ 禁止以人工目视/读日志替代机制验证；⑤ 运行级条件项不可达记 SKIPPED 不伪造 |
| 规模/范围 | 设备侧 `components/framework/{transport,message,mqtt}/` + 装配点 `main/ota/ota_service.cc` + 消费侧适配 `main/xiaozhi/`（契约归 xiaozhi-service 组件）+ host 门禁 `test/message/`；服务端 `core/handle/sendAudioHandle.py`、`helloHandle.py`、`textMessageProcessor.py`（拍平归属 xiaozhi-service REQ-48，本组件双记口径一致）+ `tests/` |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── .speckit/constitution.md                       # 项目宪法 v1.0.0（门禁依据）
├── specs/
│   ├── changes/20261020_transport/                # 需求台账（旧四文件原文 + 各轮 changelog/AC 含命令原文分节留档 + 完成报告）
│   └── specs/transport/                           # 本组件五件套
│       ├── specify/                               # spec.md + design.md（本文件）+ data-model.md + xiaozhi-esp32-embedded2-api.md + xiaozhi-esp32-server-api.md + quickstart.md + checklists.md + integration-test.md
│       ├── tasks/tasks.md                         # 历史轮归档（T1~T20/V1~V20）+ 迁移轮 + 未闭环 V-a~V-e
│       ├── review/review.md                       # 逐轮评审留档（含在码无册修复轮）
│       ├── artifacts/hello-envelope-example.json  # AC-26 契约基线样例（自旧目录复制）
│       └── .loop-state.json                       # 循环状态与每轮 VERIFY 明细
├── xiaozhi-esp32-embedded2/                       # 固件工程 · 对应 embedded2-api.md
│   ├── components/framework/transport/            # F-1/F-2：Transport 抽象 + WS/MQTT 适配器（include/ + .cc）
│   ├── components/framework/message/              # F-3/F-5/F-6：MessageChannel 单例 + message_envelope + audio_route + json_util（纯逻辑）
│   ├── components/framework/mqtt/                 # MQTT 真实服务骨架（占位，待 4G 板）
│   ├── components/framework/ws/                   # 真实 WS 传输层（websocket2 组件契约，本组件仅订阅其事件基）
│   ├── main/ota/ota_service.cc                    # F-4 唯一装配点（顺序约束见 embedded2-api §2）
│   ├── main/xiaozhi/                              # 消费侧（xiaozhi-service 组件）：route 0 监听、type 订阅、协商注入与应答消费
│   └── test/message/                              # host 门禁：5 ctest 程序（envelope/channel/audio_route/dispatch/json_and_frame）
└── xiaozhi-esp32-server/                          # 服务端 · 对应 xiaozhi-esp32-server-api.md
    ├── core/handle/sendAudioHandle.py             # build_audio_frame 纯函数 + _do_send_audio 路由门控
    ├── core/handle/helloHandle.py                 # 协商受理（audio_route 布尔声明 / audio_params 采纳 / mcp_tools 归 mcp 组件）
    ├── core/handle/textMessageProcessor.py        # payload 拍平（归属口径见该文件头注）
    └── tests/                                     # test_audio_frame.py / test_text_message_processor.py 等
```

## 3. 宪法/门禁符合性核对

- **分层**：全部机制落 `components/framework/`，装配在 `main/ota`，业务消费在 `main/xiaozhi`——依赖方向单向成立（消息通道不 include main/ 任何头）；框架零业务字面量由 AC-12/AC-18 grep 门禁常态把关。
- **spec/plan 职责边界（宪法 §2 MUST）**：本迁移已把旧 spec.md 各 AC 内嵌的 grep/cmake/pytest 全命令与实现符号（`kReservedHelloType`、文件路径、字节偏移等）下沉至 `plan/` 与 `quickstart.md`，spec 正文只留可观测判据句——红线实例已纠正；skill 补强与工作区规则回流此前轮已完成（见宪法 §2.4 元纪律执行记录），本轮无新增漏洞。
- **纯逻辑优先 host**：信封编解码、路由解析、字段精确提取、协商组包/解析均在 `test/message` 宿主门禁自动判定（42 用例）；不以日志目视作判据。
- **异常纪律**：固件 `-fno-exceptions` 下 provider 契约「不得抛异常 + 值防御」已入 embedded2-api 对外契约与 AC-24④ 判据（D6-A）。
- **冻结后复检**：2026-10-20 迁移对齐轮未引入新违反（补录 AC-28/29 仅登记既成事实，未扩权）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 自研轻量 JSON 信封编解码与字段精确提取（`message_envelope` / `json_util` / type 扫描 / payload 括号配对 / 布尔字面量提取） | REQ-12/REQ-15/REQ-22 要求通道机制在**收发热路径**零依赖纯逻辑、宿主可测；AC-28 要求字段**类型精确**判定（布尔 vs 数值不混判） | ① 引入 `espressif/cjson` 到框架收发路径：框架层引入第三方组件依赖 + 解析产物需再序列化回 payload 原文（信封语义要求载荷**逐字节原样**嵌入/提取，DOM 往返会破坏字节保真）；② 复用 `main/xiaozhi` 既有轻量提取头：框架不得依赖 main（方向红线），故框架层独立实现、口径同源（历史决策留档：双实现漂移风险以判据用例同契约锚定）；③ 业务层（协议解析/配置）仍用 cJSON，归 xiaozhi-service 消费侧——两轨分工明确不互侵 |
| 自研音频帧头 packed struct 解析 + 服务端对称纯函数构造 | v3 1 字节 / v2 4 字节 reserved 承载 route_id 属**线上契约**，两侧字节级成对演进（REQ-16），需零依赖互解 | 现成协议库无此私有帧头；猜测式判定被明确禁止（AC-28 教训：误判即噪声），只能双侧同一布局常量 + 协商门控 |
| `std::function` 回调表分发（type 订阅表 / 路由表 / provider 表） | 多消费者按 key 分发 + 值拷贝快照是最小机制 | 引入事件总线：框架不得反向依赖设备事件机制语义且宿主不可测；锁内快照锁外回调已覆盖线程纪律 |

## 5. 变更记录

- 20261020_transport 自旧 `design.md`（§0~§6 含偏差 D1~D5、D6.1~D6.6、D6-A~D6-E）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，接口契约与装配时序归 `embedded2-api.md`，线上契约与内存态归 `data-model.md`，服务端契约归 `xiaozhi-esp32-server-api.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：AC-6 装配点口径修正（偏差⑦）、两态翻译现状登记（偏差⑧）、修复轮补录（偏差⑨）、Stop 生产挂接未落地登记（偏差⑩），逐条见 `embedded2-api.md` §4 偏差与对齐记录。
