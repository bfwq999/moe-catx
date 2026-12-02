# design.md — digital-human 公共·主纲（设计现状）

> 本文件是数字人组件**总体设计**：设计思想（定调）+ 技术上下文 + 子工程布局 + 宪法门禁 + 复杂度。接口契约 / 数据模型 / 可运行验证分别在 `xiaozhi-esp32-embedded2-api.md` `xiaozhi-esp32-server-api.md` `xiaozhi-esp32-scripts-api.md` `data-model.md` `quickstart.md`；决策历史在 `checklists.md`。本文件只引 spec 的 F/AC 编号、不重写需求语义。
> **宪法符合性：通过**（产出前核对 MUST；冻结后复检通过）

## 1. 设计思想

数字人接管 ESP32-S3 面板、以参数化实时合成引擎（rig/v3）渲染虚拟形象。整体取向：

- **应用层板级无关**：像素格式 / 面板尺寸 / 几何映射 / 送显细节全部收敛在框架 `DisplayDevice` 原语与板级适配器，应用层（`main/digital_human`）只走框架原语、不造新显示后端（F-10）。
- **资源外置 + 双槽热替换**：主题以单文件 XZRG v3 包（RGB565+A8 紧凑 + zlib 压缩）外置，A/B 双槽翻槽热替换、启动回滚兜底。
- **纯逻辑可测**：表情 / 情绪 / 口型 / 聆听语义由零 ESP 依赖模块承载，host 可编译、验收禁人工目视。

关键不变式：① 防撕裂三要素（自有画布合成 / 短写入窗口整帧覆盖 / 送显在途避让上限 300ms 降级不冻结）任何优化不得退化；② 跨子工程契约只在过程文档定义（`xiaozhi-esp32-embedded2-api` ↔ `xiaozhi-esp32-server-api` ↔ `xiaozhi-esp32-scripts-api` ↔ `data-model`），不在代码 / 对话私改。

模块分工：设备侧 `main/digital_human`（引擎壳层 + 纯逻辑 + REPL）经框架 `DisplayDevice` 落屏，板级 `board_qemu` 覆写送显原语；服务端仅提供下载路由 + 下发指令；工具链产出包格式契约。依赖方向 `main → board_<x> → framework` 强制。

**渲染性能与送显优化（设计变更，非需求变更）落点**：送显由整面板推送改为仅推舞台子矩形（`DisplayDevice::FlushFrameRect`，默认退化整屏）、边框仅接管首帧整屏清底、渲染帧预算 100ms→40ms(~25fps)。接口与伪代码见 `xiaozhi-esp32-embedded2-api.md` §1.4 + §2.1，本文件不展开。

**运行主流程**：`human on`（REPL）→ `EnterDigitalHuman("on")` 置接管归属 MANUAL + 呈现态 → RenderTask 循环：`ShouldRender` 门控 → `rig_rule_update` 求值 → `rig_render` 整帧合成自有画布 → 首帧 `Clear` 铺边框 → `FlushFrameRect` 仅推舞台子矩形 → 送显避让 300ms 上限。详见 `xiaozhi-esp32-embedded2-api.md` §2.1。

## 2. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | 渲染内核与纯逻辑模块为 C（零 ESP 依赖、host 可编译）；封装/接线/更新器为 C++；ESP-IDF v6.0.2 |
| 目标平台 | ESP32-S3；QEMU 虚拟板与 Waveshare 1.75C 真机板共用同一应用层（板级无关，F-10） |
| 主要依赖 | 设备侧 `espressif/cjson`；服务端 Python 标准 json；框架 `framework::DisplayDevice`/`NVS`/littlefs POSIX VFS；IDF HTTP 下载 |
| 存储 | 资源文件系统分区（littlefs，单文件包）+ NVS（槽位键）；服务端 `data/xiaozhi/` |
| 测试框架 | host CTest（纯逻辑秒级主闸）+ **QEMU 目标端 UT（显示/渲染/送显相关一律走此栈，`idf.py -DBUILD_TESTS=1` + fork QEMU + Unity）** + 构建 + boot test + QEMU 行为断言；服务端 pytest；工具侧 Python/TS 夹具 |
| 性能目标 | ≥20fps（帧预算 40ms，~25fps）；整帧合成（关闭部件 alpha≈0 跳过）；送显仅推舞台子矩形（数据量降约 40%）+ 边框首帧清底；送显避让上限 300ms（降级路径保留）；资源包 ≤3.0MiB（XZRG v3 压缩后）、**像素常驻 = 紧凑 3B/px（RGB565+A8，解压即常驻，不再展开 4B/px）**、按素材条目分散持有（单块最大 ≤ 单素材 388,800B = w*h*3）；**运行时预算**（20261101）：真实出厂包像素常驻 3.66MiB + cJSON 树解析后释放（0）+ 结构 ≈0.3MiB + 画布 0.52MiB，与系统基线合计须 < 8MB PSRAM |
| 约束（宪法/AGENTS 红线） | ① 应用层板级无关（F-10）；② 依赖方向 `main → board_<x> → framework`；③ 基础设施复用第三方（cJSON/littlefs/HTTP/NVS 显示原语，无自研）；④ 纯逻辑 host 编译、验收禁人工目视；⑤ AI 自启 QEMU 端口 5590–5599 |
| 规模/范围 | rig 内核 + 壳层 + REPL + 7 纯逻辑模块；工具链 3 脚本 + 预览工程；host 测试 21 可执行 / 100+ 用例（含 `test_display_flush_rect` 守护 `FlushFrameRect` 默认退化契约；`test_rig_render_incremental_preview` 守护增量路径 == 预览 golden）；QEMU 目标端 UT 2 套 / 8 用例（`board_qemu/test` 显示送显 4 用例 + `main/test` 渲染 vs 预览 golden + 送显回读 4 用例，后者含嵌入的 1.05MB golden 包）；跨 embedded2/server/scripts 三子工程 |

## 3. Project Structure（本组件涉及的子工程）

| 子工程 | 目录 | 设计份 |
| --- | --- | --- |
| 设备固件 | `xiaozhi-esp32-embedded2` | `xiaozhi-esp32-embedded2-api.md`（接口 / 显示通路 / 渲染循环） |
| 服务端 | `xiaozhi-esp32-server` | `xiaozhi-esp32-server-api.md`（下发 / 路由 / 跨仓契约） |
| 资源工具 | `xiaozhi-esp32-scripts/make_human_assets` | `xiaozhi-esp32-scripts-api.md`（打包 / 部署 / 校验产物格式） |
| 公共（跨子工程） | — | `data-model.md` `quickstart.md` `checklists.md` |

## 4. 宪法符合性门禁

- [x] specify/ 为组件长期设计现状、就地维护；本次渲染性能优化属设计变更、实现先行已回写设计（2.1 顺序偏差见 `tasks.md` 留痕）；实现与验证状态见 spec「验证状态汇总」。
- [x] 应用层无板型常量（AC-61 静态六项全绿）；框架显示接口仅本次性能优化轮新增 `FlushFrameRect` 原语（默认退化整屏、不影响其它板，见 `xiaozhi-esp32-embedded2-api.md` §1.4）。
- [x] 跨子工程契约全部落过程文档（`xiaozhi-esp32-embedded2-api` ↔ `xiaozhi-esp32-server-api` ↔ `xiaozhi-esp32-scripts-api` ↔ `data-model`）。
- [x] 基础设施复用：cJSON / littlefs POSIX VFS / IDF HTTP / 框架 DisplayDevice·NVS；无自研简化版。
- [x] AC 可自动判定；TP 全覆盖（单元测试从 `./spec.md` 的 AC 派生 + 跨单元集成见 `./integration-test.md` 的 IP/IT）；host 主闸 + 构建 + boot test + QEMU 行为断言 + server pytest 五路证据。
- [x] 本需求（20261028_dh-pack-shrink）无损压缩换代：复用 ESP-IDF 内置 zlib（基础设施复用、无自研简化版），包格式 version 2→3、像素 RGB565+A8 紧凑存储 + zlib 压缩，不引入新自研能力；复杂度表整表 N/A。

## 5. 复杂度与自研合理性

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| （无） | 本组件未自研任何基础设施类能力 | 全部复用成熟组件（cJSON/littlefs/IDF HTTP/框架显示与 NVS）；整表 N/A |

**已知限制（跨子工程聚合，未闭环）**：
1. 真机 GC9B72 整帧后端暂缺（`dh_display_gc9b72()` 返回 NULL → 降级无渲染），需按「stage 整帧分块推面板」重写；
2. ~~真机 175c（16MB flash）装不下 5.06MiB 包 + 时钟 + 字体（需压缩或外挂）；~~ **[已解-20261028]** 包格式换代为 XZRG v3（RGB565+A8 紧凑 + zlib），压缩后 ≤3.0MiB，175c 资源分区可容纳 包 + 时钟皮肤 + 字体（AC-74）。
3. QEMU 虚拟面板无图形消费者 → 无人工目视，但**像素级断言已可在 QEMU 上跑**（`main/test` UT 回读面板帧缓冲 + 嵌入 golden 包）；真机 fps/目视仍缺；
4. 连续热替换 PSRAM 峰值（真机 8MB 更敏感，不足时按 F-8 安全降级）；
5. 上游堆越界写点未定位（直接崩溃路径已消除，残余风险待长跑回归）；
6. V18 QEMU 夹具热替换回归未补（REPL 无主题包上传通道，改用 `human update` HTTP 链）；
7. **多主题切换的用户侧链路尚未在真实设备上闭环**：本次（20261030_dh-multi-theme）打通了「服务端登记 → 移动端列表/选中 → 向默认设备下发」上半程，设备侧下载/校验/翻槽/热替换属既有闭环（IP-3/IP-6），但真实设备在本环境不可达，切换后设备是否真换脸仍待 ⑥ 人工或有设备环境补跑（不伪造 PASS）。
8. **8MB PSRAM 上的运行时余量仍偏紧（20261101 部分收敛）**：像素常驻由 4.87MiB 降至 3.66MiB、cJSON 树 0.6MiB 改为解析后释放，合计腾出约 1.8MiB；但与系统基线（LVGL/帧缓冲/WiFi/字体/时钟皮肤）合计后余量仅约 0.6MiB。若真机复跑仍不足，下一步方向为**素材分辨率瘦身（打包侧）**或**像素 2B/px（丢 alpha）**两选一，均涉及画质取舍，须单独立项并重新裁决。

## 6. 增量：多主题仓库与用户端切换（20261030_dh-multi-theme）

- **要解决的问题**：此前服务端只有一个主题资源文件、移动端没有数字人入口，「能否存在第二个主题」与「用户能否切换」两件事都无法验证；本次把主题从「一个文件」变成「一份登记多个主题的仓库」，并在用户端给出列表与切换入口。
- **范围边界**：只动链路两端（服务端仓库与接口、移动端列表与切换）与工具链的「主题源生成 + 部署登记」；**不改引擎、不改设备侧更新闭环、不改既有下载契约**——设备拉到包之后的行为完整复用 F-8。
- **关键取舍**（理由详见 `checklists.md` 本需求已闭环分节）：清单按索引登记而非目录扫描（清单语义确定，不被临时文件污染）；新主题资源文件平铺而非子目录（保既有下载路由白名单语义不变）；第二主题程序化生成而非复制美术（可复现、不制造同源副本）；出厂主题资源连带换代为现行包格式（旧格式包在设备加载期已明确拒绝，不换代则「切回出厂主题」必然失败）。
- **Project Structure 增量**：`xiaozhi-esp32-scripts/make_human_assets/` 下新增 `tools/gen_robot_theme_src.py` 与 `themes/robot/`；服务端 `core/api/xiaozhi_handler.py` 增加按标识的清单/封面/切换处理并在 HTTP 服务器注册路由；移动端在既有「风格」页增一区块，两个请求封装与响应类型集中在 `src/services/api.ts`。
- **自研合理性**：无新增自研基础设施——打包复用 `pack_rig.py`、下发复用既有下行消息通道、存储用文件系统索引、移动端复用既有列表与错误处理范式，符合「基础设施优先复用」门禁。

## 7. 增量：REPL human clock 进入钟表应用（20261101_repl-enter-clock）

- **要解决的问题**：开发期需在 REPL 手动把前台应用切到钟表（例如从数字人接管态交还、或验证钟表应用入口），此前只有 `wake` 进入会话、无手动进入钟表的命令。
- **范围边界**：只加 `human clock` 一个 REPL 子命令 + 应用层 `EnterClockApp()` 入口 + `kEnterClock` 状态机事件；**不**改钟表应用自身、不改数字人接管策略、不引入进入其它应用的通用命令（见 `spec.md` F-14 范围段与 app-manager F-12）。
- **关键取舍**：进入钟表复用既有的"事件 → 状态机 → AppManager Start/Resume"单一入口（与 `wake` 一致），不留"直接调 `AppManager::StartDefault(kClock)`"旁路；数字人手动接管态下先 `EnterDigitalHuman("off")` 交还画面再进入，避免与钟表抢帧缓冲（详见 app-manager design §10）。
- **自研合理性**：无新增自研基础设施——复用应用事件总线、`AppStateMachine`、`AppManager` 既有机制。

## 8. 增量：像素按需展开（20261102_dh-lazy-pixel）

- **要解决的问题**：2026-11-02 崩溃复盘的第二问题——① 修好关 cache 断言（`tcp_receive`/`ssl_receive` 栈回片内，见 embedded2 AGENTS.md「内存与任务栈纪律」例外条 + transport/esp-ml307 侧修复）后，数字人仍因**像素装载期全量展开常驻**而降级无画面。实测出厂级主题 106 素材展开总量 ≈4.87MB（`sum w*h*4`，单素材峰值 518400B 已符合 AC-70），叠加画布 `stage_`+`clip_buf_`（各 ≈0.5MB）后接管峰值 ≈5.9MB，8MB PSRAM 扣常驻后余量 ≈5.5MB → 装载中途 `ESP_ERR_NO_MEM`（AC-70 注释预言的「总量不足」失效，非「连续块不足」）。
- **机制**：装载阶段每素材**只保留压缩字节流**（RGB565+A8+zlib，量级≈包体积），不再展开；`images[i].rgba` 首次取用前置 NULL。渲染合成经新访问器 `rig_image_pixels(t, idx)` 取像素——首次访问时从常驻压缩流经**同一** `inflate_to_rgba8888` 展开、写入 `images[idx].rgba` 并计入缓存字节；展开缓冲按主题级预算 `pix_cache_budget` 持有，超限按 LRU（`pix_stamp` 单调时钟）释放最旧展开缓冲（置回 NULL），下次取用重展开。分配失败时兜底「淘汰其余全部 → 重试单素材展开」，保证渲染不因预算判断失误而崩。
- **持有结构（详见 `data-model.md` §2）**：`RigTheme` 新增 `comp_bufs[]/comp_sizes[]`（压缩常驻；流式模式独立 rig_alloc、`comp_borrowed=false`；内存模式指针落在 `pack_buf` 内、`comp_borrowed=true` 不单独 free）、`pix_bufs[]`（语义改为「已展开缓存」，装载后全 NULL）、`pix_cached_bytes/pix_cache_budget/pix_stamp[]/pix_clock`。
- **关 cache 红线兼容**：展开发生在渲染任务（`kPsramOnly` PSRAM 栈）上，压缩字节流已常驻 RAM，取像素只 `heap_caps_malloc(SPIRAM)` + inflate，**不读 flash**（不关 cache），故不触碰 ① 那条红线。装载（读 littlefs）仍在接管边沿、且经 ① 修复后落片内栈的接收任务上触发，语义不变。
- **预算取值**：默认常量（2 MiB 级，覆盖典型工作集）；固件 `EnsureLoaded` 装载成功后按实测空闲 PSRAM（留余量）经 `rig_theme_set_pixel_cache_budget` 调整；渲染端「分配失败即全淘汰重试」使预算即使估偏也不崩（退化为重展开开销）。真机最优预算值待硬件复核微调（不伪造 PASS）。
- **关键取舍 / 备选被否**：
  - 备选 A「常驻 565+A8（3B/px）、blit 内逐像素展开」：省 25% 仍超容（3.65MB+1MB）、且热路径逐像素解码损帧率——否。
  - 备选 B「装载后从 flash 现读现展开」：渲染任务 PSRAM 栈读 flash 即命中 ① 关 cache 断言——否（故压缩字节流必须常驻）。
  - 备选 C「不建 `clip_buf_`（省 0.5MB）」：边际收益小、脆弱——非根治，仅保留其「失败退化为整舞台推送」既有降级。
- **验证口径**（对应 AC-83/AC-84，全 host 可判，无需真机）：mock 分配器证「装载峰值=压缩常驻」；懒展开像素逐字节 == 整量展开；预算淘汰后重取等价；`test_digital_human_render_consistency` golden 回归不退化（懒展开与预览真值一致）。既有读 `images[].rgba` 的装载/等价类测试改用 `rig_theme_materialize_all`（仅测试/开发机全量展开入口）先行展开再比对。
- **自研合理性**：不新增基础设施——复用既有 `inflate_to_rgba8888`/`rig_alloc`/zlib；LRU 缓存为纯逻辑、可 host 测。

## 9. 增量：主题描述 cJSON 树解析期归还（20261104_dh-json-release）

- **要解决的问题**：rebase 整合时 `20261101_dh-psram-budget` 整条被「已被懒展开取代」而丢弃，但其中「结构解析完成即释放 cJSON 树」与像素常驻形态正交、仍适用于当前基线。基线 `rig_pack.c` 把 `t->json` 留到 `rig_theme_free` 才释放，出厂主题约 9,000+ 节点、上万小块、≈0.6MiB 常驻 PSRAM，既是白占也制造碎片。
- **机制**：`parse_check()` 在 `parse_commands()` 成功、且进入素材压缩流装载之前，调用 `rig_json_delete(t->json)` 释放整棵树并置 `t->json = NULL`；此后失败路径的 `rig_theme_free` 因 `if (t->json)` 判空而跳过，不会重复释放。所有字符串已由 `dup_str` 复制进 rig 结构，释放后结构完整可查。
- **范围边界**：只动 `rig_types.h/.c`（暴露内部接口）与 `rig_pack.c`（释放时机）及 host 回归锁；不改 XZRG v3 包格式、像素常驻形态、懒展开/LRU、渲染语义、画布与送显路径、更新/双槽/热替换语义。
- **关键取舍**：复用 `rig_types.c` 已有的 `json_delete_with_rig_hooks`（窗口内把 cJSON hooks 指向 rig 分配器再 `cJSON_Delete`，离开窗口恢复默认，保证跨固件 PSRAM / host libc 分配器配对释放），把它包成 `void rig_json_delete(void*)` 内部接口，而非像旧提交那样在 `rig_pack.c` 复制第二份；避免两份 hooks 切换逻辑漂移。
- **验证口径**（对应 AC-85，全 host 可判）：`test_rig_pack_v3` 新增带 AC 号的用例，用 `make_v3()` 合成包调真实 `rig_pack_load`，断言 `t->json == NULL`、`rig_theme_find_param(t, "P") >= 0`、部件/表达式按名可查；既有装载/等价类/golden 用例全绿证渲染输出未变。
- **自研合理性**：无新增基础设施——复用既有 cJSON、`rig_alloc/rig_free` 与 `rig_theme_free` 生命周期，新增能力仅是「释放时机的可回归断言」。

> 变更记录：`20261104_dh-json-release` 新增 §9 与 AC-85；起因是把被取代需求里正交的内存收益按需求名一刀切丢弃，本轮按「先文档后实现」回补，不改既有 §8 懒展开设计。
## 10. 增量：主题包预览与选择界面（20261106_dh-expr-pack-ui · 设计对齐与落点）

> 需求侧 CHK-1~4 已闭环（见 `./checklists.md`，SP-CHA-28）；本节记录实现落地前的**设计对齐决策**（实现期盘点发现的三处跨组件事实对齐），均已回写对应设计份。

- **范围边界**：移动端 ExprPacks/Expr 双页（Moe-Cat 外壳内归属屏）+ 服务端清单/下发/进度受理/`t_user_theme` + 设备侧下载进度上报 + scripts 预览图生成；设备侧渲染/切换闭环（F-1/F-2/F-8）零改动。
- **对齐决策 ①（响应包络换代，SP-CHA-28）**：本增量把 `/xiaozhi/xiaozhi/list`、`/xiaozhi/xiaozhi/update/{id}` 纳入 moecat-app server 份 §2.3「归属需求交付业务屏时增量纳入统一响应体」义务——移动端 Moe-Cat 域统一请求封装把非 `{ok,...}` 体归一为 `SERVER_ERROR` 失败态（`normalizeResponse`，已交付实现），不做服务端改造则页面永远拿到失败态；客户端映射方案已被 moecat 份 CHK-19① 显式否决。故两端点响应包络换代为 `{ok, code?, message?, data?}`：清单 `data=[清单项]`（`themes` 同义键随包络退役，唯一旧消费方为不可达旧屏）；下发成功 `{ok:true,data:{theme_id}}`、失败 `{ok:false,code,message}`，码值按 moecat 份 §4.1 码表登记（`NOT_FOUND`/`NO_DEVICE`/`NO_DEFAULT_DEVICE`/`DEVICE_OFFLINE`/`PUSH_FAILED` 加行；缺参 `BAD_REQUEST` 归一为既有 `INVALID_PARAM`）。清单语义（索引登记项、置顶、空清单 200）与下发语义（四失败分支不下发、成功写 `t_user_theme`）不变。
- **对齐决策 ②（鉴权白名单，SP-CHA-29）**：moecat-auth 统一鉴权中间件（fail-closed）上线后，`/xiaozhi/xiaozhi/*` 默认全部要求 JWT——其中三条路由在物理上不可能携带 Bearer，须白名单放行：`download/`（设备侧下载，设备无 JWT，放行=恢复 F-8/AC-27 既有匿名语义，否则设备主题下载 401）、`asset/`（移动端 `<Image>` 按 URL 加载，无鉴权头通道）、`list`（§1.6 契约为可选登录态，匿名可用）。`update/` 保持受保护（401 统一响应体与码表一致）。此为 moecat-auth 交付引入的既有缺陷修复（未放行时设备链路已断、无测试覆盖——单测直构 handler 不过中间件），随本增量一并落地并补「中间件在位时 download 匿名可达」的 L2 断言。
- **对齐决策 ③（移动端落点与消费形态，SP-CHA-28）**：屏落 Moe-Cat 域（`src/moecat/dh/`，页面文件 + 清单项类型声明），`nav/registry.ts` 追加 `ExprPacks` 行（22→23 屏）并把 `Expr` 行归属改判 `20261106_dh-expr-pack-ui`（component 接线）；首页「表情库」入口卡导航目标 `Expr` → `ExprPacks`（`home/EntryCards.tsx`）。消费走统一请求封装 + 统一响应体；颜色取机制层 tokens（CHK-4）、文案走 `t()`/`useText()` 键登记、零主题/表情 ID 字面量（AC-91）。
- **预览图生成方案（AC-94）**：沿用 `tools/make_theme_cover.py` 既有路线——零第三方依赖（`pngio` + 参数化合成）、部署时随包生成、用途为移动端辨识度缩略、**不追求与设备渲染逐像素一致**（同封面工具显式声明的口径；像素级一致性无 AC 要求，设备端渲染才是权威）。生成器解析主题 `bindings`（param→part→prop 的 map/curve 模型）按表情参数（M 级）解析部件帧替换/透明度/摆位，无法解析的绑定回退首帧摆位（同封面兜底）。预览图不进设备 bin（打包白名单外）、随 `--deploy-server-data` 部署到主题根目录 `previews/` 并登记 `index.json` `expressions[].icon`；生成失败须使部署失败（不留半登记态，scripts 份 §1.9）。
- **Project Structure 增量**：server（`core/api/xiaozhi_handler.py` 清单/下发/asset、WS 进度受理、`core/user/models.py` + `sql/migrations/` + `sql/schema.sql` 的 `t_user_theme`、`core/api/auth_middleware.py` 白名单 3 前缀）；embedded2（F-8 更新状态机进度上报出口，`main/digital_human/` 更新链路）；scripts（`make_human_assets/tools/make_expr_previews.py` 新增 + `make_human_assets.py` 部署链挂接 + 索引登记 `expressions`/`status`/`member_only`）；mobile（`src/moecat/dh/` 新域 + `nav/registry.ts` + `home/EntryCards.tsx` + i18n 键登记 + `__tests__/xiaozhi_expr_pack.test.tsx`）。
- **自研合理性**：无新增基础设施——表迁移复用工程既有 Flyway 风格纯 SQL 机制、WS 上行复用既有设备消息通道、预览合成复用 `pngio` 既有零依赖路线、移动端网络/状态/文案复用 Moe-Cat 机制层既有设施；不引入任何第三方新依赖。
- **实现期补记（SP-CHA-28 续）**：试看单表情落新路由 `GET /xiaozhi/xiaozhi/preview/{theme_id}/{expr_id}`（server-api §1.10）——app 侧原无任何可触发单表情下发的既有路由（`/xiaozhi/emoji/preview` 为图片浏览语义），按「设备侧零改动、复用 send_emote 命令族」的冻结意图新增；`expressions[]` 增 `icon_url` 绝对地址（与 cover/cover_url 同款约定）。

## 10. 增量：接管水位门禁右尺寸化（20261108_dh-gate-rightsize）

- **要解决的问题**：2026-11-08 真机日志——首次接管成功（`空闲=4007672 最大块=3997684`），交还释放后总量回升但最大连续块塌到 `2228212`（时钟 ~1.3MB 皮肤 + 0.52MB 画布被 Pause 后未退、钉在堆中部制造碎片）；第二次接管被 `EnsureLoaded` 门禁拒掉（`最大连续块=2228212 < 底线 2252800`，差 ~24KB）→「降级为无渲染」，数字人第二次唤醒不出画。根因：旧门禁 `kLoadFloor=2200KB` 要求「**最大连续块** ≥ 整工作集（画布 0.52MB + 包 1.16MB + 余量）」，是整包一次性驻留时代标定的不变量；20261026 改流式逐素材装载（AC-70）、20261102 改懒展开（AC-83）后，装载**单次分配峰值已降到单素材展开 518400B**，真实失效模式是 design §8 预言的「**总量不足**」而非「连续块不足」——门禁却仍按连续块卡整工作集，口径与装载机制错配。
- **机制**：水位判定抽零依赖纯函数 `main/digital_human/include/dh_load_gate.h`（`app::dh_load_water_ok(free_psram, largest_block)`，与 `dh_display_gate.h` 同范式，host 可直测）。放行须两道底线**同时**满足：
  - **总量底线** `kLoadTotalFloor = 2200KB`：空闲 PSRAM ≥ 工作集（画布×2 ≈0.52MB + 压缩常驻 ≈1.16MB + 运行余量）。沿用旧门禁的工作集估算量级，但**改作用于空闲总量**（承载「总量不足」失效）。
  - **连续块底线** `kLoadContigFloor = 768KB`：最大连续块 ≥ 最大单次分配（AC-70 单素材展开峰值 518400B + ~250KB 余量；亦覆盖画布单块 259200B）。**不再要求连续块容纳整工作集**（承载「连续块不足」失效）。
  `EnsureLoaded` 改调该纯函数；拒绝日志同时打印空闲/最大块与两道底线（旧日志只打连续块单底线，真机难辨是哪道不足）。
- **范围边界**：只右尺寸化门禁判定与其诊断日志；**不**改时钟 Pause 释放时序（碎片根源，登记为后续候选）、**不**改像素缓存预算算法（§8 既有 `free - canvas - margin` 上限 3MB）、**不**改包格式/双槽/热替换/送显。门禁右尺寸化后，真机快照（空闲 5.39MB / 最大块 2.13MB）两道皆过 → 第二次接管放行；即便碎片仍在，流式装载也能在 2.13MB 最大块下逐素材装入（单素材 ≤518400B）。
- **关键取舍 / 备选被否**：
  - 备选 A「修时钟 Pause 可靠释放以消除碎片」：根治碎片但触碰时钟生命周期时序（join 预算/在途帧），改动与回归面大；用户拍板本轮先做门禁右尺寸化——否（本轮）。
  - 备选 B「直接把 kLoadFloor 调小到 2100KB 绕过」：仍是单一连续块门禁、未对齐流式装载真实约束，下次碎片再重一点又会被拒，且无法区分总量/连续块两类失效——否（治标）。
  - 备选 C「门禁完全去掉连续块检查」：单素材展开仍需一块连续 518400B，最大块连单素材都放不下时流式装载必中途 NO_MEM（AC-70 已证）；保留连续块底线（匹配单素材）才能快速失败给可解释诊断——否。
- **验证口径**（对应 AC-86，全 host 可判）：`test_dh_load_gate` 注入边界值——真机第二次接管快照（5654436 / 2228212）放行（旧门禁此快照 FAIL，精确复现）；总量 < 2200KB 拒；最大块 < 768KB 拒；常量自洽（连续块底线 ≥ 518400B 且 < 总量底线）。既有 `test_digital_human_memory`/装载等价类用例复跑无回归。
- **自研合理性**：无新增基础设施——复用既有纯函数门禁范式（`dh_display_gate.h`/`digital_human_gate.h`）与 heap_caps 查询；新增能力仅是「与流式装载对齐的双底线判定 + 可回归断言」。

## 11. 增量：渲染资源并发生命周期不变量（20261109_dh-render-uaf）

- **要解决的问题**：QEMU 唤醒会话日志出现 `Core 1 LoadProhibited` 于 `rig_render_clip` —— 同一主题被完整装载两次（两次 `loaded` + 预算 `2798496 → 2191240` 与 `free - canvas - 1MB` 公式吻合），`theme_load_file()` 成功时先 `theme_unload()` 释放旧主题，而渲染任务仍处呈现态并持有文件级静态指针 `g_theme/g_rule/g_scratch`，`g_rule->t` 与行为状态也指向主题内存 → 释放后堆复用，`&t->parts[pi]` 成低地址野值，读 `p->columns.n` 踩空。既有握手只覆盖 `Unload()` 交还路径；`EnsureLoaded()` 幂等靠普通 bool 且无互斥；`ReloadTheme()` 用 `SetPresenting(false)` + 固定 302ms 延时替代同步。伴生问题：画布覆盖式重分配泄漏约 518400B。
- **机制（方案 A）**：① 把 `unloading_/render_idle_` 握手提升为覆盖全部卸载/重建路径的共同前置——先关闭呈现态 → 等渲染任务自报空闲且无在途帧 → 置空引擎全局指针 → 才允许 `theme_unload()` / `BuildRuntime()` → 重建完成后恢复呈现态；② `EnsureLoaded` 从幂等判定到状态置位全程互斥，重分配画布前释放旧缓冲；③ `theme_load_file` / `theme_load_from` 的「卸载→挂载」纳入同一临界区，失败路径清 `g_theme`；④ `rig_render_clip` 补入口结构一致性校验，不满足即按既有失败语义「置零脏区 + 返回负值」；⑤ `play` / 音频能量写入与渲染帧读同一运行时，沿用现有非阻塞口径，本轮不引入全链路锁（见 DEC-2）。
- **范围边界**：只动设备端数字人组件的生命周期同步、引擎入参防御与其回归测试；不改主题包格式、A/B 双槽、热替换用户可见语义、送显原语、服务端 / 移动端 / 打包工具；不改时钟 `Pause` 释放时序（§10 已登记为后续候选）。
- **关键取舍 / 备选被否**：
  - 备选 B「主题双缓冲 + 引用计数 + 全链路锁」：根治所有窗口，但牵动 `rig_rule`、口型驱动、消息与音频回调，回归面大且易引入死锁——否（本轮），列后续增强。
  - 备选 C「仅加空指针判断 + 表情转发去重」：把 LoadProhibited 变成「永久不出画」，且 `ReloadTheme` 窗口仍在——否（治标）。
  - 备选 D「把固定延时加长」：不消除竞态，只降低命中概率——否。
- **验证口径**：host 纯逻辑单测锁「是否允许重建 / 并发进入」判定与引擎非法入参表；QEMU IT（真实渲染任务 + 真实主题包）在呈现态注入热替换 / 二次接管并并发驱动表情与音频，断言无 panic、装载计数为 1、内存漂移 ≤ ±4KB；真机烧录复核为条件项，本环境不可达时记 `SKIPPED(env)`，不伪造 PASS。
- **自研合理性**：无新增基础设施——复用既有 `unloading_/render_idle_` 握手、原子标志与既有失败语义（负值 + 脏区置零），不引入新第三方组件。
- **D-CHA-01** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 design §11 / embedded2-api §3.3 / integration-test IP-14·IT-14 ｜ 原因：运行日志暴露既有 SPEC 未约束的并发生命周期边界 ｜ 对端需求份回写：`spec.md` F-1 AC-97、F-12 正文与 AC-95/AC-96（F-CHA-01）｜ batchId `20261109_dh-render-uaf-01`。
- **卡点裁定（2026-11-09 用户「按推荐进行」）**：CHK-1 不纳入时钟 `Pause` 释放时序；CHK-2 以 host 单测 + QEMU IT 为第一事实源（真机烧录复核记 `SKIPPED(env)`）；DEC-1 采纳候选 A（复用 `unloading_/render_idle_` 握手 + `EnsureLoaded` 全程互斥），B 列后续增强、C 否决；DEC-2 只做合成入口结构一致性校验、逐部件热路径不加锁。四条答复已回写本节、`xiaozhi-esp32-embedded2-api.md` §3.3 与 `spec.md`，确认区分节已删空移除，契约冻结。

## 12. 增量：主题资源开机长驻装载与轻量交还（20261110_dh-resident-load）

- **要解决的问题**：数字人资源「接管边沿装载、交还释放」使每次唤起都重走 littlefs 读包（1.16MB）+ cJSON 解析（~9000 节点、瞬时 0.6MB）+ 结构复制 + 压缩流装载 + 画布/运行时建立；且交还→再接管的卸载/重装循环是 2026-11-08（门禁误拒第二次接管）与 20261109（UAF）两类缺陷的共同温床。20261102 懒展开（装载峰值=压缩常驻）与 20261108 门禁右尺寸化之后，稳态占用 ≈2.0MB（压缩流 1.16 + 结构/运行时 0.3 + 画布 0.52），8MB PSRAM 上与时钟皮肤（1.3MB）共存余量充足（真机快照：开机 3.82MB / 稳定态 5.39MB 空闲）——整包时代的「超容」前提已失效，长驻成为更优解。
- **机制**：① 开机预装载——`kBootComplete` 经应用通配订阅投递 `kDigitalHumanPreload` 应用事件，由片内栈事件循环任务（fw_evt，16KB 片内栈）执行 `EnsureLoaded()`：与接管路径**同一入口**、同一水位门禁（AC-86）、同一互斥/幂等（AC-95）；时序由事件队列顺序保证——kBootComplete 分发中状态机 handler 先投 kMainStateChanged（驱动 AppManager 启动钟表装载皮肤），预装载事件后投、后处理，故装载发生在时钟皮肤之后（U-1 假设，QEMU 启动日志核实，不符则改显式等待钟表就绪）。② 轻量交还——渲染任务空闲分支的交还释放由全量 `ReleaseResources` 改为 `ReleaseVolatile`：仅清 LRU 展开缓存（新 rig API `rig_theme_evict_pixel_cache`，纯内存动作、PSRAM 栈任务安全），保留压缩流 + 结构 + 画布 + 运行时；`loaded_` 保持 true，后续 `EnsureLoaded` 幂等早退（零装载唤醒）；交还完成回调机制不变。③ 热替换（ReloadTheme）路径不变：仍经 `ReleaseRuntimeGlobals` + `theme_load_file` 卸旧装新，替换后回到长驻形态。④ 预装载失败（门禁拒绝/装载失败）仅告警、不阻断启动，回退既有延迟装载语义。
- **内存账目**（对照真机快照，8MB PSRAM）：长驻稳态净增 ≈2.0MB；开机装载后空闲 ≈1.8MB（LRU 预算自动回落 256KB 下限——2026-11-03 真机曾以装载后空闲 207KB 正常渲染，包络内）；稳定态空闲 ≈3.4MB；渲染峰值与现行一致（LRU 动态预算钳制 ≤3MB）。
- **关键取舍 / 备选被否**：
  - 备选 A「仅常驻压缩流+结构、画布仍按需」：省 0.52MB 但保留交还/接管画布分配窗口与「资源归位前画布分配失败」缺陷类（2026-11-07 复盘），收益小、保留风险——否。
  - 备选 B「开机全量展开像素常驻（3.66MB）」：抵消懒展开全部收益且顶穿预算——否。
  - 备选 C「维持现状、仅加速装载（缓存文件句柄/mmap）」：装载解析时间仍在，卸载/重装缺陷温床仍在——否（治标）。
- **范围边界**：不改包格式、双槽、热替换语义、送显路径、水位门禁常量、像素预算算法；时钟 Pause/Resume 释放时序不动（长驻形态下无重装载窗口，时钟碎片不再威胁数字人装载）；服务端 / 移动端 / 工具链零改动。
- **验证口径**（AC-98~100）：QEMU IT-15（boot 预装载 + on/off/on 序列：装载计数恒 1、交还后空闲不出现 ≈2MB 级回升、二次接管首帧出画、无 panic）+ host `test_dh_resident`（清缓存后逐素材重取逐字节等价 + 记账归 0 + 重取重填）+ L2 启动链路既有断言全绿（装载日志先于接管）。
- **自研合理性**：无新增基础设施——复用既有 `EnsureLoaded`/握手/门禁/事件总线/统一任务门面；新增能力仅「清缓存 API + 预装载事件 + 轻量释放路径」，均可 host/QEMU 自动判定。
- **D-CHA-02** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 design §12 / embedded2-api §3.4 / integration-test IP-15·IT-15 ｜ 原因：用户需求「开机长驻避免唤起慢」经内存测算确认可行，装载生命周期口径换代 ｜ 对端需求份回写：`spec.md` F-12 正文改写 + AC-69 改写 + AC-98~100（F-CHA-02）｜ batchId `20261110_dh-resident-load-01`。
- **执行口径（2026-11-10）**：用户指令「SPEC 回流后，无需确认设计，直接进入实现」——本节 DEC 按推荐裁定留痕（详见 `checklists.md` 本需求分节），契约随本轮落盘即冻结，直进 ③ IMPLEMENT。

## 13. 增量：下行口型自适应能量归一化（20261111_dh-lipsync-agc）

- **要解决的问题**：用户 2026-11-11 报「嘴型不跟声音同步、只是偶尔开口」——根因为 `voice` 行为采用固定绝对区间 `[rms_min,rms_max]=[0.04,0.5]` 连续映射，而真实下行 TTS 解码后 RMS 普遍落在 0.02~0.15，落在该区间极低端，`open=(rms-0.04)/(0.5-0.04)` 长期≈0（`MouthShape`≈0~1，几乎闭嘴），仅偶发峰值才推高 → 表现"偶尔开口"。绝对电平对 TTS 响度/音色/增益敏感，换音色又失准。
- **机制（方案 A，与 `spec.md` AC-101 一致）**：在 `MouthDriver`（`dh_mouth_driver.c` 的 `mouth_driver_feed_audio`）对逐块下行 RMS 做**自适应能量归一化**——维护慢速跟踪的「能量尺度」`env_max`（慢速峰值：`env_max = max(decay·env_max, rms)`，`decay` 按块时长推算、半衰期约 0.5~1s），归一化 `norm = rms / max(env_max, ε)`（ε 防零），再经既有延迟线（`kMouthLatencyMs`）回退后喂 `rig_rule_feed_audio`。`voice` 行为区间固定为 `rms_min=0 / rms_max=1`（theme.json），弃用 `bands`（连续模式本就忽略 bands）；`rig_rule` 的 attack/release 包络保持不变（与归一化正交）。归一化使无论 TTS 响度高低，嘴型开合都饱满且反映当前语句相对强弱。
- **关键取舍 / 备选被否**：
  - 备选 B「滑动均值/标准差 z-score」：对语音突发能量鲁棒性略好，但需维护均值与方差双状态、短句首包易过冲——否（本轮）。
  - 备选 C「只收窄 theme 绝对区间到真实分布」：治标，换 TTS 响度/增益仍失准——否（用户已选治本 AGC）。
  - 备选 D「在 rig `voice` 行为通用层做归一化」：牵连 REPL `speak` 合成路径语义（其合成 RMS 已落在 [0.04,0.40] 设计区间），牵连面大——否（收敛到 MouthDriver 下行专有路径，DEC-1）。
- **范围边界**：只改下行口型驱动的能量预处理（`MouthDriver`）+ theme.json `voice` 行为区间；不改上行聆听（AC-66/AC-67）、不改 `talk:start/stop` 二值激活、不改延迟线语义、不改 `dh_speak_synth_rms` 合成路径（仍走 [0.04,0.40] 落在 [0,1] 内）；服务端/移动端/打包工具零改动（theme.json 属主题资源，行为侧回本组件 spec）。
- **验证口径**（对应 AC-101）：host 单测 `test_digital_human_mouth_pipeline.cc` 注入恒定低 RMS（0.03）断言归一化后开合度接近满幅、跨响度高/低切换平滑；QEMU IT-16（`run_dh_lipsync_it16.sh`）真实下行音频能量注入（高/低响度两段）断言 `MouthShape` 跨响度饱满一致、无"偶尔开口"；既有 AC-20/AC-55/AC-66/AC-67 单测复跑不回归。
- **自研合理性**：无新增基础设施——复用既有 `MouthDriver` 延迟线与 `rig_rule` voice 行为；新增仅一个标量状态 `env_max` 与一次除法，零第三方依赖。
- **SPEC-CHA-01** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 design §13 / spec.md F-6 AC-55·AC-101 / integration-test IP-16·IT-16 ｜ 原因：运行实测暴露既有 SPEC 未约束的"绝对电平敏感导致口型偶发开合"边界 ｜ 对端需求份回写：`spec.md` AC-101 + AC-55 修订（F-CHA-01）｜ batchId `20261111_dh-lipsync-agc-01`。
- **执行口径（2026-11-11）**：用户裁定 CHK-1 与 DEC-1~5 **全按推荐采纳**——① 范围收紧（仅 MouthDriver 能量预处理 + theme.json `voice` 区间，不动上行聆听 / talk 二值 / `dh_speak_synth_rms` / 服务端 / 移动端 / 打包工具，CHK-1）；② 归一化落 `MouthDriver` 层（DEC-1=方案 A）；③ 慢速峰值跟踪算法（DEC-2=方案 A）；④ theme `voice` 区间固定 `rms_min=0/rms_max=1`、显式弃用 `bands`（DEC-3）；⑤ 延迟线保持 `kMouthLatencyMs=60`（DEC-4）；⑥ 测试口径 host 单测（`test_digital_human_mouth_pipeline.cc`）+ QEMU IT-16，既有 AC-20/55/66/67 复跑不回归（DEC-5）。确认区分节按「回写即删」纪律删除，契约随本轮落盘冻结，直进 ③ IMPLEMENT。裁定台账见 `specs/changes/20261111_dh-lipsync-agc/requirement.md`。

## 14. 增量：下行口型音画同步时序修复（20261112_dh-lipsync-sync）

- **要解决的问题**：用户 2026-11-12 报「嘴型和声音还是没同步」——AC-101 修复的是响度归一化（嘴不动），未触及**对齐时序**。取证两处确定性缺陷，均使**嘴恒定超前于声音**：
  - **缺陷 1（主因）· MouthDriver 延迟线取帧 off-by-one**：取帧循环把最新帧自己的时长先累加再判 `acc >= latency_ms`；生产播放块长恰 60ms、`kMouthLatencyMs=60`，首轮即命中 → 永远选中最新帧，60ms 输出延迟补偿**实际恒等于 0**，嘴超前整整一个输出通路延迟（I2S/QEMU ring + 宿主音频栈）。既有单测全以 16/20ms 小块喂入（`latency/dt ≥ 3`），恰好绕开该边界——测试全绿、生产无效。
  - **缺陷 2 · 输出 ring 满重试路径重复喂能量**：下行播放任务在 `DeliverPcm` 之前按整块算 RMS/峰值喂能量；ring 满写不满、剩余压回队头重试时，同一块音频能量被再次喂入（能量双倍推进、talk 边沿随重试重复翻转），积压期嘴进一步超前。
- **机制（与 `spec.md` AC-102/AC-103 一致）**：
  - **延迟线取帧语义修正**：取帧循环改为「先回退一帧、再累加被跳过帧的时长」，使选中帧的**年龄**（离最新帧的时间）≥ `latency_ms`——生产 60ms 块 + 60ms 补偿 → 恰好推迟一个块喂入，与「嘴在声音被听到时才开」的设计语义一致；顺带消除超长 latency 下回退越界绕回最新帧的隐患（回退步数以缓冲深度为界）。归一化（AC-101 env_max）先于延迟线的次序与算法不变。
  - **能量喂入时机对齐实际交付**：下行播放任务把嘴部驱动移到 `DeliverPcm` **之后**，按**实际写出样本前缀**计算 RMS/峰值再喂（部分写出只喂写出前缀、写出 0 样本不喂）；`talk:start/stop` 边沿判定同步使用写出前缀的峰值；无音频输出设备（codec 缺席）时保持按整块喂入的历史行为。喂入块时长按实际写出样本数推算，延迟线时间轴与真实交付节奏对齐。
- **关键取舍 / 备选被否**：
  - 备选 B「动态延迟补偿」：按输出缓冲占用量（ring 积压）实时推算补偿量——`CodecDevice` 无缓冲占用量查询接口，加接口属框架层变更，牵连面大；且 QEMU 宿主 PulseAudio 的 100~250ms 延迟从 guest 侧不可测——**否（本轮）**，登记后续候选（`kMouthLatencyMs` 板级可调 / menuconfig）。
  - 备选 C「只调小 `kMouthLatencyMs` 缓解超前」：治标——缺陷 1 使补偿恒为 0，任何静态取值都不生效；须先修取帧语义——**否**。
- **范围边界**：只改 `MouthDriver` 取帧循环与下行播放任务的能量喂入时机；归一化算法（AC-101）、`voice` 行为区间、上行聆听（AC-66/67）、talk 二值激活语义（上升沿 start / 去抖 stop）、`dh_speak_synth_rms` 合成路径、rig 引擎、theme.json、包格式 / 双槽 / 热替换、服务端 / 移动端 / 打包工具零改动。
- **验证口径**（对应 AC-102/AC-103）：host `test_digital_human_mouth_pipeline.cc` 新增生产块长（60ms）延迟用例 + 既有小块长延迟用例随修复跑（`test_pipeline_delay_compensation` 断言随语义修正补一块静音）；既有 AC-20/55/66/67/80/101 用例复跑不回归；AC-103 以源码结构断言 + QEMU IT-16 端到端冒烟承接（AudioOutputTask 属固件任务、host 不可编译）。
- **自研合理性**：无新增基础设施——纯取帧循环重写与喂入点移动，零新依赖、零新接口。
- **D-CHA-03** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 design §14 / spec.md F-6 AC-102·AC-103 / integration-test IP-16 断言扩展 ｜ 原因：用户复测暴露 AC-101 未覆盖的时序对齐缺陷（延迟补偿恒 0 + 重试重复喂能量）｜ 对端需求份回写：`spec.md` AC-102/AC-103（F-CHA-03）｜ batchId `20261112_dh-lipsync-sync-01`。
- **执行口径（2026-11-12）**：用户拍板「按此执行，先回归spec」——三处改动文件（`dh_mouth_driver.c` / `xiaozhi_app.cc` / `test_digital_human_mouth_pipeline.cc`）与两项夹带决定（随修测试断言、本轮不做动态延迟测量）已显式批准；无新增 CHK/DEC 待裁定项，契约随本轮落盘冻结，直进 ③ IMPLEMENT。裁定台账见 `specs/changes/20261112_dh-lipsync-sync/requirement.md`。


## 15. 增量：下行 talk 边沿门控修复（20261112_dh-lipsync-active）

- **要解决的问题**：用户复测 20261112_dh-lipsync-sync 后报「还是不行」，经澄清为**嘴完全不动**（QEMU 虚拟板 / 已重烧含上轮修复固件），并补充「用 human speak，是能说话的」。端到端复现取证：真实服务端 TTS 播报期间 tts 消息、OPUS 帧、`下行音频已写出 16320 样本` 均正常，但渲染脏区恒定 ≈17537px²、静止跳过 100+ 帧——嘴一帧未动；临时埋点抓到 `mouth_driver_set_speaking` 的 1/0 **高频交替**（tts 之前即出现 6 对）。
- **根因（与 §14 两处时序缺陷正交）**：`xiaozhi_app.cc` 下行播放任务在 `pcm.empty()`（播放队列空）时**立即**发 `talk:stop`，没有任何去抖；真实 TTS 由服务端实时节流下发（60ms/块），设备消费后队列几乎每块后都排空一次 → 每块一对 stop/start。`rig_rule.c:450` 的 `if (!s->active) continue` 使 inactive 期间跳过连续 RMS→开合度映射（`rig_rule_feed_audio` 只更新平滑能量、不写参数值），voice 行为几乎全程停用 → 嘴完全不动。`human speak` 合成包络路径绕开该门控、期间从不下发 stop、voice 持续 active，故能动——两条路径的行为差异完美吻合用户观察。
- **机制（与 `spec.md` AC-104 一致）**：
  - 新增纯逻辑模块 `main/digital_human/dh_voice_gate.h/.c`（零 ESP 依赖、host 可编译）：把「有声块 / 静音块 / 队列空 / 会话强制收尾」四类输入统一收敛为一个门控状态机 `DhVoiceGate { voiced, silence_blocks, empty_ms }`，输出 `NONE / START / STOP` 三类边沿事件。
  - `feed_block`：任意块到达即清零 `empty_ms`；`peak ≥ kPlaybackVoicePeak` 时清零 `silence_blocks`、仅 `!voiced` 上升沿发 START（避免每块重置 rig voice 序列）；连续静音块满 `kDownlinkSilenceStopBlocks`（=4）才发 STOP。
  - `feed_empty`：按**墙钟累计**队列空时长（每次空轮询 `pdTICKS_TO_MS(DelayTicks(5))`≈10ms），累计 ≥ `kDownlinkSilenceStopBlocks × 60ms`（≈240ms，与静音块去抖同口径）才发一次 STOP；未 voiced 时不累计。真播报结束仍可靠闭嘴，网络抖动下的瞬空不再打断口型。
  - `force_stop`：会话结束 / 停止态强制收尾（防 talk 悬挂），返回 STOP 事件供上层补发 `false`。
  - 固件侧 `XiaozhiApp` 移除散落成员 `playback_voiced_` / `downlink_silence_blocks_`，改持有 `DhVoiceGate`；三类边沿统一经 `downlink_speech_listener_` 下发。
- **关键取舍 / 备选被否**：
  - 备选 B「队列空时完全不发 stop，交由 tts stop 消息驱动闭嘴」：现有代码的下行 talk 边沿只由音频任务产生，tts 状态消息未接 `downlink_speech_listener_`，改动面大且播报结束易悬挂——**否**。
  - 备选 C「在 `rig_rule_feed_audio` 里对 inactive 行为也写参数值」：把门控语义下沉到引擎、破坏 voice 行为通用契约（表情仲裁 / 聆听形态共用），且掩盖真实缺陷——**否**。
  - 阈值复用既有 `kDownlinkSilenceStopBlocks=4` 与 60ms 块长口径，不新增强量 / 不引调参。
- **范围边界**：只改 talk 边沿判定与新增门控模块；MouthDriver 延迟线 / 归一化（AC-101/102/103）、能量喂入时机、`human speak` 合成包络、`rig_rule` 引擎、theme.json、上行聆听、会话状态机、服务端 / 移动端 / 打包工具零改动。
- **验证口径**（对应 AC-104）：host 新增 `test_dh_voice_gate`（每块后瞬空不翻转的回归锁、静音块去抖、真结束才停、强制收尾）+ 既有 `digital_human` 全量复跑不回归；QEMU 真链路（用户常驻真实服务端 + REPL `say` 触发真实 TTS）观察渲染脏区随播报波动、talk 翻转降为句级。
- **自研合理性**：纯逻辑状态机、零新依赖；把此前只能靠 QEMU 肉眼观测的门控行为变成 host 可断言的单元，堵住「unit 测试停在 rig 层、复刻接线测不到真实 bug」的盲区（与 §13 同口径）。
- **D-CHA-04** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 design §15 / spec.md F-6 AC-104 / integration-test IP-16 断言 ⑦ ｜ 原因：上轮修复后用户复测暴露「队列瞬空即停嘴」致 voice 全程 inactive（嘴完全不动）｜ 对端需求份回写：`spec.md` AC-104（F-CHA-04）｜ batchId `20261112_dh-lipsync-active-01`。
- **执行口径（2026-11-12）**：按用户上轮已表达的「按此执行，先回归spec」口径，先落 SPEC 再进实现；无新增 CHK/DEC，契约随本轮落盘冻结直进 ③ IMPLEMENT。裁定台账见 `specs/changes/20261112_dh-lipsync-active/requirement.md`。

## 16. 增量：主题表情卡、标准表情与表情清单动态注入（20261116_standard-emotion-set）

- **要解决的问题（三条）**：
  ① **表情语义与表情形象绑死**：现状「服务端 23 个情绪名 → 设备侧硬编码表 → 12 个固定预设表情名」，语义与形象挤在一张表——同一语义跨主题只呈现同一形象、`eyeroll → WINK` 之类近似映射语义失真、上层无法按语义消费。
  ② **表情清单写死在提示词里**：`agent-base-prompt.txt` 的表情清单段（23 行「符号 + 语义名 + 描述」）是硬编码的，与主题包实际拥有的表情无关——换主题后 LLM 仍按旧清单挑表情，主题自己的表情用不上；REPL 侧同样按写死的预设名集合解析。
  ③ **心情值无处挂靠**：上层要按语义给心情加权，但语义集合不存在。
- **定稿模型（用户三轮口径演进后的最终版）**：**主题包是表情的唯一源头**，服务端唯一固定持有**标准表情**：

| 层 | 是什么 | 真源 | 谁消费 |
| --- | --- | --- | --- |
| 表情形象 | 主题包内的动画资源（屏幕上真正播的） | 主题包 `expressions`（承接 F-2，不动） | 设备渲染、REPL、预览 |
| 表情卡 | 给 LLM 的表情菜单项：符号 / 语义名 / 描述 / 指向的形象 / 标准表情 | 主题包 `cards[]`（新增，卡与形象**多对一**） | 提示词动态注入、服务端解析下发、心情值取标准表情、REPL 别名 |
| 标准表情 | 固定小集合（缺省 6 档，每档一个心情权重） | 跨仓唯一真源（服务端与工具链读同一份） | **仅心情值计算**（不进提示词、不决定播放什么） |

- **机制**：
  ① **主题声明 cards**：`theme.json` 新增 `cards[]`，每张卡 `{symbol, name, desc, expr, standard}`——`expr` 指向本主题存在的形象，`standard` 指向标准表情（可缺省，缺省按符号查服务端兜底映射，仍未知按中性）；卡与形象多对一，卡与形象一一对应即「卡 = 形象」。
  ② **打包校验**：`symbol` 唯一、`expr` 指向存在的形象、`standard` 在标准表情清单内——任一不合法判非法包（AC-105）。
  ③ **提示词动态注入**：`agent-base-prompt.txt` 的表情清单段改为占位符（`{{expression_list}}`），服务端按设备当前主题的卡清单逐项渲染（符号 + 语义名 + 描述）；换主题即变（AC-107）。
  ④ **服务端解析下发**：LLM 输出符号 → 当前主题卡清单 → 形象名 + 标准表情 → 下发形象名（设备按名直播）；主题外符号忽略（不换表情、不改心情）（AC-108）。
  ⑤ **心情值加权**：本次输出卡 → 标准表情 → 权重（AC-109；计算实现属独立需求 `20261116_mood-value-system`）。
  ⑥ **设备侧退役硬编码表**：`server_emotion_map.h` 的 23 → 12 就近映射退役，设备只认主题内形象名（AC-110）；服务端 `EMOJI_MAP` 的「情绪名下发」语义同步退役（AC-113），其符号集仅保留为标准表情符号兜底映射的数据来源。
  ⑦ **REPL 动态化**：解析集 = 当前主题形象名 ∪ 卡名别名；未命中回执「当前主题无此表情」并保持不变（AC-111）。
- **服务端如何判定「设备当前主题」（既有缺口，已裁定 DEC-5）**：设备经既有 WS 上行通道上报当前主题标识，服务端以**设备上报为准**、`t_user_theme` 作回退（`server-api` §1.12）。
- **现有主题补数据（已裁定 CHK-4）**：现有 paopao（15 形象）/ robot（6 形象）主题包没有 cards 数据，本期必须补齐（否则提示词无表情可用）；**卡面数据（15 + 6 张卡的 symbol / desc / standard）由 AI 起草、用户审**。
- **范围边界**：动 主题包 cards 声明与打包校验 / 提示词模板占位符与服务端渲染 / 服务端解析下发 / 设备侧硬编码表退役与 REPL 动态化 / 标准表情跨仓真源；**不改** 渲染内核、表情时序与档位语义、包格式（XZRG v3）、双槽与热替换、送显路径、口型与聆听链路、移动端 UI、LLM 情绪提取算法本身（`get_emotion` 仍提符号）。
- **关键取舍 / 备选被否**：
  - 备选 A「标准表情清单（23 张）驱动主题形象、主题挂卡」（首版）：把「给 LLM 的菜单」锚在服务端固定集合上，主题只能挑子集——**否**（用户裁定：LLM 菜单直接取自主题包，主题有什么 LLM 就能用什么）。
  - 备选 B「LLM 直接输出主题表情名」：LLM 输出自然语言标识不稳定、且把主题内部命名泄漏给模型层——**否**（保留符号交互面，卡是形象的「对 LLM 名片」）。
  - 备选 C「卡内嵌在形象里（一对一）」：表达不了多对一（主题只画一个"开心"动画、但菜单想给 smile/laughing/wink 三张卡）——**否**（卡为一等公民的独立列表，天然覆盖一对一）。
  - 备选 D「主题必须覆盖全部卡 / 覆盖全部标准表情」：限制主题自由度——**否**（主题自定卡集；未覆盖的标准表情只是该主题用不到）。
  - 备选 E「服务端 23 情绪名保留作解析层」：与「菜单取自主题包」矛盾，两套解析并存必漂移——**否**（EMOJI_MAP 下发语义退役，仅符号兜底映射留作数据）。
- **标准表情集合（已裁定 CHK-1）**：6 档 `love +4 / joy +3 / surprise +1 / calm 0 / sad −4 / angry −5`（权重区间 `[-5, +4]`；23 张存量卡 → 6 档的归类表见 `data-model.md` §9，作为符号兜底映射数据）。4 档过粗（分不出爱慕与喜悦）、8 档以上归类争议大。
- **验证口径**：打包卡校验（AC-105）+ 标准表情跨仓直读守护与结构断言（AC-106）+ 双主题渲染差异（AC-107）+ 双主题解析下发与未知符号忽略（AC-108）+ 卡→标准表情映射完备（AC-109）+ 设备侧静态扫描零命中硬编码表（AC-110）+ REPL 双主题解析集与未命中回执（AC-111）+ 部署登记与预览一致（AC-112）+ EMOJI_MAP 下发语义退役扫描（AC-113）；真机目视复核属环境条件项，记 `SKIPPED(env)`，不伪造 PASS。
- **自研合理性**：无新增基础设施——复用既有 Jinja2 模板渲染、cJSON 主题解析、打包校验链、跨仓 pytest 直读守护范式与 WS 上行通道；不引入第三方依赖、不新增数据库表。
- **D-CHA-05** ｜ 状态 `done` ｜ 方向 需求→设计 ｜ 变更项 design §16 / data-model §1+§5+§8+§9 / embedded2-api / server-api / scripts-api / integration-test IP-17·IP-18 ｜ 原因：用户要求把 23 个表情下沉到主题并引入跨主题稳定语义层 ｜ 对端需求份回写：`spec.md` F-17（AC-105~111）｜ batchId `20261116_standard-emotion-set-01`。
- **D-CHA-06** ｜ 状态 `done` ｜ 方向 需求→设计 ｜ 同上范围 ｜ 原因：用户补充需求——标准表情精简且仅用于心情值、提示词按主题动态注入、REPL 按实际主题表情 ｜ 对端需求份回写：`spec.md` F-17 改写（AC-105~113）｜ batchId `20261116_standard-emotion-set-01`。
- **D-CHA-07** ｜ 状态 `done` ｜ 方向 需求→设计 ｜ 同上范围 ｜ 原因：用户最终裁定——LLM 菜单直接取自主题包（cards 一等公民、卡与形象多对一），服务端唯一固定持有标准表情（仅心情值），服务端 23 情绪名与设备侧硬编码表退役 ｜ 对端需求份回写：`spec.md` F-17 定稿（AC-105~113）｜ batchId `20261116_standard-emotion-set-01`。

## 17. 增量：交还标记卡死毒态自愈与等待限流诊断（20261124_dh-unload-stuck）

- **性质**：纯 Bug 修复 + 诊断埋点（I-8.1 豁免 spec 条目变更，无新增 F/AC）——恢复 F-12 并发生命周期不变量下「交应在百毫秒级完成」的既有预期行为，不改任何对外契约。
- **现象（moe 真机 2026-11-24）**：`EnsureLoaded：交还 5s 未完成（继续等待，避免并发装载踩内存）` WARN 刷屏——超时判定在 while 轮询体内，超 5s 后每 10ms 打一条（100 条/s），且交还等待分支无上限死等（对照 `rebuild_busy_` 分支有 break 降级）。
- **根因（候选①，本期修复）——接管/交还窗口竞态把 `unloading_` 卡死**：`EnsureLoaded` 通过 `unloading_==false` 检查后，`Unload()` 在窗口内置 `presenting_=false, unloading_=true`；`EnsureLoaded` 因长驻形态 `loaded_==true` 幂等早退返回 true，`SetPresenting(true)` 重申 `presenting_=true`；渲染任务下一轮循环头 `ShouldRender()==true` → 永不进空闲分支 → `unloading_` 无人清理；此后 `Unload()` 幂等早退不清 `presenting_` → 状态永久卡死（`presenting_` 与 `unloading_` 双真），下一次接管死等。moe 真机表情自动进出（EmoteReturnTimer + 接管）高频触发 on/off 边沿，窗口虽窄现实可撞。
- **修复（用户显式「确认」拍板）**：
  ① **WARN 限流**：交还等待分支超时打印 5s 一条（对齐渲染 Loop `last_push_warn_us` 做法），打印附 `presenting/render_idle/rebuild_busy` 三标志快照；
  ② **渲染任务诊断**：超时限流打印时附 dhuman 任务 `eTaskState` + 栈高水位——`Blocked`=卡板级送显互斥 / esp_lcd 事务（候选②，moe 板 `LockFrame()` 为 portMAX_DELAY 递归互斥、无优先级继承，若真机复现另立需求处理板级锁）；`Ready/Running`=任务饿死或长帧；
  ③ **毒态自愈**：渲染循环头检测「`unloading_` 为真且 `ShouldRender()` 为真」→ 本次交还已作废（接管在交还窗口内重新生效），仅清 `unloading_`、**跳过** ReleaseVolatile（展开缓存保留反而利于本次接管）与交还完成回调（接管进行中恢复前台是错误语义——夹带决定，用户已确认）；
  ④ **Unload 幂等兜底**：`unloading_` 在途早退分支重申 `presenting_=false`（交还被重复调用时兜底停呈现，渲染任务随后的空闲收尾或毒态自愈两条路径均收敛）。
- **范围边界**：不动 AC-95/96 装载互斥机制、渲染管线、板级送显实现、时钟/前台应用、包格式、服务端与移动端；候选②板级锁加固不在本轮。
- **验证口径**：host `digital_human` 既有用例全量复跑不回归（含 AC-95~97、AC-99 相关用例）；固件构建通过；真机复现为用户侧运行级验证项（毒态自愈生效后 WARN 应停止刷屏、接管/交还循环恢复正常）。
- **自研合理性**：零新依赖——纯标志位竞态兜底与日志限流，复用既有原子握手与文件级静态句柄。
- **D-CHA-08** ｜ 状态 `done` ｜ 方向 设计自洽（实现暴露缺陷回流，无需求条目变更）｜ 变更项 design §17 / `digital_human.cc` 竞态兜底与诊断 ｜ 原因：moe 真机暴露非阻塞交还与接管窗口竞态的毒态死锁 ｜ 对端需求份：无条目变更（纯 bug 修复豁免）｜ batchId `20261124_dh-unload-stuck-01`。
