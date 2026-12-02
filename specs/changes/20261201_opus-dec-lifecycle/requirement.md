# 原始需求留档：20261201_opus-dec-lifecycle

---
- **需求ID**：`20261201_opus-dec-lifecycle`
- **类型**：纯 Bug 修复边界补全（I-8.1：修复暴露既有 AC 未显式约束的并发边界，回五件套追加 AC-202）
- **组件**：`xiaozhi-service`（单组件，仅 `xiaozhi-esp32-embedded2` 子工程；协议帧 / server / mobile / DB 零改动）
- **处置裁定（2026-12-01 用户）**：worktree A＝复用 `xiaozhi-esp32-xiaozhi-service` 分支与在途 `20261201_offline-prompt-asset-ogg` 并行追加式编辑；方案 X＝解码器句柄收敛任务栈内 + `ReopenDecoder`/decode 同锁 + 新任务启动前等待 `offline_hint_exited_`（备选 Y 引用计数、Z 仅加空判均不采纳）
---

## 原始输入（真机日志，2026-12-01 21:33）

```
D (26-12-01 21:33:20.255) ES8311: Set volume reg:a0 db:-15
I (26-12-01 21:33:20.321) Adev_Codec: Open codec device OK
D (26-12-01 21:33:20.321) ES8311: Set volume reg:a0 db:-15
E (27212) ESP_OPUS_DEC: Invalid parameter, handle(0), in_frame(0x3c794a30), in_frame_buf(0x3c242918), out_frame(0x3c794a40), out_frame_buf(0x3fcb4bec) on esp_opus_dec_decode
E (27222) ESP_OPUS_DEC: Invalid parameter, handle(0), in_frame(0x3c794a30), in_frame_buf(0x3c242996), out_frame(0x3c794a40), out_frame_buf(0x3fcb4bec) on esp_opus_dec_decode
```

## 定性

`handle(0)`＝传给 `esp_opus_dec_decode` 的解码器句柄为 NULL（codec/I2S 本身正常，`Open codec device OK` 在前）。两帧间隔 10ms，出声首帧附近。地址特征（`in_frame`/`out_frame` 落 PSRAM 栈且相差 16 字节＝`esp_audio_dec_in_raw_t` 大小、`out_frame_buf` 落片内堆）指向 `xiaozhi_app.cc` 的 `DecodePacketToPlayback`（AudioOutputTask PSRAM 栈）或 `OfflineHintTask`。

## 根因（双竞态）

1. **离线提示任务重启竞态**：`StartOfflineHint()` 先 `CancelOfflineHint()`（仅置 cancel 标志、不等旧任务退出）即复用成员 `offline_hint_cancel_` / `offline_decoder_` 拉新任务；旧任务收尾 `esp_opus_dec_close(offline_decoder_)` + 置空会清掉新任务句柄 → 新任务后续帧 decode 拿到 NULL。
2. **会话解码器 TOCTOU**：`EnsureAudioReady()` 在 AudioInput/AudioOutput 两任务循环内均可触发 `OpenAudioCodec() → ReopenDecoder()`（无锁 close/open/置空 `opus_decoder_`）；`DecodePacketToPlayback` 的空指针检查与 decode 调用之间存在竞态窗口。

## 影响

报错帧被丢弃（短暂断音/无声），不崩溃（库仅返回错误）。

## 影响面

- SPEC 回流：`spec.md` F-28 追加 AC-202（F-CHA-22）、`design.md` §3.20 解码器生命周期互斥段（D-CHA-31）、`integration-test.md` IP-30/IT-30（TC-CHA-25）、`xiaozhi-esp32-embedded2-api.md` §1.24（API-CHA-18）、`checklists.md` DEC-13 备注、`loop-state.json` 变更桥。
- 实现（7c 后 ③ IMPLEMENT）：`main/xiaozhi/xiaozhi_app.cc`（`StartOfflineHint` 等待门控 + `offline_decoder_` 收敛任务栈内 + 会话解码器专用互斥）。
