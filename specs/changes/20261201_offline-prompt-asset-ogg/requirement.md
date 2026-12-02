# requirement.md — 20261201_offline-prompt-asset-ogg

> 原始需求留档（I-4.5）：本文件只留原文与元信息，有效需求抽取进 `specs/specs/xiaozhi-service/specify/spec.md`。

## 1. 原始需求原文

用户 2026-12-01 原话（按轮次）：

1. 「网络不可用的声音你放到哪个资源目录下去了，现在这个声音有点卡，并不清晰」
2. 「是有拖音的那种卡」
3. 「你将它放到assets，作为一个ogg文件行不行？」
4. 对方案呈报回复「1」（选方案 1：先出 SPEC 回流方案 + 完整落地清单，确认后再动代码）。

## 2. 澄清与拍板过程

- AI 取证：现离线提示音「网络不可用，请稍后再试」为构建期 `edge-tts` 生成 mp3 → ffmpeg 转 Opus 16kbps/60ms → 剥 Ogg 提裸帧 → bin2c 固化为 `main/xiaozhi/network_unavailable_prompt.cc` 常量数组（49 帧/4541B），运行时 `esp_opus_decoder` 逐帧解码、`codec_->Write` 连续投放。上一需求（20261130）已修过一次「60ms pacing 致断续卡顿」。
- 用户反馈「拖音、不清晰」：AI 实测帧 TOC 全部 `cfg=11`（SILK WB 60ms）、cc=0 单帧，帧长与解码器配置一致，排除帧长错位；AI 首轮误判 cfg=11 为 20ms，已于本轮纠正。定位可疑因：16kbps 低码率时域伪影 + 尾部 7 个 21B DTX 帧（约 420ms）可能被 PLC 填充拖尾 + 构建期脚本未处理 `OpusHead.pre_skip`。
- 用户拍板：把提示音从内嵌 C 数组改为 `main/assets/` 下的 `.ogg` 文件，运行时从 `/assets` 读取播放（方案 1）。
- AI 调研（very thorough）：可行——assets 分区 8MiB、已用约 3MiB，`Storage::file().Open(path,"rb")` + `Read` 现成（`sleep_dial.cc:101` 范例），`esp_audio_codec` 自带 OGG simple decoder 且三块板 `sdkconfig` 均已开 `CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT=y`。最大坑：播报任务在 PSRAM 栈，直接读 flash 会触发 `esp_task_stack_is_sane_cache_disabled()` 断言复位，须在片内栈上下文预读整段 ogg（<8KB）到内存再交播报任务解码。
- 待裁定项（本轮 SPEC 落盘后呈报）：CHK-18（ogg 读取/解码失败时是否沿用 F-28 降级支）、DEC-11（Ogg 解码路径选型：组件自带 simple decoder vs 自写 lacing 解析）、DEC-12（片内栈预读位置：事件任务预读 vs 播报任务改片内栈）。

## 3. 元信息

- 需求 ID：`20261201_offline-prompt-asset-ogg`
- 归属组件：`xiaozhi-service`（单组件内闭环；核心改动在 embedded2 固件 `main/xiaozhi/` 与 `main/assets/`）
- 子工程：仅 `xiaozhi-esp32-embedded2`（固件）；`xiaozhi-esp32-server` / `xiaozhi-esp32-mobile` 零改动
- 约束：不新增业务数据表、零 DDL、零 vp-config、零第三方运行时依赖（复用组件自带的 `esp_audio_codec`）；运行时零联网
- worktree：复用 `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`（分支 `xiaozhi-esp32-xiaozhi-service`），分支内 spec 与主干一致、状态干净
