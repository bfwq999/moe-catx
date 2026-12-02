# 交付证据快照 — F-18 全双工语音 barge-in（真机 AEC 落地）

> 需求：`20261114_full-duplex-voice`（F-18 · AC-100~104）。本快照随 ③ IMPLEMENT 阶段 C 归档落盘。
> 实施日期：2026-11-15 · 需求分支：`xiaozhi-esp32-xiaozhi-service` · 提交：`d945f7a`
> 落点工程：`xiaozhi-esp32-embedded2`（固件）。服务端 `xiaozhi-esp32-server` **本次零改动**（复用 master 既有实现）。

## 0. 交付边界（用户 2026-11-15 拍板）

- 路线：**方案 A 原义 —— 完整移植真 AFE**（esp-sr AFE AEC + 播放期本地 VAD 命中即 abort）。
- 已实现部分：**复用，不重复实现** —— 服务端即时 abort（T-19/T-20）、设备侧上行门控（`ShouldSuppressUplink`）据实标注为已完成。
- 本次只补设备侧真正缺口：真 AEC 引擎、codec 参考通道、采集链接入、播放期 VAD→barge-in abort。

## 1. 交付物清单

| 任务 | 内容 | 文件 |
| --- | --- | --- |
| T-21 | 裁剪版 esp-sr AFE 声学前端引擎（**仅 AEC + VAD**）：`AFE_TYPE_FD` + `aec_init`；`input_format="MR"`；内置 WebRTC VAD（`CONFIG_SR_VADN_WEBRTC`）⇒ **无需模型文件 / model 分区**；**不含唤醒词**（唤醒词已由板级 `wake_word` 组件承载，两套并存会重复检出）；`Init/Feed/Reset/Stop` + fetch 任务出帧与 VAD 边沿回调 | 新增 `main/audio/include/afe_audio_engine.h`、`main/audio/afe_audio_engine.cc` |
| T-22 | codec 参考通道：框架 `CodecDevice` 新增 `input_reference()` / `input_channels()` 自报接口（默认 `false`/`1`，其余板零变更）；waveshare 按老项目同款 1.75C 板接法开 ES7210 四路 MIC + `channel_mask` 取 ch0(mic)/ch1(ref) | 改 `components/framework/device/codec.h`、`components/board_waveshare_amoled_175c/include/waveshare_devices.h`、`components/board_waveshare_amoled_175c/waveshare_codec.cc` |
| T-23 | 采集链接入 AFE：交织帧喂 AFE → 消回声后 60ms 单声道帧 → Opus 编码上行；播放期 AFE VAD 起音即发 `abort`（**零新增帧类型**）+ 本地立即停播（不等服务端 `tts stop`）；每轮播报至多打断一次（防 abort 风暴）；上行帧后处理抽为 `ProcessUplinkFrame` 供 AFE / 单声道两条路径共用 | 改 `main/xiaozhi/include/xiaozhi_app.h`、`main/xiaozhi/xiaozhi_app.cc` |
| T-24 | 构建接入：`main` 显式依赖 esp-sr；AFE 源文件与 esp-sr 依赖**按板条件**纳入（qemu 板不编译、不链接） | 改 `main/idf_component.yml`、`main/CMakeLists.txt` |
| T-20 | barge-in 三条件判定纯逻辑（header-only，零 ESP 依赖）：`app::ShouldTriggerBargeIn` —— **生产代码与测试共用同一份判定**；host 单测 7 例 | 新增 `main/xiaozhi/include/barge_in_gate.h`、`test/codec/test_barge_in_abort.cc`；改 `test/codec/CMakeLists.txt` |

### 关键设计取舍（实现期落定，记录在案）

1. **AFE 裁剪而非全量移植**：老项目 `afe_audio_engine.cc`（约 450 行）含 WakeNet/MultiNet/多网分发；本工程唤醒词由 `components/wake_word` 独立承载，移植全量会造成**两套唤醒词并存、重复检出、互相抢帧**。故只保留 AEC + VAD。
2. **VAD 走内置 WebRTC 而非 vadnet 模型**：`CONFIG_SR_VADN_WEBRTC` 是 esp-sr 2.4.7 的 Kconfig 默认项 ⇒ AEC + VAD **零模型依赖**，waveshare 分区表零变更（无 model 分区）。
3. **参考通道用硬件第 2 通道（对齐老项目）**：老项目同款 1.75C 板用 `BoxAudioCodec`（ES8311+ES7210）并传 `AUDIO_INPUT_REFERENCE=true`，其 ES7210 开四路 MIC、`channel_mask` 取 MASK(0)|MASK(1)、AFE `input_format="MR"`。本实现按同一接法落地（**已被老项目真机验证过的接法**）。
4. **barge-in 动作在采集任务上下文执行**：AFE VAD 回调（fetch 任务上下文）**只置原子标志**，实际打断动作（发 abort + 清播放队列）回到采集任务执行，避免跨线程操作 `playback_queue_` 与协议发送，与既有 `playing_` / `playback_mutex_` 纪律一致。
5. **barge-in 判定三条件缺一不可**：`vad_speaking`（消回声后起音）× `playing`（确在播音频）× `!already_triggered`（每轮至多一次，防 abort 风暴）—— 抽为 header-only 纯逻辑，使**生产路径与单测共用同一份判定**，杜绝测试与真实路径漂移。
6. **唤醒词链路零影响**：唤醒词任务本就按立体声降混取**左声道（ch0）**；本实现 ch0 = mic、ch1 = ref ⇒ 唤醒词降混语义**不变**，无需改动。

## 2. 任务 → AC → 证据映射（本次实跑）

| 任务 | 回链 | 证据 |
| --- | --- | --- |
| T-21 AFE 引擎 | AC-100 / AC-101 / AC-103 | `idf.py build`（waveshare）EXIT=0；`build/config/sdkconfig.h`：`CONFIG_AFE_INTERFACE_V1=1`、`CONFIG_SR_VADN_WEBRTC=1`、`CONFIG_MODEL_IN_FLASH=1`；`build/esp-idf/main/CMakeFiles/__idf_main.dir/audio/afe_audio_engine.cc.obj` 编译产物存在；`build/esp-idf/espressif__esp-sr/` 静态库已链接 |
| T-22 参考通道 | AC-100 / AC-103 | waveshare `StartInput`：`fs.channel=4`（参考模式）+ `channel_mask=MASK(0)\|MASK(1)`；ES7210 `mic_selected` 参考模式开四路 MIC；`BOARD_AUDIO_INPUT_REFERENCE` 由**无人引用**转为被 codec 层实引用 |
| T-23 采集链接入 + VAD→abort | AC-100 / AC-101 / AC-104 | waveshare 构建 EXIT=0；静态断言：`AudioInputTask` 内 `XIAOZHI_AEC_CAPABLE` 分支存在、喂 AFE → 取 AFE 输出帧 → `ProcessUplinkFrame`；播放期 VAD 起音 → `AbortSpeaking(AbortReason::kNone)` + 清 `playback_queue_`/`decode_queue_` + `playing_=false` |
| T-24 构建接入 | AC-103 / AC-100 | waveshare `idf.py build` EXIT=0；qemu `idf.py build` EXIT=0（`build_qemu/embedded2.bin` 生成）；qemu 板**不编译** AFE 源文件、**不链接** esp-sr（`MAIN_AFE_SRCS`/`MAIN_AFE_DEP` 按板条件） |
| T-20 host 单测 | AC-101 | `ctest barge_in_abort` PASS（7 例断言：播放期起音⇒打断；未播 / VAD 未起音 / 已触发⇒不打断） |
| T-19/T-20 服务端（**复用**） | AC-102 | `pytest tests/test_full_duplex_abort_it.py tests/test_llm_inflight_resend_it.py` → **4 passed**（conda esp 环境）；服务端**本次零改动** |

## 3. AC 覆盖做差（spec.md F-18 全量 AC-100~AC-104）

| AC | 判定 | 守护用例 / 证据 |
| --- | --- | --- |
| AC-100 真机 AEC 板播放期持续上行 | **覆盖（真机效果待 ⑤）** | 上行门控以 AEC 能力为条件（`ShouldSuppressUplink(..., true)` → AEC 板播放期不抑制）；采集链经 AEC 后持续 OPUS 上行；构建退出码 0；**播放期上行帧计数 > 0 的真机实测属 ⑤ 人工验收** |
| AC-101 真机 barge-in 打断 | **覆盖（真机效果待 ⑤）** | `ctest barge_in_abort` PASS；设备侧 grep：`SendAbortSpeaking` 经 `AbortSpeaking(AbortReason::kNone)` 在播放期 VAD 命中路径调用；服务端 `handleAbortMessage` 管道已由既有 pytest 覆盖（4 passed） |
| AC-102 服务端播放中即时 abort | **覆盖（复用既有实现）** | 既有 `pytest tests/test_full_duplex_abort_it.py` PASS（命中即 abort / 无语音帧不误中断两条断言）；服务端本次零改动 |
| AC-103 范围边界（QEMU / 无 AEC 半双工） | **覆盖** | ① qemu `idf.py build` EXIT=0；② qemu 板 AFE 源文件与 esp-sr **编译期隔离**（`XIAOZHI_AEC_CAPABLE` 不定义 → 全链路走原单声道路径）；③ `bash test/boot/run_boot_test.sh` → **启动链路测试 PASS**（零 abort / 单轮启动 / Booting→运行入口态 / PSRAM / OTA / 数字人就绪 / 渲染首帧等断言全过） |
| AC-104 不回归 | **覆盖** | ① host 全量 22 模块 **20 通过**（既有环境性失败 2 个，见 §4）；② qemu 启动链路回归 PASS；③ 服务端 IT-15/IT-16 4 passed；④ 服务端**本次零改动** ⇒ 全量回归结果与本次改动无关；⑤ 零 lint 错误（IDE 诊断） |

缺口四分类：**missing 0 / partial 0 / contradicts 0 / unrequested 0**；
waived（条件项，见 `integration-test.md` IP-15）：**真机 AEC 回声消除效果**与**播放期打断手感** —— 本机无真机扬声器/麦克风可测回声消除，属运行级条件项，归 ⑤ 用户验收。

## 4. 验证命令与结果（本次实跑）

| # | 命令 | 结果 |
| --- | --- | --- |
| 1 | `XIAOZHI_BOARD=waveshare_amoled_175c idf.py -B build build` | **EXIT=0**，`build/embedded2.bin` 生成（41% 分区空闲） |
| 2 | `XIAOZHI_BOARD=qemu idf.py -B build_qemu build` | **EXIT=0**，`build_qemu/embedded2.bin` 生成 |
| 3 | `./test/run_all_host_tests.sh` | **22 模块 20 通过**；`codec` 模块含新增 `barge_in_abort` PASS |
| 4 | `bash test/boot/run_boot_test.sh` | **启动链路测试 PASS**（QEMU 虚拟板，2 次重试内通过） |
| 5 | `pytest tests/test_full_duplex_abort_it.py tests/test_llm_inflight_resend_it.py`（conda esp） | **4 passed** |
| 6 | `pytest tests/ -q --ignore=tests/test_clock_package_import.py`（conda esp） | **worktree：10 failed / 693 passed / 26 errors**；**master 基线同命令：9 failed / 694 passed / 26 errors**；差集经逐条比对 = **仅 1 条差异**，且为**分支状态断言**非代码缺陷（见 §4.1） |
| 7 | IDE 诊断（`read_lints`，本次全部改动文件） | **0 错误 0 警告** |

### 4.1 服务端全量回归的 1 条差异说明（**非缺陷**）

差集唯一项：`tests/test_tts_stream_it.py::TestAC87ChangeSet::test_ac87_change_set_has_no_device_files`

该断言的实现是**版本控制改动集边界断言**：

```
git diff --name-only master...HEAD -- xiaozhi-esp32-embedded xiaozhi-esp32-embedded2
⇒ 断言输出必须为空（本需求改动集不含设备侧文件）
```

它是 **AC-87（TTS 流式引擎需求）的需求边界断言**，隐含前提为「当前分支的改动集只服务于该需求」。
而 **F-18 恰是设备侧需求**（改动落在 `xiaozhi-esp32-embedded2`），故在分支态下该断言必然失败 ——
**与 F-18 的代码质量无关**（F-18 对服务端零改动，TTS 流式相关用例的其余 8 条失败在两侧完全一致）。

该测试自身 docstring 已写明解法：「**需求分支合并主干后本断言平凡通过**（diff 为空）；
交付闸门证据在分支态核验（`git diff master...HEAD` 无 embedded 文件，快照落 review/）」。

⇒ 处置：按 ③ IMPLEMENT 阶段 C 完成**合并回主干**（§7），合并后该断言即恢复通过；
分支态的改动集证据已固化于本快照（即该 docstring 所指的「快照落 review/」）。

### 既有失败留证（非本次引入）

| 失败项 | 根因 | 留证 |
| --- | --- | --- |
| host `clock` 模块 | `ModuleNotFoundError: No module named 'build_clock_theme'` | **master 基线同命令同样失败**；与本次改动零关联 |
| host `digital_human` / `test_rig_pack` | 断言 `Expected 189424 Was 200265`（主题包 JSON 段长度），依赖外部仓库 `../xiaozhi-esp32-s` 的 fixtures | **worktree 未签出 `xiaozhi-esp32-s`**（master 已签出）；`git diff master..worktree -- main/digital_human test/digital_human` **零差异** ⇒ 代码同、仅构建资源不同；该模块其余 32 例全通过 |
| server `test_clock_package_import.py` | 同 `build_clock_theme` 缺失（收集期 ImportError） | 同 clock 根因；worktree 外部仓库缺失所致 |

> 结论：上述 3 项均为**环境性既有失败**（worktree 未签出 `xiaozhi-esp32-s` 外部仓库），非本次改动引入。

## 5. 过程文档归档的受阻点（须知会）

本 worktree 内**并存另一在途需求 `20261115_xiaozhi-role`（F-19~F-21）的未提交 SPEC 产物**，占用以下共享文件：
`specs/changes/changes.md`、`specs/specs/xiaozhi-service/loop-state.json`、`specify/spec.md`、`specify/design.md`、
`specify/integration-test.md`、`specify/checklists.md`、`specify/data-model.md`、`specify/xiaozhi-esp32-server-api.md`、
`specify/xiaozhi-esp32-mobile-ui.md`。

为**不污染其在途工作**，本次实现**未改写**上述共享文件（`git status` 中它们保持未暂存、未提交）。
本次可安全落盘的归档已写入：

- `specs/specs/xiaozhi-service/tasks/tasks.md`（F-18 分节据实细化，已随 `d945f7a` 提交）
- 本证据快照 `specs/changes/20261114_full-duplex-voice/review/20261115-full-duplex-voice-delivery-evidence.md`

**待回填项**（待 `20261115_xiaozhi-role` 归档完成后，由其维护方或下一次归档批次一并回填）：

1. `changes.md`：F-18 行状态 → 实现完成（待 ⑤ 真机验收）。
2. `loop-state.json`：`currentStep` 归属与 F-18 的 `lastVerify` 记录（当前 `currentStep=SPEC` 属 xiaozhi-role 在途阶段）。
3. `integration-test.md` IP-15 的 IT-15 运行级回填（真机 AEC 消回声与打断效果实测结论，⑤ 阶段回填）。

## 6. ⑤ 人工验收清单（交由用户在真机执行）

1. 烧录 waveshare 1.75C 固件（`build/embedded2.bin`）后，确认启动日志含 `AFE 引擎就绪：通道=2 参考=1（AEC 开）` 与 AFE pipeline 日志含 AEC 节点。
2. 小智播报期间**持续说话**，确认：播报被**立刻打断**（本地静默 + 服务端 `tts stop`），而非播完才响应。
3. 确认**不自激**：播报期间安静不误触发打断（回声未消除则会出现自激误打断）。
4. 确认非播报期的常规对话、唤醒词、数字人呈现不受影响。
5. 确认 QEMU / 无 AEC 板仍为半双工（播放期不上行、不打断）。

## 7. 提交与分支

- 需求分支：`xiaozhi-esp32-xiaozhi-service`（worktree：`/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`）
- 提交：`d945f7a feat(embedded2): F-18 全双工 barge-in 设备侧真 AEC（esp-sr AFE + 参考通道 + 播放期 VAD 打断）`
- 合并状态：提交落在需求分支 worktree 内；合并回主干见 §5 说明（共享 SPEC 文件待他人在途归档完成后一并处理）。

## 8. moE 板补充（2026-11-16，用户授权「补」）

**首次交付只覆盖 waveshare 1.75C；moE（MOE-CAT XD）板经用户 2026-11-16 授权补做。**

### 8.1 moE 与 waveshare 的硬件差异（故不能套用同一接法）

| | waveshare 1.75C | moE（MOE-CAT XD） |
| --- | --- | --- |
| 采集芯片 | ES7210，MIC1 + **参考通道** | ES7210，`MIC1 \| MIC2` 均为**真实麦克风**（原理图 MIC1/MIC2/MIC3 三麦阵列） |
| 参考信号来源 | **硬件第 2 ADC 通道**（ch1 = ref） | **无参考 ADC 通道**（`config.h` 无 `BOARD_AUDIO_INPUT_REFERENCE`） |
| AEC 参考实现 | 交织帧喂 AFE，`aec_init=true` | **软件回环**：`Write` 存播放 PCM 入 ref 环形缓冲，`Read` 取延迟样本作参考 |

### 8.2 交付物（T-25）

| 文件 | 改动 |
| --- | --- |
| `components/board_moe/include/moe_devices.h` | 覆写 `input_reference()`/`input_channels()`（`true`/`2`）；新增 ref 环形缓冲成员与 `kRefRingSamples`/`kRefDelaySamples` 常量；`MoeWakeDevice` 新增 `stereo_buf_` |
| `components/board_moe/moe_codec.cc` | `Write` 存播放 PCM 入 ref 环形缓冲（静音存 0、写指针照常推进保时延对齐）；`Read` 改交织帧输出 `[mic, ref]`（`samples` = 总交织样本数） |
| `components/board_moe/moe_wake.cc` | 交织帧降混取 ch0（mic）喂 WakeNet（与 `waveshare_wake.cc` 同构），参考通道不参与唤醒 |
| `main/CMakeLists.txt` | AEC 分支扩为 `waveshare_amoled_175c\|moe`（`XIAOZHI_AEC_CAPABLE` + AFE 源/esp-sr 依赖） |

### 8.3 跨板 Read 契约统一（消除既有分裂）

moE 原 `Read(dest, samples)` 语义为「**单声道样本数**」（内部读 `samples*2` 立体声后取一路），
而 waveshare 为「**总交织样本数**」（直接读 `samples` 个 int16）。本次统一到交织契约
（`samples` = 总样本数，帧数 = `samples/2`），与 `AudioInputTask` 的 `got / channels` 折算一致。
`moe_wake.cc` 随之从「单声道假设」改为「交织降混」，与 `waveshare_wake.cc` 同构，唤醒词行为不变。

### 8.4 验证（本次实跑）

| # | 命令 | 结果 |
| --- | --- | --- |
| 1 | `XIAOZHI_BOARD=moe idf.py -B build_moe build` | **EXIT=0**，`build_moe/embedded2.bin` 生成；`CONFIG_AFE_INTERFACE_V1=1`、`CONFIG_SR_VADN_WEBRTC=1`；`afe_audio_engine.cc.obj` 编译入固件；`espressif__esp-sr` 库链接；`XIAOZHI_AEC_CAPABLE` 已定义 |
| 2 | `XIAOZHI_BOARD=waveshare_amoled_175c idf.py -B build build` | **EXIT=0**（回归，moE 改动未破坏） |
| 3 | `XIAOZHI_BOARD=qemu idf.py -B build_qemu build` | **EXIT=0**（AC-103 零影响） |
| 4 | `bash test/run_all_host_tests.sh` | **22 模块 21 通过**（`clock` 为既有环境性失败，同 §4） |
| 5 | `bash test/boot/run_boot_test.sh` | **启动链路测试 PASS**（AC-104） |
| 6 | IDE 诊断（4 个改动文件） | **0 错误 0 警告** |

### 8.5 moE 的待调参数

`moe_devices.h` 的 `kRefDelaySamples = 16000 * 80 / 1000`（**80ms** 时延对齐）为经验值 ——
mic 采集的回声对应「过去」写入 DAC 的 PCM，延迟取值取决于 DAC/喇叭播放延迟 + 采集延迟。
真机验收时若发现消回声不彻底，可调整此常量后重建验证。

### 8.6 ⑤ 人工验收补充（moE 板）

烧录 `build_moe/embedded2.bin` 后，按 §6 同样 5 条验收；另注意：

- 启动日志应含 `AFE 引擎就绪：通道=2 参考=1（AEC 开）`；
- 若播报期说话能打断但**安静时偶发自激误打断** ⇒ 参考时延不对，调 `kRefDelaySamples`。

### 8.7 提交

- `15623ce1 feat(embedded2): F-18 moe 板全双工 barge-in（软件参考通道 + AEC）`
