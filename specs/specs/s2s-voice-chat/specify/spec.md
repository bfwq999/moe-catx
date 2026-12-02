# s2s-voice-chat 需求清单

> 组件职责：服务端 S2S（speech-to-speech）实时语音对话——设备语音直送实时对话模型（DashScope realtime WebSocket），模型语音回复经既有 TTS 下发通路回到设备；S2S 激活时绕过 VAD→ASR→LLM→TTS 聊天链路。

## F-1 对话型实时语音 provider（qwen_audio_realtime） `[← 20261123_s2s-voice-chat]`

基于既有 livetranslate 协议骨架改造为实时**对话** provider（模型 `qwen-audio-3.1-realtime-plus`），纯语音交互：语音进、语音出，无字幕文本下发。

- **AC-1**：`type=qwen_audio_realtime` 经工厂 `create_instance` 可加载为 `S2SProvider` 实例；未知 type 抛 `ValueError`。
- **AC-2**：`session.update` 含 `instructions`（取连接人设 `conn.prompt`，为空时用配置 `instructions` 兜底）、`voice`、`output_modalities: ["text","audio"]`，且**不含** `translation` 字段。
- **AC-3**：端点 URL 携带 `model=qwen-audio-3.1-realtime-plus`；配置 `workspace_id` 时走业务空间域名，否则走 dashscope 通用域名。
- **AC-4**：下行 `response.audio.delta`（24k PCM base64）经重采样 + opus 编码后，以 `FIRST`/`MIDDLE` 帧进入 `tts_audio_queue`（无文本）。
- **AC-5**：收到 `input_audio_buffer.speech_started`（模型侧检出用户开口）时触发打断——清空播放队列、向设备下发 tts stop、复位说话态（复用 `handleAbortMessage` 语义），不抛异常。
- **AC-6**：收到 `response.done` 时复位首发标记并向队列推 `LAST` 帧，收敛本轮播放状态。
- **AC-7**：纯语音——`response.audio_transcript.delta` 与 `conversation.item.input_audio_transcription.completed` 事件**不产生任何文本下发**（不调用字幕/STT 显示消息）。
- **AC-8**：连接断开后按指数退避自动重连（1s 起步、30s 封顶），重连成功后重新握手。
  - 本期不做：无（沿用既有机制并保留测试）。

## F-2 旧同传 provider 移除 `[← 20261123_s2s-voice-chat]`

- **AC-9**：`core/providers/s2s/qwen_livetranslate.py` 删除；工厂对 `qwen_livetranslate` 类型抛 `ValueError`，全仓无该 provider 的引用。
- **AC-10**：`config.yaml` 的 `S2S` 段为 `QwenAudioRealtime`（`type: qwen_audio_realtime`、`model: qwen-audio-3.1-realtime-plus`），无 `target_language`；`selected_module.S2S` 默认 `""`（禁用）。

## F-3 S2S 装配与分流（沿用既有机制） `[← 20261123_s2s-voice-chat]`

- **AC-11**：`initialize_s2s` 选中 `QwenAudioRealtime` 且配置段齐全时装配成功；选中但缺配置段时报 `ValueError`；`selected_module.S2S` 为空/缺失时不初始化。
- **AC-12**：S2S 激活时设备音频帧直送 `feed_audio`（不进 VAD）；未激活时帧照旧走既有聊天链路（分流守卫行为不劣于未启用 S2S）。
  - 本期不做：无。

## 流程描述

1. 运维在 `config.yaml` 将 `selected_module.S2S` 设为 `QwenAudioRealtime` 并填 API Key，重启服务。
2. 设备连接后 S2S provider 建连握手（人设 instructions 注入）；激活后设备语音持续上行至实时对话模型。
3. 模型语音回复经重采样/opus 编码入 `tts_audio_queue`，按既有流控下发设备播放。
4. 用户在模型说话期间开口（barge-in），打断播放、回到聆听态；对话多轮连续。

## 术语

- **S2S**：speech-to-speech，服务端内直连实时模型的音频双工通道，绕过四段聊天流水线。
- **barge-in**：对话模型说话期间用户开口，即时打断当前播放。
