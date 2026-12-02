# 内存与任务栈问题复盘（片内堆纪律）

> 本文汇总本工程历次内存类事故的根因、修复口径与红线清单。纪律总纲见根 `AGENTS.md`「内存与任务栈纪律（片内堆为稀缺资源）」一节；本文是其**事故细节与时间线**的展开，二者口径一致，冲突时以 AGENTS.md 为准。
>
> 落域/删除 API/栈深三组决策的**唯一真源**是零依赖纯函数头 `components/78__esp-ml307/include/receive_task_caps.h`（host 单测 `test/receive_task_caps/`、静态扫描 `test/boot/check_task_caps.sh` 双重锁死）。

## 1. 为什么片内堆是稀缺资源

ESP32-S3 片内 DRAM 同时承载：任务栈（WithCaps/静态创建）、WiFi 驱动 RX 缓冲与 IRAM 段、lwIP、各外设 DMA、≤`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` 的小额 malloc。它有两类互相独立的约束：

| 约束 | 判据 | 典型故障 |
| --- | --- | --- |
| **总量**不足 | `heap_caps_get_free_size(MALLOC_CAP_INTERNAL)` | `esp_wifi_init` 返回 `ESP_ERR_NO_MEM`（WiFi RX 静态缓冲，2026-11-05） |
| **最大连续块**不足 | `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)` | `xTaskCreateWithCaps` 8KB/16KB 栈分配失败（2026-11-07 / 11-22） |

历史教训反复验证：**片内预算是总量约束 + 碎片化约束的双约束**，「省片内」不能只靠把单个任务改小，也不能靠开机再预留一块（预留是净增常驻占用，会挤掉别的任务）。

另有一条与容量无关的**关 cache 红线**（见 §3-R1）：`spi_flash` 操作会临时关闭 cache，期间 PSRAM 不可访问——凡「栈在 PSRAM 的任务」在其上下文里同步读 NVS/flash，都会命中 `esp_task_stack_is_sane_cache_disabled()` 断言并整机复位（`rst:0xc`）。

## 2. 事故时间线（按日期）

| 日期 | 事故 | 根因 | 修复口径 | 细节出处 |
| --- | --- | --- | --- | --- |
| 2026-11-01 | `sleep_audio` 64KB 解码栈放片内，QEMU 下任务创建失败、睡眠音乐无声 | 大栈任务与常驻任务争用片内堆 | 大栈任务一律 PSRAM 栈（`heap_caps_malloc(SPIRAM)` + `xTaskCreateStaticPinnedToCore`），碰 flash 的除外 | `main/sleep/sleep_audio.cc` 注释 |
| 2026-11-01→11-02 | 把 `tcp_receive` 栈搬进 SPIRAM 省片内 → 关 cache 断言复位（2026-11-02 复盘） | WS 下行 handler（emote→主题加载）在接收任务上**同步**读 littlefs/NVS | 接收任务同步回调链会读 flash ⇒ 栈必须片内（红线 R1）；判定抽为 `decide_receive_task_stack_domain` 纯函数 | `receive_task_caps.h` 头注、`check_task_caps.sh` 规则 4 |
| 2026-11-05 | 第二次 `human on` 崩溃：`dhuman` 渲染任务（32KB PSRAM 栈）交还空闲分支同步执行 `release_done_cb_ → ClockApp::Resume → ClockTheme::Load → littlefs`，触发同一关 cache 断言 | PSRAM 栈任务的同步回调链读了 flash（红线 R1 的对偶面） | PSRAM 栈任务只做纯内存动作（如经事件总线投 `kDigitalHumanReleased`）；读 flash 的后置动作转交片内栈任务（`fw_evt`，16KB 片内栈）执行 | AGENTS.md 例外条第三则、`check_task_caps.sh` 规则 5、`test/boot/run_dh_repl_it7.sh` |
| 2026-11-05 | 真机 `esp_wifi_init` 返回 `ESP_ERR_NO_MEM`：10×1600B 静态 RX 缓冲分配失败 | 片内 DIRAM 余量不足（`ALWAYSINTERNAL=16384` + WiFi IRAM 优化把指令段压进 DIRAM） | 关 `CONFIG_ESP_WIFI_IRAM_OPT` / `ESP_WIFI_RX_IRAM_OPT`（省 >10KB / >17KB，回落 DIRAM 可用堆）；代价是真机性能回归必须实测 | AGENTS.md「moe 板片内 SRAM 与 WiFi 静态 RX 缓冲」 |
| 2026-11-05 | Guru Meditation：`task_mon` 周期性解引用已释放 TCB → 反复重启 | `framework::task` 注册表只增不减，自删/跨任务删除的任务留下悬垂句柄（`clock_face` 反复重建持续累积） | 退出前在句柄仍有效时 `UnregisterTask(xTaskGetCurrentTaskHandle())`（幂等） | AGENTS.md「已登记任务退出前必须注销总账」、`check_task_caps.sh` 规则 6 |
| 2026-11-07 | 冷启动第一次建连即 `接收任务创建失败`，OTA/WS 全链路不通（`free=4543B / largest=1652B`） | `audio_input`(40KB)+`audio_output`(24KB) 用 `kInternalFirst`，开机必然选中片内，两块常驻栈吃光片内 | 这两个音频任务不写 NVS/Flash ⇒ 改 `TaskDomain::kPsramOnly`，释放约 64KB 片内；`sleep_audio` 64KB PSRAM 已验证同构可行 | AGENTS.md「2026-11-07 moe 真机复盘」 |
| 2026-11-07 | 每次建连泄漏 16KB 片内栈 + TCB（高频压测暴露） | `xTaskCreateWithCaps` 创建的任务被裸 `vTaskDelete(NULL)` 自删，idle 不回收静态借出的栈/TCB | WithCaps 任务必须只用 `vTaskDeleteWithCaps()` 删除（红线 R3）；判定抽为 `decide_receive_task_delete_api` 纯函数，三重锁死 | `receive_task_caps.h`、`esp_tcp.cc`/`esp_ssl.cc` |
| 2026-11-07 | 高频时钟主题下发 2 次 `接收任务创建失败`（`free=27887B largest=15348B`，总量够但恰差 1036B） | 并发建连把 16KB 连续块切碎；上一连接栈由 IDF cleanup task 异步回收，立即重试拿不到 | 接收任务创建失败走**有界延迟重试**（`kReceiveTaskCreateRetry*`）+ 常态→降级栈深两轮；`Launch` 的落域判据改用 `largest_free_block` 而非 `free_size` | AGENTS.md 第 148、151 条 |
| 2026-11-07 | 60 次并发下发下 `clock_upd`(4096B) 亦创建失败 | ① 主题更新任务忙标记非原子，check-then-set 并发漏放 → 重复建连白吃栈；② 碎片化 | ① 忙标记必须 `std::atomic<bool>::exchange`，`Launch` 失败须复位；② 同上条重试机制 | AGENTS.md 第 151 条 |
| 2026-11-07 | 一次数字人交还期的瞬时画布 `NO_MEM` 变成**永久**静止画面 | `kSkipValid` 分支画布缺失时不重试分配；画布缓冲单点判空 | 画布缺失只重试分配（不重装主题）；两块缓冲分别判空；Start 对「主题已装载但画布没拿到」有界等待重试（200ms×10） | AGENTS.md「主题画布分配失败不得与主题不可用混为一谈」 |
| 2026-11-21 | （治理）四个低频下载任务各持 16~20KB 片内栈，合计 ~72KB | 常驻片内占用过大 + 多种大小块互为外部碎片 | 合并为 `SharedDownloadService` 单一共享 worker（20KB 片内静态栈、懒加载、队列互斥）；OTA 退避重试改 `esp_timer` 延迟重投，不霸占 worker。省 ~52KB | `main/common/shared_download.{h,cc}` |
| 2026-11-22 | WS 重连接收任务创建失败（`largest` 仅 7668B，两栈并存需 32KB） | ① 旧 WS 断开后未释放即建新连接；② 16KB 常态栈在 handler 轻量化后严重浪费（HWM 峰值仅 2332~3660B，使用率 <23%） | ① `ws_service.cc::Connect()` 建连前先 `DisposeWs(stale)`；② 常态 16KB→8192B、降级 12KB→6144B（`kMeasuredPeakUsage=3660` + 1024B 余量，`static_assert` + UT-10 锁死）；**两栈仍必须落片内**（红线 R1 不变） | AGENTS.md 第 152 条、`receive_task_caps.h` |
| 2026-11-22 | 睡眠主题包下载必败：`8192B 片内栈不足（最大连续块=5620B）→ 接收任务创建失败`，退纯时钟呈现 | HTTP 连接的接收任务栈被误锁片内——`OnTcpData` 只做入队缓冲与协议解析**不碰 flash**（落盘都在调用方 Read 循环任务上下文），睡眠进入瞬间片内碎片化拿不到 8KB/6KB 连续块 | `Tcp` 新增 `SetReceiveStackTouchFlash(bool)`（默认保守锁片内）；`HttpClient` 建连时声明 `false` ⇒ HTTP/HTTPS 接收栈落 PSRAM（PSRAM 整轮失败回退片内兜底）；WS 保持片内红线不变 | `tcp.h`、`esp_tcp.{h,cc}`、`esp_ssl.{h,cc}`、`http_client.cc`、`receive_task_caps.h::decide_receive_task_stack_domain` |
| 2026-12-01 | 数字人交不回钟表、随后 wake 无“我在”：真机 `dhuman` 诊断 `eTaskState=Blocked`、`render_idle=0`、`unloading_` 不消，服务端 WS 音频帧增量=0 且无 `listen.detect` | moe 帧缓冲锁 `xSemaphoreTakeRecursive(send_mutex_, portMAX_DELAY)` 无界等待；持锁方卡在 TE/esp_lcd 事务时 dhuman/clock 两渲染任务互卡，交还完成事件不投递，接管/资源释放等待拖住 wake 受理链 | 帧锁改 100ms 有界等待、超时跳过本帧（互斥不撤）；App 交还加 1s 片内栈兜底定时器，强制清标记并幂等投递完成事件；host 纯判定单测锁死触发条件与一次性投递 | AGENTS.md「送显互斥不得无界等待、交还必须有超时兜底」、`dh_release_gate.h`、`test_dh_release_gate.cc` |

## 3. 红线清单（当前生效，强制）

- **R1 关 cache 红线（同步回调口径）**：任务的栈若在 PSRAM，则该任务及其**同步回调链**上不得读 NVS/littlefs（`spi_flash` 关 cache 期间 PSRAM 不可访问）。两类对偶禁令：
  - 片内栈任务的例外不可反向利用——接收任务若同步派发读 flash 的 handler（WS 下行），其栈**必须片内**，不得为省片内搬 PSRAM；
  - PSRAM 栈任务（`dhuman` 渲染、音频解码）只做纯内存动作，读 flash 的后置动作转交片内栈任务（事件总线 → `fw_evt`）。
- **R2 大栈任务放 PSRAM**：新增解码/编解码/TLS 等大栈任务，栈用 `heap_caps_malloc(..., MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` + `xTaskCreateStaticPinnedToCore`（参考 `sleep_audio.cc` / `ota_service.cc` 静态栈模式）；PSRAM 不可用回退片内。HTTP/HTTPS 网络接收任务栈已按「回调不碰 flash」声明落 PSRAM（2026-11-22）；WS 接收任务栈恒为片内（R1）。
- **R3 WithCaps 删除 API**：`xTaskCreate*WithCaps` 创建的任务必须只用 `vTaskDeleteWithCaps()` 删除（裸自删泄漏栈 + TCB）；自删处只能取 `xTaskGetCurrentTaskHandle()`，不得解引用 `this`（被动断连回调可能已同步 delete 本对象）。
- **R4 分配返回值必须检查**：`heap_caps_malloc` / `xTaskCreateStatic*` / `xTaskCreateWithCaps` 失败不得静默（L4 静态检查纪律）；创建失败须显式回滚已建连接/已借资源并上报。
- **R5 判据用最大连续块**：判断「能否放下」用 `heap_caps_get_largest_free_block()`，不用 `free_size()`；`kInternalFirst` 任务片内瞬时不足时先有界等待重试，不得立即回退 PSRAM 栈（可能踩 R1）。
- **R6 有界重试而非无限自旋**：接收任务创建失败按 `kReceiveTaskCreateRetryCount × kReceiveTaskCreateRetryDelayMs`（常态/降级各一轮）延迟重试，等 IDF cleanup task 回收上一块栈；超时仍失败按「连接失败」上报，不得静默。
- **R7 判忙原子化**：低频下载/更新任务的「判忙 + 置忙」必须 `std::atomic<bool>::exchange(true)`，启动失败原子复位；普通/`volatile` bool 的 check-then-set 会并发漏放、重复建连。
- **R8 任务退出注销总账**：经 `framework::task` 注册表登记的任务退出前必须 `UnregisterTask(当前句柄)`，防悬垂 TCB 被监控任务解引用。
- **R9 瞬时 NO_MEM ≠ 永久不可用**：资源类分配失败（画布、缓冲）须区分「瞬时不足（可等待重试）」与「真不可用」，不得把一次 NO_MEM 固化为永久降级状态。
- **R10 HWM 持续观察**：`tcp_receive` / `ssl_receive` 退出前经 `LogReceiveStackHwm<Depth>()` 打印峰值用量；实测最大值回填 `kMeasuredPeakUsage`，由 `static_assert`（峰值 + `kReceiveStackMargin` ≤ 降级栈深）与 host 单测锁死。峰值逼近阈值须立即回调栈深，**不得**直接放宽下限。
- **R11 帧缓冲锁必须有界、交还必须有兜底（2026-12-01）**：会写帧缓冲/送显的任务取 `send_mutex_` 必须用有界等待（moe 板 100ms），超时跳过本帧而非继续无锁访问；数字人交还必须同时具备渲染任务空闲收尾与片内栈超时兜底（1s）两条路径，完成事件幂等投递，任一任务卡送显都不得让前台恢复永久缺席。

## 4. 落域决策速查（receive_task_caps.h）

| 连接/任务 | 栈落域 | 依据 |
| --- | --- | --- |
| WS（`ws_service` 经 EspTcp/EspSsl）接收任务 | **片内**（常态 8192 / 降级 6144，有界重试） | 同步回调链读 littlefs/NVS（R1），恒声明 touch_flash=true |
| HTTP/HTTPS（`HttpClient`）接收任务 | **PSRAM**（失败回退片内） | `OnTcpData` 只入队缓冲与解析，不碰 flash；落盘在调用方 Read 循环任务上下文 |
| 共享下载 worker（`SharedDownloadService`） | **片内**静态 20KB（懒加载） | 作业内同步写 littlefs / 读 NVS（R1） |
| `sleep_audio` 解码/播放任务 | **PSRAM** 64KB（回退片内） | 纯内存解码，不碰 flash（R1 对偶面）；避让 audio_input/audio_output |
| `audio_input` / `audio_output` | **PSRAM**（`kPsramOnly`） | 不写 NVS/Flash（音量 NVS 写在 MCP 回调，不在任务循环） |
| `dhuman` 渲染任务 | **PSRAM** 32KB，绑 CPU1 | 渲染纯内存；release 回调只投事件，flash 动作转 `fw_evt` |
| OTA 下载任务 | 片内（例外条允许）或按 R2 评估 | 任务内同步写 flash，不得 PSRAM（R1） |

## 5. 验证与观察手段

- **host 单测**：`test/receive_task_caps/`（UT-10）锁死三组决策纯函数（落域 / 删除 API / 栈深与 HWM 判据）；统一入口 `test/run_all_host_tests.sh`。
- **L4 静态扫描**：`test/boot/check_task_caps.sh` 规则 4（接收栈落域）、5（PSRAM 栈回调禁读 flash）、6（退出注销）、8（WithCaps 删除 API）。
- **运行期证据**：`EspTcp` / `EspSsl` 接收任务退出 HWM 日志（`峰值用量≈`）；WS 重连日志（`dispose stale ws before reconnect`）；`SharedDl` worker 就绪日志。
- **真机回归强制**：涉及 WiFi IRAM 开关、栈深调整、落域变更的改动必须真机烧录回归（QEMU/构建通过不能代替行为验证）。
