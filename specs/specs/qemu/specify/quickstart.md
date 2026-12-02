# quickstart.md — qemu 端到端验证指南（现状）

> **测试追溯指针**：单元测试自 `spec.md` 各 AC 就地派生（本文件即其判据命令唯一落点）；跨单元集成测试设计见 `./integration-test.md`，旧 `UT-n`/`TP-n` 编号全部保留映射，对照见该文件「旧 TP/UT → 新落点映射」表。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（integration-test.md 只留指针，不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。
>
> **迁移轮纪律（2026-10-20）**：本轮为结构迁移 + 实现对齐，**不执行 `idf.py build`、不启动 QEMU**；下列运行类命令为环境就绪后的常规验证指引与历史结论留档，本轮不重跑、不虚构新结果。

## 0. 端口纪律（REQ-8 / AC-1，贯穿所有运行命令）

- 用户侧固定：`5555`（monitor/UART0）、`5557`（REPL/UART1）——**AI 自启实例严禁占用**。
- AI 自启验证一律用 `5590–5599` 段（boot L2 现用 `5597` 作 UART1 REPL、UART0 走 `-serial file:`）。

## 1. 构建主闸（AC-2 / AC-5 / AC-6 / AC-7 / AC-9 / UT-8）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0（默认 build/，不另建目录）
```

## 2. 启动 QEMU（运行验证前置，AI 侧端口）

```bash
# 用户/AI 日常：先 ./gen_qemu_flash.sh（首次或改码/分区表后）→ ./run_qemu_5557.sh（带 --flash-file 复用镜像）
# AI 自启验证实例（禁占 5555/5557，改 5590–5599）示例：
qemu-system-xtensa ... -m 16M -machine esp32s3 \
  -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16 \
  -global driver=w25q80,property=size,value=0x1000000 -audio none -display none \
  -serial tcp::5595,server,wait=off -serial tcp::5596,server,wait=off   # UART0=5595 / UART1(REPL)=5596
nc 127.0.0.1 5596     # 连 REPL，出现提示符 qemu>
```

- 无 X11/PA 的远程环境：去掉 `--graphics`、改 `-audio none`（ISSUE-4）；远程看 UI 改 `-display vnc=127.0.0.1:1`（避开 5901 用户端口）。

## 3. 结构断言组（静态扫描类 AC 判据命令；符号真源见 xiaozhi-esp32-embedded2-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2
# AC-5（UT-9，归属/方向）：板级不反向依赖 main
grep -rnE '#include\s+"(application|app_events|main/|\.\./main)' components/board_qemu --include=*.cc --include=*.h   # 须为空
grep -nE 'StartConsoleRepl|DispatchConsoleCommand|ConsoleCommandToEvent' components/board_qemu/qemu_board.cc
# AC-6（UT-9，开关）：Kconfig 符号 + 条件编译 + CMake 纳入
grep -nE 'BOARD_QEMU_CONSOLE_REPL' components/board_qemu/Kconfig
grep -nE '#ifdef CONFIG_BOARD_QEMU_CONSOLE_REPL|#else|ESP_ERR_NOT_SUPPORTED' components/board_qemu/qemu_console_repl.cc
grep -nE 'qemu_console_repl.cc|console' components/board_qemu/CMakeLists.txt
# AC-4 / AC-8（TP-4/5，语义命令归一含 abort）：
grep -nE '"wake"|"screen"|"power"|"skip"|"ok"|"prov"|"abort"|kUserAbort' components/board_qemu/qemu_board.cc
# AC-9（UT-7，应用扩展通道）：注册表 + UTF-8 前缀 + 整行分发
grep -nE 'ReplExtension|RegisterReplExtension|HandleRawLine|MatchReplPrefix|SetReplOutputSink' components/board_qemu/include/qemu_console_repl.h
grep -nE 'ReplExtensionCount|HandleRawLine\(line\)|esp_console_run' components/board_qemu/qemu_console_repl.cc
# AC-7（say 中文 UTF-8 输入路径，静态面）：自写读行绕开 linenoise 过滤
grep -nE 'ReadLine|BackspaceUtf8|UTF-8 字节原样|linenoiseHistoryAdd' components/board_qemu/qemu_console_repl.cc
grep -nE 'MatchReplPrefix|SendUserText|usage: say' main/xiaozhi/xiaozhi_repl.cc
# 交叉一致性（OTA_URL slirp 口径，与 ota 组件对齐；不改 ota）：
grep -nE '^CONFIG_OTA_URL="http://10\.0\.2\.2' sdkconfig
```

- 判定口径：断言以 grep 命中计数与「须为空」扫描为准；控制流类（分发顺序、早退、不抢 UART）以代码审查双锚，不接受人工目视关键词。

## 4. 参数基线一致性自检（AC-1 / AC-10 / UT-10）

```bash
cd xiaozhi-esp32-embedded2
bash test/boot/check_qemu_params.sh          # PSRAM octal/size ↔ ssi_psram、flash 16MB ↔ w25q80、OTA_URL 10.0.2.2、SPIRAM_IGNORE_NOTFOUND 保底
# 漂移核对（人工，登记偏差⑧，非脚本判 PASS）：
grep -oE 'w25q80,property=size,value=0x[0-9a-f]+' run_qemu_5557.sh .vscode/settings.json   # run=0x1000000 vs .vscode=0x2000000 → 不一致
grep -oE '\-serial tcp::[0-9]+' run_qemu_5557.sh .vscode/settings.json                       # run 双 serial vs .vscode 单 serial → 不一致
```

## 5. 启动链路 L2 + REPL 冒烟（AC-2 / AC-7 / AC-9，运行留档，本组件仅登记通道）

```bash
cd xiaozhi-esp32-embedded2
bash test/boot/run_boot_test.sh [重试次数=5]   # UART0 落 file、REPL 走 TCP 5597（5590–5599 段）；含 REPL 冒烟 human on/sad/off
```
- 十二项启动断言主体（PSRAM 16MB 识别、单轮启动零 abort、主题加载、数字人就绪、OTA 10.0.2.2 口径等）**归属 xiaozhi-service / digital-human 组件**（其 AC-44 记 PARTIAL）；本组件仅认「REPL 冒烟经本通道端到端覆盖」。
- `say` 中文上行运行判据（AC-7 / UT-6）：REPL `say 你好世界` 非 unknown、回显含中文、串口日志 `listen` detect `text` 为 UTF-8 中文；未就绪有失败提示。**历史：round1 PASS；round3（2026-09-26）修复 linenoise 后 BUILD PASS、运行绿 BLOCKED（宿主 signal 11）——迁移轮不重跑、不伪造 PASS。**

## 6. 宿主机测试

当前**无** host 用例（REPL 依赖 UART/esp_console/linenoise 不可独立编译）。UTF-8 前缀解析（`MatchReplPrefix`）与命令映射（digital-human `human_command_map`）的纯逻辑单测归 digital-human 组件（`test/digital_human/`），非本组件。

## 7. 自检脚本（AC-1 C1/C3/C4；含迁移路径告警）

```bash
cd xiaozhi-esp32-embedded2/..    # 仓库根
python3 specs/specs/qemu/artifacts/verify_qemu_spec.py
```
- **迁移告警（偏差⑦）**：脚本内置路径 `ROOT/specs/qemu/` 与 C1 判据（四文件 + README `specs/qemu/`）仍锚**旧四文件布局**；迁至五件套（design.md→plan/）后 C1/C3 会失配。本轮**不重跑、不改脚本**（不动代码/不跑构建约束），作 artifact 留档；脚本重锚列未闭环 V1。历史 PASS（2026-09）照旧留档。

## 8. F-9 AEC 参考通道判据（AC-12~15 · 20261116_qemu-afe；③ 已交付，2026-11-16 执行留证）

```bash
# AC-12（双侧静态）：QEMU 侧参考旁路/交织/ref_en（QEMU 仓）
grep -n "ref_en\|ref_hist\|QEMU_AUDIO_REF" /home/leiyf/esp/qemu/hw/xtensa/esp32s3_qemu_audio.c /home/leiyf/esp/qemu/include/hw/xtensa/esp32s3_qemu_audio.h
# AC-12（固件侧）：交织帧输出 + input_reference/input_channels 覆写
grep -n "input_reference\|input_channels\|ref_capable" xiaozhi-esp32-embedded2/components/board_qemu/qemu_codec.cc
# AC-12/14（装配与退化）：XIAOZHI_AEC_CAPABLE 扩 qemu 板 + 能力探测退化分支
grep -n "XIAOZHI_AEC_CAPABLE\|afe_audio_engine" xiaozhi-esp32-embedded2/main/CMakeLists.txt
grep -n "ref_capable_\|aec_init" xiaozhi-esp32-embedded2/components/board_qemu/qemu_codec.cc
# AC-15（不回归）：AC-11 派生用例复跑
cd xiaozhi-esp32-embedded2 && idf.py build   # 构建主闸（§1）
# host 纯逻辑：test/codec/test_codec_pcm.cc（ctest）；L1-QEMU：components/board_qemu/test/test_codec.cc
```

```bash
# AC-12/14 探测正例 + AC-13 装配链运行级实证（2026-11-16 实测 PASS）：
#   新 QEMU 二进制 + 新固件起实例（AI 侧端口 5590–5599，禁 5555/5557；-audio none 即可，
#   协商为 MMIO 级与音频后端无关），串口日志判定三行：
#   qemu-codec: QEMU 音频设备就绪 @0x6000F000 (16kHz/16bit/mono+AEC参考(交织))，接入系统声音
#   afe.engine: AFE 就绪：format=MR 通道=2 参考=1（AEC 开）
#   AFE Pipeline: [input] -> |AEC(FD_LOW_COST, NLP_VERY_AGGRESSIVE)| -> |VAD(WebRTC)| -> [output]
# AC-13 ①~③（TTS 播放期上行计数 / 宿主 mic 注入人声 barge-in / 纯播放不误触发负例）：
#   需宿主声卡真实回放/采集注入 + 可达服务端 → SKIPPED(env) 留证，不判 FAIL、不伪造 PASS。
#   补跑时：mock server（AI 侧端口）+ patched QEMU（-audio pa 或 fifo 镜像）+ 宿主注入，
#   判定 ① 播放期上行帧计数>0；② 播放中注入人声 → VAD 起音 + SendAbortSpeaking/abort 上行；
#   ③ 纯播放持续 N 秒零 abort（负例，防 AEC 空转假绿）。
# AC-13/14 ④ 旧 QEMU 退化对照：需旧 QEMU 二进制（重建后不可得）→ SKIPPED(env)；
#   探测退化分支由 L5/L1-QEMU 用例 + 静态 grep 覆盖（读回不含 b3 ⇒ false/1，与
#   present_=false 静音路径同构）。
```

## 9. 执行证据（2026-11-16 · 20261116_qemu-afe ③ IMPLEMENT 交付）

- QEMU 仓：`ninja -C /home/leiyf/esp/qemu/build qemu-system-xtensa` EXIT=0；`meson test -C /home/leiyf/esp/qemu/build esp32s3-audio-ref` 6/6 绿（字布局/FIFO 顺序/补零/逐出最旧/奇字节/复位）。
- 固件 qemu 板：`idf.py build` EXIT=0（esp-sr + afe_audio_engine 编入）；`xtensa-esp32s3-elf-nm build/embedded2.elf | grep CreateBoard` 工厂唯一。
- L1-QEMU UT：`test/boot/run_display_ut.sh`（新 QEMU 二进制）14 Tests 0 Failures 0 Ignored（AC_11 三用例复跑 + AC_12 两新用例）。
- host 全量：`test/run_all_host_tests.sh` 21/22 模块绿；唯一失败 `clock_pack_roundtrip` 为既有环境缺口（`/home/leiyf/esp/xiaozhi-esp32-scripts` 工作区不存在，`ModuleNotFoundError: build_clock_theme`），与本需求零交集。
- L2 启动链路：`REPL_PORT=5598 bash test/boot/run_boot_test.sh` PASS（12 断言 + 静态断言全绿；5597 被残留实例占用按纪律改 5598）。
- 运行级协商实证：见 §8 三行日志（boot 冒烟 /tmp/afe_boot_smoke.log）。


## 10. F-10 QEMU 本地唤醒真检测判据（AC-16~23 · 20261117_qemu-wake）

```bash
# AC-16（据实 + 降级分支）：IsAvailable 镜像检测器状态（非恒假）+ 缺模型降级 warn 分支
grep -n "IsAvailable() const override { return detector_.IsAvailable()" xiaozhi-esp32-embedded2/components/board_qemu/include/qemu_devices.h
grep -n "本地语音唤醒模型不可用\|本地语音唤醒已就绪" xiaozhi-esp32-embedded2/components/board_qemu/qemu_wake.cc
# AC-17（采集链路）：StartInput + 采集任务 Launch + mono/交织双分支 + Feed + 降混纯函数（20261118_wakenet-switch：单检测器，multinet_.Feed 已删）
grep -n "StartInput\|input_reference()\|DecodeMicCh0\|detector_.Feed\|vTaskDelay" xiaozhi-esp32-embedded2/components/board_qemu/qemu_wake.cc
grep -n "Launch(qemu_wake_spec" xiaozhi-esp32-embedded2/components/board_qemu/qemu_wake.cc
# AC-17（降混纯函数，host 单测锁定）：DecodeMicCh0 头 + host 用例
grep -n "DecodeMicCh0" xiaozhi-esp32-embedded2/components/board_qemu/include/wake_downmix.h xiaozhi-esp32-embedded2/test/qemu_wake/test_wake_downmix.cc
# AC-19（降级/释放/幂等）：不可用早退 + Stop 释放 + CaptureTask 注销
grep -n "if (!detector_.IsAvailable())\|if (running_)\|capture_buf_.clear\|UnregisterTask" xiaozhi-esp32-embedded2/components/board_qemu/qemu_wake.cc
# AC-20（零改动面）：git diff 面 = board_qemu + 板级头常量 + assets/sdkconfig/文档；framework 与 main/ 唤醒相关零 diff
git diff --stat master...HEAD -- xiaozhi-esp32-embedded2/components/framework xiaozhi-esp32-embedded2/main/xiaozhi xiaozhi-esp32-embedded2/main/include xiaozhi-esp32-embedded2/main/state xiaozhi-esp32-embedded2/main/audio | head -3   # 期望空（应用唤醒链路代码零 diff；main/assets 资产为 AC-23 明确要求、不计入）
git diff --stat master...HEAD -- xiaozhi-esp32-embedded2/components/board_qemu xiaozhi-esp32-embedded2/main/assets xiaozhi-esp32-embedded2/sdkconfig.defaults | tail -5
# AC-24（20261118_wakenet-switch：MultiNet 移除零残留 + 热装载降级）
grep -rn "EspMultiNet\|SetWakeCommand\|multinet_" xiaozhi-esp32-embedded2/components xiaozhi-esp32-embedded2/main   # 期望零命中（AC-33/AC-24 静态面）
ls -la xiaozhi-esp32-embedded2/main/assets/wake_word/wn9l_nihaoxiaozhi_tts3   # 仅默认词出厂
test ! -d xiaozhi-esp32-embedded2/main/assets/wake_word/mn6_cn && test ! -d xiaozhi-esp32-embedded2/main/assets/wake_word/fst && echo "mn6/fst 已移除"
# AC-24 / wake AC-30~32（热装载缝）：SetWakeWordModel override 三板 + EspWakeWord::SetModel 缝 + 门控/下载编排
grep -n "SetWakeWordModel(const char\* model_name) override" xiaozhi-esp32-embedded2/components/board_qemu/include/qemu_devices.h xiaozhi-esp32-embedded2/components/board_moe/include/moe_devices.h xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/include/waveshare_devices.h
grep -n "SetWakeWordModel" xiaozhi-esp32-embedded2/main/xiaozhi/xiaozhi_app.cc xiaozhi-esp32-embedded2/main/ota/wake_model_update.cc   # AC-135 受理缝 + 装载出口
grep -n "SetModel(const char\* model_root\|PadSdcardListForDeinit" xiaozhi-esp32-embedded2/components/wake_word/src/wake_net.cc   # 热装载缝（deinit→重扫）
grep -n "WakeModelNameValid\|ParseWakeModelManifest" xiaozhi-esp32-embedded2/main/ota/include/wake_model_gate.h xiaozhi-esp32-embedded2/main/ota/wake_model_update.cc
# CONFIG_MODEL_IN_SDCARD 保留（目录模式承载热装载）
grep -n "CONFIG_MODEL_IN_SDCARD=y" xiaozhi-esp32-embedded2/sdkconfig.defaults xiaozhi-esp32-embedded2/sdkconfig_qemu
```

```bash
# 运行级（L1-QEMU UT，一键）：
bash xiaozhi-esp32-embedded2/test/boot/run_wake_ut.sh
#   判定：Unity "N Tests 0 Failures 0 Ignored"（含 display/codec/brightness 既有用例不回归；
#   wake 用例换代为 AC_30/16/31/32×2 五条）
#   锚点留证（串口日志）：
#   QemuWake: 本地语音唤醒已就绪（模型路径 /assets/wake_word）          ← AC-16/AC-30 正例
#   EspWakeWord: Wake word(wn9l_nihaoxiaozhi_tts3), freq: 16000        ← AC-30 默认词装载
#   EspWakeWord: 唤醒词模型切换: wn9l_nihaoxiaozhi_tts3                 ← AC-31 重装载（deinit→重扫链）
#   QemuWake/TestWake: 唤醒词模型不可用, 回退默认词                     ← AC-32/qemu AC-24 降级
# AC-18 detect 命中运行级正/负例（宿主 mic 注入唤醒词音频）：仍受 F-CHA-06 仿真边界关断
#   （升级条件不变）；真机在线热更端到端（bind 选词 → 下发 → 下载装载 → 喊新词命中）归 ⑤。
```

## 变更记录

- 20261020_qemu 迁移新建：命令自旧 `design.md` §4 测试计划（T-1~T-6）与 §3.6 验证端口迁入，按现码对齐新增 §4 参数一致性自检（check_qemu_params.sh）、§3 abort/ReplExtension 静态断言、§5 boot L2 REPL 冒烟登记；标注迁移轮不跑构建/不启 QEMU、脚本重锚告警。
- 20261116_qemu-afe 新增 §8 F-9 AEC 参考通道判据（AC-12~15 静态 grep + IT-4 运行级正/负例命令占位；运行驱动命令待 ③ IMPLEMENT 随 IT-4 脚本回写）。
- 20261117_qemu-wake 新增 §10（F-10 QEMU 本地唤醒真检测判据：AC-16~23 静态 grep 组 + L1-QEMU UT 一键 + 运行级锚点/宿主注入说明；F-CHA-05 v3 统一模型根口径）。
