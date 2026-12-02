# 数据模型：qemu 组件（现状）

> 本组件**无数据库表、无 NVS 键**（运行环境与 REPL 均无落盘结构；持久化镜像 `build/qemu_flash.bin` 为构建产物，storage 由 `gen_qemu_flash.sh` 预格式化）。本文承载：QEMU 启动参数基线（逐项「为什么/风险」）、控制台命令表、串口→guest UART 映射、板级固定常量与 Kconfig 开关。
>
> **符号真源**：本文件为 QEMU 参数串 / UART 常量 / Kconfig 符号 / 命令名 的单点定义处；`spec.md` 仅在验证手段括注引用、不复述。

## 1. QEMU 启动参数基线（REQ-1 / REQ-8）

两处权威载体 + 一处运行测试：

| 位置 | 受版本控制 | 说明 | 现状一致性 |
| --- | --- | --- | --- |
| `xiaozhi-esp32-embedded2/run_qemu_5557.sh` 的 `EXTRA` | 是 | 命令行复用镜像启动（用户/AI 主用） | 基准（16MB flash、双 serial） |
| `xiaozhi-esp32-embedded2/.vscode/settings.json` → `idf.qemuExtraArgs` | 否（`.gitignore` 忽略） | IDE「启动 QEMU」读取 | **与 run 脚本漂移**（32MB flash、单 serial，见偏差⑧/embedded2-api） |
| `xiaozhi-esp32-embedded2/test/boot/run_boot_test.sh` 的 `run_once` | 是 | 启动链路 L2 一次性实例 | 参数与 run 脚本一致（除 hostfwd 去、audio none、serial 落 file+5597） |

`run_qemu_5557.sh` 现值（`--graphics --flash-file build/qemu_flash.bin` + 下列 `EXTRA`）：

```
-m 16M -machine esp32s3 -nic user,hostfwd=tcp::8088-:80
-global driver=ssi_psram,property=is_octal,value=true
-global driver=ssi_psram,property=size_mbytes,value=16
-global driver=w25q80,property=size,value=0x1000000
-audio pa,in.frequency=16000,in.channels=1,out.frequency=16000,out.channels=1,in.latency=200000,out.latency=200000
-serial tcp::5555,server,wait=off -serial tcp::5557,server,wait=off
```

### 1.1 逐项「为什么 / 风险」（改前必读，删参数前先查本表）

| 参数 | 作用 | 为什么必须有 / 风险 |
| --- | --- | --- |
| `-m 16M` | guest 内存（QEMU esp32s3 下即 PSRAM 容量） | **原 8M → 16M（2026-10-10）**：8M 被 framework/LVGL/EAF 常驻占满（FREE ~1.05MB），数字人各模块 OOM（ISSUE-8）。真机仍 8MB，治本待精简 |
| `-machine esp32s3` | 指定机器类型 | 与 IDF 生成项一致；显式带上避免 sdkconfig 推断漂移 |
| `ssi_psram is_octal=true` + `size_mbytes=16` | QEMU 侧 PSRAM 设备模式/容量 | **必需**：固件 `CONFIG_SPIRAM_MODE_OCT=y` 若 QEMU 不声明 octal → 探测失败 → `mspi_init` abort 重启循环（ISSUE-7，由 `check_qemu_params.sh` 判定） |
| `w25q80 size=0x1000000`（16MB） | flash 大小 override | 须与固件 `CONFIG_ESPTOOLPY_FLASHSIZE="16MB"` 一致（`check_qemu_params.sh` §6）；`.vscode` 现记 `0x2000000`（32MB）与 run 脚本不一致 → 偏差⑧ |
| `-nic user,hostfwd=tcp::8088-:80` | slirp 用户态网络 + 把 guest 80（配网配置页）转发到宿主 `127.0.0.1:8088` | slirp 下宿主访问不到 guest 内部地址（`192.168.4.1` 类 softAP 网关不存在）→ 无 hostfwd 配置页打不开；QEMU 内网 `10.0.2.15`/宿主 `10.0.2.2`，**按 LAN IP 配的服务端连不上**——端到端联调须把服务端地址配成 `10.0.2.2`（现 `CONFIG_OTA_URL="http://10.0.2.2:8003/xiaozhi/ota/"`，与 ota 组件口径一致，`check_qemu_params.sh` §4 判定 OTA_URL 须 10.0.2.2） |
| `-audio pa,in/out.frequency=16000,.channels=1,.latency=200000` | PA 后端，与固件虚拟音频设备同为 16kHz mono | 删 16k 强制 → QEMU 内部 16k→44.1k 重采样 → WSLg 可闻 hiss（ISSUE-3）；**无 PulseAudio 的远程环境须改 `-audio none`**（否则启动即退，ISSUE-4） |
| `-serial tcp::5555,server,wait=off` | 第 1 个 serial → **guest UART0**（日志/monitor，用户侧固定 5555） | 必须给：只给 5557 时它落到 serial_hd(0)=UART0（日志口），UART1 无 chardev → REPL 无输入输出、5557 反被日志占用（ISSUE-9） |
| `-serial tcp::5557,server,wait=off` | 第 2 个 serial → **guest UART1 = REPL**（用户侧固定 5557） | 用户侧固定 REPL 端口；**AI 自启实例严禁占 5555/5557**，须换 5590–5599（REQ-8） |
| `--graphics` | SDL 窗口（看 UI/表情） | 远程无 X11 时须去掉（SDL 失败 → 退出），改 `-display vnc=127.0.0.1:1`；L2 用 `-display none` |
| `--flash-file build/qemu_flash.bin` | 复用持久化镜像，跳过启动前 merge | 不带则每次 merge，`flash_args` 未覆盖的 nvs（`0x9000`，存 `wifi_cred`）被重填 `0xFF` → 每次进配网；storage 恒未格式化 → `Corrupted dir pair`（ISSUE-2） |

**变更记录**
- 20261020_qemu 迁入并**按现码对齐**：`-m 8M→16M`、新增 `ssi_psram is_octal/size_mbytes`、`w25q80 0x2000000→0x1000000`（run 脚本）、显式双 `-serial`（5555+5557）；记 `.vscode`↔run 漂移（偏差⑧）与 OTA_URL=10.0.2.2 与 ota 组件一致性。

## 2. 串口 → guest UART 映射（决定 REPL 落在哪个通道）

| 证据 | 结论 |
| --- | --- |
| `hw/xtensa/esp32s3.c`：`uart[0] ← serial_hd(0)`、`uart[1] ← serial_hd(1)` | QEMU esp32s3 machine 第 1/2 个 `-serial` = guest **UART0/UART1**，chardev **直连 UART 寄存器、不经 GPIO 矩阵** |
| `idf_py_actions/qemu_ext.py` `QEMU_PORT_SERIAL=5555`，`qemu_extra_args` 追加在参数**末尾** | `idf.py qemu` 自带 `-serial tcp::5555` 占 `serial_hd(0)`=UART0；extra args 里的 `-serial tcp::5557` 为第 2 个 = `serial_hd(1)`=**UART1=REPL**（现 run 脚本再显式补一个 5555 以稳序，见 ISSUE-9） |

⇒ REPL 只需把控制台跑在 UART1（`BOARD_CONSOLE_UART_NUM=1`），**无需** GPIO 交叉（ISSUE-5 / 偏差②）。

## 3. 控制台命令表（REQ-3~REQ-9 现状）

| 命令 | 类别 | 归属/行为（可观测语义） | 绑定 |
| --- | --- | --- | --- |
| `version` | 板级诊断 | 固件版本 + 芯片型号/rev/核数 + 空闲堆 | REQ-4 / AC-3 |
| `heap` | 板级诊断 | 当前空闲 / 历史最小 / 最大空闲块 | REQ-4 / AC-3 |
| `tasks` | 板级诊断 | 任务数 + 任务列表（`vTaskList`，依赖 FreeRTOS stats 格式化） | REQ-4 / AC-3 |
| `restart` | 板级诊断 | 软重启 | REQ-4 / AC-3 |
| `wake` | 语义输入 | → 唤起聆听事件 | REQ-5 / AC-4 |
| `screen` | 语义输入 | → 熄屏/亮屏切换事件 | REQ-5 / AC-4 |
| `power` | 语义输入 | → 关机意图事件 | REQ-5 / AC-4 |
| `skip` | 语义输入 | → 跳过（配网/绑定界面离线降级退出）事件 | REQ-5 / AC-4 |
| `ok` | 语义输入 | → 确认（配网/绑定界面）事件 | REQ-5 / AC-4 |
| `prov` | 语义输入 | → 手动重配网事件 | REQ-5 / AC-4 |
| `abort` | 语义输入 | → 主动退出当前会话/应用、回退钟表态事件（REQ-22 修复，**旧 REQ-5 枚举缺此，本次补录**） | AC-8 |
| `say <文本>` | 应用扩展（小智应用注册） | 文本作用户说话经云端会话上行（UTF-8 原样）；会话语义归 xiaozhi-service | REQ-9 / AC-7 |
| `human <…>` | 应用扩展（数字人应用注册） | 驱动数字人表情/接管/主题热替换；动作语义归 digital-human | AC-9 |
| `help` | 内置 | esp_console help 命令 | REQ-3 / AC-2 |

- 语义输入命令共用同一回调，按命令名走板级 `ConsoleCommandToEvent()` 归一表；未知命令打印 `unknown input command: <cmd>` 并非 0 返回（REQ-5 不得静默）。
- `say`/`human` 不再硬编码在板级：由各应用实现 `board_qemu::ReplExtension` 经 `RegisterReplExtension` 注册，`StartConsoleRepl` 统一挂载、REPL 循环把整行原始 UTF-8 先交 `HandleRawLine`（绕过 esp_console 中文分词）（**应用命令归位，偏差⑩/⑪**）。
- 板级诊断/语义命令仍自持于 `components/board_qemu/`，不依赖应用服务。

## 4. 板级固定常量与 Kconfig（embedded2）

### 4.1 config.h 不可变常量（QEMU 虚拟板固定，不经 Kconfig）

| 宏 | 值 | 含义 |
| --- | --- | --- |
| `BOARD_TYPE_NAME` | `"qemu"` | 板级身份串 |
| `BOARD_CONSOLE_UART_NUM` | `1` | REPL 所在 UART（第 2 个 -serial） |
| `BOARD_CONSOLE_UART_BAUD` | `115200` | REPL 波特率 |
| `BOARD_CONSOLE_UART_TX` / `_RX` | `5` / `4` | REPL UART 引脚宏（QEMU chardev 直连、实际不参与 GPIO） |
| `BOARD_AUDIO_INPUT/OUTPUT_SAMPLE_RATE` | `16000` | 虚拟音频采样率（设备本体归 xiaozhi-service，环境侧仅登记） |

### 4.2 Kconfig（`components/board_qemu/Kconfig`，前缀 `CONFIG_BOARD_QEMU_*`）

| 符号 | 类型/默认 | 含义 | 本组件相关 |
| --- | --- | --- | --- |
| `BOARD_QEMU_CONSOLE_REPL` | bool，默认 `y` | REPL 开关（REQ-7 / AC-6） | **本组件** |
| `BOARD_QEMU_PROVISIONING` | bool，默认 `y` | 配网模式开关 | 归 wifi-provisioning（QEMU 空 Start/StopConfigAp 模拟） |
| `BOARD_QEMU_MIC_INPUT_GAIN_PCT` | int 1~200，默认 50 | 采集软件增益 | 归 xiaozhi-service（OPUS 上行削波） |

### 4.3 REPL 任务/读行运行期常量（`qemu_console_repl.cc` 内部）

| 名称 | 值 | 含义 |
| --- | --- | --- |
| prompt | `"qemu> "` | REPL 提示符 |
| `max_cmdline_length` | 256 | 单行上限（ReadLine 行缓冲 cap） |
| REPL 任务栈 / 优先级 / 钉核 | `8192` / `5` / `0` | `xTaskCreatePinnedToCore(QemuReplTask, "qemu_repl", …)` |
| `kCommands` 板级命令数 | 10（4 诊断 + 6 语义… abort 经归一表、注册表 10 项含 wake/screen/power/skip/ok/prov；`abort` 归一在 keymap、命令注册随扩展） | 见 §3 |

> `abort` 说明：`ConsoleCommandToEvent` 已含 `abort→kUserAbort`；命令表 `kCommands` 的语义命令注册项以现码为准（wake/screen/power/skip/ok/prov 显式注册，abort 经归一表可达）——登记为偏差⑨核对项。

### 4.4 sdkconfig 约束（embedded2）

| 项 | 当前取值 | 说明 |
| --- | --- | --- |
| `CONFIG_IDF_TARGET` | `esp32s3` | 工程固定 |
| `CONFIG_LIBC_PICOLIBC` | `y` | 决定 REPL stdio 用任务级 `tls_stdin/tls_stdout`（embedded2-api 内部约束） |
| `CONFIG_ESP_CONSOLE_UART_NUM` | `0` | 日志走 UART0；REPL 走 UART1，互不抢占 |
| `CONFIG_SPIRAM` / `CONFIG_SPIRAM_MODE_OCT` | `y` / `OCT` | 与 QEMU `ssi_psram is_octal` 必须匹配（ISSUE-7） |
| `CONFIG_ESPTOOLPY_FLASHSIZE` | `"16MB"` | 与 QEMU `w25q80 size=0x1000000` 匹配（须与 run 脚本一致，`.vscode` 现 32MB → 偏差⑧） |
| `CONFIG_FREERTOS_USE_TRACE_FACILITY` / `USE_STATS_FORMATTING_FUNCTIONS` | `y` | `tasks` 命令 `vTaskList` 链接必需 |
| `CONFIG_BOARD_QEMU_CONSOLE_REPL` | `y`（qemu 板合并 defaults） | REPL 开关现状值（AC-6） |

**变更记录**
- 20261020_qemu 迁入（原 design §3.5 / §1.4）；命令表按现状重写（应用命令归位 + `abort` 补录 + `human` 登记）；常量补 `CONFIG_LIBC_PICOLIBC`/`FREERTOS stats` 等现状项。

## 5. 迁移与回滚

- N/A：本组件无数据库/NVS 结构迁移；参数基线为构建期/启动期取值，Kconfig/常量为编译期，改动随固件重编译或改脚本生效，回滚即回退代码/脚本/sdkconfig 默认值。持久化镜像 `qemu_flash.bin` 由 `gen_qemu_flash.sh` 重新生成即可。
