# design.md — qemu 公共·主纲（设计现状）

> 本文是 QEMU 运行环境 + 交互式控制台 REPL 组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（REPL 对外/内部接口契约 + 应用扩展通道 + 偏差记录）、`data-model.md`（参数基线逐项「为什么」+ 命令表 + UART/串口映射常量 + 串口→guest UART 映射）、`quickstart.md`（端到端验证命令 + 端口纪律 + 脚本清单，命令单点真源）、`integration-test.md`（跨单元集成测试设计）；决策确认区（原 `checklist.md`，当前无未闭环 DEC）已并入 `checklists.md` 留痕。
>
> **实现符号单点真源在 specify 设计份**：路径/文件名/函数名/常量/Kconfig 符号/QEMU 参数串只在本目录定义，spec 主体不承载（符号纪律）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-20 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、QEMU 端口纪律 5590–5599）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），板级命名空间 `board_qemu`，框架 `framework` |
| 目标平台 | ESP32-S3，QEMU 虚拟板（`BOARD=qemu`）为 embedded2 唯一功能验证环境 |
| 主要依赖（板级组件 `components/board_qemu/`） | `console`（esp_console / linenoise：help、历史、`esp_console_run`）、`esp_driver_uart`（UART1 直写/非阻塞 VFS）、`esp_hw_support`（`esp_chip_info`）、`esp_app_format`（`esp_app_get_description`）、`framework`（`Board::EventId` 语义事件、`EmitInput`）；显示/网络/音频各适配器依赖（`esp_lcd_qemu_rgb`/`esp_eth`/MMIO）为同组件其他设备，非本 REPL 环境范围（归 xiaozhi-service 等） |
| libc 事实 | `CONFIG_LIBC_PICOLIBC=y`（picolibc + NEWLIB 兼容）——直接决定 stdout 走进程级全局、须用任务级 `tls_stdin/tls_stdout` 而非全局 stdio（见 xiaozhi-esp32-embedded2-api 内部约束） |
| 存储 | 本组件**无 NVS 写入**（环境知识与 REPL 均无落盘；持久化镜像 `build/qemu_flash.bin` 为构建产物） |
| 测试框架 | 结构断言（grep）+ `idf.py build` + QEMU REPL 交互（socket 5590–5599）+ 启动链路 L2（`test/boot/run_boot_test.sh`，REPL 冒烟为本组件运行留档）+ 参数一致性自检（`test/boot/check_qemu_params.sh`）；本组件无独立 host 单测目录（REPL 依赖 UART/esp_console，不可 host 编译） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：REPL 自持任务栈 8192、优先级 5、钉核 0；ReadLine EOF 空转 `vTaskDelay(10)` |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，板级不反向依赖 main；② 业务命令归应用经板级扩展注册表挂载（现状，非板级自持）；③ 端口纪律：用户 5555/5557，AI 自启 5590–5599；④ UTF-8 零 ASCII 过滤 |
| 规模/范围 | `components/board_qemu/`：`qemu_console_repl.{h,cc}`（REPL 通道）+ `qemu_board.cc`（板级聚合 + 归一表 `ConsoleCommandToEvent` + REPL 接线）+ `Kconfig`/`CMakeLists.txt`/`config.h`/`sdkconfig.defaults`/`partitions.csv`；运行环境基线在工程根 `run_qemu_5557.sh`/`gen_qemu_flash.sh`/`.vscode/settings.json`（后者被 `.gitignore` 忽略）；`test/boot/` 三脚本 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_qemu/                    # 需求台账（旧四文件原文按轮分节 + U-x + 完成报告）
│   └── specs/qemu/                               # 本组件（specify 七份 + tasks/review + artifacts）
│       ├── artifacts/verify_qemu_spec.py         # AC-1 C1/C3/C4 自检脚本（迁移自旧 specs/qemu/artifacts/，路径仍锚旧布局，见偏差⑦）
│       ├── specify/  tasks/  review/             # specify 七份 + tasks/review（20261028 重写，旧 spec/+plan/ 待主控删除）
├── xiaozhi-esp32-embedded2/                      # 固件工程（唯一部署子工程）
│   ├── components/board_qemu/                    # QEMU 虚拟板板级组件（本组件落点）
│   │   ├── qemu_console_repl.{h,cc}             # REPL 通道 + 诊断/语义命令 + 扩展注册表 + 自写 ReadLine
│   │   ├── qemu_board.cc                         # 板级聚合 + ConsoleCommandToEvent 归一 + Init() 末启动 REPL
│   │   ├── qemu_codec.cc / qemu_display.cc / qemu_network.cc / qemu_wake.cc  # 其余设备适配器（音频/显示/配网模拟归其他组件）
│   │   ├── Kconfig / CMakeLists.txt / config.h / sdkconfig.defaults / partitions.csv
│   ├── main/xiaozhi/xiaozhi_repl.cc              # XiaozhiRepl（say 扩展，语义归 xiaozhi-service）
│   ├── main/digital_human/digital_human_repl.cc  # DigitalHumanRepl（human 扩展，语义归 digital-human）
│   ├── run_qemu_5557.sh / gen_qemu_flash.sh      # 运行环境基线脚本（受版本控制）
│   ├── .vscode/settings.json                     # IDE idf.qemuExtraArgs（不受版本控制）
│   └── test/boot/                                # run_boot_test.sh / check_qemu_params.sh / check_task_caps.sh
└── （xiaozhi-esp32-embedded/ 老工程 specs/qemu 保留不动，见 xiaozhi-esp32-embedded2-api 偏差①）
```

## 3. 宪法/门禁符合性核对

- 分层：REPL 全落 `components/board_qemu/`；板级反向 `#include "application"`/`"main/…"` 扫描为空（板级不依赖 main）——符合 AGENTS 依赖方向红线。业务命令归应用、经板级 `RegisterReplExtension` 注册（`main → board_qemu`，选中 qemu 板时链接，非 qemu 板须移除，工程根 CMake 注释）——方向合规（现状口径，见偏差⑩）。
- 复用第三方：REPL 采 IDF `esp_console`/`linenoise` 成熟组件，非自研 REPL 基础设施；仅**自写读行 `ReadLine`** 以绕开 linenoise `sanitize` 的 ASCII 过滤（举证见 §4 与知识库 QEMU-ISSUE-6）。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（业务命令归属反转、参数基线更新均为对齐现码，非新增设计）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 自写 `ReadLine()`（替 `linenoise()` 读行） | IDF linenoise 返回前 `sanitize()` 用 `isprint()` 逐字节过滤，UTF-8 中文（0x80–0xFF 作 signed char 为负）整段删除 → `say 你好` 变空（REQ-9「零 ASCII 过滤」硬约束） | `linenoise()` 无禁用 sanitize 开关；标准 `esp_console_start_repl` 黑盒不可插入整行原始分发。折中：保留 `new_repl_uart` 的 UART/linenoise 初始化、不调 `start_repl`（内置任务不被唤醒、不抢输入），spawn 自有 `QemuReplTask` 自写读行 + 整行分发；仍复用 `linenoiseHistoryAdd/SetMaxLineLen/Free` |
| 自有 REPL 任务（不 `esp_console_start_repl`） | 内置 `esp_console_repl_task` 与本会话循环抢同一 UART1，且调用者线程 stdio 指向 UART0 → 无限刷 prompt 空转 | 见知识库 QEMU-ISSUE；picolibc 下只设任务级 `tls_stdin/tls_stdout`（绝不动全局 stdout，否则全系统日志混入 REPL）。单实例读 UART1 |
| 输出直写 UART1（`ReplWrite`/`ReplPrintf` 而非 printf） | PICOLIBC 下 printf/stdout 走默认 console（UART0 日志口），REPL 会话（telnet 5557）内不可见 | esp_console stdout 重定向在 `repl_com->_stdin` 非空时才生效，本工程该指针为空 → 不生效。故输出一律 `uart_write_bytes(UART1, …)` |
| UART0↔UART1 GPIO 交叉不迁 | 老工程 `configure_uarts/connect_uarts` 源自真机双 UART 环回示例；QEMU `-serial` 为 chardev 直连寄存器、GPIO 矩阵不参与 | 见知识库 QEMU-ISSUE-5；照抄还会在 UART0 被占用时对 `uart_driver_install(UART0)` 触发 abort 风险 |

## 5. QEMU AEC 参考通道与 AEC 装配（F-9 · 20261116_qemu-afe）

分工（方案乙，用户 2026-11-16 拍板）：**QEMU 侧供参考通道（虚拟硬件能力）+ 固件侧 AEC（业务策略，复用 F-18 AFE）**——与 waveshare「ES7210 硬件参考通道 → 固件 AEC」同构；不把 AEC 算法下沉 QEMU（barge-in 策略属业务），不做 moE 式固件软件回环（ref 取样点在 guest `Write` 处、距真实发声隔 QEMU play ring + 宿主声卡缓冲，时延靠猜不稳定——用户质疑后取证裁定）。

### 5.1 QEMU 侧（QEMU 工程 `hw/xtensa/esp32s3_qemu_audio.c` + `include/hw/xtensa/esp32s3_qemu_audio.h`，xiaozhi 自持定制虚拟设备）

- **参考旁路点（双点互斥，F-9-CHA-01 实现细化）**：play PCM **写向宿主时刻**旁路——pipe 模式（`fifo_fd>=0`）在 `fifo_drain_thread` 写 FIFO 处旁路、pa 模式在输出回调 `AUD_write` 处旁路；**pipe 模式下 pa 回调只喂静音保活、绝不旁路**（双点互斥防参考被双喂错位）。guest play ring 积压段不引入参考偏差（旁路点即发声时刻）。
- **参考历史缓冲（定值回写）**：自持纯逻辑模块 `hw/xtensa/esp32s3_qemu_audio_ref.{c,h}`（零 QEMU 依赖，供 L5 宿主侧单测独立编译）——ring 容量 `ESP_AUDIO_REF_RING_BYTES = (1<<15)`=32768B（16kHz mono s16LE ≈ 1.02s，满足 ≥500ms）；**满时逐出最旧保最新窗口**（回溯偏移保持有界）；奇数尾字节按样本对齐取整。
- **交织配对**：mic 采集回调写 rec ring 时，从 ref 历史缓冲回溯取同时刻参考样本（先进先出），逐帧配对成 `[mic, ref]` 写入 rec ring——guest 读到的每帧天然同刻（等价双 ADC 同刻采样语义）；参考历史不足补零（静音参考 = 无回声）；回溯偏移初值 0（残余=声卡 DAC+空气+麦克风物理时延，与功放回环同构，交 esp-sr AEC 自适应），调参留运行级观察。锁序：弹参考（`ref_lock`）与写 rec（`rec_lock`）分开持锁、无嵌套锁环。
- **控制位（形态 A · 采推荐）**：`QEMU_AUDIO_REG_CTRL` 新增 **b3=`ref_en`**，默认 0（rec 流单声道，现状行为不变）；置 1 后 rec ring 改为交织帧流。置/清位时清空 rec ring 与 ref 历史缓冲（防半帧旧格式残留）；reset 位（b2）连带清 ref 历史。
- **交织字布局（契约）**：ref_en=1 时每个 32-bit 字 = 1 帧，**低 16 位=mic 样本、高 16 位=ref 样本**（little-endian 内存序即 `int16 [mic, ref]` 交织序）；`QEMU_AUDIO_REG_REC_AVAIL` 语义保持「32-bit 字数」（=帧数）。
- **L5 宿主侧单测**：QEMU 仓 `tests/unit/esp32s3-audio-ref.c`（meson 注册）锁死字布局/FIFO 顺序/补零/逐出最旧/奇字节/复位六面（2026-10 音频修复缺测教训反补）。

### 5.2 固件侧（`components/board_qemu/qemu_codec.cc` + `include/qemu_devices.h`）

- `Read(dest, samples)`：ref_en 生效时按交织契约输出——`samples`=**总交织样本数**（须偶数，帧数=`samples/2`），每次 MMIO 读一字拆 `[mic, ref]` 两样本；未生效（旧 QEMU/未启用）维持单声道现状行为（同一读取循环对两种流格式天然同形，F-9-CHA-01）。
- 覆写 `input_reference()`：参考能力生效返回 true（否则 false）；`input_channels()` 返回 2（交织）/ 1（mono）。**能力=设备属性**（与 moE/waveshare 板「常开」语义一致），不随会话启停变化。
- **能力探测与退化（AC-14，F-9-CHA-01 探测点细化）**：探测点为**板级 Init 惰性一次性探测**（`EnsureDetected`，`std::call_once` 并发安全：签名判定 + 置 CTRL b3 读回校验）+ `StartInput` 幂等重置位——因应用装配（步③）早于板级 Init（步④），音频任务可能抢在 codec Init 前取 `input_reference()` 装配 AFE，getter 内保证「先探测后取值」任意时序正确；读回不含 b3 即判旧 QEMU、`ref_capable_=false` 走 mono 半双工（不崩溃不自激），探测失败路径与 `present_=false` 静音路径同构。**`StopInput` 只清 rec_en、保留 ref_en**：rec 流格式必须恒与读方交织口径一致（会话启停不改流格式）。
- **无固件 ref 环形缓冲**：`Write()` 不存播放 PCM（参考由 QEMU 侧旁路），无 `kRefDelaySamples` 类软件回环参数（与 moE 板差异点，见 §5.4）。

### 5.3 AEC/AFE 装配（`main/`，承 F-18，零新增引擎）

- 复用 `main/audio/afe_audio_engine.cc`（F-18 T-21：`AFE_TYPE_FD` + `aec_init` + `CONFIG_SR_VADN_WEBRTC`，交织帧喂入→消回声 60ms 帧）**零改动**；既有装配 `afe_config->aec_init = codec_->input_reference()` 在 qemu 板取 true。
- `main/CMakeLists.txt` AEC 分支扩板：`MAIN_BOARD MATCHES "^(waveshare_amoled_175c|moe|qemu)$"` → `XIAOZHI_AEC_CAPABLE` + `MAIN_AFE_SRCS=audio/afe_audio_engine.cc` + `MAIN_AFE_DEP=espressif__esp-sr`（实现时核对现值，符号真源此处）。
- **采集通道数运行时化（F-9-CHA-01）**：`AudioInputTask` 采集通道数由编译期常量改为运行时 `codec_->input_channels()`（waveshare/moe 恒 2 零变化；qemu 板旧 QEMU 探测退化 mono 时，AFE 装配/交织读取/flush 与上行抑制丢弃口径三处一致，不错配流格式）。
- barge-in 判定零新增：复用 header-only `barge_in_gate.h`（`app::ShouldTriggerBargeIn` 三条件，生产与单测同源，F-18 T-21/706beec2 口径）；**触发处加参考资格门**（`codec_->input_reference()`，F-9-CHA-01）——codec 无参考（旧 QEMU 退化）时 AFE `aec_init=false`，VAD 听到的是含回声原始麦克风，起音不构成打断依据（AC-14 防回声自激 abort）；`XIAOZHI_AEC_CAPABLE` 板播放期上行不抑制（F-18 已就位门控自动生效）。

### 5.4 跨板 Read 契约统一（承 F-18 moE 补做轮 · 20261117_qemu-wake 改写）

- 音频输入 `Read` 三板统一：`samples`=总交织样本数（帧数=`samples/2`，每帧 `[mic, ref]`）——waveshare=ES7210 硬件 ch0/ch1、moe=固件软件回环（`kRefDelaySamples=80ms`）、qemu=QEMU 侧参考旁路（§5.1）；**qemu 无固件延迟缓冲**是与 moE 的差异点，契约（交织帧）相同。
- 唤醒降混取 ch0（mic）：**原结论作废（20261117_qemu-wake 改写）**——F-9-CHA-01 时点记「`qemu_wake.cc` 完全降级、无交织降混落点、零改动」；本需求 QEMU 本地唤醒升级为真检测（F-10），`qemu_wake.cc` 改为经 `QemuCodecDevice::Read()` 采集：ref_en 交织时取每帧低 16 位（mic/ch0）降混为单声道、mono 时直取样本，与 waveshare/moe 唤醒降混口径一致（详见 §5.7）。

### 5.7 QEMU 本地唤醒真检测实现（F-10 · 20261117_qemu-wake）

- **能力来源**：复用板级无关共享组件 `components/wake_word` 的 `EspWakeWord`（封装 esp-sr WakeNet，AC-16），`Initialize("/assets/wake_word")` 从 assets 分区加载模型（该资产已由 20261025_wake-model 预置、`gen_qemu_flash.sh` 烤入 QEMU 镜像）；失败则 `IsAvailable()=false` 优雅降级（不崩、不产事件）。不另造检测器、不新建 model 分区。
- **采集链路**：`StartDetection()` 打开 `QemuCodecDevice` 输入（`StartInput`，F-8 既有能力）、起板级自持采集任务（`framework::task::Launch`，原值平移 waveshare 口径）；任务循环 `Read()` 立体声/交织缓冲 → 取 ch0（ref_en 时低 16 位）降混 mono（`int16_t` 单声道 16kHz）→ `detector_.Feed()`；读空（`n<=0`）时 `vTaskDelay` 快速让出、不阻塞。`StopDetection()` 置停止、停 codec 输入、停检测器、清缓冲（任务自行退出并注销句柄，不悬垂）。
- **模型/采集率契约**：`EspWakeWord` 自模型读取采样率与 chunksize（真源 `components/wake_word/include/wake_word/wake_net.h`），QEMU codec 基线 16kHz/mono 与之匹配；喂入前不做重采样（模型采样率即 16kHz 系）。
- **命中上报**：`EspWakeWord::OnWakeWordDetected` 回调内 `EmitWakeWord(word)` —— 只报「检测到唤醒词」硬件事实（承 wake REQ-2 纪律），下游收敛入口/会话启动链路零改动。
- **称呼命令词检测（MultiNet）——〔20261118_wakenet-switch 移除〕**：原 CHK-2 扩围的 MultiNet 接线（`EspMultiNet` 成员 + `SetWakeCommand` override + 命中 `EmitWakeWord("bot_name")` + mn6 资产）随 20261118_wakenet-switch **整体移除**（用户裁定：去 MultiNet 改 WakeNet 内置词 + 服务端下发所选模型）；本板回归单一 `EspWakeWord` 检测器，并承接 wake F-7 的热更新装载承载面——`SetWakeWordModel(model)` override（`detector_.SetModel(kModelPath, model)`：成功 ESP_OK / 缺失 ESP_ERR_NOT_FOUND / 非法名拒绝；缺失/失败保持默认词装载不崩）。下载与编排归应用侧 `WakeModelUpdate`（wake api §6 真源），本板只承载装载与采集。
- **模型资产（AC-23 历史 / AC-24 现行 · F-CHA-07 修订）**：**统一模型根目录树** `/assets/wake_word/`（L1-QEMU UT 实证收敛）：〔20261118_wakenet-switch 起仅保留默认词〕`wn9l_nihaoxiaozhi_tts3/{_MODEL_INFO_, wn9_data, wn9_index}`——`mn6_cn/`、`fst/commands_cn.txt` 随 MultiNet 移除（释放 ≈3.6MB）；下载的新模型由应用侧 `WakeModelUpdate` 写入同根后经 deinit→重扫装载。（历史形态替代原「打包 srmodel 二进制」形态——**mn6 create 的 fst/参数构建必须文件系统读取**（`read_spiffs_params`/fread，buffer 模式 `(null)` base 直接 LoadProhibited，UT 首跑实证），且 esp-sr 目录模式下 `esp_srmodel_init` 为**全局单例缓存**（第二次调用返回首次扫描结果不重扫）⇒ 热装载切换经 `esp_srmodel_deinit` 释放单例后重新 init 重扫（wake api §6 SetModel 链路），模型文件落盘同根即可见）——历史双检测器共用根口径随 MultiNet 移除废止。**工程级 `CONFIG_MODEL_IN_SDCARD=y`**（esp-sr MODEL_DATA_PATH 目录模式；模型参数由 lib 按文件懒读、无双份 RAM）。**全板共享落点**：`main/assets` 三板共用，唤醒模型资产由「单二进制」改为目录树入三板镜像（总量 ≈3.9MB，qemu assets 0x9E0000≈9.87MiB / moe、waveshare 8MiB 均容纳）——真机板称呼唤醒**实际激活**（`SetWakeCommand` 板级代码已接好，现模型 + fst 齐备）——兑现 `specs/specs/xiaozhi-service/specify/spec.md` AC-130 的 waived 升级条件与其「embedded2 QEMU/host 集成测试」验证路径；AC-130 契约文本零改动。
- **esp-sr 算法库无需 sdkconfig 模型选择**：`libwakenet.a`/`libmultinet.a` 对 esp32s3 无条件链接（`managed_components/espressif__esp-sr/CMakeLists.txt` add_prebuilt_library 直链），检测器按前缀从模型文件动态解析（`wake_net.cc` 的 `esp_srmodel_filter(ESP_WN_PREFIX, ...)` + `srmodel_load` 整读回退；`multi_net.cc` 已删）——**不改 `sdkconfig_qemu` 的 `CONFIG_SR_WN_*/CONFIG_SR_MN_*`**（该 Kconfig 仅服务 esp-sr「model 分区」打包流，本项目模型经 assets 分区承载，qemu 现值 `SR_MN_CN_NONE`/无 WN 选择不影响运行时加载）。
- **降级与负例**：无模型 / 非 patched QEMU（codec `present_=false`，`Read` 静音）时可用性为假或采集恒静音 ⇒ 不产虚假 `EmitWakeWord`（AC-18 负例）；`SetWakeWordModel` 目标缺失/非法 ⇒ 保持默认词装载、返 `ESP_ERR_NOT_FOUND`/拒绝，不崩（AC-24 降级分支）；开/关检测幂等、空操作返 ESP_OK（AC-19）；命中检测后 detector 内部 `running_=false` 自动停喂（既有机制）。
- **qemu detect 仿真边界关断（F-CHA-06）**：esp-sr 2.4.7 预编译库 `wakenet9l detect`（`dl_tie728_normalization` SIMD 汇编）在本 fork qemu 下**确定性 IllegalInstruction**（同 PC `0x420b2e82` 复现；栈 4096→8192 无变化排除溢出——栈用量仅 336B；qemu 已实现 `ee.*` 系 1466 条排除 ISA 全缺；与 AGENTS「esp-sr UT 特有崩溃与真机无关」同类仿真限制）——`qemu_wake::StartDetection` 按仿真边界关断 detect 计算步（warn 留证返 ESP_OK），模型加载/装载/采集链/事件出口代码全保留（静态面与真机同源），REPL wake 语义命令（AC-4）继续承载 qemu 板唤醒链路验证；真机板不受影响。**另有 mn6 解压 ~4.5MB PSRAM 余量自适应门**（`heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < 6MB ⇒ 跳过 mn6 加载保持降级`，三板统一）——〔20261118_wakenet-switch：mn6 随 MultiNet 移除，该门废止；wn9 单模型 PSRAM 占用远低，L2 8M 基线 OOM 根因消除〕。
- **构建接线**：`components/board_qemu/CMakeLists.txt` 的 `REQUIRES` 增 `wake_word`（链接 esp-sr WakeNet）；`qemu_wake.cc` 增成员 `EspWakeWord detector_`、`QemuCodecDevice* codec_`（由 `QemuBoard::Init()` 注入）、采集任务与缓冲（镜像 waveshare `WaveshareWakeDevice` 结构）；`IsAvailable()` 由恒 false 改返回 `detector_.IsAvailable()`。
- **零改动面**：framework 设备抽象、`main/` 应用唤醒链路、服务端与移动端零改动（AC-20）；第三类板无该设备仍走 wake AC-27 空设备降级。

### 5.5 复杂度 / 自研合理性追踪（对 §4 表补充）

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| QEMU 侧参考旁路（改虚拟音频设备） | 参考取样点在「写宿主」时刻，时延确定、等价 waveshare 硬件参考通道；QEMU 音频设备本就桥接宿主真实声卡（真实回声存在） | moE 式固件软件回环被否（时延靠 `kRefDelaySamples` 猜、含 QEMU play ring 积压不确定段）——用户质疑「在 qemu 工程中改是不是更合理」后取证裁定方案乙；AEC 算法下沉 QEMU 被否（barge-in 策略属业务、与真机板架构分裂） |
| CTRL `ref_en` 开关位 + 写后读回探测 | 新 QEMU+新固件=参考交织 AEC；任意旧组合优雅退化不破现状（AC-14） | 直接切换交织格式被否（旧固件配新 QEMU 会把 ref 误读为 mic 样本、脏数据）；新增 CAPS 寄存器亦可但 CTRL 位改动面更小（形态 A 采推荐，留痕 checklists 待复核） |

### 5.6 范围外（不进本设计）

服务端 abort 管道与即时 VAD（xiaozhi-service F-18 AC-101/102 已交付零改动）；waveshare/moe 板 AEC 实现（已交付）；QEMU 音频后端（pa/pipe）选型与 hiss 底噪根修（ISSUE-3 长期候选，另案）；AEC 效果调参专项（留 ⑤ 验收观察）。

## 6. 问题知识库（REQ-2 · 单一事实源）

> 格式：**现象 → 根因 → 方案 → 反例/防回退 → 状态**。编号 `QEMU-ISSUE-n` 跨轮累积、只增不删（防丢失反例）。老工程专有条目见 `xiaozhi-esp32-embedded/specs/qemu/design.md`（不复制，避免双份漂移）。

### QEMU-ISSUE-1｜`load_partitions 0x105` 无限重启（已解决；参数基线后续演进见 ISSUE-7/8/9）
- 现象：`esp_mmu_map: no such vaddr range` → `load_partitions returned 0x105` → `ESP_ERROR_CHECK` → `abort()` 无限重启；业务代码根本没跑到。
- 根因：`idf.py qemu` 内置参数（旧记 `-m 32M`）与本工程 flash/PSRAM 布局不匹配、未显式传 override。
- 方案：显式传内存/flash/PSRAM override（当前基线真值见 `data-model.md` §1，随工程演进已更新）。
- 反例：出现 0x105 **先查参数基线，不要动 sdkconfig**（与 `CONFIG_SPIRAM`/`CONFIG_IDF_ENV_FPGA` 无直接因果）；不要相信"这些参数是旧的、可以不要"。
- 状态：已解决（老工程同源：`xiaozhi-esp32-embedded/specs/qemu` QEMU-ISSUE-9）。

### QEMU-ISSUE-2｜每次启动都进配网 / storage `Corrupted dir pair`（已解决）
- 现象：每次冷启动判"未配网"进配网态；storage 挂载报 `Corrupted dir pair` 后自动格式化。
- 根因：启动未带 `--flash-file` → 每次按 `@build/flash_args` 重新 merge，`flash_args` 不含 nvs/运行时格式化 storage ⇒ nvs 凭据被清 `0xFF`、storage 恒未格式化。
- 方案：`./gen_qemu_flash.sh` 生成持久化镜像（预格式化 storage），`./run_qemu_5557.sh` 带 `--flash-file` 复用；改代码/分区表后重新 build + 重新生成。
- 反例：不要为"每次进配网"去改配网逻辑或清 NVS；不要手改 `build/` 生成物。
- 状态：已解决。

### QEMU-ISSUE-3｜音频 hiss 与 WSLg PulseAudio 卡顿/卡死（宿主侧，卡顿/卡死已解决 · 底噪未解决）
- 现象：播放持续沙沙底噪；TTS 对话卡顿跳段（QEMU pa 拉取停顿 → guest play ring 积压 → 固件 4s 队列超限整块丢最旧，日志「下行音频积压/丢弃最旧块」）；严重时 WSLg PA 卡死（`pactl list sinks` 空 / `sink-inputs` 超时）。
- 根因（老工程实测 + 20261110 复核）：QEMU 音频后端连 WSLg PA 后，播放 ring 的唯一排空动力是 pa 拉取回调（`qemu_audio_out_cb` 只在 pa 后端有可写空间时被调）；WSLg PulseServer/RDPSink 停顿、或 QEMU 主循环（vCPU/SDL 同线程）繁忙，都会让拉取停摆数秒 → ring 积压丢块。根因在宿主音频链路，非固件 codec、非 `out.frequency`。
- 方案：保 16kHz 基线（hiss 底线）；pipe 模式下播放 ring 排空改由**设备内专用线程按宿主真实时钟驱动**（按 `QEMU_CLOCK_REALTIME` 实测流逝折算字节配额，ring 不足补静音、FIFO 满丢弃、欠账上限 500ms），pa 流仅静音保活——排空与 PulseServer 健康度、QEMU 主循环负载彻底解耦。读端两条获取途径（互斥防双读端）：`QEMU_AUDIO_FIFO` 环境变量（调用方自备读端，`run_qemu_5557.sh`）或设备 `fifo` 属性（设备自动 fork+exec `paplay` 读端并在 unrealize 回收，适配 IDE `idf.qemuExtraArgs` 纯参启动；paplay 缺失回退纯 pa）；宿主卡死仍可 `wsl --shutdown` 临时恢复；长期候选=全链路 44.1k stereo（未立项）。
- 反例：不要为消卡顿删 `out.frequency=16000`（hiss 回归）；不要再改固件输出/`out.latency`；不要拿 `wsl --shutdown` 当根治；pipe 模式下勿在 out_cb 与排空线程**双重消费** play ring（会丢样本）。
- 状态：**卡顿/卡死已解决**（20261110 排空线程解耦，qemu 仓 esp-develop 提交；隔离验证 PASS：运行速率 31894 B/s、monitor `stop` 冻结 vCPU/虚拟时钟期间速率 31911 B/s 不掉、quit 干净退出）。读端补齐轮（同日）：新增设备 `fifo` 属性并接入 IDE `idf.qemuExtraArgs`，纯参启动亦进 pipe 模式；隔离验证 A/B/C 三用例两轮复跑全 PASS（A 自拉 paplay + 16kHz sink-input + 退出无残留；B env 路径不自拉、速率 31907 B/s；C paplay 缺失回退纯 pa 且固件音频设备就绪），IDE 实际取值路径冒烟「自动建管道 + 自拉 + 回收」PASS。两读端途径互斥，勿并存（双读端互抢字节）。**沙沙底噪未解决**：20261110 用户实听确认仍存在（16k mono 过 WSLg RDP 的已知底噪，卡顿修好后变得可闻；当前 16kHz 强制即历史最佳配置，根修候选=全链路 44.1k stereo 未立项——注意反例曾记录 mixeng 侧重采样致 hiss 回归，立项须谨慎设计）。20261111 E2E 自动化实测（mock server→隔离固件→QEMU pipe→落盘 PCM）：静音段 -84.9~-86.6 dBFS 数字级干净、440/880Hz 精确、积压/丢弃 0——**设备链路（QEMU+固件+pipe）无噪声注入，底噪定位在 paplay 之后的 PulseServer 重采样/RDPSink RDP 传输**（报告 ~/.cache/qa-e2e/report.md）。QEMU 音频设备本体（MMIO 系统声音）归 `specs/specs/xiaozhi-service/specify/`（其 AC-27），本条仅记环境侧。

### QEMU-ISSUE-4｜远程（无 X11 / PulseAudio）QEMU 启动即退（已解决）
- 现象：monitor 连 5555 报 `Connection refused`，QEMU 后台进程立即退出。
- 根因：`--graphics`（SDL）与 `-audio pa` 在无显示/无 PA 的 SSH 环境初始化失败。
- 方案：改 `-display vnc=127.0.0.1:1`（5901）+ `-audio none`；VNC 5901 同属用户日常端口，AI 自启须避开。boot L2 用 `-display none -audio none -serial file:` 规避。
- 反例：这不是固件/分区/镜像问题，不要据此改 sdkconfig 或重生成镜像。
- 状态：已解决。

### QEMU-ISSUE-5｜老工程 REPL 的 GPIO 交叉接线在 QEMU 下冗余（已解决，不迁）
- 现象：老工程 `StartConsoleRepl()` 额外 `configure_uarts()/connect_uarts()` 把 GPIO2/3（UART0 引脚）经 GPIO 矩阵与 UART1 TX/RX 交叉相连。
- 根因：源自 IDF console 真机双 UART 环回示例；QEMU `-serial` 是 chardev 直连 UART 寄存器（映射见 `data-model.md` §2），GPIO 矩阵不参与。
- 方案：迁移时**不迁**该段（偏差②）；REPL 直接跑 UART1。
- 反例：不要照抄——还会在 UART0 已被占用时对 `uart_driver_install(UART_NUM_0)` 触发 `ESP_ERROR_CHECK` abort 风险。
- 状态：已解决（不迁）。

### QEMU-ISSUE-6｜`say 你好` 文本被吞空（linenoise `sanitize` ASCII 过滤）（已解决，构建面）
- 现象：`say 你好` 回显"已发送文本: "后无内容、云端无任何上行（英文可、中文不可）。
- 根因：IDF `linenoise()` 返回前 `sanitize()` 用 `isprint()` 逐字节过滤，C locale 下 UTF-8 中文字节判为不可打印 → 整段删除，`say 你好` 到手只剩 `say `；空文本静默返回。
- 方案：REPL 读行改自写 `ReadLine()` 逐字节原样入行（UTF-8 不滤），保留最小行编辑（UTF-8 安全退格/Ctrl+C/吞 ESC 序列）；扩展 `HandleRawLine` 用板级公共 `MatchReplPrefix` 从整行切「前缀 + 原样文本」；空文本回显 `usage: say <文本>`（杜绝误导性静默）。
- 反例：不要退回 `linenoise()` 读行、不要用 esp_console `split_argv`（picolibc UTF-8 下 `isspace` 误判中文高位字节吞参数，早期 D-7 走过弯路）。
- 状态：修复构建 PASS（2026-09-26）；运行绿 BLOCKED（round3 宿主 signal 11），历史留档待复验。

### QEMU-ISSUE-7｜PSRAM line mode 不匹配 → `mspi_init` abort 重启循环（已解决，脚本固化）
- 现象：用户侧"一直 booting"、重启循环。
- 根因：固件 sdkconfig 为 octal 16MB PSRAM，QEMU 启动脚本未声明 `ssi_psram is_octal` → QEMU 默认 quad 4MB 设备 → 探测失败 → `mspi_init` abort。
- 方案：`run_qemu_5557.sh`/`.vscode` 加 `-global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16`；`CONFIG_SPIRAM_MODE_OCT=y`。由 `test/boot/check_qemu_params.sh` 固化为可判定检查（AC-10）。
- 反例：不要为消 abort 关 PSRAM 或改 mode 非 OCT（字体 >16KB 分配会 OOM）；探测失败须保 `CONFIG_SPIRAM_IGNORE_NOTFOUND=y` 降级不 abort。
- 状态：已解决（脚本 PASS 历史留档）。

### QEMU-ISSUE-8｜`-m 8M` 被 framework/LVGL/EAF + 数字人占满 → OOM（已解决，调 16M）
- 现象：数字人各模块（emotion_organs/blink/离屏）分配失败 / OOM；PSRAM FREE 仅约 1.05MB。
- 根因：esp32s3 QEMU 下 guest 内存即 PSRAM 容量，原 `-m 8M` 被常驻占满、余量不足数字人。
- 方案：临时 `-m 8M → 16M` 解 OOM（2026-10-10）。真机仍 8MB；治本候选=精简数字人占用/接管时释放前台内存（未立项）。
- 反例：不要把 `-m` 再调回 8M；`-m` 与 ssi_psram size 应协同（现 16M/16MB）。
- 状态：已解决（环境侧临时值，治本列后续）。

### QEMU-ISSUE-9｜只给第 2 个 `-serial` → UART1 无 chardev、5557 反被 UART0 日志占用（已解决）
- 现象：REPL 输入输出被丢弃、5557 里看到的是 UART0 系统日志。
- 根因：串口映射按顺序绑定 chardev（映射见 `data-model.md` §2）——第 1 个 `-serial` = UART0、第 2 个 = UART1；只给一个 5557 时它落到 serial_hd(0)=UART0（日志口），UART1 无 chardev。
- 方案：`run_qemu_5557.sh` 显式给两个 serial（`tcp::5555` = UART0 日志/monitor + `tcp::5557` = UART1 REPL）。boot L2 用 `-serial file:`（UART0 落盘）+ `-serial tcp::5597`（UART1 REPL）。
- 反例：`.vscode/settings.json` 现仍只给单个 5557（与 run 脚本不一致，见偏差⑧）——IDE 侧起 QEMU 时 REPL 通道可能退化，须与 run 脚本对齐后再用。
- 状态：run 脚本已解决；IDE 侧一致性列未闭环（AC-10 偏差⑧）。

- 20261117_qemu-wake **F-CHA-06**（实现暴露运行级边界，状态 `pending-impl-sync`）：esp-sr detect 在 qemu 仿真不可执行（证据链：同 PC 确定性 + 栈 8192 排除溢出 + ee.* 覆盖排除全缺 + mn6 OOM 门修复后仍崩）→ qemu 板 detect 计算步关断、采集链代码保留；AC-17 采集链成立以崩溃回溯（RunCapture→Feed→model_detect 全链到达）+ 静态/host 实证；AC-18/22 运行级记升级条件（真机 / qemu 底座回流）；mn6 PSRAM 自适应门落三板（L2 8M OOM 修复）。归因：esp-sr 预编译库与 fork qemu 的仿真兼容边界属技术事实发现非规范漏洞（batchId `20261117_qemu-wake-01`）。

## 7. 变更记录

- 20261020_qemu 自旧 `design.md`（§1 参数基线 / §2 知识库 ISSUE-1~6 / §3 REPL 设计 / §4 测试计划 / §5 偏差 D-1~D-9）拆分迁入：技术上下文/结构/门禁/自研举证/问题知识库归本文件，REPL 接口契约归 `embedded2-api.md`，参数基线逐项 + 命令表 + 常量/映射归 `data-model.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：① 业务 REPL 命令归属由「板级自持 say」反转为「应用命令归位 ReplExtension 注册表」（新增 `human`）；② 参数基线更新为 `-m 16M`/octal 16MB PSRAM/16MB flash/双 serial，`.vscode`↔`run` 不一致记偏差⑧；③ 语义命令补 `abort`；④ 知识库随参数演进补录 ISSUE-7/8/9。设计口径变更逐条见 `embedded2-api.md` 偏差段。
- 20261116_qemu-afe 新增 **§5 QEMU AEC 参考通道与 AEC 装配**（F-9）：QEMU 侧参考旁路（写宿主时刻旁路 + 时间戳配对交织 `[mic,ref]` + CTRL b3 `ref_en` 开关 + 旧 QEMU 读回探测退化）、固件侧交织帧契约（`samples`=总交织样本数）与 `input_reference()/input_channels()` 覆写、AFE 装配复用 F-18（`XIAOZHI_AEC_CAPABLE` 扩 qemu 板）、跨板 Read 契约统一与 `qemu_wake.cc` 交织降混；原 §5 知识库顺延 §6、§6 变更记录顺延 §7。QEMU 仓代码落 `hw/xtensa/esp32s3_qemu_audio.{c,h}`（工程约束「不改虚拟设备」例外，见 spec.md）。
- 20261116_qemu-afe **F-9-CHA-01**（③ IMPLEMENT 实现细化回写，状态 done——随本需求交付消费）：① 探测点细化——板级 Init 惰性一次性探测（`EnsureDetected`/`std::call_once`）+ `StartInput` 幂等重置位（应用装配步③早于板级 Init 步④，音频任务可抢跑取 `input_reference()` 装配 AFE，getter 内「先探测后取值」任意时序正确）；② `StopInput` 只清 rec_en 保留 ref_en（rec 流格式恒与读方交织口径一致）；③ `AudioInputTask` 采集通道数编译期常量→运行时 `codec_->input_channels()`（旧 QEMU 退化 mono 时 AFE/读取/flush 三处口径一致）；④ barge-in 触发处加参考资格门 `codec_->input_reference()`（无 AEC 时 VAD 起音不构成打断依据，AC-14 防回声自激）；⑤ 参考历史定值回写 `ESP_AUDIO_REF_RING_BYTES=(1<<15)`（32768B≈1.0s）+ 自持纯逻辑模块 `esp32s3_qemu_audio_ref.{h,c}` + L5 宿主侧单测 `tests/unit/esp32s3-audio-ref.c`；⑥ 旁路点双点互斥细化（pipe 模式 pa 保活静音不进 ref）；⑦ `qemu_wake.cc` 核对结论：完全降级不读音频，交织降混无落点零改动（§5.4 —— **该结论 20261117_qemu-wake 起作废**，改为真检测实现，见 §5.7；F-9 其余交付结论不变）。
- 20261117_qemu-wake **F-CHA-03**（设计↔需求双向，状态 `pending-impl-sync`）：§5.4 唤醒降混结论改写（qemu 由零改动改为真检测实现）+ 新增 §5.7 实现设计（EspWakeWord + assets 模型 + codec 采集 + 交织取 ch0 降混 + EmitWakeWord + 优雅降级 + 构建接线）；需求侧新增 F-10/AC-16~20；对端 api wake 段、IT-5 同步（batchId `20261117_qemu-wake-01`）。
- 20261117_qemu-wake **F-CHA-04**（澄清裁定回写，状态 `pending-impl-sync`）：CHK-2 用户裁定「multinet 一并做」（否决「称呼检测维持降级」推荐）——§5.7 增 MultiNet 称呼命令词检测接线（`EspMultiNet` 成员 + `SetWakeCommand` override + 命中 `EmitWakeWord("bot_name")` + `/assets/multinet` mn6_cn 资产入库全板共享）与「esp-sr 算法库无条件链接、无需 sdkconfig 模型选择」事实；需求侧 F-10 扩围新增 AC-21~23；对端 api wake 段、IT-6 同步（batchId `20261117_qemu-wake-01`）。
- 20261117_qemu-wake **F-CHA-05**（实现暴露设计修正，状态 `pending-impl-sync`；v1「二进制+multinet_fst 辅助」与 v2「板级 set_model_base_path 接线」两版均被 UT 实证推翻，v3 定稿）：唤醒模型资产由「打包 srmodel 二进制」修订为「**统一模型根目录树** `/assets/wake_word/{wn9l_nihaoxiaozhi_tts3, mn6_cn, fst}`」+ 工程级 `CONFIG_MODEL_IN_SDCARD=y`——三轮 UT 实证链：① buffer 模式 mn6 fst 构建以 null base 拼路径 LoadProhibited（`srmodel_load` 末尾 `set_model_base_path(NULL)` 上游行为，组件内恢复被 `read_spiffs_params` fread 需求推翻——mn6 参数整体走文件读取，buffer 形态根本不可用）；② esp-sr 目录模式 `esp_srmodel_init` 为全局单例缓存（第二次调用返回首扫结果不重扫）⇒ 双检测器共用 `/assets/wake_word` 扫描根（前缀过滤各取所需、顺序无关）；③ `esp_mn_commands_update` 纯内存、base 翻转无害。归因：设计期「与 wake_word 同机制」假设未核 mn6 fst/参数的运行时文件需求（该 create 路径全工程首跑，属技术事实发现非规范漏洞）。落点 §5.7 资产条目、api wake 段、AC-23、T8/T11 任务卡、`main/assets/README.md`（batchId `20261117_qemu-wake-01`）。
- 20261118_wakenet-switch **F-CHA-07**（需求方向变更回流，状态 `pending-impl-sync`）：§5.7 MultiNet 接线/资产/降级门条目改写为移除后口径（单 WakeNet 检测器 + `SetWakeWordModel` 热装载 + 资产仅默认词）；需求侧 AC-21~23 废止、新增 AC-24；对端 api wake 段、IT-5/IT-6 同步（batchId `20261118_wakenet-switch-01`）。归因：需求方向变更非规范漏洞，按 I-4.6 不登记 feedback。
