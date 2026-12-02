# s2s-voice-chat 接口设计（xiaozhi-esp32-server 份）

本变更**无对外接口变更**：

- 设备侧 WebSocket 帧协议零变更（S2S 复用既有 `handleAudioMessage` 分流入口与 `tts_audio_queue` 下发通路，帧格式不变）。
- 无新增 HTTP 端点（`core/http_server.py` 不动）。
- 模型侧 DashScope realtime WebSocket 协议为 provider 内部实现细节（session.update / input_audio_buffer.append / response.audio.delta 等事件族，见 `core/providers/s2s/qwen_audio_realtime.py` 模块注释），非本工程对外契约。

无 `API-n` 条目。
