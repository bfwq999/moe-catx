# 跨单元集成测试设计：qemu（QEMU 运行环境 + 交互式控制台 REPL）

> **20261028_specs-rewrite 注记**：自 plan/unittest.md 改写为跨单元集成测试设计（IP-n/IT-n）；旧 TP-n/UT-n 编号保留映射，见下「旧 TP/UT → 新落点映射」表。
> 宪法符合性：沿袭 design.md 门禁结论——**宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**。
> 执行命令、端口纪律、环境限制的单一归宿见 `./quickstart.md`，本份不复述命令。

## 分工与边界

- **单元测试**：一律从 `spec.md` 每条 AC 就地派生（测试名带 AC 号、grep/命令可定位，判据命令唯一落点 `./quickstart.md`）；本份**不登记、不维护单元用例清单**。旧 unittest.md 承接版 U-1/U-2 与 UT-1~UT-10 的「待回填/待细化」字段按 2026-10-28 规范由「从 AC 派生」机制取代（历史版本看 git）。
- **本份与 `20261030_qemu_audio`**：AC-11 声音设备能力单测（QEMU 音频 codec REC/PLAY FIFO 读写、限幅/缩放、不阻塞、不连服务）按上「从 AC 派生」机制就位——`components/board_qemu/test/test_codec.cc`（L1-QEMU 组件级 UT，fork QEMU 真实运行）+ `test/codec/test_codec_pcm.cc`（host 纯逻辑测试，限幅/缩放边界）；本份不立 IT（单元测试不立清单约定）。
- **本份测什么**：跨单元耦合——① board_qemu REPL 扩展通道 ↔ main 应用扩展（say/human）的注册与整行 UTF-8 分发；② QEMU 启动参数基线 ↔ 固件 sdkconfig 的取值一致性；③ 板级语义命令 → framework 事件广播的跨层链路。
- **不测什么**：REPL 单元内部的连接/诊断/开关行为（归 AC-2/AC-3/AC-6 派生单元测试）；业务可用性与会话语义（say 归 xiaozhi-service、human 归 digital-human）；界面观感。
- **谁跑**：静态 grep 断言与构建主闸由 ③ IMPLEMENT/④ CONVERGE 执行；运行级（QEMU REPL 会话、boot L2）依赖空闲 QEMU 实例（AI 侧固定 5590–5599，禁占用户 5555/5557）与可达服务端，环境不满足记 `SKIPPED(env)`/`BLOCKED`，不判 FAIL、不伪造 PASS。
- **子工程分节**：本组件仅涉 xiaozhi-esp32-embedded2 单子工程；跨组件事实归属见 `./spec.md`「组件契约与不变量」。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | board_qemu REPL 扩展通道 ↔ main 应用扩展（XiaozhiRepl/DigitalHumanRepl） | `ReplExtension`/`RegisterReplExtension`/`HandleRawLine`/`MatchReplPrefix` 接口 + 工程根 CMake `MAIN_BOARD_DEP`/`XIAOZHI_BOARD_QEMU_REPL` 链接（`main → board_qemu`，仅 qemu 板） | 已落地（AC-9），静态断言在册 | IT-1 |
| IP-2 | QEMU 启动参数基线（run_qemu_5557.sh / .vscode / run_boot_test.sh）↔ 固件 sdkconfig | `check_qemu_params.sh` 可判定核对：ssi_psram octal/16MB ↔ `CONFIG_SPIRAM_MODE_OCT`、w25q80 0x1000000 ↔ `CONFIG_ESPTOOLPY_FLASHSIZE="16MB"`、OTA_URL 10.0.2.2、`CONFIG_SPIRAM_IGNORE_NOTFOUND` 保底 | run 脚本与 sdkconfig 一致；`.vscode` 漂移＝偏差⑧（差异登记，未对齐） | IT-2 |
| IP-3 | board_qemu 语义命令（ConsoleCommandToEvent）↔ framework 事件总线（EmitInput）及订阅者 | 归一表把 wake/screen/power/skip/ok/prov/abort 映射为 `framework::Board` 语义事件并广播，状态机订阅消费 | 已落地（AC-4/AC-8），round1 运行留档 | IT-3 |
| IP-4 | QEMU 虚拟音频参考通道（QEMU 仓 `esp32s3_qemu_audio.c`）↔ 固件 AEC/AFE barge-in 链路（board_qemu codec + main AFE + xiaozhi app） | CTRL `ref_en`（b3）+ `[mic,ref]` 交织字布局（低16=mic/高16=ref）+ `Read` 交织帧契约（samples=总交织样本数）+ `input_reference()`→`aec_init` 装配 + 播放期 VAD→`SendAbortSpeaking` | 已实现并验证（20261116_qemu-afe ③ 交付：静态断言全命中 + L5/L1-QEMU 单测绿 + 新 QEMU 协商/AFE MR 装配运行级实证；AC-13 ①~③ 音频场景 SKIPPED(env) 留证） | IT-4 |
| IP-5 | QEMU 本地唤醒：`EspWakeWord`（wake_word 组件 + esp-sr WakeNet + assets 模型）↔ `QemuCodecDevice::Read()` 采集（F-8 REC FIFO）↔ 板级 `EmitWakeWord` → wake/xiaozhi-service 收敛入口；〔20261118_wakenet-switch：MultiNet 称呼命令词检测移除，单检测器形态；新增 `SetWakeWordModel` 热装载链（承 wake F-7/IP-7，AC-24）〕 | 模型根 `/assets/wake_word`（esp-sr MODEL_IN_SDCARD 目录模式单例扫描；deinit→重扫承载热装载）+ 16kHz 单声道 PCM（ref_en 交织取 ch0 降混）+ `Feed` chunksize + `OnWakeWordDetected`→`EmitWakeWord` 词值透传（检测器词值随装载模型变化） | IT-5 已交付（20261117_qemu-wake）；IT-6 改写为热装载降级档（20261118_wakenet-switch 待实现） | IT-5、IT-6 |

### IP-1 应用 REPL 命令扩展通道（main 应用扩展 ↔ board_qemu REPL）｜P1｜静态断言 + 运行级冒烟
- 链路：应用初始化实现 `board_qemu::ReplExtension` 并 `RegisterReplExtension` 注册 → REPL 启动统一挂载并入 `help` → REPL 循环把整行原始 UTF-8 先交各扩展 `HandleRawLine`（say/human 中文原样），未被消费再回落 `esp_console_run`（诊断/语义命令）。
- 真实依赖：`main/xiaozhi/xiaozhi_repl.cc`、`main/digital_human/digital_human_repl.cc` 为真实产品代码；运行级须真实 QEMU 实例（REPL 口）。
- 断言（IT-1）：静态——扩展接口/注册表/分发循环符号 grep 命中（`./quickstart.md` §3 AC-9 组）；板级无 `main/` 反向依赖扫描为空（AC-5，本 IP 静态前提）。运行级——REPL 会话 `say 你好世界` 非 unknown、回显含中文、串口日志 `listen` detect text 为 UTF-8 中文、未就绪有失败提示（AC-7，历史 round1 PASS / round3 BLOCKED 留档，见「本期不做」表）；boot L2 REPL 冒烟 `human on/sad/off` 经本通道端到端覆盖（主体断言归 xiaozhi-service/digital-human，PARTIAL 留档，不重跑）。
- 为什么单元测试抓不到：注册、前缀解析、分发循环各自可静态检查，但「应用命令经板级通道端到端到达应用回调、UTF-8 中文整行不丢失」只有把 main 与 board_qemu 真链接起来运行才知道（REPL 依赖 UART/esp_console，不可 host 编译）。

### IP-2 QEMU 启动参数基线 ↔ 固件 sdkconfig（环境 ↔ 固件）｜P1｜check_qemu_params.sh
- 链路：`run_qemu_5557.sh`/`.vscode/settings.json` 的 QEMU 参数 ↔ 固件 sdkconfig 配置取值 ↔ `build/` 镜像布局。
- 真实依赖：真实脚本与真实 sdkconfig（无替身）；镜像由 `gen_qemu_flash.sh` 生成。
- 断言（IT-2）：`bash test/boot/check_qemu_params.sh` 逐项 PASS（PSRAM octal/size ↔ `ssi_psram`、flash 16MB ↔ `w25q80`、OTA_URL slirp 10.0.2.2、`CONFIG_SPIRAM_IGNORE_NOTFOUND` 保底）；`.vscode`↔run 漂移按「差异登记」判定（flash 32MB vs 16MB、单 vs 双 serial → 偏差⑧），不判脚本 PASS。
- 为什么单元测试抓不到：脚本参数与固件配置分属环境/固件两个单元，任一侧单独看都「自洽」；只有交叉核对才暴露尺寸/模式/地址不一致（QEMU-ISSUE-7/8/9 即此断言捕获的实录）。

### IP-3 板级语义命令 → framework 事件广播（board_qemu ↔ framework/应用订阅者）｜P1｜REPL 会话 + 串口日志观测
- 链路：REPL 输入 wake/screen/power/skip/ok/prov/abort → `CmdInput → QemuBoard::OnConsoleCommand → ConsoleCommandToEvent → framework::Board::EmitInput` 归一广播 → 状态机订阅者消费。
- 真实依赖：真实 framework 事件总线与真实状态机（不可 host 编译）；未知命令返 `unknown input command: <cmd>`。
- 断言（IT-3）：`wake` 后串口日志出现语义事件投递/消费证据（板级日志 + 上层状态变化）；`abort` 归一为退出会话/回退钟表事件（AC-8）；未知命令可辨识失败、非静默（AC-4）。round1 QEMU 实测 PASS 留档（2026-09-22），复验依赖空闲实例。
- 为什么单元测试抓不到：归一表映射可静态检查，但「事件真的被投递且有订阅者消费」跨了板级与 framework 两个单元，只有运行时日志能证明。

### IP-4 QEMU AEC 参考通道 ↔ 固件 AEC/AFE barge-in 链路（QEMU 仓 ↔ board_qemu codec + main AFE）｜P1｜静态断言 + QEMU 运行级实测
- 链路：QEMU 音频设备按 CTRL `ref_en`（b3）把 play PCM 旁路为参考、与 mic 配对交织 `[mic, ref]` 写 rec ring（字布局低16=mic/高16=ref）→ 固件 `QemuCodecDevice::Read` 按交织帧契约读出（`samples`=总交织样本数、帧数=`samples/2`）→ `input_reference()=true`/`input_channels()=2` 使 `afe_config->aec_init=true` → `afe_audio_engine`（`AFE_TYPE_FD`+WebRTC VAD）消回声 → 播放期持续上行 + 用户起音（非回声）经 `barge_in_gate` → `SendAbortSpeaking` 发 abort（服务端 `tts stop` 归 xiaozhi-service 断言）。
- 真实依赖：patched QEMU（含参考通道实现，QEMU 仓 `hw/xtensa/esp32s3_qemu_audio.c`）+ 真实固件（`BOARD=qemu`、`XIAOZHI_AEC_CAPABLE`）+ 宿主声卡采集（`-audio pa`/pipe）；不可 host 编译（QEMU MMIO + esp-sr）。
- 断言（IT-4）：
  - 静态——QEMU 侧参考旁路/交织/ref_en 符号 grep 命中（`esp32s3_qemu_audio.c/.h`）；固件侧 `Read` 交织输出、`input_reference`/`input_channels` 覆写、能力探测退化分支 grep 命中（`qemu_codec.cc`）；`main/CMakeLists.txt` AEC 分支含 qemu 板（AC-12/AC-14）。
  - 运行级（AC-13）——QEMU 实跑（AI 侧 5590–5599，禁 5555/5557）：① TTS 播放期间上行帧计数 > 0（播放期不抑制）；② 播放中宿主 mic 注入人声 → 串口日志出现 VAD 起音 + `SendAbortSpeaking`/abort 上行（barge-in 生效）；③ 纯播放（无注入人声）持续 N 秒**不得**出现 abort（消回声有效、非回声自激——**负例断言，防 AEC 空转假绿**）；④ 旧 QEMU（无 ref_en）下退化半双工、上行静默（AC-14）。
  - 不回归（AC-15）——AC-11 派生用例复跑全绿（`components/board_qemu/test/test_codec.cc` + `test/codec/test_codec_pcm.cc`）。
- 为什么单元测试抓不到：参考旁路与交织读取跨 QEMU/固件两单元，各侧单独看都自洽；「消回声真的消了」（回声不触发 VAD）与「人声真的能触发」只有真实音频链路（宿主声卡回放+采集）双场景（正例+负例）才能证明——负例断言缺位即 AEC 空转也会假绿（同 20261113_asr-eot 假绿回流教训口径）。
- 测试类回填（③ 交付）：静态面——quickstart §8 grep 组（AC-12/14 全命中，2026-11-16 实测）；L5 宿主侧——QEMU 仓 `tests/unit/esp32s3-audio-ref.c`（meson test `esp32s3-audio-ref`，6 用例：字布局/FIFO 顺序/补零/逐出最旧/奇字节/复位，全绿）；L1-QEMU——`components/board_qemu/test/test_codec.cc` 的 `AC_12_codec_reference_negotiated_interleaved` / `AC_12_codec_reference_capability_persists`（新 QEMU 二进制下 14 Tests 0 Failures 0 Ignored）；不回归（AC-15）——AC_11 三用例复跑 + host `test/codec`（ctest）+ `test/xiaozhi`（barge_in/aec_uplink_gate）全绿；运行级——新 QEMU+新固件 boot 实测（AI 侧 5598）：`qemu-codec: QEMU 音频设备就绪 @0x6000F000 (16kHz/16bit/mono+AEC参考(交织))` + `afe.engine: AFE 就绪：format=MR 通道=2 参考=1` + `AFE Pipeline: |AEC(FD_LOW_COST, NLP_VERY_AGGRESSIVE)| -> |VAD(WebRTC)|`（AC-12 协商/AC-14 探测正例实证）；①~③ 音频场景与 ④ 旧 QEMU 二进制不可得 → SKIPPED(env)。

### IP-5 QEMU 本地唤醒检测链（wake_word 检测器 ↔ codec 采集 ↔ wake 事件出口）｜P1｜静态断言 + QEMU 运行级注入【真实链路档】
- 链路：板级 Init `EspWakeWord::Initialize("/assets/wake_word")` 加载模型 → `StartDetection` 打开 codec 输入 + 起采集任务 → 循环 `QemuCodecDevice::Read()` 读 REC FIFO → ref_en 交织取 ch0 降混 / mono 直取 → `detector_.Feed(mono, frames)` → 命中 `OnWakeWordDetected` → `EmitWakeWord(word)` → （wake/xiaozhi-service 既有收敛入口，零改动）。
- 真实依赖：真实 patched QEMU（MMIO 音频设备 + 宿主麦克风注入含唤醒词音频）、真实 assets 分区模型（`main/assets/wake_word`，由 `gen_qemu_flash.sh` 烤入镜像）、真实 esp-sr WakeNet（不可 host 编译）；不可用时 `SKIPPED(env)` 不伪造 PASS。
- 断言（IT-5）：静态——`qemu_wake.cc` 的 `Initialize`/`IsAvailable` 返回检测器状态（非恒假）、`StartInput`/采集任务 `Launch`/`Feed`/`OnWakeWordDetected`→`EmitWakeWord` 符号 grep 命中；`board_qemu/CMakeLists.txt` `REQUIRES` 含 `wake_word`（AC-16/17/20）；**负例静态**——无模型/非 patched 分支保留降级、不无条件产事件。运行级（AC-18）——① 宿主注入含唤醒词音频后日志出现 `检测到唤醒词` + 板级唤醒事件产出（正例）；② 静音/非唤醒词音频持续输入 N 秒不得产事件（负例，防虚假唤醒）；③ 模型加载就绪日志锚点、无 `wake model not found`。不回归（AC-19/20）——无模型/非 patched QEMU 两分支不崩不产事件、`main/`/framework 唤醒链路零 diff。
- 为什么单元测试抓不到：模型加载（assets 分区）、codec REC FIFO 采集（QEMU MMIO）、唤醒词命中（esp-sr 真推理）、事件出口（板级→应用收敛入口）跨四个单元，各侧单测全绿无法证明「宿主真说出唤醒词→板级真产事件」端到端成立；负例（静音不误触）只有真实音频链路能证伪假绿。
- 装配同构声明：本 IT 为【真实链路档】——必须起真实 patched QEMU + 真实固件镜像（含 assets 模型）+ 宿主 mic 注入，不得用 mock 检测器 / 桩 `EmitWakeWord` / 内存假 PCM 替代；断言跨「宿主音频→QEMU 设备→固件采集→检测器→事件」真实装配链，任一环桩掉即退化为装配链档、不得据此判生产已验证。
- 测试类回填（③ 已落地，2026-11-18）：host——`test/qemu_wake/test_wake_downmix.cc`（`AC_17_downmix_interleaved_ch0`/`boundary_values`/`odd_samples_truncates`/`zero_samples`，ctest 全绿）；L1-QEMU——`components/board_qemu/test/test_wake.cc` 的 `AC_16_wake_model_ready` + `AC_16_wake_unavailable_degradation_branches`（UT 18/18 绿，锚点「本地语音唤醒已就绪」实测）；静态面——`./quickstart.md` §10 AC-16/17/19/20 grep 组全命中；运行级正/负例（AC-18）见「本期不做」表 SKIPPED(env)。

### IP-5 唤醒词热装载与降级链（`SetWakeWordModel` ↔ `EspWakeWord::SetModel` ↔ 检测语义不回归）｜P1｜静态断言 + L1-QEMU UT【真实链路档】｜ [→ 20261118_wakenet-switch]
- 链路：应用下发所选模型名（OTA 三键 / WS 帧，契约真源 xiaozhi-service IP-18）→ 应用侧 `WakeModelUpdate`（名称门控 → 本地在位判定 → 缺失下载 manifest+sha256 落盘）→ 板级 `SetWakeWordModel(model)` → `EspWakeWord::SetModel`（互斥锁内销毁句柄 → `esp_srmodel_deinit` → 重扫 `/assets/wake_word` → 按名装载）→ 检测开关/命中事件出口语义零变更；缺失/非法 ⇒ `ESP_ERR_NOT_FOUND`/拒绝，保持默认词装载不崩（本板 assets 仅默认词 ⇒ qemu UT 全部降级分支可实证）。
- 真实依赖：真实 patched QEMU + 真实 assets 分区（默认词目录树）+ 真实 esp-sr 装载（不可 host 编译）；detect 计算步运行级仍受 F-CHA-06 仿真边界关断（本 IT 只验装载/降级，不验 detect 命中）；真机在线热更端到端归 ⑤。
- 断言（IT-6 改写）：静态——`SetWakeWordModel` override + `SetModel` 链符号 grep 命中、`EspMultiNet`/`SetWakeCommand`/`mn6_cn` 全仓零命中（AC-24/wake AC-33）；UT——① 默认词装载就绪锚点（`Wake word(wn9l_nihaoxiaozhi_tts3), freq: ...`，AC-30）② 默认词重装载成功（AC-31）③ 缺失模型 `ESP_ERR_NOT_FOUND` + `IsAvailable()` 保持真 + 不崩（AC-24/wake AC-32 降级分支）④ 非法名拒绝（AC-32）⑤ 采集任务在切换后存活继续喂入（不回归，AC-19/20）；三板 `idf.py build` EXIT=0（AC-24）。
- 为什么单元测试抓不到：单例重扫与句柄换代的时序合流跨「管理器→板级→esp-sr」三单元，且降级分支是缺模型组合性质
- 装配同构声明：本 IT 为【真实链路档】——UT 走真实板级 WakeDevice 装配与真实 assets 目录装载，不得桩 `SetModel`/内存假模型替代；detect 命中判据不在本 IT 范围（F-CHA-06）
- 测试类回填：L1-QEMU `components/board_qemu/test/test_wake.cc` 改写已实落（2026-11-19，③ IMPLEMENT）：`AC_30_default_model_ready` / `AC_16_wake_unavailable_degradation_branches` / `AC_31_reload_default_model`（真实 esp-sr deinit→重扫→create 全链实证，串口锚点「Wake word(wn9l_nihaoxiaozhi_tts3)」重装载）/ `AC_32_missing_model_falls_back_to_default`（ESP_ERR_NOT_FOUND + 回退默认词保持可用不崩）/ `AC_32_invalid_name_rejected`——`run_wake_ut.sh` 退出 0（「== 本地唤醒 UT PASS ==」）；静态组 `./quickstart.md` §10 已改写（AC-24/wake AC-30~33 grep 组）；三板 `idf.py build` EXIT=0。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
| --- | --- | --- |
| AC-7 `say` 中文运行绿复验（TP-6/UT-6） | round3 修复后 BUILD PASS，运行绿 BLOCKED（AI 侧 QEMU 连续 4 次 signal 11 / guest 卡 Loaded app，WSL 宿主劣化非固件问题） | 空闲 QEMU（5590–5599）+ 可达服务端可用时按 `./quickstart.md` §5/§2 复跑；环境不满足记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS |
| boot L2 十二项启动断言重跑 | 主体归属 xiaozhi-service/digital-human 组件（其 AC-44 PARTIAL 留档），本组件仅登记「REPL 通道为 L2 运行载体」，不重复判定 | 由归属组件收敛轮补跑；本组件随其结果联动登记 |
| AC-6 置 `n` 侧对照构建 | 历史未做（tasks V2 未闭环），纯构建面 | 时间允许时补一次 `BOARD_QEMU_CONSOLE_REPL=n` 构建退出 0 即可 |
| `.vscode/settings.json` 对齐 run 脚本（偏差⑧/V4） | IDE 配置不受版本控制、非规格资产 | 人工对齐 flash 16MB + 双 serial 后重跑 IT-2 漂移核对归零 |
| F-9/IT-4 AC-13 ①~③ 音频场景与 ④ 旧 QEMU 退化对照（静态/协商/单测面已交付，见 IP-4 回填） | ①~③ 需宿主声卡真实回放/采集注入 + 可达服务端（TTS 播报正例/纯播放负例）；④ 需旧 QEMU 二进制对照（重建后原二进制不可得） | ⑤ 验收/后续收敛轮在具备宿主音频注入与旧 QEMU 对照物时补跑 `./quickstart.md` §8 运行级命令；环境不满足记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS |
| F-10/IT-5 AC-18 正例（宿主 mic 注入唤醒词）+ AC-16/17 运行级锚点 | 需 patched QEMU + 宿主声卡采集注入含唤醒词音频 + assets 模型就绪；静态面（AC-16/17/19/20）可先判 | 具备宿主音频注入环境时补跑 IT-5 运行级正/负例；环境不满足记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS |
| IT-6 下载装载运行级（真机在线热更端到端） | 真机 + 在线服务端联调（AI 侧以 qemu UT 降级分支 + host UT 纯函数 + 静态面承载）；下载链路真机验证归 ⑤ | ⑤ 用户验收轮真机执行 bind 选词 → 下发 → 下载装载 → 喊新词命中；不满足记 `SKIPPED(env)` |
| F-10/IT-5 AC-18 detect 计算步运行级（含 AC-17「检测开启后」采集锚点） | esp-sr 2.4.7 wakenet9l detect（dl_tie728 SIMD）在 fork qemu 确定性 IllegalInstruction（F-CHA-06，同 PC 0x420b2e82；栈 8192 排除溢出、ee.* 覆盖排除 ISA 全缺）——qemu 板 StartDetection 已按仿真边界关断；采集链成立以崩溃回溯（RunCapture→Feed→model_detect 全链到达）留证 | 真机验收轮在 moe/waveshare 真机执行 detect 正/负例；或 qemu 底座工程补齐 esp-sr 指令仿真（I-8.5 跨仓回流）后 qemu 补跑 |
| F-10/IT-6 AC-22 正例（宿主 mic 注入称呼命令词）+ AC-21 装载锚点 | 同 IT-5 环境前提 + 称呼拼音下行通路（既有 AC-130 缝）；静态面（AC-21/23 资产与降级分支）可先判 | 具备宿主音频注入环境时补跑 IT-6 运行级正/负例（与 IT-5 同会话）；环境不满足记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS；detect 计算步 qemu 仿真边界同 IT-5 行（F-CHA-06）——真机验收轮执行 |
| F-10/IT-5 镜像级「缺模型」对照分支（无 assets 镜像起 QEMU 观察降级路径） | esp-sr MODEL_IN_SDCARD 目录模式下 `esp_srmodel_init` 全局单例缓存——同镜像内无法用伪路径二次扫描构造缺模型场景（UT `AC_16_wake_unavailable_degradation_branches` 已锁降级分支矩阵为机器判据） | 构造剔除 `wake_word/` 目录的对照镜像（gen_qemu_flash 变体）后补跑降级路径运行级观察；当前以降级分支 UT + 静态 grep 互证承载 |

### 旧 TP/UT → 新落点映射

| 旧 TP | 旧 UT | 新落点 |
| --- | --- | --- |
| TP-1（spec 就位 + 知识库 + 端口纪律） | UT-1 | 由 AC-1 派生单元测试承载（知识库五小节/端口纪律豁免扫描，判据见 `./quickstart.md` §0/§3/§4/§7）；端口纪律为本份所有运行级 IP 的前置纪律 |
| TP-2（REPL 可连可交互） | UT-2 | 由 AC-2 派生单元测试承载（REPL 冒烟，`./quickstart.md` §5）；跨单元分发面归 IP-1/IT-1 |
| TP-3（诊断命令） | UT-3 | 由 AC-3 派生单元测试承载（REPL 会话实测，同 AC-2 会话） |
| TP-4（语义命令归一） | UT-4 | 由 AC-4 派生承载 + IP-3/IT-3（跨层事件广播） |
| TP-5（abort 语义） | UT-5 | 由 AC-8 派生承载 + IP-3/IT-3 |
| TP-6（say 中文上行） | UT-6 | 由 AC-7 派生承载 + IP-1/IT-1 运行级断言（当前 BLOCKED 留档，见「本期不做」表） |
| TP-7（扩展通道静态断言） | UT-7 | 由 AC-9 派生静态断言承载＝IP-1 静态面（`./quickstart.md` §3 AC-9 组） |
| TP-10（构建主闸） | UT-8 | 由 AC-2/5/6/7/9 派生构建回归闸承载（`./quickstart.md` §1）；`main → board_qemu` 链接面为 IP-1 静态前提 |
| TP-8（归属与开关静态断言） | UT-9 | 由 AC-5/AC-6 派生静态断言承载（`./quickstart.md` §3）；AC-5 为 IP-1 的依赖方向前提 |
| TP-9（参数基线三方一致性） | UT-10 | 由 AC-10/AC-1 派生承载＝IP-2/IT-2（`check_qemu_params.sh`，`./quickstart.md` §4） |

> 旧 UT 用例清单不复制（单元测试从 AC 就地派生、以代码为准）；旧 unittest.md 各 UT「期望·断言点」中的跨单元断言要点已逐条吸收进对应 IP 小节，信息未丢失；旧「覆盖角度/覆盖对账/豁免」节按 2026-10-28 规范不再维护（历史看 git），豁免项为无，原补充维度两条（.vscode↔run 漂移差异登记、boot L2 载体登记）已并入 IP-2 断言与「本期不做」表。旧文件「派生来源」注记（原 spec/testpoints.md 已废止，TP 原号语义来自该清单）为历史表述，此处留痕。
- TC-CHA-06（20261118_wakenet-switch/SPEC 增量日志 · 需求改写回流）状态 `done` · 方向 需求→设计 · 变更项：IP-5 矩阵行改写（MultiNet 检测移除、单检测器 + 热装载链）；IT-6 整体改写为「唤醒词热装载与降级链」（原 MultiNet 称呼命令词 IT 废止）；本期不做表新增真机在线热更条件项 · 原因：F-CHA-07（用户两轮指令） · 关联 AC-24、wake AC-30~33 · batchId `20261118_wakenet-switch-01` · 对端：`specs/specs/wake/` integration-test IP-7（TC-CHA 同需求）、`xiaozhi-service` IP-18（TC-CHA-06）。
