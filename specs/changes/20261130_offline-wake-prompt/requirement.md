# requirement.md — 20261130_offline-wake-prompt

> 原始需求留档（I-4.5）：本文件只留原文与元信息，有效需求抽取进 `specs/specs/xiaozhi-service/specify/spec.md`。

## 1. 原始需求原文

用户 2026-11-30 原话：「如果唤起小智，但由于服务器未连接，这时要求小智提示，提示完后10s后自动回到钟表。」

## 2. 澄清与拍板过程

- AI 取证：现有离线分支 `xiaozhi_app.cc:918-928` 已有 `GiveOfflineFeedback(kUnavailable)` + 停留会话态等空闲超时（默认 20s=voice_timeout 30s−表情档 10s）回钟表；但 `PlayPrompt()` 只打日志（`xiaozhi_app.cc:131-143`），真实语音全部依赖服务端下行 TTS，离线不可发声；10s 目前只是表情回退档（`idle_two_stage_gate.h:12-13`）。
- 用户拍板问题 1「提示形式」：选 **B**——本地预置中文语音播报（离线可播，不依赖服务器）。
- 用户拍板问题 2「10s 起算点」：AI 推荐「提示播完后起算」，用户以「按此执行」采纳推荐。
- 用户追加：「你直接用text2ogg是不是就可以生成一段语音了」。实测 `text2ogg` 命令不存在；`edge-tts` 7.2.6 调用微软接口 403，升级到 7.4.1 后可用，已生成中文语音（zh-CN-XiaoxiaoNeural，文案「网络不可用，请稍后再试」，mp3 2.88s）。这是**离线预生成**的构建期素材（一次性工具动作），不是设备运行时依赖；设备运行时零联网、零密钥。
- 用户纠偏（第 2 轮）：「90KB 声音太大了，不是ogg么，怎么是mp3」。澄清：`edge-tts` 输出即 mp3、设备 codec 只吃 PCM 故初稿转成裸 PCM 90KB。用户裁定 **DEC-9 终稿改 Opus 方案**：mp3 转 Opus 16kbps/60ms → 剥 ogg 容器提裸帧（约 4.6KB）→ bin2c 常量数组，复用设备既有 `esp_opus_decoder` 解码；体积 90KB→4.6KB。

## 3. 元信息

- 需求 ID：`20261130_offline-wake-prompt`
- 归属组件：`xiaozhi-service`（单组件内闭环；核心改动在 embedded2 固件 `main/xiaozhi/`，状态机 / AppManager / 钟表零改动）
- 子工程：仅 `xiaozhi-esp32-embedded2`；`xiaozhi-esp32-server` / `xiaozhi-esp32-mobile` 零改动
- 约束：不新增业务数据表、零 DDL、零 vp-config、零第三方运行时依赖
- worktree：复用既有 `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`（分支 `xiaozhi-esp32-xiaozhi-service`，领先 master 6 提交，5 个未提交 ASR 相关文件与本需求无关、不触碰）
