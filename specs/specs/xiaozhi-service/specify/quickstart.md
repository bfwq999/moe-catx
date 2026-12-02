# quickstart.md — xiaozhi-service 端到端验证指南（现状）

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。所有命令在 WSL Ubuntu 内执行（工程根 `/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）。

## 1. 构建主闸（设备侧，AC-1/2/25/43/49 等）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0
```

结构断言（静态扫描类 AC 的判据命令）按 `./spec.md` 各 AC「验证手段」括注执行，目标文件与符号真源见 `xiaozhi-esp32-embedded2-api.md`；要点样例：

```bash
grep -nE "xiaozhi/xiaozhi_protocol.cc|\"xiaozhi/include\"" xiaozhi-esp32-embedded2/main/CMakeLists.txt
grep -rnE "cJSON|Application::GetInstance|Board::GetInstance|Settings\(" xiaozhi-esp32-embedded2/main/xiaozhi   # 须为空
grep -rnE "BinaryProtocol|\"hello\"|emote" xiaozhi-esp32-embedded2/components/framework/ws                      # 须为空（transport AC-6 联动）
```

## 2. 宿主机纯逻辑测试（AC-40~43，秒级，无需 IDF/QEMU）

```bash
cmake -S xiaozhi-esp32-embedded2/test/xiaozhi -B /tmp/xz_wire \
  && cmake --build /tmp/xz_wire -j"$(nproc)" \
  && ctest --test-dir /tmp/xz_wire --output-on-failure
```

- 被测：`xiaozhi_wire` 零依赖纯逻辑（契约表见 embedded2-api §3）；替身 `mock_xiaozhi_server.h` 纯 C++ 构造下行报文/帧，不连网。
- 判定：Unity 汇总 FAIL 计数 = 0；断言一律指向**产出值**（报文字段/解析结构体/解封包字段），禁止以过程日志为通过判据（AGENTS 硬约束）。

## 3. 启动链路 L2（AC-43/44）

```bash
cd xiaozhi-esp32-embedded2 && test/boot/run_boot_test.sh   # 12 项断言：零 abort、零复位循环、ROM 恰 1 次等
```

## 4. 虚拟板运行验证（条件项，AC-13/18/19/21/22/24/31/35）

**前置**：小智服务端可达（OTA 地址默认 `192.168.1.3:8003`，`curl` 验证）；不可达时**不判 FAIL**，在 `.loop-state.json` 记 `SKIPPED(server-unreachable)`。

```bash
./run_qemu_5557.sh    # 用户侧实例 5555/5557；AI 自启实例用 5590–5599 段（AGENTS 端口纪律）
```

观测序列（REPL 于串口）：
1. `FW-WS: connected` → `xiaozhi hello sent` → `xiaozhi session ready` → `CloudUp posted`；断开后 `CloudDown posted`（AC-13）。
2. REPL 输入 `wake` → 状态迁移 `kAiChatting` → 日志 `start chat` → `listen start` 上行（AC-18/19/17）。
3. 静置超过 OTA 超时时长 → `kXiaozhiIdleTimeout` → 切 `kClock`（`stop chat`）（AC-21）。
4. 会话就绪后日志可见 `{"type":"mcp",...}` 工具声明发出（AC-24）。
5. 清 NVS 后 `wake` → `prompt=need_binding` 且无 `start chat`；绑定出口 `kBindOk` 后再 `wake` → 正常启动（AC-35；注意开发期 D22 模拟注入桩存在时需在桩移除后或改动 Init 时序验证）。
6. （T31~T35 实现后）带 `-audio pa` 的 QEMU：麦克风语音经 OPUS 上行有帧计数、TTS 下行经播放通路可听（AC-31）。

## 5. 服务端验证（AC-34/36~39/48）

```bash
cd xiaozhi-esp32-server
conda run -n esp python -m pytest tests/test_send_emote.py tests/test_server_emotion_sync.py tests/test_text_message_processor.py -q   # 期望全绿
conda run -n esp python -m pytest tests -q   # 全量回归（基线 101 passed）
python -m py_compile core/api/ota_handler.py
```

- 跨仓契约：`test_server_emotion_sync.py` 直读设备 `main/digital_human/include/server_emotion_map.h` 解析 23 情绪名映射——两侧集不一致即 FAIL。

## 6. 已知环境偏差

- QEMU 无真实音频硬件（MMIO 打通后为宿主声卡转发）；服务端长期不可达是运行项 SKIPPED 的主因，不压缩伪装。
- boot L2 曾有 2 项既有渲染遗留失败（数字人接管画面/首帧提交），非本组件回归（2026-10-16 轮记明）。

## 7. 交互记忆与久别差异唤醒对白（AC-58~68）

> 本节命令为 SPEC 阶段约定的验证入口；具体实现与测试类在 ③ IMPLEMENT 阶段落地后回填文件名，未落地前不得据此宣称已验证。

```bash
# 设备侧纯逻辑（读旧→上报→写新次序、心情值变化才写、无效值兜底）
cd xiaozhi-esp32-embedded2 && ./test/run_all_host_tests.sh interaction_memory

# 设备侧构建与 NVS 写穿透（目标端）
cd xiaozhi-esp32-embedded2 && idf.py build

# 服务端唤醒受理 / 间隔判定 / 路径仲裁契约
cd xiaozhi-esp32-server && conda run -n esp python -m pytest tests/test_wake_interaction_memory.py -q
conda run -n esp python -m pytest tests -q   # 全量回归（基线 101 passed，既有失败集合须与 master 一致）
```

- 判定：host ctest 与 pytest 的 FAIL 计数 = 0；断言指向行为结果（读回值、上报字段值、两路径调用次数），禁止以日志出现当通过证据。
- 端口纪律：本组用例不监听端口 / 不起本地服务；若后续补真实 WS 联调，须按两工程 `AGENTS.md` 用系统动态分配空闲端口，避开 8000/8003/8013/5555/5557/5597。

## 8. 会话表达与表情节奏（AC-70~78）

> 本节命令为 SPEC 阶段约定的验证入口；具体实现与测试类在 ③ IMPLEMENT 阶段落地后回填文件名，未落地前不得据此宣称已验证。

```bash
# 表情清单 / 消息体 / 两阶段占位符契约
cd xiaozhi-esp32-server && conda run -n esp python -m pytest tests/test_emote_name_sync.py tests/test_server_emotion_sync.py -q

# 渲染产物契约（AC-70~72）+ 按分句扫描/去抖/兜底/三类边界（AC-73~77）+ IT-11 集成档（IP-11 断言①~⑧）
conda run -n esp python -m pytest tests/test_agent_prompt_render.py tests/test_emote_per_sentence.py tests/test_emote_rhythm_it.py -q

# 全量回归，失败集合须与主干一致
conda run -n esp python -m pytest tests -q --continue-on-collection-errors
```

- 判定：pytest 的 FAIL 计数 = 0；断言指向行为结果（下发次数 / 次序 / 入参 / 朗读文本产物 / 渲染产物结构），禁止以「模板文件里出现某段文字」或日志出现当通过证据（I-8.4）。
- AC-78（语气自然度与主动性恰当性）本期不做机器判定，由 ⑤ 用户验收人工试听；不得用静态断言顶替。
- 端口纪律：本组用例不监听端口 / 不起本地服务；若后续补真实 WS 联调，须按两工程 `AGENTS.md` 用系统动态分配空闲端口，避开 8000/8003/8013/5555/5557/5597。

## 8.5 话轮结束判定与长句防切断（AC-89~94）

```bash
# 判停状态机（长句防切断 / 停顿零提交 / 判完及时 / 降级回退 / 决策可观测）+ 接入回退 + 撤回窗
cd xiaozhi-esp32-server && conda run -n esp python -m pytest tests/test_turn_taking.py -q

# EOU Provider 加载降级（模型缺失回退 / 接口契约 / 两类 logits softmax）+ 增量识别前缀锁定与节流
conda run -n esp python -m pytest tests/test_eou_provider.py tests/test_turn_prefix_lock.py tests/test_eou_config_template.py -q

# IT-13 集成档（生产链路装配 + 真实时钟窗计时；真实权重档模型缺失时 SKIPPED(env) 不判 FAIL）
conda run -n esp python -m pytest tests/test_turn_end_eou_it.py -q

# 服务端全量回归（失败集合须与主干一致，不得新增失败）
conda run -n esp python -m pytest tests -q --continue-on-collection-errors
```

- 判定：pytest 的 FAIL 计数 = 0；断言指向行为结果（提交次数 / 送大模型文本 / 时序 / 决策字段），禁止以日志出现当通过证据（I-8.4）。
- 真实 EOU 权重推理为运行级条件项：模型文件由用户离线分发至 `models/FireRedChat-turn-detector/`（已分发，2026-11-14 实测加载 539ms、推理 7~17ms、极性完整句≫未完句）；中文 EOU 判停准确率评测归 ⑤ 人工验收。
- 端口纪律：本组用例不监听端口 / 不起本地服务 / 不联网。

## 9. 语音合成的流式化（AC-79~88）

```bash
# 流式合成契约（切句单一真源 / provider 增量直送 / 文本流分叉双消费 / 配置与首帧可观测）
cd xiaozhi-esp32-server && conda run -n esp python -m pytest tests/test_sentence_split.py tests/test_piper_stream_provider.py tests/test_tts_stream_fork_it.py tests/test_tts_stream_config.py -q

# IT-12 集成档（生产装配口径 + 双形态对拍 + 打断收尾 + 字幕存取；⑦ 运行期配置跟踪为 strict xfail 留痕）
conda run -n esp python -m pytest tests/test_tts_stream_it.py -q

# 全量回归（失败集合须与主干一致，不得新增失败）
conda run -n esp python -m pytest tests -q --continue-on-collection-errors
```

> 测试类已落地回填（2026-11-14，见 `integration-test.md` IP-12）；引擎定稿 piper-tts 1.8.0（T-16 POC RTF 0.023~0.042）；运行级真实首帧时延与尾音完整联调为条件项，不满足记 `SKIPPED(env)`、不判 FAIL、不以静态断言顶替。

## 10. 唤醒回应分档（AC-190~195）

```bash
# 分档路由与双路径互斥（abort 快照 / 非久别实时"我在" / 久别大模型简短 / 续听 / 失败传播）
cd xiaozhi-esp32-server && conda run -n esp python -m pytest tests/test_wake_response_policy.py -q

# 久别对白既有契约零回归（AC-64/67/68 派生用例）
conda run -n esp python -m pytest tests/test_wake_interaction_memory.py -q

# 全量回归（失败集合须与主干一致，不得新增失败）
conda run -n esp python -m pytest tests -q --continue-on-collection-errors
```

> 测试类待 ③ IMPLEMENT 回填（IP-28/IT-28，见 `integration-test.md`）；本组为替身装配，不联网、不起服务、不占 8000/8003/8013。设备端与移动端零改动。

## 11. 离线唤起提示与 10s 后回钟表（AC-196~201）

> 待 ③ IMPLEMENT 回填测试类。本组为设备端内部链路（host 纯逻辑 + QEMU 离线场景），不联网、不起服务、不占 8000/8003/8013；server / mobile 零改动。

- AC-196 离线唤起（`kCloudDown && !OpenSession() && is_wake`）触发本地 Opus 解码播报而非仅日志：QEMU 离线场景捕获 codec 输出非空 + 日志锚点；构建期断言 `/assets/xiaozhi/network_unavailable.ogg` 体积 ≤8KB、码率 24kbps/帧长 60ms。
- AC-197 定时器在播报结束回调内装载、超时 10000ms、播报中未启动：host 纯逻辑断言装载时刻与超时值。
- AC-198 到点 `StopChat()` + 投 `kXiaozhiIdleTimeout` → `kClock` + `Resume(clock)`：QEMU 离线唤起 → 10s 后断言当前应用为 `ClockApp`。
- AC-199 播报期 TTS 到达 / 主动退出 → 停播 + 取消定时器、无双路叠加：host 门控纯逻辑 + QEMU 场景。
- AC-200 在线链路与两档 idle 计时零回归、全量 host/pytest 零新增失败：全量回归对账。
- AC-201 提示音为 assets ogg（24kbps，可独立替换）：构建期脚本断言码率/帧长/尾部静音 ≤100ms；QEMU codec 波形尾部收尾；host 断言无裸帧常量数组引用、预读不在 PSRAM 栈。

## 变更记录

- 20261020_spec-migration 自旧 `spec.md`「验证方法」段与 design §6 拆分迁入，命令零变更。
- 20261110_record-interaction-memory 新增 §7 交互记忆与久别差异唤醒对白验证入口（受影响 AC-58~AC-68）；测试类已落地回填（2026-11-11）：host `test/interaction_memory/test_interaction_memory.cc`（ctest 7 例）、server `tests/test_wake_interaction_memory.py`（pytest 12 例）；目标端 NVS 读回 `test_dh_render_preview_qemu.cc::interaction_memory_nvs_roundtrip_on_qemu` 真实 QEMU PASS。
- 20261113_asr-eot 新增 §8.5 话轮结束判定验证入口（受影响 AC-89~AC-94）；测试类已落地回填（2026-11-14）：状态机 `tests/test_turn_taking.py`（17 例）、Provider/增量识别/配置 `tests/test_eou_provider.py` / `tests/test_turn_prefix_lock.py` / `tests/test_eou_config_template.py`（34 例）、IT-13 `tests/test_turn_end_eou_it.py`（3 例，含真实权重档）；真实模型档已由用户分发模型后实跑通过。
- 20261113_refine-agent-expression 新增 §8 会话表达与表情节奏验证入口（受影响 AC-70~AC-78）；测试类已落地回填（2026-11-14）：渲染 `tests/test_agent_prompt_render.py`（10 例）、分句下发 `tests/test_emote_per_sentence.py`（13 例）、IT-11 `tests/test_emote_rhythm_it.py`（9 例）；AC-78 转人工验收。
- 20261113_tts-stream 新增 §9 语音合成的流式化验证入口（受影响 AC-79~AC-88）；测试类待 ③ IMPLEMENT 回填，AC-88 的阈值部分转运行级条件项。
- 20261113_tts-stream 裁定回写（2026-11-13）：§9 验证入口对应本地流式引擎（DEC-2=C）、默认选中本地流式引擎（DEC-1）、无外部凭据（DEC-3）；AC-88 阈值部分转运行级条件项。
- QS-CHA-01（20261129_wake-response-policy）：新增 §10 唤醒回应分档验证入口（受影响 AC-190~195 + AC-64/67/68 回归）；测试类待 ③ IMPLEMENT 回填。
- QS-CHA-02（20261130_offline-wake-prompt）：新增 §11 离线唤起提示与 10s 后回钟表验证入口（受影响 AC-196~200）；测试类待 ③ IMPLEMENT 回填。
- QS-CHA-03（20261130_offline-wake-prompt/DEC-9 纠偏轮）：§11 AC-196 验证入口由本地 PCM 改为 Opus 裸帧解码播报 + 资源体积静态断言 ≤8KB；其余不变。
- QS-CHA-04（20261201_offline-prompt-asset-ogg）：§11 标题扩至 AC-201；AC-196 资源口径改为 assets ogg（24kbps/60ms/≤8KB），新增 AC-201 验证入口（码率/帧长/尾部静音/codec 波形/无裸帧常量/预读栈断言）；其余不变。
