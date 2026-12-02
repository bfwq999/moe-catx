# Waveshare 1.75C 板改造需求台账（合并总工单 20261020_board-waveshare-amoled-175c）

> 本工单聚合 board-waveshare-amoled-175c 组件（`specs/specs/board-waveshare-amoled-175c/`）2026-09-18 ~ 2026-10-20 共 2 个同源原始需求轮 + 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/board-waveshare-amoled-175c/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_board-waveshare-amoled-175c_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/board-waveshare-amoled-175c/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`requirements.md`/`spec.md`/`design.md`/`tasks.md` + `.loop-state.json`）迁入时建立；**旧目录原样保留未动**（与 ota 批次"迁移后删除"处置不同，索引与旧目录处置移交批次收口统一执行）。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / AC 归属。原文中 `waveshare_network.cc` 判据路径与「备份删 sdkconfig」构建口径为历史事实，现判据以组件 quickstart 为准。

## 20260918_board-waveshare-amoled-175c WiFi STA 主链路（REQ-1~7）

- 需求 ID：`20260918_board-waveshare-amoled-175c`
- 创建时间：2026-09-18
- 状态：done（结构/构建面；真机 TP-3 可选未跑）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：`specs-constitution` 初始化时为该板建**改造统一台账**（用户要求：该板后续所有设备适配、板级行为、板级配置改造一律在此追加 REQ，不再另开新 spec）；首批需求 = WiFi STA 主链路（`specs-specify` 提取）。
- 组件现状入口：`specs/specs/board-waveshare-amoled-175c/spec/spec.md`（F-2 REQ-1~4 / F-3 REQ-5~6 / F-4 REQ-7；REQ-3/4 口径已于迁移轮对齐修订，见该文件变更记录）

#### 背景 / 目标（原文留档）

1.75C 真机板为 Waveshare ESP32-S3-Touch-AMOLED-1.75C（CO5300 AMOLED 显示 + CST9217 触摸 + ES8311/ES7210 音频 + AXP2101 PMU + WiFi）。当前该板 `WifiNetworkDevice` 仅落地无线栈底座（`esp_netif` / 默认事件循环 / `esp_wifi_init`），**不启用任何工作模式**：WiFi STA 主链路（依配网凭据联网、重连 / 断线处理、上报链路事实）尚未实现。配网（`specs/wifi-provisioning`）已能保存 `wifi_ssid` / `wifi_pass` 并驱动状态机退出配网态，但退出后该板并无真实联网能力。**当前批（本轮）**：在 1.75C 板把 WiFi STA 主链路真正落地。

#### 范围（原文留档）

- 在范围内（本 spec 台账范围）：`components/board_waveshare_amoled_175c/` 的**全部改造**：设备适配器（显示 / 音频 / PMU / 触摸 / 网络）、板级聚合、板级输入归一、板级配置（`Kconfig` / `sdkconfig.defaults` / `config.h` / `partitions.csv`）与板级行为。当前批：WiFi STA 主链路——读取配网凭据 → 连接 AP → 链路就绪 / 失败 / 断开上报 → 断线自动重连 → 与配网热点模式共存 → 配网态不主动联网。
- 不在范围内（非目标）：框架机制（状态机 / 总线 / 设备抽象）与其它板型——归各自 spec（如 `specs/framework`）；跨板通用业务服务（配网 / OTA / 云端会话）——归各自 spec（如 `specs/wifi-provisioning`、`specs/websocket2`）；配网模式本身（热点 / 配置页 / 凭据保存）——见 `specs/wifi-provisioning`。

#### 原始需求（原文留档）

- **REQ-1（依据凭据联网）**：系统须能在设备已配网（存在无线凭据）时，依据该凭据自动连接目标无线网络；未配网时不进行无效的联网尝试。
- **REQ-2（链路就绪上报）**：系统须能在无线连接成功并取得网络地址后，向框架上报「链路就绪」事实，供网络轴与上层服务驱动联网后续流程。
- **REQ-3（连接失败可观测）**：系统须能在连接失败（凭据无效 / 目标不可达）时上报「连接失败」事实，使上层可观测且不误判为已联网。
- **REQ-4（断线检测与自动重连）**：系统须能在无线链路断开后检测断开并自动重连（有限次重试），断开期间上报「链路断开」事实。
- **REQ-5（配网与联网模式共存）**：系统须能使「配网热点模式」与「联网站点模式」互不破坏地切换——进入配网态启用热点、离开配网态回落站点模式。
- **REQ-6（配网态不主动联网）**：系统须能在配网态下不主动连接无线网络，完成配网后再联网（与既有 QEMU 板「配网态不投链路就绪、已配网后再投」策略一致）。
- **REQ-7（分层与契约不变）**：联网能力须由网络设备提供、向框架投递标准链路事实事件；状态机与事件总线契约不变，框架不引入无线栈依赖。

> 后续修订（以组件 spec 现状为准）：REQ-3/REQ-4 的机制职责于 2026-09-20 按 wifi-provisioning REQ-20/21 **上移框架**（板级只产分类与文案、判定与有限重连归框架配网服务）；20261020 迁移轮据此修订 AC-3/AC-4 表述（REQ 与 AC 原号保留）。REQ-4 的「间隔递增退避」自始未落地（偏差①），如实登记。

#### 追加轮 changelog（原文留档）

- 2026-09-18：初版（`specs-constitution` 初始化）。定位为 1.75C 板改造台账（按用户要求，该板后续所有改造均写入本 spec）；首批需求 = WiFi STA 主链路（REQ-1~7）。同源判定：`wifi-provisioning` 明确把「STA 联网主链路」列为非目标、`framework` 只承载机制、`websocket2` 为传输层，故本批为新能力，但仍按用户要求以板域归集。

## 20260919_board-waveshare-amoled-175c 缺陷修复批次：存储分区与显示（REQ-8~9）

- 需求 ID：`20260919_board-waveshare-amoled-175c`
- 创建时间：2026-09-19
- 状态：done（结构断言 + 构建级由后续旁证轮达成；真机日志核对 C-4 可选未跑）
- 涉及子工程：xiaozhi-esp32-embedded2（波及 framework 共享组件与 board_qemu 分区联动）
- 组件现状入口：`specs/specs/board-waveshare-amoled-175c/spec/spec.md`（F-5 / F-6）

#### 原始需求（原文留档）

- **REQ-8（板级存储分区命名与镜像一致）**：1.75C 板级 `partitions.csv` 的 littlefs 数据分区须以 `assets` 命名，挂载于 `/assets`（回退上游 xiaozhi-esp32 约定：分区 `assets` + 挂载 `/assets`）。框架 `framework::storage::Storage::Init()` 的挂载标签与 base path 须同步改为 `assets` / `/assets`；`board_qemu` 分区须同名（共享框架，否则 QEMU 存储挂载降级）。其预格式化 littlefs 镜像（`tools/mkstorageimg` 产出 `build/assets.bin`）尺寸须与该分区一致。使框架存储初始化成功挂载 `/assets`、不降级（不报 `partition "assets" could not be found`）。
  - 留档注：本条文本为**同日契约翻转轮后的终稿**；REQ-8 曾短暂定稿为 `storage`/`/storage`（缺陷批原文），被用户决策推翻——两态演进见下方 changelog 与 spec F-5。
- **REQ-9（显示帧缓冲对齐与传输可靠）**：显示设备须将 PSRAM 帧缓冲按 32 字节（cache line）对齐分配（否则 `esp_cache_msync` 回写失败），且整帧刷新须避免触发 SPI 驱动为单笔超大传输分配内部 SRAM 私有 TX 缓冲（改逐行发送）。使开机画面 / 文本正常渲染，无 cache msync 失败或 color data 发送失败。

#### 追加轮 changelog（原文留档）

- 2026-09-19：追加缺陷修复批次（REQ-8/REQ-9，同源回原 spec 追加）。背景：1.75C 真机启动报 `partition "storage" could not be found` 与显示 `Failed to allocate priv TX buffer` / `cache msync skipped (err=258)`。三处修复（`partitions.csv` `assets`→`storage`、`waveshare_display` 帧缓冲 32 字节对齐 + 逐行 `draw_bitmap`、`mkstorageimg` BLOCK_COUNT 256→2048）同属本板域；因现有 REQ/AC 仅覆盖 WiFi STA、未覆盖存储 / 显示边界，故回原 spec 追加而非走纯 bug 豁免。状态由 done 置回 implementing。
- 2026-09-19（二）：契约翻转（REQ-8/AC-8）—— 用户决策将 littlefs 分区由 `storage`/`/storage` 改回上游约定 `assets`/`/assets`（选项三：彻底回退上游约定）。波及 framework 共享组件（`storage.cc` 挂载标签 + base path）、`board_qemu` 分区（须同名）、`CMakeLists.txt`（`--partition-name` + `esptool_py_flash_to_partition`）、`gen_qemu_flash.sh` 与 `mkstorageimg` 注释、文档 `AGENTS.md`。状态维持 implementing；偏差回写 `design.md` 第 3 条。
- 2026-09-19（三，旧 tasks V-2 留档）：翻转后构建整体 **EXIT≠0**，被两处与改名无关的预存编译错误阻断（`provision_service.cc` 的 `last_connect_error_`/`BuildConfigPage` 未定义；`waveshare_network.cc` 的 `WIFI_REASON_CONNECTION_TIMEOUT`/`ASSOC_EXPIRE`/`NOT_AUTHED` 在 IDF v6.0.2 未声明），两者均不在改名范围、需另行修复方可全绿。**后续**：两处分别由 wifi-provisioning 后续轮与 2026-09-20 REQ-20/21 上移轮（换用有效 reason 码 + 删除板级计数）闭环，其 round 8/10/15 记 waveshare/双板构建 EXIT=0。

#### 完成报告

见同目录 `20261020_board-waveshare-amoled-175c_report.md` 对应分节。

## 20261020_board-waveshare-amoled-175c 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_board-waveshare-amoled-175c`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing，构建/真机条件项与范围缺口未闭）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

把旧四文件规格 `specs/board-waveshare-amoled-175c/`（requirements/design/spec/tasks/.loop-state.json）迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/board-waveshare-amoled-175c/`，并新建需求台账 `specs/changes/20261020_board-waveshare-amoled-175c/`。范围=**迁移+重新对齐实现**：逐条对照当前代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。硬约束：只新建上述两棵路径；严禁编辑共享索引与旧目录；严禁执行任何构建/烧录/测试命令（验证仅 grep/read）；framework/wake/qemu 等批次进行中组件按旧路径引用并注「迁移进行中」；诚实纪律不伪造 PASS。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；REQ-1~9 → F-1~F-7；AC-1~9 原号全保留，新增 AC-10~14；TP-1~5 原号保留，新增 TP-6~12。
- 对齐修正（口径变更点）：① REQ-3/4 判定与重连表述按现状改记「板级分类投影 + 框架判定/有限重连」（旧板级直投/自持计数记载废止，偏差⑤）；② REQ-8 镜像工具判据按现状重写（工具移位 + `--size` 参数推导，旧「写死 BLOCK_COUNT」断言作废；QEMU 分区扩容不破坏双板同名契约，偏差⑦）；③ TP-2 构建有效判定按 sdkconfig 按板隔离 + reconfigure 防假绿更新（偏差⑨）；④ REQ-4「间隔递增退避」从未落地，如实标注保留为观察项。
- 补录（已落地未承载）：板级组件与选板配置骨架（AC-10）、板级输入归一 keymap（AC-11）、PMU 先于显示的上电时序与电源轨（AC-12）、配网协同板级落点（AC-13，动因 wifi-provisioning REQ-13~17/20~22）、显示输出通道与字体/背光现状（AC-14，动因 clock-theme/font-render/framework）、`GetNetworkInterface` 供 EspNetwork 传输栈（websocket2/ota 在本板可用的前提）。
- 如实登记未落地/缺口（不判 PASS、不擅自扩范围）：PMU 充电/SOC 检测、CST9217 触摸驱动、ES8311/ES7210 音频驱动、唤醒二期（specs/wake 进行中）、TCA9554 未启用、Flash 实配 32MB 现按 16MB 测试临时、显示 Init TEMP DEBUG 红块残留。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `components/board_waveshare_amoled_175c/` 现码（7 .cc + include 两件 + 配置四件套，1435 行）为行为事实源，REQ-1~9 每条 AC 判据逐项 grep/read 核实；框架侧判定/重连以 `components/framework/provision/provision_service.cc` 现码核实。
- U-2：板级所用全部 `WIFI_REASON_*` 符号已在 IDF v6.0.2（`/home/leiyf/.espressif/v6.0.2/esp-idf`）头文件核实存在——旧 V-2 阻断的板级半边已解。
- U-3：REQ-3/4 职责上移的既成事实以 wifi-provisioning 台账 round 10 TP-12「板级 CLEAN」断言与其 spec AC-20/26/27 为证，本迁移仅登记口径、不重开机制争论。
- U-4：AC-8 构建级证据引用 wifi-provisioning round 15（2026-09-21）双板 EXIT=0 为「最近证据」，本轮禁构建、不复跑、不冒充。
- U-5：framework/wake/qemu 迁移进行中（批次 A），其 REQ-9/12/19/23/31/38/45 与 wake REQ-1/3/4/6 等编号引用指向各自旧目录（`specs/framework/` 等）并注明。

#### 完成报告

见同目录 `20261020_board-waveshare-amoled-175c_report.md`。

## 20261101_board-waveshare-amoled-175c 缺陷修复批次：显示静默黑屏（REQ-9 加严）

- 需求 ID：`20261101_board-waveshare-amoled-175c`
- 创建时间：2026-11-01
- 状态：done（真机目视 PASS）
- 涉及子工程：xiaozhi-esp32-embedded2（`components/board_waveshare_amoled_175c/waveshare_display.cc`、`include/waveshare_devices.h`；`main/main.cc` 隔离测试已回退为完整应用）
- 组件现状入口：`specs/specs/board-waveshare-amoled-175c/spec/spec.md`（F-6 / AC-9）

#### 原始需求（原文留档）

本板真机长期"日志全正常但一直黑屏"：`display ready` 正常、每次 `draw_bitmap` 均返回 `ESP_OK`、无任何传输错误日志，而屏幕无任何显示。要求定位根因并修复，且**验收以屏幕实际点亮为准**（不再以"API 返回 OK / 日志无报错"为准——静默黑屏正是被该口径漏掉的）。

#### 排查过程中的假设与结论（误判一并留档）

| 假设 | 结论 |
|---|---|
| 字节序（RGB565 高低字节） | **花屏根因（20261101 二次修复）**。屏侧 SPI 线上要求**大端（高字节在前）**，而本工程全链路（EAF 引擎/帧缓冲/文本栅格）为小端 → 上线（tx_color）前须逐像素 `__builtin_bswap16`（做法对齐 MOE 板 gc9b72 的 20261025 花屏修复：官方实机工程经 `lvgl_port swap_bytes=1` 送达同序）。**此前误判「官方 LVGL 不交换」并据此删除过交换代码 → 彩色画面花屏（文字清晰 + 背景彩噪），白/黑交换不变故纯文本画面不暴露** |
| 供电（AXP2101 电源轨 / SYS_OUT 经 GPIO3） | 排除。PMU 12 个寄存器与参考实现逐条一致；GPIO3 强制推挽拉高 1s 后仍无响应 |
| 引脚映射（DATA0/1 互换、DATA2/3 互换、降频 10MHz） | 排除。与参考实现一致仍黑 |
| 面板无响应（QSPI 回读 ID / 电源模式全 `00`） | **判据无效**：`esp_lcd_panel_io_spi` 的 `rx_param` 不插入任何 dummy 时钟，读回首字节恒为 dummy → 读数无判别意义；据此得出的"面板无响应"结论作废（该诊断代码已移除） |
| 整帧 PSRAM 直传（`SPI_TRANS_DMA_USE_PSRAM` / `psram_dma_direct`） | 不可行：`tx_color` 需为整帧分配内部 SRAM 私有 TX 缓冲（434KB 放不下）→ `ESP_ERR_INVALID_ARG(257)`；开 `psram_dma_direct` 后更污染事务队列（`259`），连逐行也一并失败 |
| **PSRAM 帧缓冲 cache 未回写** | **成立**。S3 的 PSRAM 位于 cache 内，GPDMA 直读 PSRAM **绕过 cache** 拿到陈旧数据（上电时全 0）→ 面板收到全 0 → 全黑，而所有 API 仍返回 `ESP_OK` |
| 送显中转缓冲运行时分配 | 正式应用下失败（`refresh chunk buffer alloc failed`）：应用已占用内部 SRAM → 必须 Init 期预分配复用 |

#### 落地变更（`waveshare_display.cc` / `waveshare_devices.h`）

1. `Refresh()` 送显前 `esp_cache_msync(fb_, fb_bytes_aligned_, ESP_CACHE_MSYNC_FLAG_DIR_C2M)` 回写帧缓冲（地址与长度均 cache-line 对齐）。
2. 由"逐行 466 次事务"改为**分块发送**：默认 32 行/块（29.8KB ≤ esp_lcd 单事务 32KB 上限），块内一次设窗（CASET/RASET）连续写；预分配按 32→8→1 行逐级降级（1 行为逐行兜底）。
3. 送显中转缓冲在 `Init()` 期**预分配一次并复用**（内部 SRAM + `MALLOC_CAP_DMA`），运行时不再分配（新增成员 `tx_buf_` / `tx_rows_`）。
4. 移除 `Init()` 内无效的 CO5300 寄存器回读诊断（`rx_param` 无 dummy，读数不可判别，留着会误导排障）。
5. `main/main.cc` 的隔离测试（绕过 `app::App` 直接画纯色/文字）已回退为完整应用入口。

> **归因诚实说明**：变更 1 与 2 同批落地，**未做单变量 A/B 归因**；变更 3 是正式应用下暴露的独立问题（真机目视 PASS 覆盖合并效果）。故 AC-9 将三者一并列为硬约束，而非指认单一根因。

#### 完成报告

真机（1.75C 实物，2026-11-01）：`tx buffer ready: 32 rows (29824 bytes, internal SRAM DMA)` → `display ready: 466x466 RGB565` → 应用进入 Clock 状态；日志无 `refresh chunk buffer alloc failed` / `draw_bitmap ... failed` / cache 回写错误；**屏幕点亮并显示画面（用户目视确认）**。

#### 二次修复（同日）：画面花屏（字节序）

- **现象**：屏幕已点亮出画面，但**彩色画面花屏**（文字清晰 + 背景彩噪），白/黑与文本钟面不暴露。
- **根因**：屏侧 SPI 线上要求 RGB565 **大端（高字节在前）**，本工程全链路（EAF 引擎/帧缓冲/文本栅格）为小端 → 上线前未做 16 位字节序交换，逐像素颠倒。**与 MOE 板 gc9b72 的 20261025 花屏根因同源**（官方实机工程经 `lvgl_port swap_bytes=1` 送达同序）。
- **落地变更**（`waveshare_display.cc`）：分块拷贝时逐像素 `__builtin_bswap16`（帧缓冲 `fb_` 保持小端供 `BlitText` 同域 alpha 混合，**仅在送显处交换一处，勿在别处重复**）；分块行数由 32 改为 **16**（对齐 MOE 板 `kBlockRows`）。
- **教训（写入本台账以防重犯）**：排查"静默黑屏"期间曾据"官方 LVGL 不做字节序交换"这一**误判**删除过交换代码——该结论错误（官方在 `lvgl_port` 层已开 `swap_bytes=1`）。凡本工程自建渲染链路（不经 LVGL）向屏送 RGB565，**一律须在上线前交换字节序**。

## 验收标准原文留档（AC-1~9，旧 `spec.md` 逐条命令原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/board-waveshare-amoled-175c/plan/quickstart.md`；本节保留旧文原始命令作追溯。AC-3/AC-4/AC-8 的修订说明见上面对应工单分节。

- **AC-1（绑 REQ-1）**：`waveshare_network.cc` 命中读 `framework::Provision` 凭据、置含 STA 位的模式、`esp_wifi_set_config(WIFI_IF_STA, ...)` 与起连；且仅在有凭据时起 STA（无凭据不启）。验证：TP-1 结构断言 + TP-2 构建。
- **AC-2（绑 REQ-2）**：命中 `IP_EVENT_STA_GOT_IP` 回调内 `EmitNetworkUp`（`kNetworkUp`）并置 `up_ = true`。验证：TP-1 + TP-2（+ TP-3 真机日志）。
- **AC-3（绑 REQ-3，旧原文）**：命中连接失败路径 `EmitNetworkConnectFailed`（`kNetworkConnectFailed`）（重试上限 / 鉴权失败）。验证：TP-1 + TP-2。【20261020 修订：板级不再直投，判定与补投上移框架（wifi-provisioning REQ-20/21）；现行判据=板级分类/文案/带因断开 + 框架失败补投 + 板级残留负断言空。】
- **AC-4（绑 REQ-4，旧原文）**：命中 `WIFI_EVENT_STA_DISCONNECTED` 回调内 `EmitNetworkDown`（`kNetworkDown`）与重连调用（有限次、退避）。验证：TP-1 + TP-2。【20261020 修订：重连调用归框架计数（kStaMaxRetry=5 上移）；「间隔递增退避」从未落地如实登记；板级残留 `kStaMaxRetry`/`retry_count_` 扫描须空。】
- **AC-5（绑 REQ-5）**：`StartConfigAp()`/`StopConfigAp()` 完成 AP/STA 模式切换（`WIFI_MODE_APSTA` 或停启序列）且互不破坏；`GetApSsid`/`GetApWebUrl` 行为不变。验证：TP-1 + TP-2（+ TP-3 真机）。
- **AC-6（绑 REQ-6）**：配网态（`RequiresProvisioning()==true`）不起 STA；`Init()` 重入且已配网时起 STA 并投链路就绪（与 QEMU 板策略一致）。验证：TP-1 + TP-2。
- **AC-7（绑 REQ-7）**：`components/framework/` 内 `esp_wifi` 计数为 0；设备仅投 `kNetworkUp`/`kNetworkDown`/`kNetworkConnectFailed` 三个标准事件、无新增事件/状态。验证：TP-1 + TP-2。【20261020 注：设备现投 Up/Down 两条（Down 带结构化载荷），ConnectFailed 由框架补投；事件 ID 集合无新增，红线仍成立。】
- **AC-8（绑 REQ-8）**：两块板 `partitions.csv` 含 `assets, data, littlefs` 条目且同名；框架 `storage.cc` 的 `kStoragePartitionLabel`==`"assets"`、`kStorageBasePath`==`"/assets"`；`tools/mkstorageimg/mkstorageimg.c` 的 `BLOCK_COUNT`==分区字节数/4096（8MB→2048），且 `build/assets.bin` 大小==分区大小（8MB）；真机日志无 `partition "assets" could not be found`/`storage init degraded`。验证：TP-4 结构断言 + 构建 + 真机日志（可选）。【20261020 修订：工具路径迁 `main/assets/mkstorageimg/`、写死 BLOCK_COUNT 改 `--size` 推导；QEMU assets 已扩容 0x9E0000（同名契约不变）。】
- **AC-9（绑 REQ-9）**：`waveshare_display.cc` 帧缓冲用 `heap_caps_aligned_alloc(32, ...)`，`Refresh()` 逐行 `draw_bitmap`；真机日志无 `Failed to allocate priv TX buffer`/`send color data failed`/`cache msync skipped (err=258)`。验证：TP-5 结构断言 + 构建 + 真机日志（可选）。【20261101 修订：判据加严为三项硬约束——(a) 送显前 cache 回写（`esp_cache_msync` + `DIR_C2M`，地址/长度 cache-line 对齐）、(b) 分块发送（单事务 ≤ 32KB，默认 32 行/块）、(c) 中转缓冲 `Init()` 期预分配复用（不得运行时分配）；且验收须**真机目视点亮**（原判据只到"日志无报错"，无法识别静默黑屏）。详见本文件 20261101 缺陷修复批次节与组件 spec F-6/AC-9。】

> 新增（20261020_board-waveshare-amoled-175c 补录）：**AC-10** 选板与板级配置结构组；**AC-11** 输入归一 keymap 与旧层残留负断言；**AC-12** PMU 先于显示 + 电源轨序列（检测部分 NOT-LANDED 不判）；**AC-13** 配网协同板级落点组（扫描/连接触发/文案/看门狗/netif 预创建/短路重播）；**AC-14** 显示输出通道组（BlitStrip/FlushFrame/矢量字体/0x51 背光/字体路径负断言）。判据命令见组件 quickstart §3/§4。
