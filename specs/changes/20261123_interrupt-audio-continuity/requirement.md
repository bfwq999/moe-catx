# 20261123_interrupt-audio-continuity · 打断音频流连续性（打断不丢用户语音）

## 1. 原始需求（用户原话）

> 自从语音输入支持打断后，语音总是丢失内容，换了模型后还是一样，可能是丢失输入语音了，请排查一下

> 我不需要从改动小评估，而是哪个方案可以治本

> 确认，design 后直接实施，不需要确认了

## 2. 排查结论（2026-11-23，只读排查不改码）

丢音根因链（换 ASR/LLM 模型无效——音频根本没送到模型）：

1. **`listen start` 清空 `asr_audio`**：设备 barge-in 触发 → 用户语音已上行进入服务端 `asr_audio` → 设备收 `tts stop` 补发 `listen start`（`xiaozhi_app.cc:618-621`）→ 服务端 `reset_audio_states()` 清空缓冲（`listenMessageHandler.py:78-80` → `connection.py:1898-1913`）→ 打断期整句前半段被销毁。
2. **`just_woken_up` 2 秒丢帧**：唤醒后窗口内所有音频帧直接 return 丢弃（`receiveAudioHandle.py:28-33`），唤醒词打断后接话全丢。
3. **AEC 板 tts stop 误排空**：`input_flush_` 排空采集缓冲（~120ms）+ `afe_engine_->Reset()`（`xiaozhi_app.cc:613`、`:1604-1626`）——AEC 板上行流全程连续无回声积累，排空吞掉的是用户实时首音。
4. **abort 不复位 EOU arbiter**：打断前残留判停状态（`_last_voice_ms`/`_prev_middle`/窗口）带入新话轮，可能提前错误提交半句（`abortHandle.py`）。

## 3. 拍板口径

治本方案「**音频流连续性**」：上行音频流永不因状态信号断流；有效性由 AEC + VAD + EOU 在连续流上判定，状态信号只改变判定参数、永不销毁数据。不采信"改动最小"的信号边界补丁（切分边界永远存在，每个新场景都会再踩一次）。

用户显式授权 design 后直接实施、不再逐项确认（2026-11-23）。

## 4. 归属

- 组件：`xiaozhi-service`（F-26 / AC-158~163）
- 子工程：`xiaozhi-esp32-server` + `xiaozhi-esp32-embedded2`
- 协议：WS 帧格式零变更（仅服务端处置语义修订 + 固件 AEC 门控）
