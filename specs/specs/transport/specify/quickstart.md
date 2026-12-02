# quickstart.md — transport 验证命令唯一真源（embedded2 + server）

> 本文件是全组件**唯一承载执行命令**之处（./integration-test.md 只留判据语义，避免双写漂移）。所有设备侧命令相对 `xiaozhi-esp32-embedded2/` 工程根执行。host 门禁判定口径：Unity 汇总行 FAIL 计数为 0；断言一律指向产出值，禁以过程日志作判据。
>
> **迁移轮执行声明（2026-10-20）**：本轮为结构迁移 + 实现对齐——下列 **grep 结构断言已全复跑（PASS，含 AC-12 常量唯一命中复跑）**；`idf.py build`、host ctest、pytest、boot 链路**未由迁移轮重跑**（不执行构建、不伪造执行结果），各轮历史 PASS/SKIPPED 数字按轮归档于 `../review/review.md` 与 `.loop-state.json`。

## 1. 门禁命令组

### G-1 固件构建（AC-7 / AC-14 / AC-21 / AC-27）
```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0，产出 embedded2.bin
```

### G-2 host 纯逻辑门禁（AC-8/9/10/13/16/17/19/22~25/28/29）
```bash
cd xiaozhi-esp32-embedded2
cmake -S test/message -B /tmp/msg_wire \
  && cmake --build /tmp/msg_wire -j"$(nproc)" \
  && ctest --test-dir /tmp/msg_wire --output-on-failure
```
现值 **5 个 ctest 程序 / 42 用例**（程序数演进 2→4→5 的归因见 embedded2-api §4.2 ⑨ 与 review）：
| ctest NAME | 用例数 | 覆盖 | 关键用例（RUN_TEST） |
| --- | --- | --- | --- |
| `message_envelope` | 9 | AC-8, AC-9, AC-13 | envelope_fields_fixed / envelope_empty_session / envelope_escapes_type_only / parse_new_format / parse_nested_payload / parse_legacy_flat / parse_space_variants / parse_unusable_rejected / parse_null_and_malformed_guard |
| `message_channel` | 13 | AC-10, AC-22~25, AC-29 | multi_subscribers_same_type / different_types_isolated / no_subscriber_ignored / unsubscribe_stops_delivery / send_fails_without_transport / send_uses_envelope_with_session_id / binary_forwarded_as_is / **start_is_idempotent**（AC-29①） / state_forwarded / hello_sent_on_connected_without_app_trigger / hello_once_per_connection / hello_providers_injected_and_tolerated / hello_ack_closes_loop_in_channel |
| `audio_route` | 8 | AC-17③, AC-19② | v3_fields / v3_route_default / v3_length_short / v3_json_type_rejected / raw_fallback / v2_route_low_byte / v2_length_short / null_and_empty |
| `audio_route_dispatch` | 6 | AC-16, AC-17①②, AC-19① | same_route_multicast / different_routes_isolated / interleaved_frames / raw_fallback_legacy / no_listener_dropped / unsubscribe_stops_delivery |
| `json_and_frame` | 6 | **AC-28 回归链**（「咔咔声修复链路」，补录轮） | json_get_bool_literal / json_get_bool_number / json_get_int_boolean_misclassified / negotiate_from_real_hello / strip_v3_header_yields_clean_opus / onbinary_negotiated_vs_raw |

AC-8 锚点断言（真值样例）：`BuildEnvelope("sid-1","listen",R"({"state":"start","mode":"auto"})")` ⇒ `{"session_id":"sid-1","type":"listen","payload":{"state":"start","mode":"auto"}}`（原文留档见 `specs/changes/20261020_transport/requirement.md` 验收标准原文节）。

### G-3 既有 host 回归（AC-14 / AC-21 / AC-27）
```bash
# 同一 cmake+ctest 范式逐目录（历史实录：xiaozhi 2/2、digital_human 13/13、mcp 10 用例）
cmake -S test/xiaozhi       -B /tmp/msg_xz  && cmake --build /tmp/msg_xz  -j"$(nproc)" && ctest --test-dir /tmp/msg_xz  --output-on-failure
cmake -S test/digital_human -B /tmp/msg_dh  && cmake --build /tmp/msg_dh  -j"$(nproc)" && ctest --test-dir /tmp/msg_dh  --output-on-failure
cmake -S test/mcp           -B /tmp/msg_mcp && cmake --build /tmp/msg_mcp -j"$(nproc)" && ctest --test-dir /tmp/msg_mcp --output-on-failure
```

### G-4 服务端门禁（AC-20 / AC-26②）
```bash
cd xiaozhi-esp32-server && python -m pytest -q            # 全量主闸（2026-10-18 轮实录 141 passed，归档）
python -m pytest tests/test_audio_frame.py -q             # 帧头布局/越界 ValueError/裸流回退（AC-20①）
python -m pytest tests/test_text_message_processor.py -q  # 拍平新旧双路（AC-26②，主册 xiaozhi-service AC-48）
```

### G-5 L2 启动链路（AC-14 / AC-21 / AC-27）
```bash
cd xiaozhi-esp32-embedded2 && test/boot/run_boot_test.sh
```
- 判定口径：12 项断言中**零 abort / 零复位循环 / 单轮启动**等主轴断言必须 PASS；**已知 2 项数字人渲染断言 FAIL（数字人接管画面、渲染循环首帧）为既有遗留**（与 transport 改动零交集，经 git diff 核证两轮同两项），不判本组件回归、另开 spec 修复（tasks V-e）。
- 如需重建 flash 镜像按既有 boot 流程执行。

## 2. grep 结构断言逐条（AC-1~6 / 11 / 12 / 13 / 18 / 19③）

```bash
# AC-1 抽象接口与四态枚举（命中）
grep -nE "class Transport|SendText|SendBinary|kConnected" components/framework/transport/include/transport.h
# AC-2 本层不自建连接（返回空）
grep -rnE "xTimerCreate|esp_websocket|Connect\(|TriggerConnect" components/framework/transport
# AC-3 WS 适配器（命中）
grep -nE "WebsocketTransport|kWebSocketEventBase|TransportState" \
  components/framework/transport/include/websocket_transport.h components/framework/transport/websocket_transport.cc
# AC-4 MQTT 适配器就位（命中）
grep -nE "class MqttTransport|SendText|SendBinary" components/framework/transport/include/mqtt_transport.h
# AC-5 传输层零业务语义（返回空；hello/audio_params 例外仅适用通道层，不适用本层）
grep -rnE "hello|BinaryProtocol|session_id|emote|audio_params" components/framework/transport
# AC-6/AC-11 装配点唯一（①命中；②返回空。②即 D3 精确判据：TransportState 不在其列）
grep -nE "MessageChannel|WebsocketTransport" main/ota/ota_service.cc
grep -rnE "WebsocketTransport|MqttTransport|unique_ptr<framework::xiaozhi::Transport" main/xiaozhi main/application.cc
# AC-12 通道零业务语义（①返回空；②仅命中 kReservedHelloType 定义一处；③命中接口就位。
#   session_id 为信封字段名允许命中；audio_params 契约字段豁免不在禁止模式内，D6-E）
grep -rnE "listen|tts|stt|\"llm\"|mcp|emote|BinaryProtocol" components/framework/message
grep -rn "\"hello\"" components/framework/message
grep -nE "BuildEnvelope|ParseEnvelope|Subscribe|Send\(|AddHelloProvider|SetOnHelloAck|SendHello" \
  components/framework/message/include/message_channel.h
# AC-13 信封实现零 ESP 依赖（返回空）+ G-2 退出码 0
grep -nE "esp_log|esp_err|esp_timer|event_bus" components/framework/message/message_envelope.cc
# AC-18 机制层零路由业务名（返回空；判据不含 xiaozhi 一词——框架命名空间合法使用，D3 同理）
grep -rnE "alarm|sleep|clock|chat|tts|stt" components/framework/message
# AC-19③ 路由解析零 ESP 依赖（返回空）
grep -nE "esp_log|esp_err|esp_timer|event_bus" components/framework/message/audio_route.cc
# F-6 协议层交出协商残留（返回空；消费侧联动 xiaozhi-service）
grep -nE "BuildHelloMessage|Subscribe\(\"hello\"" main/xiaozhi/xiaozhi_protocol.cc
```

## 3. 运行验证（条件项 · AC-15 / AC-21 运行面 / AC-27-C 轴；旧 V8/V14/V20）

前置：服务端可达。**端口纪律**：QEMU 自启实例仅用 5590–5599 段（禁占用户 5555/5557）；或请用户在既有 5557 实例复核。服务端不可达 ⇒ 记 `SKIPPED(server-unreachable)`，**不判 FAIL、不伪造 PASS**（历史三轮均 SKIPPED，待补跑登记 tasks V-a）。

观察链（一条链路覆盖三项）：
1. OTA 装配链日志：注入 ws 配置 → 创建传输 → 通道启动（先装配后起连顺序可见）；
2. **不经应用层触发**的连接即发协商：信封 hello 三字段完整发出；
3. 服务端 hello 回来 ⇒ `session_id` 落值、会话就绪（C 轴：kConnected⇒kCloudConnecting、ack⇒kCloudUp）；
4. 服务端下发业务消息 ⇒ 对应 type 订阅者被驱动（应用日志可见）；
5. 下行语音：route 0 播放与改动前等价；带 route 帧 ⇒ 对应监听者被驱动；
6. 超时未回应 ⇒ kCloudDown 回落语义保持（C 轴负路径）。

## 4. 契约基线比对（AC-26①）

- 基线文件：`../artifacts/hello-envelope-example.json`（含上行信封样例、`baseline_2026_10_16` 下沉前 payload 比对集、下行平铺样例三段）。
- 比对判据：现组包 payload 键名集合与 baseline 逐字段一致（零增删零改名），唯一新增可选键 `mcp_tools`；与 `git log` 既有在线格式记录对照（历史轮已完成，迁移轮文件在位复跑存在性）。

## 5. 变更记录

- `20261016_envelope` / `20261018_audio-multicast` / `20261018_hello-handover`：命令散布于旧 spec.md 各 AC 验证行（原文留档台账）。
- `20261020_transport`：命令全部收拢至本文件（宪法 §2 文档纪律执行）；grep 断言按现码全复跑 PASS；G-2 现值表（5 程序 42 用例）首次成文并锚定补录 AC 的归属用例。
