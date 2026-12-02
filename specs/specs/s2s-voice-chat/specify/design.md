# s2s-voice-chat 设计

## 门禁核对（I-5）

- 已读 `xiaozhi-esp32-server/AGENTS.md`（异步优先 / provider 可插拔 / 端口与测试隔离纪律）。
- 目标子工程无「跨工程基线」小节条目约束本变更，仅核对工程特有条款，不阻塞（I-5 正常状态）。

## 技术上下文

- 模型：`qwen-audio-3.1-realtime-plus`（实时语音对话，DashScope realtime WebSocket 协议，与 livetranslate 同端点同事件族）。
- 复用事实（既有代码）：
  - 工厂 `core/utils/s2s.py` 按文件名加载 `core/providers/s2s/<type>.py` 的 `S2SProvider`；
  - 装配 `initialize_s2s`（`core/utils/modules_initialize.py`）；
  - 分流 `core/handle/receiveAudioHandle.py:handleAudioMessage`（S2S 激活 → `feed_audio`）；
  - 下发通路 `conn.tts.tts_audio_queue`（FIRST/MIDDLE/LAST 流控、`SentenceType`）；
  - 打断语义 `core/handle/abortHandle.py:handleAbortMessage`（清队列 + tts stop + 复位说话态 + 音乐泵停泵）；
  - 人设 `conn.prompt`（`change_system_prompt` 维护，含设备角色覆盖）。

## Project Structure（本变更涉及）

| 子工程 | 改动 |
| --- | --- |
| `xiaozhi-esp32-server` | provider 改造改名 / config.yaml / tests |

## 设计决策（已拍板，回流自需求台账 DEC-1~3）

1. **协议骨架整体复用**：建连、session.update 握手、上行队列（opus→16k PCM base64）、下行音频（24k PCM→重采样→opus→队列）、断线指数退避重连、session.finish 收尾全部沿用，仅改"会话语义"层。
2. **instructions 注入**：`session.update.session.instructions = conn.prompt or config["instructions"]`；`conn.prompt` 为空（无 prompt 配置）时以配置 `instructions` 兜底，两者皆空则不发 instructions 键（模型用默认人设）。
3. **纯语音**：不处理 `response.audio_transcript.delta` / `conversation.item.input_audio_transcription.completed`（不做任何文本显示）；音频帧队列无文本（`sentence_start` 无文本不下发，由既有 `sendAudioMessage` 机制保证）。
4. **barge-in**：`_receive_loop` 收到 `input_audio_buffer.speech_started` 时 `asyncio.run_coroutine_threadsafe(handleAbortMessage(conn), conn.loop)`；复用完整打断语义（含音乐泵停泵），不另造打断路径。
5. **移除项**：`target_language` 配置、`translation` 会话字段、`send_display_message` 字幕、`qwen_livetranslate.py` 文件。
6. **voice 默认值**：沿用配置 `voice`（默认 `Cherry`，对话模型通用音色；原 `Tina` 为同传模型音色，随模型切换更新）。

## 复杂度与测试策略

- 复杂度：低（单 provider 文件 + 配置 + 测试，无 DB、无对外契约变更）。
- 单测：逐 AC 派生（测试名带 AC 号），外部依赖（DashScope WS）stub，不真连、不监听端口（AGENTS.md 测试隔离纪律）。
- 集成测试：见 `integration-test.md`（IP-1/IP-2，落 `tests/test_s2s_provider.py` 内 `*_it` 测试）。

## 本期不做

- IoT/函数调用接入实时对话模型（DEC-3，后续评估 realtime 模型工具调用）。
- S2S 激活期间的会话历史持久化（对话轮次仅存于模型会话内）。

## 变更记录

- `DES-20261123_s2s-voice-chat-01`（done）：初版设计，DEC-1~3 结论回流（prompt 复用 / barge-in 接入 / IoT 不做）。
