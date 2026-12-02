# 需求：20261123_s2s-voice-chat（S2S 实时语音对话）

## 元信息

- 需求 ID：`20261123_s2s-voice-chat`
- 创建时间：2026-11-23
- 状态：进行中
- 关联组件：`specs/specs/s2s-voice-chat/`
- 前置：20261123_s2s-livetranslate（实时同传，代码已入主干、未落 spec）

## 原始需求（用户原话记录）

> 实现，我不需要 qwen_livetranslate 这个，能否直接基于这个改。
> 推荐，但要求语音输入，同时语音输出。不按现在这个走文本。

## 需求解读

1. 将 S2S 模块的模型选型从**实时同传模型**（`qwen3.8-livetranslate-flash-realtime`）更换为**实时语音对话模型**（`qwen-audio-3.1-realtime-plus`）：用户语音进 → 模型理解语义 → **语音回复**出，替代原"翻译转述"行为。
2. **旧 provider 整体删除**（`qwen_livetranslate`），不保留切换能力：含配置段、单测、字幕文本下发逻辑一并移除。
3. **纯语音对话**：助手回复仅下发音频，不将回复/转写文本以字幕形式下发设备（区别于旧 provider 的 `[原文]`/`[译文]` 字幕）。
4. 已拍板的设计取舍（对话留痕，作为 DEC 回流结论）：
   - **DEC-1 人设 prompt 来源**：复用服务端既有 `conn.prompt`（与 LLM 聊天链路同一份人设，含设备角色覆盖），配置 `instructions` 仅作空值兜底，不新增人设配置键。
   - **DEC-2 barge-in 打断**：接上——模型侧检测到用户开口（`input_audio_buffer.speech_started`）时，触发完整打断语义（清播放队列 + 下发 tts stop + 复位说话态）。
   - **DEC-3 IoT/函数调用**：本期不做；S2S 激活期间音量控制、音乐等指令不可用，文本聊天链路不受影响。

## 范围

- 影响：`xiaozhi-esp32-server`（provider / 配置 / 单测）。
- 不影响：设备端固件、WebSocket 帧协议、VAD→ASR→LLM→TTS 聊天链路（S2S 默认关闭 `selected_module.S2S: ""`）。
