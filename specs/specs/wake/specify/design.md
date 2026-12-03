# plan.md — wake 公共·主纲（设计现状）

> 本文是唤醒组件（物理层检测 + 应用层唤醒语义）的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（设备侧接口契约 + 调用链 + **符号单点真源** + 偏差与对齐记录）、`data-model.md`（事件与载荷 + 枚举与常量 + 状态/表情表 + 日志锚点表）、`quickstart.md`（端到端验证命令与端口纪律，**命令的唯一归宿**）、`checklist.md`（决策确认区，临时）。
>
> 设计前置门禁：已读 `.speckit/constitution.md` v1.0.0（2026-10-20 批准）与 `xiaozhi-esp32-embedded2/AGENTS.md`。
>
> **宪法符合性：通过**（逐条核对：§1 技术栈 ESP-IDF v6.0.2 / esp32s3 / C++；§2 spec 只写需求口径、实现符号与分层落位单点真源在本 plan——旧四文件把接口与落位写进 `design.md`、把符号写进 AC 判据句，本次已按职责边界回流；§3 单向依赖 `main → board_<x> → framework`，业务语义不下沉框架（唤醒设备只报硬件事实）；§4 验收以静态断言 + 审查为第一事实源、运行级不可达记条件项不伪造 PASS；§5 无凭据面、文档纪律已按闭环处理）。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），应用侧 `app` 命名空间、框架侧 `framework` 命名空间 |
| 目标平台 | ESP32-S3（虚拟板与真机板共用同一应用层代码）；受支持板型两款 + 不提供唤醒设备的第三类板（自动降级） |
| 主要依赖 | 框架 `framework::WakeDevice`（设备抽象，D11）/ `framework::Board`（设备取用点）/ `framework::CodecDevice`（采集启停）/ `EventBus`（两级 `(base,id)` 事件）/ `framework::StateMachine`（主轴状态迁移）/ `esp_timer`（表情回退与静默超时）/ `app::AppManager`（应用生命周期编排）/ `app::EmoteView`（画面共用视图门面）/ `app::DigitalHuman`（呈现载体，属 digital-human 组件） |
| 语音识别 / 唤醒词模型 | **未引入**（二期真检测项，REQ-1/AC-18 未落地） |
| 存储 | 本组件**无 NVS 读写**（绑定缓存读写归 xiaozhi-service / framework storage，唤醒链路只查询） |
| 测试框架 | 结构断言（grep 静态扫描）+ 代码走查 + `idf.py build` + 虚拟板日志序列；本组件无独立 host 单测目录（可测性偏差见 §4 说明项） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：表情回退 30s、静默超时缺省 30s（可被云端下发覆盖）、唤醒词标识定长 16B |
| 约束（AGENTS/宪法红线） | ① 依赖方向 `main → board_<x> → framework`；② 物理层不引主工程头、不含板型代码；③ 载荷须可平凡拷贝（定长 char 数组）；④ 检测回调上下文不得阻塞/改状态/发请求；⑤ AI 自启虚拟板只用 5590–5599 段 |
| 规模/范围 | 框架设备层 1 头文件；板级 wake 实现 2 份（虚拟板 / 1.75C，均为降级实现）；应用层唤醒语义分布于 `main/application.{h,cc}`（入口收敛 + 检测开关）、`main/state/`（方向判定）、`main/xiaozhi/`（响应 + 分支 + 表现端口）、`main/emote/`（共用视图门面）——**本组件无独立 `main/wake/` 目录**（2026-09-25 收编重构后整体移除，历史留档见台账） |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_wake/                   # 需求台账（旧四文件原文 + 各轮 changelog/VERIFY 分节留档 + 完成报告）
│   └── specs/wake/                              # 本组件五件套
├── xiaozhi-esp32-embedded2/                     # 固件工程（唯一部署子工程）· 对应 xiaozhi-esp32-embedded2-api.md
│   ├── components/framework/device/wake.h       # 唤醒检测设备抽象（D11，板级无关；只报硬件事实）
│   ├── components/framework/device/board.h      # 设备取用点（未提供该能力的板 ⇒ 空指针）
│   ├── components/framework/event/              # 事件基声明/定义 + 事件名字面（两级 (base,id) 名称化）
│   ├── components/board_qemu/                   # 虚拟板 wake 实现（一期降级）+ 控制台命令 → 语义事件
│   ├── components/board_waveshare_amoled_175c/  # 真机板 wake 实现（一期降级）
│   ├── main/application.{h,cc}                  # 唤醒入口收敛 + 检测开关随状态（原 WakeService 收编处）
│   ├── main/state/                              # 唤醒方向判定（状态机侧）
│   ├── main/xiaozhi/                            # 会话响应三分支 / 表现端口 / 表情名呈现（原表现端口收编处）
│   ├── main/emote/                              # 画面共用单一视图门面（表情持有 + 接管抑制）
│   └── main/app/                                # 应用生命周期编排（进入会话时的启停动作）
└── xiaozhi-esp32-server/                        # 服务端（唤醒词上报对端；协议契约真源在 xiaozhi-service 组件 plan，本组件只声明消费）
```

## 3. 分层与职责划分（设计口径，spec 不复述）

| 层 | 职责 | 边界（不得做） | 落点 |
| --- | --- | --- | --- |
| 物理层（框架） | 定义"检测到唤醒词"的事实契约与能力查询、按需开关入口 | 不感知状态、不播报、不上报、不引主工程头 | `components/framework/device/wake.h` |
| 物理层（板级） | 按板能力实现：一期两板均**降级**（恒报不可用、开关空操作、永不产事件）；二期在此层接模型 | 不写业务语义；换板只改此层 | `components/board_qemu/`、`components/board_waveshare_amoled_175c/` |
| 耦合点 | 事件总线：`(kWakeEventBase, kWakeWordDetected)` 载荷 `WakeWordInfo`；等效输入源经板级归一为 `(kBoardEventBase, kVoiceListening)` | 呈现类动作**不得**经总线（AC-22） | `components/framework/event/` |
| 应用层（入口收敛） | 两来源 → 同一唤醒入口；只做语义侧登记（日志 + 唤醒词暂存） | **不得直接拉起会话**（AC-24；启停归状态编排） | `main/application.cc` |
| 应用层（方向判定） | 按当前主态求唤醒目标态（熄屏/睡眠⇒待机；运行态⇒绑定前置后到会话态；非运行态⇒不变） | 不改状态以外的业务动作 | `main/state/app_state_machine.cc` |
| 应用层（会话响应） | 本地即时反馈、C 轴三分支互斥、重协商、离线与回退定时器、基线表情 | 不感知物理层硬件、不直接访问显示设备 | `main/xiaozhi/` |
| 应用层（呈现门面） | 画面共用单一视图：表情持有/绘制互斥、转发数字人呈现、释放回归基线 | 不订阅/投递应用域事件；不识别表情名的应用侧语义外溢 | `main/emote/`（呈现载体属 digital-human 组件） |

- **交叉一致性口径（本组件必须与已迁移组件同调）**：会话启动编排归状态机进入/离开动作（`specs/specs/xiaozhi-service/` F-7 / D15 / AC-19，"wake 模块无直接启动调用"），绑定前置判定在唤醒目标态（其 F-8 / AC-32 / AC-33 / AC-35），会话全程接管在呈现载体（`specs/specs/digital-human/` F-4 / AC-5）。wake 侧只登记本组件可观测结果并单向引用上述判据，不重复计号、不出现直接装配语义。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 唤醒方向判定独立于会话启停（入口只登记、迁移只判向） | 状态驱动的启停编排若与唤醒入口各起一次会话，会出现双重触发（历史缺陷：唤醒被吞/会话闪现即被覆盖） | 候选"入口直接同步调会话启动"曾在 2026-09-25 采纳、2026-10 随状态编排改造废止（偏差①）；复用 AppManager 生命周期入口是唯一不重复触发的形态 |
| 离线不即时回退（停留会话态呈现离线反馈） | 立即回退导致"切会话后界面不刷新/秒回钟面"；REQ-15 的"可再次唤醒 + 必须有表现"两条语义经超时路径继续成立 | 候选"投失败事件立即回待机"仍在状态机保留分支但**无生产者**（死路径，偏差②），是否恢复由人工裁定（见 checklist DEC-3） |
| 表情呈现经共用视图门面转发数字人 | 呈现互斥须原子且不外溢到其它应用（钟表不得识别表情名）；直接引显示设备或经事件总线都曾被否决 | 候选"事件化呈现 + 待机应用识别表情名"被用户 2026-09-28 推翻（D-wake-view，留台账）；候选"文字占位上屏"被 2026-10-15 修订取代 |

- **可测性现状（AGENTS"能 host 就不 QEMU"的偏差项，如实记录）**：唤醒链路的判定与响应逻辑与框架类型/总线/`esp_timer` 耦合，**无 host 纯逻辑单测**（互斥分支、方向判定、超时语义全部依赖静态断言 + 审查 + 虚拟板日志）。改进候选：把"唤醒方向判定"与"C 轴三分支选择"抽为零依赖纯函数落 host ctest（参照 xiaozhi-service `test/xiaozhi` 范式），列 tasks 未闭环候选，非任何 AC 判据。

## 5. 已知限制与环境偏差（不压缩伪装）

1. **二期真检测未落地**：全仓无"检测到唤醒词"事件生产者，REQ-1/AC-18 未落地；唤醒链路的实际输入只有等效输入源。框架与应用层的零改动契约已就位（AC-23/AC-27 为落地前提证据）。
2. **运行级判据待用户侧**：V3/V4/V6 观测项历来由用户在自有虚拟板实例（5555/5557）复测；本迁移轮未运行任何实例，全部运行项维持"待用户侧/条件项"。
3. **呈现层两个旧运行锚点在现码不可观测**：表情进入日志字面与"帧已送显"日志均不在现码（后者被注释停用），故 AC-21 运行判据改为转发日志序列（偏差⑤）。
4. **构建事实为历史留档**：本组件历史构建 PASS 记录（V1/V2）不改写、不虚构新结果；纯文档迁移轮未执行 `idf.py build`。
5. **切板需重建 `sdkconfig`**（历史 known_issue，随收口执行时注意）。

## 6. 变更记录

- `20261020_wake` 自旧 `design.md`（分层总览 / §1 物理层契约 / §2.1~2.6 应用层 / §2.8 共用视图 / §三 字段产出契约 / §四 资源结构 / §五 注册项 / §六 风险表 / §七 测试计划 V1~V6 / §八 偏差记录）拆分迁入：技术上下文、分层与职责、结构、复杂度与可测性归本文件；接口与调用链与符号真源归 `xiaozhi-esp32-embedded2-api.md`；事件/枚举/常量/状态表/日志锚点归 `data-model.md`；命令与端口纪律归 `quickstart.md`；V1~V6 与历史 VERIFY 归 `review/review.md` + 台账。§2.7（事件化呈现）等已废止口径只作历史留在台账。**并按当前实现对齐**：入口→启停语义改写（偏差①）、离线回退与失败出口事实（偏差②）、表情符号换代（偏差③）、换板判据范围收窄（偏差④）、运行锚点不可观测（偏差⑤）、状态迁移日志格式漂移（偏差⑥）——逐条见 `xiaozhi-esp32-embedded2-api.md` 偏差段。

## 7. 20261118_wakenet-switch 增量：唤醒词热更新装载（方案之纲）

- **机制（F-7 / AC-30~33，符号单点真源见 `xiaozhi-esp32-embedded2-api.md` §6）**：`EspWakeWord` 增 `SetModel(model_root, model_name)`——目标模型与当前一致 ⇒ 幂等成功；否则在互斥锁内「销毁 wn 句柄 → `esp_srmodel_deinit`（释放目录扫描单例）→ `esp_srmodel_init(model_root)` 重扫 → 按名 `esp_srmodel_filter` 精确匹配 → `esp_wn_handle_from_name` → create」，任一步失败 ⇒ 回退重装载默认词（目录中首个 WN 前缀模型＝出厂「你好小智」）并返回失败；`Feed` 动态取 chunksize/采样率，天然适配换模型。esp-sr 事实（已核 2.4.7 `model_path.c`）：`esp_srmodel_init` 带引用计数全局单例（`static_srmodels`），`esp_srmodel_deinit` 释放后下次 init 重扫目录——下载落盘后重扫即见新模型。
- **下载与编排**：`WakeModelUpdate`（`main/ota/`，应用侧管理器，非物理层）——OTA 解析与 WS 帧两条通道汇入 `ApplyWakeWord(model,text)`（队列 → 自持 worker 任务）；worker：名称门控（纯函数，防穿越）→ 本地 `/assets/wake_word/<model>` 在位判定（存在且 manifest 对账通过 ⇒ 免下载）→ 缺失则拉 `manifest.json` → 逐文件流式下载写 `<model>/<file>.part` → sha256 校验（mbedtls）→ rename 落盘 → 调板级 `SetWakeWordModel`。**任务栈纪律**：worker 写 littlefs ⇒ 片内静态栈（12KB）+ 返回值检查 + 登记注销（AGENTS 内存纪律）；WS 接收任务同步链**不**做下载/写盘（禁读 flash 红线），仅入队。
- **通道契约（真源归 xiaozhi-service F-23/AC-134/135）**：OTA 响应恒携带 `wake_word`/`wake_word_text`/`wake_model_url`（下载根按请求绝对地址）；WS 帧 `{"type":"wake_word",...}` 不带 URL，设备复用 OTA 存值。
- **MultiNet 移除（AC-33）**：删 `components/wake_word/{multi_net.h,multi_net.cc}`、三板 `EspMultiNet` 成员/喂点/`SetWakeCommand` override/mn6 PSRAM 门、framework `WakeDevice::SetWakeCommand`（换代为 `SetWakeWordModel` 缺省 `ESP_ERR_NOT_SUPPORTED`）、`main/xiaozhi/bot_name_gate.h`、OTA `bot_name(_pinyin)` 解析、WS `bot_name` 订阅、assets `mn6_cn`/`fst`（释放 ~3.6MB）。
- **vp-config**：本需求无低代码平台要素（固件 + SQLite 迁移），不触发 vp-config 前置查询。

## 20261128_speaking-half-duplex-wake 播报态开检测（已裁定冻结，D-CHA-19 对端）
板级裸麦 `MoeWakeDevice` 在 TTS 播报期保持检测（不经 AEC），复用待机唤醒同一检测器与收敛入口；`DetectionEnabledFor` 开集合扩播报二级态，会话侧播报期不 Read 让位 wake 独占 codec 输入引用；命中走 `EmitWakeRequest` → `abort(wake_word_detected)` + `listen.detect` + 本地反馈 + 重走 StartChat。AFE wakenet 播报期不再承担打断职能（归 xiaozhi-service §3.16 撤销）。20261125 的「唤醒仅打断播报、不重走 StartChat」口径作废。

## 20261203_wakeword-match-source 唤醒上报文本持久化（D-CHA-20 对端）

- **取向**：服务端唤醒识别匹配集合已统一为 wakenet.json 词表派生（xiaozhi-service F-23⑥/AC-203），设备端上报文本必须与已装载模型对齐——`WakeModelUpdate` 装载成功出口把服务端下发词文本写 NVS（`wake_word_text`），`EmitWakeRequest` 上报经 `ResolveWakeReportText`（持久化值优先 → 默认词文本兜底；拼音映射仅日志展示）解析；等效输入源同口径。切换失败回退不写 NVS（持久化值与实际装载模型保持一致）。
- **不可动契约**：`listen.detect` 帧格式零变更；`WakeDevice` 抽象与 `SetWakeWordModel` 签名零变更（持久化在 app 层 `WakeModelUpdate` 出口完成，不入板级）。
- D-CHA-20 状态 `pending-impl-sync` · 方向 跨组件设计缺口回流→设计 · 变更项：新增本节（NVS 键 / 写入口 / 读出口与解析纯函数 / 测试落点，符号真源见 api §「20261203_wakeword-match-source」） · 原因：对端 server 匹配集合真源统一后，非默认词上报拼音词名必不匹配 · 关联 AC-34 · batchId `20261203_wakeword-match-source-01` · 对端需求份回写：`spec.md` F-7（F-CHA-10）。
