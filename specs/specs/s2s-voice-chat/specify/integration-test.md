# s2s-voice-chat 跨单元集成测试设计

## 分工与边界

- 本组件变更限于服务端 S2S provider；设备端固件、WebSocket 帧协议无变更。
- 外部依赖（DashScope realtime WS）一律 stub，不真连、不监听端口（服务端 AGENTS.md 测试隔离纪律）。
- 单元测试按 AC 就地派生（`tests/test_s2s_provider.py`，测试名带 AC 号）；跨单元场景落本文件 IT-n，测试实现也在 `tests/test_s2s_provider.py`（`test_*_it` 命名）。

## 集成点矩阵

| 集成点 | 上游 | 下游 | IT | 断言要点 | 状态 |
| --- | --- | --- | --- | --- | --- |
| IP-1 | 设备音频帧 → `handleAudioMessage` 分流 | S2S provider `feed_audio` / 既有 VAD 链路 | IT-1 | S2S 激活时帧直送 `feed_audio` 且不进 VAD；未激活时帧走 VAD（分流守卫双向） | 已落地 |
| IP-2 | 模型下行事件 → `tts_audio_queue` → 发送流控 | 设备播放 | IT-2 | 一轮完整语音回复：音频 delta → FIRST/MIDDLE 帧；`response.done` → LAST 收敛 | 已落地 |
| IP-3 | 模型 `speech_started` → `handleAbortMessage` 打断 | 播放队列 / 设备 tts stop | IT-3 | barge-in 后队列被清空、说话态复位、tts stop 已下发 | 已落地 |

矩阵缺口：0。

## IT 小节

### IP-1 设备音频分流（IT-1）

- 触发：S2S `active` 状态翻转。
- 断言：`handleAudioMessage` 在 active 时调用 `provider.feed_audio` 且 `conn.vad.is_vad` 不被调用；inactive 时反之。

### IP-2 轮次收敛（IT-2）

- 触发：依次投递 `response.audio.delta` × N → `response.done`。
- 断言：队列序列为 FIRST → MIDDLE… → LAST，LAST 帧音频为 None，无任何文本帧。

### IP-3 barge-in 打断（IT-3）

- 触发：先注入音频帧入队（模拟播放中），再投递 `input_audio_buffer.speech_started`。
- 断言：打断协程调度后队列为空、`client_abort` 置位、设备收到 `{"type":"tts","state":"stop"}`（对 FakeConn.websocket stub 断言）。

## 本期不做 / 执行策略

- 不做真实 DashScope 连网的端到端联调（无 API Key 凭据时豁免；运维配置后人工冒烟验证语音对话）。
