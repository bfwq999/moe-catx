# docs/qemu.md — QEMU 运行说明

> 配套 `AGENTS.md`「QEMU」分文档，也是 QEMU 启动 / 参数 / 排障的**唯一入口**。其它章节一律回引本文件，不再各自维护一份（避免多处描述漂移）。

## 1. 脚本与 IDE 配置

工程根提供两个脚本，**先生成持久化镜像、再复用启动**：

| 入口 | 作用 |
| --- | --- |
| `gen_qemu_flash.sh` | 生成「持久化」`build/qemu_flash.bin` 并预格式化 storage(littlefs) 分区 |
| `run_qemu_5557.sh` | 复用该镜像启动 QEMU（`--flash-file`，不再重新 merge） |
| `.vscode/settings.json` 的 `idf.qemuExtraArgs` | IDE「启动 QEMU」同样须带 `--flash-file`（与上同款），否则每次启动都会重新 merge |

## 2. 根因：为什么需要持久化镜像

`idf.py qemu` 每次启动都用 `@build/flash_args` 重新 merge 一份 `qemu_flash.bin`，而 `flash_args` 里**没有 storage 分区的镜像**（littlefs 是运行时靠 `format_if_mount_failed` 生成的）。因此每次冷启动 storage 都是 `0xFF` 未格式化 → 必报 `Corrupted dir pair`。

`gen_qemu_flash.sh` 的处理：
1. 合成基础镜像（bootloader + partition-table + app，pad 到 4MB，与 `idf.py qemu` 的 merge 一致）；
2. 仅当 storage 区域仍为全 `0xFF`（未格式化）时，跑一次 headless QEMU 把 storage 格式化进镜像；
3. 之后 `run_qemu_5557.sh` 复用这份镜像 → 每次启动干净挂载、资产跨重启保留。

```bash
# 首次 / 改了代码或分区表后，先构建再生成镜像
idf.py build
./gen_qemu_flash.sh
# 日常启动
./run_qemu_5557.sh
```

> 改了代码/分区表后，必须 `idf.py build` 再 `./gen_qemu_flash.sh`，否则镜像里的 app/分区还是旧的。

### `--flash-file` 的作用与代价

`idf.py qemu --flash-file <镜像>` 会**跳过启动前的 merge**、直接复用该镜像。不带它时每次启动都重新 merge，`flash_args` 未覆盖的 **nvs 分区（`0x9000`，存配网凭据 `wifi_cred`）会被重填成 `0xFF`** → 启动判定"未配网" → **每次启动都进配网态**（storage 挂载噪声同理）。

配置位置：IDE 的 `.vscode/settings.json` 里作为 `idf.qemuExtraArgs` 的**独立数组项**（它是 `idf.py qemu` 的参数，**不能**塞进 `--qemu-extra-args '...'` 字符串里，那部分是给 QEMU 二进制的）：

```json
"idf.qemuExtraArgs": [
  "--flash-file", "/abs/path/xiaozhi-esp32-embedded2/build/qemu_flash.bin",
  "--qemu-extra-args", "'-m 8M ... -serial tcp::5557,server,wait=off'"
]
```

代价：不更新固件即不再自动 merge——改代码后必须 `idf.py build` + `./gen_qemu_flash.sh` 才生效；而 `gen_qemu_flash.sh` 自身的 merge **同样会清掉 NVS**（凭据随之丢失）。

## 3. 启动参数（必需，缺了必崩）

`run_qemu_5557.sh` 使用的参数（与工程既有 QEMU 配置一致）：

```
-m 16M -machine esp32s3 -nic user,hostfwd=tcp::8088-:80 -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16 -global driver=w25q80,property=size,value=0x1000000 -audio pa,in.frequency=16000,in.channels=1,out.frequency=16000,out.channels=1,in.latency=200000,out.latency=200000 -serial tcp::5557,server,wait=off
```

> 注：当前 `board_qemu` 为 **16MB Flash**（`sdkconfig.defaults` 的 `CONFIG_ESPTOOLPY_FLASHSIZE="16MB"`，`build/flash_args` 的 `--flash-size 16MB`），故 `w25q80` 取 `0x1000000`；同时 octal **PSRAM（16MB）** 为必选项（`ssi_psram` 两个 `-global`），漏传或容量不符都会 `0x105` 重启。若该板 Flash 改回 32MB，须同步把 `w25q80` 调回 `0x2000000` 并将 `gen_qemu_flash.sh` 的 `pad-to-size` 改为 `32MB`。

| 参数 | 必要性 |
| --- | --- |
| `-m 16M` + `-global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16` + `-global driver=w25q80,property=size,value=0x1000000` | **必需，禁止删除**。三者（guest 内存/PSRAM/Flash）容量须与 `board_qemu` 的 16MB Flash + octal PSRAM 配置一致；漏传或容量不符会在 `app_main` 早期崩溃：`esp_mmu_map: no such vaddr range` → `load_partitions returned 0x105` → `ESP_ERROR_CHECK` → `abort()` 无限重启。此时业务代码根本没跑到，最易被误判为「本次改动引入的 bug」；出现 `0x105` 时**先核对 QEMU 参数容量（尤其 `w25q80` 是否 0x1000000），不要去动 sdkconfig** |
| `-audio pa,...,out.frequency=16000,out.channels=1` | 本地有 PulseAudio 时**不可删**：把 16 kHz→44.1 kHz 重采样从 QEMU core 挪到 PA 服务端，避免可闻沙沙底噪。**SSH 远程无 PA 时须改 `-audio none`**（否则 QEMU 因音频后端初始化失败退出），见第 9 节 |
| `-serial tcp::5557,server,wait=off` | 用户日常 REPL 端口；AI 自启实例须换端口（见第 4 节端口纪律） |
| `--graphics` | 本地有 X11/显示时保留，用于看 QEMU 窗口；**SSH 远程无显示时必须去掉**（SDL 初始化失败会让 QEMU 退出），改用 VNC 后端，见第 9 节 |

## 4. 端口纪律（硬）

- **用户日常 QEMU 固定占用 `5557`**（REPL/UART1，即参数里的 `-serial tcp::5557`）；远程开发用 VNC 后端时还占用 **`5901`**（VNC 显示，`:1`）。三者（`5555` console/monitor、`5557`、`5901`）均为用户日常端口。
- **AI 自行启动 QEMU 做验证/复现时，严禁占用 5555 与 5557**——抢占会互相抢串口，表现为「启动不了 / 无输出」假象。必须改用其它空闲端口（如 `5590`–`5599` 段，如 `5595`/`5597`），且 `-serial tcp::<port>` 的端口同样避开 5555/5557；VNC 显示端口同理避开 `5901`（用 `5902` 等）。

## 5. sdkconfig 约束（QEMU 下）

| 项 | 当前取值 | 说明 |
| --- | --- | --- |
| `CONFIG_IDF_TARGET` | `esp32s3` | 工程固定目标芯片 |
| `CONFIG_SPIRAM` | `y`（当前 sdkconfig） | 当前选中的 waveshare 真机板在硬件上带 PSRAM，故 sdkconfig 为 `y`。如切到 QEMU 专用板型且出现加载卡死，需按对应板型的 sdkconfig 调整 |
| `CONFIG_PARTITION_TABLE_CUSTOM` | `y` | 使用 `partitions.csv`（含 littlefs storage 分区） |

> 若改用纯 QEMU 虚拟板且 QEMU 对 PSRAM 支持不完整，需将 `CONFIG_SPIRAM` 设为 `n`（视具体板型而定）。当前工作副本以 waveshare 真机板为主，按其硬件能力配置。

## 6. 网络（slirp）

QEMU 内网为 slirp：设备 `10.0.2.15`，宿主机 `10.0.2.2`，**访问不到宿主机局域网 IP**（如 `192.168.1.x`）。按 LAN IP 配置的服务端在 QEMU 设备默认连不上（WebSocket 首次握手后持续 `Failed to connect`）；端到端联调需把服务端地址配成 `10.0.2.2`，或在真机上做。

> **配网配置页（HTTP 80）必须走 hostfwd**：QEMU 下设备是「模拟配网」，配置页 HTTP 服务跑在 guest 以太网（slirp）的 80 端口。slirp 不允许宿主机直接访问 guest 内部地址，且 `192.168.4.1` 这类 softAP 网关在 QEMU 下根本不存在，故浏览器打不开。`-nic user,hostfwd=tcp::8088-:80` 把 guest 80 转发到宿主机的 `127.0.0.1:8088`；浏览器访问 `http://127.0.0.1:8088` 即可打开配置页（等价于真机连热点后访问 `192.168.4.1`）。启动参数见第 3 节，已默认带上该 `hostfwd`。

## 7. 常见问题速查

| 现象 | 原因 / 处理 |
| --- | --- |
| `esp_mmu_map` / `load_partitions 0x105` 无限重启 | QEMU 参数缺漏或与 `board_qemu` 的 16MB Flash / octal PSRAM 容量不符（**不是** sdkconfig 问题）；核对 `w25q80 size=0x1000000`、`ssi_psram size_mbytes=16`、`-m 16M` 是否齐全且一致，先检查 `run_qemu_5557.sh` / IDE `idf.qemuExtraArgs` 参数 |
| `Corrupted dir pair` / storage 挂载噪声 | 用了 `idf.py qemu` 重新 merge（未用持久化镜像）；改走 `gen_qemu_flash.sh` + `run_qemu_5557.sh` |
| 播放有沙沙底噪（hiss） | 删了 `out.frequency=16000` → 加回 |
| 启动或串口无输出 | 端口被占用（与其他 QEMU 实例抢 5555/5557）→ 换用 5590–5599；或确认 `idf.py build` 已产出 `build/qemu_flash.bin` |
| monitor 连 `5555` 报 `Connection refused`、QEMU 起不来 | SSH 远程无 X11/PulseAudio 时 `--graphics`(SDL) 或 `-audio pa` 让 QEMU 后台进程退出；改 `.vscode/settings.json` 用 VNC 后端 + `-audio none`，见第 9 节 |
| 表情 / UI 黑屏（仅 QEMU 虚拟显示） | QEMU RGB 面板拿到的是 cache 虚拟地址，需拷进线性帧缓冲再刷新（真机路径不受影响） |
| 改了代码但 QEMU 跑的还是旧的 | 忘了 `idf.py build` + `./gen_qemu_flash.sh` 重新生成镜像 |
| 每次启动都进配网 / 配网保存后重启又回配网 | 启动未带 `--flash-file`（IDE 直启、或跑过 `gen_qemu_flash.sh`）→ nvs 分区被 merge 清空；见第 2 节 `--flash-file` 说明 |
| **启动很慢 / 运行很卡** | 当前 ASan/O0 版就是固有慢（约 1/3~1/7 速），非固件问题；**不要为提速换 O1/O2 版——wake 时会 QEMU 段错误**，见第 10 节 |
| 界面卡在 Booting、REPL 无响应、串口刷 `Ringbuffer of AFE is empty` | 会话外 AFE fetch 空转刷 WARN 洪泛；已由 `AfeAudioEngine` 空闲门控从源头修复（见 `main/audio/include/afe_fetch_gate.h`），若仍出现检查该门控是否被绕过 |

## 8. 验证口径

- **权威验证**：`idf.py build` 必须通过并产出 `build/embedded2.bin`。
- **选板生效**：`xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep CreateBoard` 期望唯一且类型为 `T`（强符号）。
- **类型校验**：不要另造一套「无 ESP 平台」的校验参数（会跳过条件编译掉的实现，产生误导性通过）；以 `idf.py build` 生成的 `build/compile_commands.json` 交给 clangd 或复用真实编译参数。

## 9. SSH 远程开发（无 X11 / PulseAudio）

远程 SSH 开发机没有本地显示与音频守护，直接用 `--graphics`（`-display sdl`）或 `-audio pa` 会让 QEMU 后台进程初始化失败、立即退出，表现为 monitor 连 `5555` 报 `Connection refused`（**不是固件问题**，与第 5/6/7 节的分区、网络、镜像无关）。我在同环境（IDF v6.0.2）用完全相同参数前台启动 QEMU 均能正常监听，证明命令本身没问题，差异仅在远程缺少图形/音频后端。

解决：**VNC 显示后端 + 关闭音频**，全部通过 `.vscode/settings.json` 的 `idf.qemuExtraArgs` 配置（VS Code 下 `idf.py qemu` 会读取）：

```json
"idf.qemuExtraArgs": [
  "--qemu-extra-args",
  "'-m 16M -machine esp32s3 -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16 -nic user -global driver=w25q80,property=size,value=0x1000000 -audio none -display vnc=127.0.0.1:1 -serial tcp::5557,server,wait=off'"
]
```

要点：
- `-display vnc=127.0.0.1:1`：`:1` = 端口 **5901**，绑定本地回环（安全）。不依赖 X11，绕开 SDL 的坑。
- `-audio none`：远程无 PulseAudio，PA 后端必崩；先关音频跑通固件。底噪重采样（第 3 节）只在本地有 PA 时才有意义。
- 端口仍遵守第 4 节纪律：`5555`（console/monitor，idf.py 默认）、`5557`（UART1/REPL）为用户日常端口；**VNC 5901 也属用户日常端口，AI 自启验证须避开**（用 `5902` 等）。

连接屏幕：
- VS Code Remote-SSH 通常会把 `5901` 自动转发到本地，直接用本地 VNC 客户端连 `localhost:5901`。
- 普通 SSH：`ssh -L 5901:127.0.0.1:5901 user@远程机`，再本地连 `localhost:5901`。

启动：
```bash
idf.py -B build qemu monitor
```
（`monitor` 连 `5555` 看串口日志；屏幕走 VNC 5901）

> 若远程确需音频：先确保远程起了 PulseAudio（`pulseaudio --start`），再把 `-audio none` 改回 `-audio pa,...`（第 3 节参数）；否则维持 `none` 仅保证能跑。

## 10. QEMU 二进制版本、性能与优化陷阱

> **结论先行（2026-11-21 实测）**：当前环境**必须用 `/home/leiyf/esp/qemu/build/qemu-system-xtensa`（ASan/O0 版）**。任何 O1/O2 优化版在 `wake` 触发数字人播放时会让 QEMU 进程 SIGSEGV 崩溃（表现为 monitor `socket disconnected`）。"去 ASan 提速"单独做没有收益；提速只能靠 O1/O2，而 O1/O2 会崩。因此**编译优化这条路在本 QEMU 上走不通**，不要再把默认二进制切到 release 版。

### 10.1 CPU 频率的三个层面（别混淆）

| 层面 | 数值 | 说明 |
| --- | --- | --- |
| guest 固件配置 | **160 MHz**（`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_160=y`，日志 `cpu_start: cpu freq: 160000000 Hz`） | 固件自认频率，用于 timer/APB 分频 |
| QEMU TCG 模拟 | **无固定 Hz** | TCG 是动态二进制翻译，按宿主 CPU 批量翻译执行，不存在「1 guest 周期 = N 宿主周期」的固定换算；guest 里的 160MHz 只影响 timer 计数，不决定执行速度 |
| 实际吞吐 | 当前 ASan/O0 版约 **1/3~1/7 实时速** | 由宿主单核性能 + QEMU 编译方式 + 图形/音频后端共同决定；实测 60s 宿主约推进 8~10s guest |

「QEMU 是几 Hz」没有直接答案——它是软件翻译。**改固件的 CPU 频率配置不会让 QEMU 变快**；提速只能靠 QEMU 自身的编译优化，但见 10.3，那条路会崩。

### 10.2 ASan 版 vs 优化版

| | 当前默认（ASan/O0） | 优化版（O1/O2，无 ASan） |
| --- | --- | --- |
| meson 配置 | `-Db_sanitize=address -Doptimization=0 -Ddebug=true -Ddebug_tcg/graph_lock/mutex=true` | `-Db_sanitize=none -Doptimization=1或2`（debug 开关开关过、音频开关过，均无效） |
| 体积 | 84 MB | 22 MB |
| 典型特征 | 每次启动打 `==...==WARNING: ASan doesn't fully support makecontext/swapcontext`；`nm -D ... \| grep __asan_init` 有符号 | 无 ASan 警告、无 `__asan_init` 符号 |
| `wake` 后稳定性 | **不崩** | **SIGSEGV（exit 11）**，见 10.3 |
| 用途 | 日常跑固件（唯一可用）；也用于调试 QEMU 自身内存 bug | 不可用（会崩）；仅用于定位该崩溃 |

ASan 原理：编译期在每次内存读写前插桩 + 影子内存标记可访问性 + 分配块周围填红区，越界立即命中。代价是慢 2~5 倍。它是 QEMU 的调试工具，但本工程里它恰好也是唯一稳定的运行版本。

### 10.3 关键实测：优化版 wake 必崩（避坑）

用固定复现流程验证（同镜像同参数：release 二进制 + `-audio pa` 或 `-audio none` 均试过；发 REPL `wake` 命令触发）：

| 版本 | 优化级别 | ASan | `wake` 后结果 |
| --- | --- | --- | --- |
| 原版（当前默认） | O0 | 有 | **不崩** |
| 无 ASan | O0 | 无 | 不崩，但速度≈原版（**无收益**） |
| 优化版 | O1 | 无 | **SIGSEGV** |
| 优化版 | O2（debug 三开关开/关均试） | 无 | **SIGSEGV** |

早期"60s 宿主推进 15.3s guest、快 2~3 倍"的观测是在**没触发 wake** 的场景下测的；一旦走真实交互（wake → 数字人 emote 播放），优化版立刻崩溃。该提速结论作废。

**崩溃现象**：monitor 报 `--- Error: read failed: socket disconnected`、`--- Waiting for the device to reconnect`；guest 日志停在 `采集启动：排空采集残留 1920 样本` 之后，无任何 `abort()`/backtrace/重启日志——是 **QEMU 进程自身段错误**，不是固件崩溃。

**根因（已定位）**：用 ucontext SIGSEGV handler 抓到真实 `fault_addr == RIP`，指向 `.data` 段的 `helper_info_fft_cmul_st_low_s3`（`target/xtensa/helper.h:156`，Espressif 自定义 TCG helper `fft_cmul_st_low_s3`，ESP-DSP 的 FFT 复数乘加指令）。即 TCG 生成的 helper 调用在 O1+ 下把 **helper_info 结构地址当成函数指针**调用，跳去执行数据 → 段错误。数字人播放 emote 触发 guest 的 esp-dsp FFT 运算才走到这条路径。属于 QEMU 移植深层的优化敏感 UB，非简单补丁可修（且本环境无 gdb、WSL core dump 被管道截走，无法安全单步验证）。

**结论**：在 "wake 不崩" 的硬约束下，唯一可用的是 ASan/O0 版。不要试图通过换编译优化级别提速。

### 10.4 当前环境的二进制状态

- 生效二进制：`/home/leiyf/esp/qemu/build/qemu-system-xtensa`（**原 ASan/O0 版**，已恢复到 PATH 首位）。
- `idf.py qemu` 用 `shutil.which('qemu-system-xtensa')` 从 PATH 找二进制；IDF 激活后 PATH 第一位是 `/home/leiyf/esp/qemu/build`，VSCode 插件用的就是它。
- 曾短暂把该路径软链到 `build-release` 优化版，已撤销；所有 QEMU 源码调试打点（`hw/display/esp_rgb.c`、`system/main.c`）已用备份逐字节还原。
- `build-release/` 目录是实验产物（当前为 O1 + 调试打点编译的二进制），**不在 PATH 上、不生效**；如误切过去会在 wake 时崩溃。无需时可删除整个目录。

### 10.5 启动阶段的固定开销（与运行卡顿区分）

`idf.py qemu` 会把 `all`（build）加为依赖，每次点"启动 QEMU"都跑一遍 CMake 配置（约 24s）+ bootloader 配置（约 6s）+ ninja。这是**构建开销**，不是固件或 QEMU 运行卡顿，且无法在 QEMU 层优化。想省掉：改代码后先单独 `idf.py build` + `./gen_qemu_flash.sh`，再用 `run_qemu_5557.sh` 复用镜像启动（它仍走 `idf.py qemu`，若仍强制 build 则直接调用 `qemu-system-xtensa` 命令行绕过）。
