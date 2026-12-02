# 小智云端会话服务完成报告（合并总工单 20260922_xiaozhi-service）

> 本文件聚合 14 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/xiaozhi-service/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260922_migration

#### [migration] 2026-09-22 首轮实现（VERIFY：静态+构建 PASS，运行项 SKIPPED）

- **实现**：`main/xiaozhi/` 落地协议抽象 `app::Protocol`（`protocol.{h,cc}`）+ 小智会话协议 `XiaozhiProtocol`（`xiaozhi_protocol.{h,cc}`）：hello 协商（异步发起 + 解析 `session_id`/`audio_params`，双模顶层/子对象）、ping→pong 探活应答、五类业务消息构造（字符串拼接，无 cJSON——核实 IDF v6.0.2 无 JSON 组件）、二进制帧 v2/v3/裸流封装解封、C 轴三态上报（`kCloudConnecting`/`kCloudUp`/`kCloudDown`）+ `esp_timer` 协商超时回落；`application.cc` 移除原传输层连通→Cloud 翻译桩。
- **验证**：`idf.py build` 退出码 0；AC-1~AC-12 grep 结构断言全 PASS（AC-9 判据按 D3 修正为 `grep -nE "ping|pong"` ≥3 处）；AC-13 运行验证 `SKIPPED(server-unreachable)`（`192.168.1.3:8003` 不可达，curl 退出码 7）。
- **偏差**：D1 协商由阻塞改异步（框架事件循环线程不可阻塞 10s）；D2 确认无 cJSON、`OnIncomingJson` 载荷定为文本；D3 AC-9 措辞修订；D4 AC-13 SKIPPED；D5 C 轴语义变更已回写 `specs/websocket2`（追加 REQ-20/AC-20、修订 AC-12）。

## 20260922_downlink-split

#### [downlink] 2026-09-22~25 追加轮（VERIFY：PASS）

- **实现**：T7~T9 抽应用侧服务类 `XiaozhiService`（`main/xiaozhi/`，与 `OtaService`/`ClockView` 同构）：持有 `XiaozhiProtocol`、注入传输、注册 `OnIncomingJson` 分发 tts/stt/llm/mcp（配套组件未迁先日志占位）、表情空接口 `SetEmote`（仅日志）；`App` 只装配 `xiaozhi_svc_.Start(this)`。
- **回退修正**：首版误把 `OnEmote` 下沉协议层（违反 REQ-8/REQ-9），已回退（D6）；`XiaozhiConfig` 定义在改造中遗漏致编译错，按 design §1.3 补回（D7，既有缺口修复非需求变更）；业务从 `application.cc` 抽到服务类（D8），连带修订 `specs/transport` 装配点判据。
- **验证**：AC-14/AC-15 grep 命中/返回空全 PASS；`idf.py build` 退出码 0。

## 20260925_run-loop

#### [run-loop] 2026-09-25 闭环轮（VERIFY：编译 PASS，运行项 SKIPPED）

- **实现**：T10~T19 运行/停止状态机（`XiaozhiRunState`/`running_`、`StartChat`/`StopChat`）、进入即自动监听、唤醒事件显式启动（后由 D15 改状态机 entry/exit）、OTA 超时获取（`GetVoiceTimeoutMs`，同源追加 ota）、空闲超时投 `kXiaozhiIdleTimeout`→状态机切 `kClock`、音频上行（新增 `main/audio/AudioService`，QEMU 虚拟静音源）、下行 tts/emote/mcp 分类消费、MCP 工具预取（`GetMcpTools()` 占位，D9）、`CodecDevice` 增 `StartOutput/StopOutput`。
- **验证**（V1/V2/V4）：`idf.py build` 退出码 0（含 audio 模块，AC-25）；AC-16/17/19/20/21/22/23/24 结构断言 + 代码审查 PASS；AC-13/18/21/22/24 运行类断言 `SKIPPED(server-unreachable)`，QEMU 音频为虚拟源/空接收（D10）。
- **偏差**：D12 命名 `EnterXiaozhi/ExitXiaozhi`→`StartChat/StopChat`；实现修正 `app_` 类型改 `app::App*`（派生取用点可见性）、空闲超时事件改经 `EventBus::Instance()` 投递（绕 protected `Bus()`）。

## 20260925_boot-entry

#### [boot-entry] 2026-09-25 两轮修订（VERIFY：V9 PASS）

- **实现**：T20 默认入口硬编码（第一轮 `kBootEntryAiChat=true`、删 `BOOT_ENTRY_MODE` choice 与死配置，D14）→ T25 第二轮改回 `false`（默认开机进 kClock，会话由唤醒触发，D17）；T21 启动编排归状态机 entry/exit action（删 `MaybeAutoStartSession`/`boot_auto_wake_pending_`，D15）；T26 删 "hello world" 演示桩与 `rendered_once_`。
- **验证**：grep `kBootEntryAiChat = false` 命中、`rendered_once_`/"hello world" 于 `main/` 无命中、`idf.py build` 退出码 0（2026-09-25 PASS）；QEMU 运行级（默认主状态 kClock、屏幕钟表）留用户启动复核（条件项）。

## 20260925_audio-codec

#### [audio-direct] 2026-09-25 D16 重构轮（VERIFY：V8 PASS）

- **实现**：T23 删 `main/audio/`+`AudioService`，`XiaozhiService` 经 `GetBoard()->GetCodec()` 直连（`capture_timer_` 周期 `Read()`→`SendAudio()`；tts 开关映射 `StartOutput/StopOutput`）；T24 framework `CodecDevice` 增补 `Read/Write` 虚函数 + `QemuCodecDevice` 实现 MMIO `0x6000F000` 系统声音（REC/PLAY FIFO + CTRL 使能位，寄存器与 QEMU 同步，参考原 embedded qemu_audio_codec）。
- **验证**：grep 无 AudioService 残留、`GetBoard()->GetCodec()` 命中 xiaozhi_service.cc、`0x6000F000` 命中 qemu_codec.cc；`idf.py build` 退出码 0。端到端可听运行项待服务端可达环境（条件项，不判 FAIL）。

## 20260925_binding-recovery

#### [binding-recovery] 2026-09-25 T27~T30（VERIFY：构建 PASS，运行项待用户）

- **实现**：T27 绑定演示桩投 `kBindOk` 前写 NVS `bound_flag=1`（`Storage::nvs().SetInt` 自动 commit）；T28 `App::OnEvent` 增 `from == kDeviceBindingMode` 弹回 `kAiChatting` ⇒ `StartChat()`；T29 `idf.py build`（QEMU 板）退出码 0。
- **遗留**：T30 运行时验证（用户侧 5557）：wake → session ready 后不再反复弹 `DeviceBindingMode`、会话保持——待用户复核。

## 20260926_audio-codec **[未闭环]**

#### [opus] 未实现（无 VERIFY）

- T31~T36 全部未落：`esp_audio_codec` 依赖引入、OPUS enc/dec、`AudioInputTask`（Read 960 点 PCM→编码→SendAudio）、`OnIncomingAudio` 解码入队 + `AudioOutputTask`（Write PLAY FIFO）、构建与运行验证。AC-29/30/31 阻塞，为组件 status=implementing 的唯一功能缺口，列为下轮实现主体（见 `specs/specs/xiaozhi-service/tasks/tasks.md`「未闭环与下轮目标」）。

## 20260926_binding-gate

#### [binding-gate] 2026-09-26 T37~T44（VERIFY：T43/T44 PASS，T45 条件项）

- **实现**：T37 服务端 `ota_handler.py` POST 响应增 `"binding": {"bound": bool}`（Device-Id 查 `Device` 表，异常 false+日志）；T38 `Binding::SetBound` + `kBindStateSynced` 事件；T39 `OtaService` 解析 `binding.bound`→`SetBound`+投事件；T40 `WakeTargetState` 运行态未绑定⇒`kDeviceBindingMode` + 状态机 `kBindStateSynced` 分支；T41 `StartChat` 未绑定守卫（`PlayPrompt(kNeedBinding)` 返回 `ESP_FAIL`）；T42 进入绑定模式告警+提示。
- **验证**：`idf.py build` 退出码 0；`py_compile core/api/ota_handler.py` 通过；AC-32/33/34/35 grep 判据全命中 ⇒ PASS。T45 运行项（QEMU 清 NVS → `prompt=need_binding` 且无 `start chat`）待用户 5557 复核。
- **偏差**：D20 绑定事实来源改 OTA 下发；绑定注入桩相关编号在旧 design 与 REQ-49 轮冲突（两处"D21"），迁移时改记 **D22**（见组件 review 留档）。

## 20261014_server-emotion

#### [server-emotion] 2026-10-14（VERIFY：AC-36~39 PASS）

- **实现**：server `textUtils.send_emote(conn, emotion)` 独立下发（`{"type":"emote",...}`，默认 smile，异常告警不抛）；`get_emotion` 改经 `send_emote`（emoji 扫描/默认值/session_id/开关门控不回归）；设备侧 emote 分支（`xiaozhi_app.cc`）与 `server_emotion_map.h` 23 名映射为契约单一事实源。
- **验证**：`tests/test_send_emote.py`（3+7 用例）与 `tests/test_server_emotion_sync.py`（4 用例，直读设备头文件）全 PASS；server 全量 pytest **101 passed**（原 87+新增 14，无破坏）；AC-39 静态断言（含设备侧启动链路测试 static_assertions 6 项）全过。

## 20261014_wire-testability

#### [wire] 2026-10-14~16（VERIFY：AC-40~44 PASS）

- **实现**：报文构造/解析抽为零依赖纯逻辑 `xiaozhi_wire.{h,cc}`（协商请求/响应解析、业务消息构造、pong、帧封装解封、文本转义），协议层委托改造；宿主机测试替身 `test/xiaozhi/mock_xiaozhi_server.h`（纯 C++ 构造，不连网）。方案 b（复用既有 host ctest，弃 QEMU 路线 A）。
- **验证**：AC-40 grep 无 ESP 依赖 + host 编译链接成功；AC-41 产出值断言（hello 三情形/上行报文字段/pong/信封 session_id/转义）；AC-42 边界（空载荷/短帧/payload_size 超限不越界、v1/v2/v3 往返一致、缺省分支不崩溃）；AC-43 行为零变更回归（AC-6/9/11/12 复跑 + build 0 + L2）；AC-44 稳定与堆水位。断言一律指向产出值，不以日志为通过判据（AGENTS.md 硬约束）。

## 20261016_envelope

#### [envelope] 2026-10-16（VERIFY：AC-45~48 PASS；判据后经 10-18 修订）

- **实现**：上行文本改经框架消息通道固定信封 `{session_id,type,payload}`（`SendTyped`，协议层不再拼接外层）；下行改按 type 订阅（协议层自订阅 hello/ping，应用层订阅 tts/stt/llm/mcp/emote/dh_theme，单一全量回调删除）；会话服务不再创建/持有传输实例（装配归 OTA，transport REQ-10）；server `process_message` payload 拍平合并（payload 字段优先），旧平铺格式行为不变。
- **验证**：AC-45（协议层不持 `session_id_`、`SendTyped/MessageChannel` 命中）、AC-46（自订阅 hello/ping 各 1、业务订阅 ≥6、全量回调全空）、AC-47（传输类名全仓 grep 空）、AC-48（`tests/test_text_message_processor.py` 8 passed + server 全量不回归）全 PASS；`idf.py build` 0，`test/xiaozhi`/`test/digital_human` ctest 不回归。QEMU 日志类运行断言记条件项 SKIPPED。
- **偏差**：transport design D3 判据口径修正（`xiaozhi::Transport` 宽判据误伤 `TransportState`）。

## 20261017_single-file

#### [single-file] 2026-10-17（VERIFY：PASS，无实现偏差）

- **实现**：T46~T48 `protocol.{h,cc}` 并入 `xiaozhi_protocol.{h,cc}`（去 virtual/override、protected→private），`main/CMakeLists.txt` 同步移除源文件；调用点 `XiaozhiApp` 零改动。
- **验证**（T49）：AC-49 五条静态断言全命中（无 protocol 文件 / `class Protocol` 空 / 类型 5、消息接口 6 / 无残留 include / 协商探活帧编解码实现完整）；AC-1/AC-10/AC-45 修订后判据全命中；`idf.py build` 退出码 0（1413/1413，bin 0x1d4b00）；`test/xiaozhi` host ctest 2/2 PASS。本轮曾置 status=done。

## 20261018_hello-handover

#### [handover] 2026-10-18（VERIFY：修订判据复跑 PASS）

- **实现**：无本层代码新增——`specs/transport` 增量 B（REQ-17~22）把 hello 触发/组包/响应消化移交消息通道层；本 spec 修订 AC-6/AC-12/AC-45/AC-46/AC-43/AC-41 判据并回写。
- **验证**：AC-6（`ParseServerHello|audio_params|BuildFeaturesFragment` 命中 8 处 ≥6；`BuildHelloMessage`=0 为移交预期）、AC-12（binary/SetOnHelloAck/OnServerHelloAck/OnPing 各命中；`Subscribe("hello")`=0、`Subscribe("ping")`=1）、AC-45（SetHelloConfig/AddHelloProvider/SetOnHelloAck ≥3；无 `SetSessionId(` 调用）、AC-46（app 六类型订阅=6，`dh_theme`→`xiaozhi` 更名同步）PASS；`idf.py build` 0，`test/xiaozhi` 2/2、`test/message`、`test/mcp`、`test/digital_human` 13/13 不回归。

## 20261020_spec-migration

#### [migration-structure] 2026-10-20 结构迁移（VERIFY：迁移自检，无功能验证）

- **产物**：旧四文件 → `specs/specs/xiaozhi-service/` 五件套（spec/{spec,unittest,checklists}.md、plan/ 六件、tasks/tasks.md、review/review.md、.loop-state.json）+ 本合并总工单；REQ-1~49 按能力域重切 F-1~F-10 + P-1~P-4 + 基线 + 工程约束（REQ→F 映射表留档），AC 编号全保留。
- **status 校正**：旧 spec.md front-matter 记 `done`，但 REQ-28/29（T31~T36）从未实现且 10-18 回写时已注明「status 维持 implementing」——迁移后统一校正为 `implementing`（理由记 `.loop-state.json` migration_note）。
- **自检发现**（详见组件 `review/review.md`）：① `artifacts/xiaozhi-downlink-example.json` 悬空引用（全仓无此文件，报文格式参考仅能以文字口径保留）；② 旧 design 两处 "D21" 编号冲突→绑定注入桩改记 D22；③ 工程无 constitution.md，以子工程 AGENTS.md 为基准（plan.md 已注记）。
- **后续修订入口**：AC/UT 复跑、代码改动一律走新工作流（下轮主体 = `20260926_audio-codec` 未闭环段）。
