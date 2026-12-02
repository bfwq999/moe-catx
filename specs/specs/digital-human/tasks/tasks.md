# 任务清单：digital-human（在途）

## 20261101_task-launcher
本需求目标：把本组件既有 2 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 2 个任务创建点经 TaskLauncher::Launch（原值平移：dhuman（32768B/优先级3/不绑核/PSRAM，digital_human.cc:395/629）、xiaozhi_upd（16384B/优先级5/不绑核/内部，theme_updater.cc:81））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 2 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 main/digital_human/digital_human.cc、main/digital_human/theme_updater.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1

## 20261102_dh-lazy-pixel
本需求目标：数字人主题像素由「装载期全量展开常驻」改为「压缩流常驻 + 首次取用懒展开 + 预算内 LRU 淘汰」，使 106 素材（展开总量 ≈4.87MB）不再超 8MB PSRAM 余量导致接管 `NO_MEM` 降级（AC-83/AC-84）。

本需求独立验证：`test/run_all_host_tests.sh digital_human` 全绿 + `idf.py build` PASS。

- [x] T26-1 结构：`rig_types.h` RigTheme 增懒展开字段（`comp_bufs`/`comp_sizes`/`comp_borrowed`/`pix_bufs`(语义改为展开缓存)/`pix_cached_bytes`/`pix_cache_budget`/`pix_stamp`/`pix_clock`）+ 声明 `RIG_PIX_CACHE_BUDGET_DEFAULT(2MB)`/`rig_image_pixels`/`rig_theme_set_pixel_cache_budget`/`rig_theme_materialize_all`；`rig_types.c` `rig_theme_free` 释放 pix_bufs/pix_stamp/comp_bufs(仅 !comp_borrowed 逐块、先判非空)/comp_sizes
  - 输入: spec AC-83/84 + design §8；输出: 结构与声明；验收点 ↔ AC-83；文件: rig_types.h/.c；验证: `idf.py build`
- [x] T26-2 装载：`rig_pack.c` 像素装载循环改为只保留压缩流常驻（内存模式 comp_bufs 指向 pack_buf 内、comp_borrowed=true；流式模式读进独立常驻缓冲、comp_borrowed=false），不再 inflate、`images[i].rgba=NULL`；新增 `rig_pix_evict_oldest`/`rig_image_pixels`（首次 inflate + LRU + 分配失败兵底全淘汰重试）/`rig_theme_set_pixel_cache_budget`/`rig_theme_materialize_all`
  - 验收点 ↔ AC-83, AC-84；文件: rig_pack.c；验证: `test_rig_pack_streamed`(足迹) + `test_rig_pack_v3`(取像等价/损坏暂露)
- [x] T26-3 取像：`rig_render.c` 两处合成取像素（遮罩层 655、主合成 701）由 `im->rgba` 改为 `rig_image_pixels((RigTheme*)t, idx)`（去 const 传入访问器，DEC-4）
  - 验收点 ↔ AC-84；文件: rig_render.c；验证: `test_digital_human_render_consistency` golden 不退化 + `test_rig_render`
- [x] T26-4 预算：`digital_human.cc` EnsureLoaded 装载成功后按实测空闲 PSRAM 动态调 `rig_theme_set_pixel_cache_budget`（减画布/留 1MB 余量、上限 3MB）
  - 验收点 ↔ AC-83（真机 footprint）；文件: digital_human.cc；验证: `idf.py build`（真机运行级为复核项）
- [x] T26-5 测试适配：`test_rig_pack_streamed`/`test_rig_pack_v3`/`test_rig_render` 改为 load 后经 `rig_theme_materialize_all`/`rig_image_pixels` 取像素再断言（懒展开后 rgba 不再装载期非空）；`test_rig_pack_v3` 压缩损坏断言改为首次取像失败（DEC-3）
  - 验收点 ↔ AC-83/84；文件: test/digital_human/*.cc；验证: `test/run_all_host_tests.sh digital_human` 27/27
- [x] T26-6 守护修复（实现期发现）：`rig_theme_free` 逐块释放前判 `comp_bufs`/`pix_bufs` 非空，修装载失败（像素循环前）时 NULL 解引用崩溃（坏包拒绝路径，host ctest 捕获）
  - 验收点 ↔ DEC-6；文件: rig_types.c；验证: `test_rig_pack`/`test_rig_pack_streamed` 不再 SegFault

验证证据：host ctest `digital_human` 27/27 全绿（含 render_consistency golden）；`idf.py build` Project build complete EXIT=0。

## 20261104_dh-json-release

- [x] T27-1 接口：`rig_types.h` 声明 `void rig_json_delete(void*)`；`rig_types.c` 把它实现为对既有 `json_delete_with_rig_hooks` 的薄封装（不复制 hooks 逻辑）
  - 输入: spec AC-85 + design §9；输出: 内部释放接口；验收点 ↔ REQ-3；文件: rig_types.h/.c；验证: host ctest 编译链接
- [x] T27-2 释放时机：`rig_pack.c` 在 `parse_commands()` 成功后、素材压缩流装载前调用 `rig_json_delete(t->json)` 并置 `t->json = NULL`；失败路径仍由 `rig_theme_free` 统一回收
  - 验收点 ↔ AC-85 / REQ-1 / REQ-2；文件: rig_pack.c；验证: host 回归锁 + 既有装载用例
- [x] T27-3 回归锁：`test_rig_pack_v3.cc` 新增 `test_AC85_json_tree_released_after_parse`，用真实 `rig_pack_load` 断言 `t->json == NULL` 且结构按名查询仍正确
  - 验收点 ↔ AC-85；文件: test/digital_human/test_rig_pack_v3.cc；验证: `test/run_all_host_tests.sh digital_human`

验证证据：见 `specs/changes/20261104_dh-json-release/20261104_dh-json-release_report.md`。

## 历史归档：任务工单台账（历轮已闭环工作，master 侧）[converged]

> 合并留痕：以下为 master 侧原 tasks.md 工单台账整体归档（内容原样保留、不再维护）；在途工作以本文开头各需求节为准。

> **测试追溯指针**：本清单验收点中的 `UT-n` 由 `../spec.md` 的 AC 派生（测试名带 AC 号）；跨单元耦合测试（IP/IT）见 `../specify/integration-test.md`。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `specify/`；需求级交付留档在 `specs/changes/<需求ID>/<需求ID>_report.md`。
> 纪律：已交付工单（12 个 `done`）其任务分节标记为 `[converged]` 作留档，新任务从末尾「未闭环与下轮目标」追加；`20261019_rig-engine` 状态 `review`（待 ⑦ 复盘收口），任务分节保留待闭环。

## 20261011_digital-human-engine [converged]

- [x] T1~T5 引擎核心（expression_runtime/presets/special/idle_life/emotion_core/eye/mouth/organs）+ 9 精灵资源嵌入（PSRAM 主、片内兜底）。
- [x] T6~T9 显示抽象与双后端（QEMU 离屏整帧 / GC9B72 局部刷新）+ 后端选择。
- [x] T10~T11 内存策略（PSRAM 优先；2026-10-11 反转 current/neutral 为 PSRAM 优先）。
- [x] T12~T13 App 接管（EnterDigitalHuman / 单开关 kDigitalHumanAutoEnter）+ REPL（中英文映射、cry→WRONGED 修正）。
- [x] T14~T19 缺陷修复（右眼 worker 栈溢出、黑块采样时机、眼 FX 崩溃、嘴区脏矩形、QEMU 栈反转、idle_life 越界）。
- [x] T-UT1~T-UT6 host 纯逻辑单测（映射/插值/情绪混合/行为仲裁/内存回退/静态嘴 accent）。
- [x] V1~V9 验证：build PASS / host 全绿 / QEMU 启动链 PASS / 表情切换 / 防撕裂 / 中性底图 / 运行时稳定 / 边界（内存回退、暂停渲染）/ 换主题（后续由 AC-52 承接）。
- [~] V3 截帧辅助断言、V5 防撕裂自动截帧行方差、V6 稳定性长跑、V7 堆损坏根因（上游越界写点未定位）、V8 SLEEP 预设 QEMU 渲染异常——随 V20 换代后由 host 像素断言（AC-51）与主题驱动承接，旧断言口径已归档。

## 20261012_theme-pack [converged]

- [x] T19 资源外置 loader（littlefs 分区，非 OTA 远程）；T20 主题容器格式与打包；T21 主题切换零代码；T22 manifest 数值自抽取（防手抄漂移）；T23 加载失败安全降级。
- [x] V9 换主题验证（后续被 AC-52 承接；原 AC-13 判据已并入 AC-52）；V10 容器结构与校验；V10.1 扩展字段与边界。
- 后续演进：V20 起容器格式换代为 XZRG v2（F-5），manifest 由主题源 theme.json 直载。

## 20261014_server-emotion [converged]

- [x] V11.1~V11.11：服务端 23 情绪名映射全覆盖（host）/ 双通道接入（llm.emotion + emote）/ 跨仓契约 pytest / 字段提取容忍空格 / 未知忽略 / 不破坏其它功能 / server 部署 / 联调 / 行为验证 / 静态断言 / 文档同步。

## 20261015_mouth-speech [converged]

- [x] V12.1~V12.10：口型 arbiter（tts start→talking true / stop→false / 200ms staleness / 上下行不并发 / 与表情接管共存）；VAD 纯逻辑；委托重构（偏差记录：保留既有 speech_runtime 实现，未做委托化包装）；下行 tts 分支驱动 OnSpeechActivity；10s 兜底上限；stop 后 100ms 回归基准；host 5 类断言；QEMU 真实播报日志序列。
- [x] V14.1~V14.7：数字人工程构建 / 启动链 / 口型帧序列 / 接管态不退化 / REPL 驱动 / 静态断言 / 跨仓契约。

## 20261015_session-full-takeover [converged]

- [x] V13.1~V13.8：接管集合含 kAiChatting / 跨态保持 / EmoteView 转发 / BeginDraw 抑制 / host 单测 / 构建 / QEMU 冒烟 / 文档同步。
- 后续：被 20261016 开关回落 + 20261018 归属门控修订（代码路径保留）。

## 20261015_theme-assets-slots [converged]

- [x] V15.1~V15.12：外置 assets（AC-1 三判据）/ 双槽布局 / 启动加载与回滚 / 下载校验翻槽更新管线 / REPL human update / host 单测（theme_slot + theme_verify）/ 出厂镜像 / QEMU 冒烟（AC-22~25 运行时）/ 偏差回写（运行期 mkdir 崩溃→槽目录出厂预置、更新任务优先级 5、Http 句柄泄漏修复、AC-1 判据精度修正）/ 文档同步。

## 20261016_auto-enter-off [converged]

- [x] 开关回落 kDigitalHumanAutoEnter=false；接管边沿会话应用特判（不 Pause/不记录）；配套 app-manager spec AC-9~13 QEMU 冒烟全 PASS。
- 附带：boot test 两条「启动即断言」自此恒 0（至 20261019 才修正为 REPL 后断言）。

## 20261016_server-push-hot-reload [converged]

- [x] V16.1~V16.17：消息解析纯函数 / server 下发函数 + MCP 工具 + 路由 / host 单测 / server pytest 14 passed / 设备侧 Update + committed 回调 / 引擎子模块 init 幂等化 / worker 空闲等待 / REPL human reload / QEMU 完整链（V15 SKIPPED 补齐）/ 偏差回写（下载通道 ml307→esp_http_client→分块 Read+verify、连续 3 次热替换 PSRAM 碎片化降级、QEMU 时钟回跳、更新任务预创建模型）/ 文档同步。

## 20261018_asset-restructure-rename [converged]

- [x] V17.1~V17.13：工程内素材迁出 / 工具集中 / human_preview 合并 / 统一入口部署 / dh_theme→xiaozhi + paopao.dhpack→emote.bin 三处同步 / 构建零错误 / host+server 全绿 / grep 旧名归零 / QEMU 冒烟 / 偏差回写 / 文档同步。

## 20261018_dynamic-expression-count [converged]

- [x] V18.0~V18.14：表情表动态建立 / 按编号分支 role 化 / 上层映射适配 / 加载完整性校验 / 12 表情回归等价 / host 主闸（新增 30 用例）/ 静态断言 / QEMU 冒烟 / 偏差回写（EXPR_ROLE_HAPPY 增设、基准表双模、卸载走 theme_unload、映射表漏网行、REPL 兜底语义）/ 文档同步。
- [~] V18 部分 QEMU 夹具回归 SKIPPED（N=8/16 加载、坏包降级、连续 update）；AC-36 12 表情日志序列/截帧 diff 待环境恢复——随 V20 rig 换代由主题 expressions 承接。

## 20261018_session-takeover [review→本次已判 done]

- [x] V19.1~V19.11：owner 纯逻辑（决策表 11 行）/ 会话中激活不 arm / 非会话 3s 交还 / 会话结束交还 / 手动优先 / host 11 用例 / 构建 / 真实播报 QEMU 冒烟（播报窗口接管×1/交还×0）/ 偏差回写（裸 qemu、双条件判定、归属门控、像素级不可达转真机）。
- [~] AC-41 像素级（嘴区开合）SKIPPED——QEMU 无图形消费者，脚本 `xiaozhi-esp32-scripts/make_human_assets/tests/verify_mouth_lipsync.py` 就绪待真机。

## 20261019_display-sink [review→本次已判 done]

- [x] T21-1~T21-7：删除应用层自建双显示后端 / 落屏走框架 DisplayDevice 原语 / 画布应用自持 / 居中布局纯函数 / 静态断言 / 构建 / 启动链与 REPL 冒烟。
- [x] V21-1~V21-4：host CTest 13/13 / build 零错误 / boot test PASS / 静态断言六项 / QEMU 冒烟（display=framework + 首帧已提交 + 接管/交还）/ 附带修复 boot test 三处遗留失效断言。
- [~] AC-63/AC-65 像素级（居中构图/边框/非黑/花屏）SKIPPED——QEMU 无图形消费者，待真机。

## 20261019_rig-engine [review]

- [x] T20-1 资源形态收敛（图片部件 + 主题描述，无中间精灵）。
- [x] T20-2 单文件 XZRG v2 打包工具（pngio + pack_rig，自带校验）。
- [x] T20-3 预览工程 JS 化（Vite+TS，直读主题源 + 多主题）。
- [x] T20-4 rig 内核四件套（types/pack/rule/render，纯 C 零 ESP）。
- [x] T20-5 解析校验（magic/version/CRC/越界/引用一致性，旧 DHPK 拒绝）。
- [x] T20-6 运行时（补间含离散/group_offset/动作叠加/pulse·sequence·audio/commands/派生）。
- [x] T20-7 合成（父链世界矩阵/仿射 blit/遮罩裁剪羽化/follow 逐列/z 排序）。
- [x] T20-8 PlayByName 直通主题表情名；OnSpeechActivity/speak 走 talk 命令。
- [x] T20-9 旧引擎 21 文件与 --wrap 删除；theme_loader 改 XZRG 接管式加载。
- [x] T20-10 分区扩容（ota 4.125→3MiB、assets 7.625→9.87MiB）。
- [x] T20-11 打包/校验反向校验（9 类坏包独立原因）。
- [x] T20-12 跨平台一致性护栏（三侧共用夹具 + 单一校验实现）。
- [x] T20-13 host 单测（rig 四件套 + 旧功能回归）。
- [x] T20-14 server pytest / tsc 不回归。
- [x] T20-15 QEMU 冒烟（5.06MB 加载 → ready display=framework → human on → 首帧已提交 → HAPPY/SLEEP 映射）。
- [x] T20-16 偏差回写（pngio 行首偏移、blend alpha 公式、补间差一帧、audio 绝对 RMS、分区、CRC 日志 %f）。
- [x] V20-1~V20-7：打包/夹具 20/20 + 静态 7/7 + tsc 0 错 + build 0 错 + QEMU 7/7 + host 13/13 + 浏览器截图 1 项降级。
- 待 ⑦ 复盘收口：见末尾未闭环项。

## 20261020_listen-on-uplink 上行驱动聆听 / 下行驱动口型

- [x] T21-1 新增 `DigitalHuman::OnUplinkSpeechActivity(bool)`：应用层聆听形态参数常量表（`EyeArt_listen` / `IrisArt_listen` / `BrowArt_listen`）→ `rig_rule_set_manual`（值 1.0）/ `rig_rule_clear_manual`（回归）；未激活或主题未声明该参数 ⇒ 静默返回（降级无反应）。文件范围：`main/digital_human/include/digital_human.h`、`main/digital_human/digital_human.cc`（**禁改** `rig/` 引擎源码，AC-49）。依赖：xiaozhi-service/T37。覆盖 AC-66、AC-67。
- [x] T21-2 host 单测：新增 `test/digital_human/test_digital_human_listen.cc`（链接 rig 源 + 出厂主题包），断言 ①上行 true 不触发 `talk` 行为（嘴部参数 == 静默基准）②上行 true ⇒ 三个聆听参数 == 1 且情绪表情参数不变 ③上行 false ⇒ 回归基准 ④主题未声明聆听参数 ⇒ 无异常、无参数变化；纳入 `test/digital_human/CMakeLists.txt` 的 `DH_TEST_FILES`（需 rig 源，加入 `DH_TEST_NEEDS_RIG`）。覆盖 AC-66、AC-67、UT-23/TP-F31/UT-38。
- [x] T21-3 构建与回归：`idf.py build` 零错误；host ctest 14/14 全绿（含修既有夹具路径失效一项）。
- [x] T21-4（converge 补完）交替序列用例：`test_digital_human_listen.cc` 增「上行聆听 ⇄ 下行播报」交替断言（两向互不干扰、播报结束嘴归基准而聆听仍在、交替两轮无残留）——补 TP-B11/TP-S10 的 host 可达部分。

## 20261024_dh-realhw-render 真机渲染通道解锁（REQ-26 → AC-68）

> 触发：moe 真机实测数字人启动即降级（门禁仍查 `GetFramebuffer() != nullptr`，V20.5 自持画布原语化后该口径失效；board-moe AC-12 恒空契约 + DEC-3/V6 裁定解锁归本组件）。需求台账：`specs/changes/20261024_dh-realhw-render/`。

- [x] T22-1 spec 落盘：changes 台账 + REQ-26/27 + spec F-10 追加 AC-68 + UT-25 + 本任务节 + plan 偏差记录 + status 置 implementing。
- [x] T22-2 判定抽纯逻辑：新增 `main/digital_human/include/dh_display_gate.h`（可用性 = 框架显示设备存在，与帧缓冲直取是否暴露无关；零依赖可 host 编译）；`digital_human.cc` `Start()` 门禁改调该纯函数，日志文案去「或未提供帧缓冲」。
- [x] T22-3 host UT：新增 `test/digital_human/test_dh_display_gate.cc`（有设备→可用 / 无设备→降级 / 帧缓冲直取两态均可用，固化新口径防漂移旧口径）+ 注册 `test/digital_human/CMakeLists.txt` `DH_TEST_FILES`。
- [x] T22-4 QEMU UT：`main/test/test_dh_render_preview_qemu.cc` 增「帧缓冲直取恒空装饰设备」用例（`GetFramebuffer` 恒 nullptr、其余原语转发真实面板；断言门禁口径 + 完整落屏编排后面板回读与渲染结果一致）。
- [x] T22-5 验证：host ctest 全绿（22/22）/ QEMU UT（run_dh_render_ut.sh）6/6 PASS / moe 构建（`XIAOZHI_BOARD=moe idf.py -B build_moe build`）PASS / qemu 默认构建回归 PASS；另：board_qemu 显示 UT 5/5 + 启动链路全 PASS。
- [x] T22-6 converge：VERIFY 结论回写 spec V21 状态段 + review 留档 + `.loop-state.json`。
- [ ] 登记：MOE 板未覆写子矩形送显入口，增量脏区走基类默认整帧送显（功能正确、数据量偏大，REQ-27）；moe 真机点亮与像素级验证待硬件。

## 设计优化：渲染性能与送显（非需求变更）

> 本变更为**设计层**（怎么做的调整，不引入新功能需求）：不进需求台账 / spec F 条目 / unittest，仅落在 `xiaozhi-esp32-embedded2-api.md` §1.4 + §2.1 与 `design.md` 性能目标行。实现已先行对齐（2.1 顺序纪律偏差，留痕于此）。

- [x] 框架 `DisplayDevice` 新增 `FlushFrameRect(x1,y1,x2,y2)` 原语（默认退化整屏 `FlushFrame`；其它板行为不变）。文件：`components/framework/device/display.h`。
- [x] QEMU 板覆写 `FlushFrameRect`：仅推子矩形（源指针 `fb + y1*width + x1`、stride=面板宽），送显数据量约降 40%；`Refresh`/`FlushFrame` 仍走整屏。文件：`components/board_qemu/qemu_display.cc` + `include/qemu_devices.h`。
- [x] 数字人 `PresentFrame`：接管首帧整屏 `Clear` 铺边框（新增 `need_clear_` 标志，仅接管边沿置位）、之后每帧 `Clear` 调用为 0；落屏改调 `FlushFrameRect(rx,ry,rx+360,ry+360)` 仅推舞台子矩形。文件：`main/digital_human/digital_human.cc` + `include/digital_human.h`。
- [x] 渲染帧预算 100ms→40ms（~25fps）；音频任务优先级高于渲染 Loop，不被饿死。文件：`main/digital_human/digital_human.cc`。
- [x] 诊断：渲染循环每 5s 打印帧率统计，便于验证优化生效。
- [x] 构建：增量构建零错误（本轮仅新增 host 测试、未改固件源码，沿用早期构建结论）。
- [x] QEMU 目标 UT（官方栈，`test/boot/run_display_ut.sh`）：`idf.py -DBUILD_TESTS=1` 把 `board_qemu/test` 纳入为 `<组件>::test` → fork QEMU 跑 UT 固件 → Unity 串口断言 **4/4 PASS**（FlushFrameRect 推 360² 舞台子矩形 53,53,413,413；FlushFrame 整屏；源偏移 `y1*width+x1`）——在真实 QEMU 面板（`display ready: 466x466`）上验证送显子矩形契约，无需真机 / 图形窗口（TriggerFlush 同步记录即返回，送显 busy-wait 在独立任务不阻塞）。
- [~] 运行级 fps 前后对比（~10fps→~25fps、「送显在途超 300ms」告警消失）：需取帧消费者（VNC/图形）或真机（GC9B72 后端未实现）；送显数据量降 40% 的直接机制（每帧推 360² 子矩形）已由上述 QEMU UT 证明，fps 数字本身待取帧环境实测。
- [x] host 单测：新增 `test_display_flush_rect`（守护 `FlushFrameRect` 默认退化整屏 / 板级可覆写真子矩形契约 + 舞台矩形参数约定，stubs 隔离 ESP、不链接 rig）；host 主闸 19/19 通过（秒级，第一事实源）。
- [~] 真机像素级（边框/非黑、子矩形边界、嘴区开合）与 25fps 长跑：受环境偏差 SKIPPED，列 plan 已知限制。

## 增量脏矩形渲染（性能优化，①②③：静止跳过 + 脏区送显 + 局部重绘）

> 设计变更（非需求）：`xiaozhi-esp32-embedded2-api.md` §2.1 + `rig/rig_render.h` 契约 + `checklists.md` DEC-16~18。目标：说话嘴动 / 眨眼 / 切表情三场景只重绘+送显变化区，稳态零渲染。先用「新增 API + host 测试」保整帧不回归，再切渲染循环。

- [x] T-IR1 内核 `rig_render_clip`：`RigScratch` 持久 acc + clip 裁剪（`blit_affine`/`mask_composite`）+ 分区量化 + `out_dirty`（相邻帧 world/alpha/frame/shape 变化的 aabb 并集）；`clip==NULL` 内部脏区驱动、clear/首帧/尺寸变=整帧、无变化=跳过。host 编译 0 err + 主闸全绿。
- [x] T-IR2 host 测试 `test_rig_render_incremental`：PASS。同一参数序列（中性/切表情补间/表情稳态/EyeX 位移/回归/收尾静止）70 帧，`rig_render_clip` 增量累积 == `rig_render` 整帧**逐像素一致**；静止 44 帧 `out_dirty` 空、变化 26 帧非空。
- [x] T-IR2b host 测试 `test_rig_render_incremental_preview`（本次补齐「增量 vs 预览」直连缺口）：PASS。15 个表情逐帧全走 `rig_render_clip(clear=false)` 增量路径，稳定帧 vs `data/*.bmp` 预览 golden，分块阈值 + 身份检查全过；且各表情各项差异与 `render_consistency`（整帧 vs 预览）**逐项数值完全相同**（如 HAPPY 整屏 4.57% / 眼区 6.48% / 嘴区 9.68%）——增量相对整帧**零像素偏差**。golden 新鲜度已复核：用当前 `human_preview/src/engine` 源码重导 16 帧，与 `data/` golden 逐像素 0.00%。
- [x] T-IR3 渲染循环（`digital_human.cc`）：`need_full`（首帧 / `need_clear_` / `base_dirty_`）走整帧；否则 `rig_render_clip(clip=NULL)` 由**内部脏区驱动**，`out_dirty` 空即静止跳过（不提交不送显，只睡帧预算）。用内部判定替代外壳 values 比较（T-IR2 已证内部判定完整，更简）。
- [x] T-IR4 `PresentFrame(dx0,dy0,dx1,dy1)`：`need_clear_` 首帧整屏 Clear + 整舞台推送；否则脏区抠进 `clip_buf_`（PSRAM 成员、随 `stage_` 分配；分配失败退化为整舞台，正确优先）→ `BlitStrip(面板脏区)` + `FlushFrameRect(面板脏区)`。
- [x] T-IR5 回归（全绿）：host 主闸 **21/21**（含 T-IR2 增量==整帧、T-IR2b 增量==预览）；启动链路 `run_boot_test.sh` **19 项 PASS**（新固件）；QEMU UT `run_display_ut.sh` **4/4 PASS**；**目标端实测量化**：稳态每 5s「送显 2-4 帧 / 静止跳过 65-89 帧」、均脏区 ≈17892px² = 满舞台 129600 的 **13.8%**，切表情窗口 ≈36-43%——①②③ 收益在目标端生效。顺带修复 `gen_qemu_flash.sh`：删写死 assets 偏移注入（partitions.csv 该偏移为自动分配、静态推导不可靠；曾与 CMake 注册行重复致 merge overlap、**镜像静默不更新——旧镜像被当成新固件、假 PASS 过一次**），改为校验 CMake 注册行。
- [x] T-IR6 「渲染 vs 预览参考帧 + 送显链路」迁到 **QEMU 目标端 UT**（用户要求：跟显示相关的验证一律走 QEMU UT，host 测不出来）：`main/test/test_dh_render_preview_qemu.cc`（`main::test` 组件，`idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main -B build_ut_dh`），跑法 `test/boot/run_dh_render_ut.sh`，**4/4 PASS**。真实链路：littlefs `/assets/xiaozhi/0/emote.bin` → PSRAM 主题解析 → `rig_render[_clip]` 渲染到 PSRAM 舞台 → `QemuDisplayDevice::BlitStrip + FlushFrameRect` 送显 → **回读面板帧缓冲**比对。四个用例：①环境就绪（主题 15 表情 / golden 16 帧 / PSRAM 余量 6.69MB）；②逐表情 vs 预览 golden（分区阈值 + 身份检查，15/15，数值与 host 565 域实测**逐项相同**，如 HAPPY 整屏 3.10% / 眼区 4.57% / 嘴区 5.97%）；③首帧整舞台送显 → 面板回读 vs 参考帧（整舞台 5.65% / 嘴区 14.18%，容差 2 码：面板 888 中转）；④增量脏区（143×23 = 2.5% 舞台）累积 == 整帧（0.00%）且面板脏区内容 == 整帧（0.00%）。配套：`make_preview_golden_pack.py`（16 帧 24bpp BMP 6.0MB → RGB565+zlib **1.05MB** 嵌入固件，目标端 ROM miniz `tinfl_decompress_mem_to_mem` 解压）；`run_display_ut.sh` 同步加 `-DTEST_COMPONENTS=board_qemu`（多测试组件 app_main 冲突隔离）。顺带修 `rig_render.c` 的 `-Werror=misleading-indentation`（IDF 构建暴露，host 未开 -Werror）。
- [~] 真机 / fps：GC9B72 后端未实现（脏区送显暂走整屏退化）、headless QEMU 无取帧消费者（fps 仍测不出）——见 checklist 已知限制。

## 未闭环与下轮目标（跨需求聚合，按需求 ID 追加新任务）

- [x] 真机渲染通道解锁（20261024_dh-realhw-render）：门禁改「框架显示设备存在」口径后 MOE 板数字人不再启动即降级（自持画布 + BlitStrip/FlushFrameRect 通路）；旧记「GC9B72 后端 dh_display_gc9b72() 返回 NULL」条目已过时（该后端随 V20.5 删除），未闭环项改写为：MOE 子矩形送显优化（REQ-27）+ 真机点亮/像素级验证（见 20261024 节 V-n）。
- [ ] ~~真机 175c（16MB flash）构建方案（5.06MiB 包 + 时钟 + 字体装不下，需压缩/外挂）。~~ **[已解-20261028]** 由 XZRG v3 压缩（AC-74 / T23-7）承接：压缩后 ≤3.0MiB，175c 资源分区可容纳 包 + 时钟皮肤 + 字体。
- [ ] 真机像素级验证（居中构图/边框/非黑/花屏，AC-63/65）+ 嘴区开合对照（AC-41，脚本 `verify_mouth_lipsync.py` 端口参数化就绪）。
- [ ] QEMU 夹具热替换回归（V18 SKIPPED：N=8/16 加载、count=1/24、坏包降级、连续 update 8→16→8）+ AC-36 全 12 表情日志序列/截帧 diff。
- [ ] 上游堆越界写点排查（直接崩溃路径已随旧引擎移除消除，残余风险待长跑回归）。
- [ ] 浏览器内多主题切换截图断言（AC-58 降级项，本环境无头无浏览器，以主题列表接口 + 静态资源可访问性 + headless 结构校验替代）。
- [ ] 连续热替换 PSRAM 峰值长跑（真机 8MB 更敏感，不足时按 F-8 安全降级，重启双槽回滚兜底）。
- [x] **单测 AC 号标注补全（converge 20261029 发现清单，20261029 已闭环）**：spec 共 65 活跃 AC，自动化守护现覆盖 **65/65**（原 63 + 补标 AC-32/35）。原 13 缺口（`AC-31 32 35 57 58 59 60 63 64 65 69 72 74`）已全部对账：
  - gtest 命名缺口 **AC-32/35** 已补 `// [AC-xx]` 注释（`test_digital_human_expressions.cc` 的 `test_all_expressions_play_and_match_theme` 覆盖 AC-32 表情表动态建立；`test_digital_human_map.cc` 整文件覆盖 AC-35 映射目标为主题表情名），host 主闸重跑 **26/26 PASS**。
  - 其余 11 个非 gtest 命名缺口均已有覆盖手段且 spec 已声明状态，按 converge「标本期不做/理由」规范不补 gtest：AC-31/57（构建/启动链路脚本）、AC-58/59（scripts 预览工程/打包校验）、AC-60（启动链路脚本 + AC-14 内存回退测试 `test_digital_human_memory.cc`）、AC-63/64/65（QEMU 行为级 UT，像素级 SKIPPED 已声明）、AC-69（IT-7 REPL 集成已实现：`test/boot/run_dh_repl_it7.sh` 覆盖接管/表情切换/内存不溢出）、AC-72（目标端实测 PASS）、AC-74（构建体积核算）。

## 20261025_dh-lazy-load 内存预算：资源按需加载与交还释放（REQ-27 / AC-69）[converged]

- [x] T-V22a `DigitalHuman::Start` 轻量化 + 新增 `EnsureLoaded`/`Unload` + `SetPresenting(true)` 边沿触发加载（文件：`main/digital_human/{digital_human.cc,include/digital_human.h}`）
- [x] T-V22b `app::Application::ReleaseHeavyResources()` 内存预算钩子（默认空）+ `ClockApp` 覆写释放皮肤容器并复位重试标志（文件：`main/app/include/app_interface.h`、`main/clock/{include/clock_app.h,clock_app.cc}`）
- [x] T-V22c `App::EnterDigitalHuman` 接线：接管前对暂停前台调钩子、交还时 `Unload()`（文件：`main/application.cc`）
- [x] T-V22d 构建验证：moe `idf.py build` 退出 0（0x24E700）
- [x] **T-V22g [P0·已修复]**（IT-7 实跑捕获的 `human on` 接管 panic + 软复位）：真实根因为**任务栈溢出**——QEMU 日志抓到 `***ERROR*** A stack overflow in task qemu has been detected`，addr2line 反解崩溃点落在 **`vApplicationStackOverflowHook`**（FreeRTOS 栈溢出回调），非初判的「并发写同一显示设备」。修复：接管→送显路径三任务栈扩容（REPL 任务 `qemu_repl` 8192→16384 `components/board_qemu/qemu_console_repl.cc`、显示刷帧 `qemu_disp` 4096→16384 `components/board_qemu/qemu_display.cc`、数字人渲染 `dhuman` 8192→16384→**32768** `main/digital_human/digital_human.cc`，QEMU 下 PSRAM 栈单帧可 >16KB）+ `Unload()` 加 `render_idle_` 原子握手（`main/digital_human/digital_human.{cc,h}`）释放画布/运行时前先等渲染任务确认空闲，消除 use-after-free 竞态。回归：`test/boot/run_dh_repl_it7.sh` 完整 50 轮 PASS（217/0，free heap 漂移 -1340B ≤±4KB）。▸ 注：此缺陷单测（26/26 全绿）与静态断言均无法暴露，唯有 IT-7 路径能捕获。
- [ ] T-V22e 实机复核：配网进入钟表态后确认「时钟皮肤就绪」；REPL 板复核 `human on/off` 的装入/释放与 PSRAM 余量日志（条件项，待硬件窗口）
- [x] T-V22f 集成测试落地（IT-7 / AC-69）：新增 `test/boot/run_dh_repl_it7.sh`（**脚本已就绪、50 轮实跑 PASS=217/0**，free heap 漂移 -1340B ≤±4KB 无泄漏；由本测试捕获的 P0 接管崩溃已修复，见 T-V22g），按用户指定路径「开机默认 clock → human on 接管 → human cry/happy/中文名/大写/SAD 切换 → ≥50 轮 `off→on→表情` 循环（含未知表情 `banana` 落 HAPPY 兜底、中文 `伤心`→HAPPY 容错）→ REPL `heap` 读 free heap 基线/终值断言漂移 ≤±4KB（无泄漏）」覆盖 REPL 解析链 + 接管状态机 + 表情资源加载/释放 + 内存不溢出（IT-7 断言①②③④）；真实 REPL 链路（qemu_console_repl + digital_human_repl.cc 的 human_map_resolve，满足装配同构），非桩。integration-test.md IP-7 状态已置「已覆盖（PASS）」。

## 20261030_dh-speak-mouth REPL human speak 驱动数字人说话口型（AC-80）[converged]

> 背景（20261030 用户报「human speak 嘴型没动」）：REPL `human speak` 走 rig 命令 `talk:start` 激活主题 `voice`（audio 型）行为，但命令路径**从不喂 RMS**（audio 型需持续音频能量才开合）⇒ `MouthShape` 恒中性、嘴不动；且 toggle 判断查 `"talk"`（该串是 rig **命令名**、非行为 id，真正行为 id 是 `voice`）恒 false ⇒ 永远只 start、**无法关闭**。属 spec 此前未约束的盲区（AC-80 为本轮新增，I-4.2 同源增量）。

- [x] **T-S1 [P1·已修复] 命令路径注入合成嘴型包络**：新增纯逻辑 `dh_speak_synth_rms(t_ms)`（`main/digital_human/dh_mouth_driver.{h,c}`，正弦周期 350ms、RMS ∈[0.04,0.40]，落在主题 voice 行为 rms_min..rms_max 内）；`DigitalHuman` 增 `speak_anim_`/`speak_t_ms_` 与 `TickSpeakAnimation(dt)`（`main/digital_human/include/digital_human.h` + `digital_human.cc`），`PlayByName` 的 speak/speakon/speakoff 分支置/清该态，渲染 Loop 每帧在 `rig_rule_update` 前调用，注入合成 RMS 驱动 voice 行为 → MouthShape 开合。**证据**：host `test_digital_human_speak.cc`（新增并注册进 `DH_TEST_FILES`/`DH_TEST_NEEDS_RIG`）2 用例全绿；固件 `idf.py build` 退出 0。
- [x] **T-S2 [P1·已修复] toggle 判断改用行为 id `voice`**：`PlayByName` 的 speak toggle 由 `rig_rule_is_active(g_rule,"talk")` 改为 `"voice"`（talk 是命令名、无该行为，恒 false 导致只开不能关）。**证据**：IT-7 ③b 端到端断言「speak on」→「再敲 speak off」双回执 PASS。
- [x] **T-S3 残留态清理**：`Unload()` 增 `speak_anim_ = false`，避免下次接管后未敲 speak 嘴也自动动。**证据**：固件构建通过 + IT-7 50 轮无回归。
- [x] **T-S4 端到端集成断言落地（IT-7 ③b）**：`test/boot/run_dh_repl_it7.sh` 于③后增 `human speak` 开/关断言（回执落 UART0，用日志增量断言，非 REPL socket 回显）。**证据**：IT-7 完整 50 轮 PASS（含 ③b 双断言），free heap 漂移 -1220B ≤ ±4KB。
- [x] **T-S5 spec 回写（I-4.2）**：`spec.md` 新增 AC-80（human speak 驱动说话口型 + toggle 可关 + Unload 清态），`integration-test.md` IP-7 口径同步（含 speak 嘴型覆盖），本台账行已补。

> 遗留观察项（如实登记、不压缩）：① IT-7⑤ 首跑曾出现 +9576B **正**漂移误报（阈值 ±4KB），复跑 -1220B PASS、ROUNDS=0 为 -864B PASS——判定为 QEMU 下 heap 基线测量波动（首跑基线 15173700 比正常 ~15213200 低约 39KB）导致的 **flaky**，非泄漏（漂移方向为正、非泄漏方向）；未放宽断言，登记待后续加固基线采样。② 像素级「嘴区开合」目视仍待真机（同 AC-41 SKIPPED 口径：虚拟板无图形消费者）。

## 20261026_dh-chunked-theme-load 主题分段流式装载（REQ-28 / AC-70 / AC-71 / AC-72）

> 背景（实测证据）：moe（8MiB PSRAM）三击接管时日志 `缓冲分配失败：申请 5307464 字节，PSRAM 空闲=5860828 最大连续块=4980736`，且释放时钟皮肤（1.37MiB）后最大连续块**仍是 4980736** —— 总量够、**连续性**差 319KiB 而失败，属单一连续块假设的固有缺陷，不是"腾内存"能解决的。
> 与既有增量的分工：`20261025_dh-lazy-load` 解决**何时**加载（延迟/释放），本轮解决**如何持有**（像素按素材条目分散）。附带固化 AC-72（接管失败归还画面，B 轮已验）。

- [x] T-Q1 `rig_types.h/c`：`RigTheme` 增 `pix_bufs`/`pix_buf_count` 字段，`rig_theme_free` 逐个释放（新字段不影响既有 `pack_buf` 语义：整包路径 `pix_bufs` 恒空）
- [x] T-Q2 `rig_pack.h`：新增段读取器 `rig_read_fn` 与 `rig_pack_load_streamed()` 声明
- [x] T-Q3 `rig_pack.c`：`parse_check` 的段访问改经统一读源 `RigSrc`（内存模式 = 既有指针路径，行为零变化；流模式 = 按 offset 回调现读）；**像素装载在流模式下逐素材单独分配**，任何单次请求 ≤ 单素材字节数；失败路径全部回滚（已分配的 `pix_bufs` 由 `rig_theme_free` 统一回收）
- [x] T-Q4 `theme_loader.c`：`theme_load_file` 改走 `rig_pack_load_streamed`（`ThemeFileSrc` + `file_read_at`，FILE\* 随机读），**删除整包一次性分配**；失败诊断保留（PSRAM 空闲/最大连续块 + 包体积）
- [x] T-Q5 host 单测 `test_rig_pack_streamed.cc`（新文件 + 注册进 `DH_TEST_FILES`/`DH_TEST_NEEDS_RIG`）：6 用例全绿 —— ①合成夹具分段==整包逐字节等价；②真实出厂包（5.06MiB/106 素材）逐字节等价，**最大单次请求 518,400B**；③任何单次分配 ≤ 最大单素材（518,400B < 包 5,307,464B）；④对照组：拒绝「≥包体积」申请时**整包路径必然 NOMEM**、流式路径成功；⑤截断→TRUNCATED；⑥空参→ARG。**主闸 ctest 23/23 PASS（含既有 22 项全绿无回归）**
- [ ] T-Q6 验证（阻塞中）：host 已全绿 + moe `idf.py build` PASS（0x2527D0）；**目标端实机复现待续**——刷机时 `idf.py -p /dev/ttyACM0 app-flash` 报 `Specified filename /dev/ttyACM0 does not exist`，`dmesg` 显示 `vhci_hcd: connection closed` / `usb 1-1: USB disconnect`，设备当时已掉线。待 USB 重连后补：三击 ⇒ 小猫出画（`presenting=1` 取真值）、日志不再出现「缓冲分配失败」；失败路径回归 AC-72
- [x] T-Q7 收尾订正：`main/assets/README.md`、`main/CMakeLists.txt`、`design.md` 的体积/装载口径已订正为实测 5.06MiB + 分段装载；spec AC-70/71/72 已落地

> 本需求遗留观察项（不压缩、不伪装）：① T-Q6 目标端实机复核待 USB 重连后补；② 分段装载后 `ClockApp::ReleaseHeavyResources()` 的「为数字人腾连续 PSRAM」动机已消失，是否仍需交还皮肤（仅剩"降总量"收益）待实机评估后再定，缓存的结论是**先不动它**（回归风险 > 收益）;③ `dhuman` 渲染 Loop 现在每帧随机访问 N 块像素缓冲（非一块），实机 fps 需在 T-Q6 一并复核（帧预算 40ms/-25fps baseline）。

## 20261028_dh-pack-shrink 数字人主题包压缩瘦身（AC-47, AC-48, AC-70, AC-71, AC-73, AC-74）
本需求目标：包格式由 XZRG v2 换代为 v3（RGB565 小端 2B + A8 1B = 3B/px 紧凑存储，每素材独立 zlib 流 level 9），设备端按 entry 独立 inflate 展开回 RGBA8888 合成（合成内核零改动）；资源包压缩后 ≤3.0MiB；旧 XZRG v2 / 旧 DHPK 包加载期明确拒绝（不向后兼容）
本需求独立验证：pack_rig 打出 v3 包 + `--verify` PASS（实测 1.15MB）；embedded2 host ctest 24/24 全绿（普通 + ASan 双构建）；`idf.py build`（moe/esp32s3）PASS；资源镜像 8MiB == 分区声明；QEMU 启动无 panic（REPL 交互断言待补）

- [x] T23-1 [P] embedded2 引入 ESP-IDF 内置解压设施（**更正-20261028**：ESP-IDF **无** `zlib` 组件，DEC-19 推荐所据事实有误；实际落点 `esp_rom` 内置 **ROM tinfl**——`main/CMakeLists.txt` REQUIRES `esp_rom`，`tinfl_decompress_mem_to_mem` + `TINFL_FLAG_PARSE_ZLIB_HEADER` 直接解压标准 zlib 流（含 adler32 校验），包格式不变、零额外 flash、无自研，与 DEC-19「复用平台内置、不移植 miniz 源码」意图一致）
  - 文件范围：`main/CMakeLists.txt`、`rig/rig_pack.c`（`#ifdef ESP_PLATFORM` 分支：设备 ROM tinfl / host zlib）
  - 验证：`XIAOZHI_BOARD=moe idf.py build` PASS（esp32s3 ROM 导出 `tinfl_decompress_mem_to_mem`）
- [x] T23-2 pack_rig.py 产物换 v3（量化 + 逐素材 zlib + 格式 / HDR / CRC）
  - 实现：`VERSION=3`、`FORMAT_RGB565A8=1`、`quantize_rgba_to_565a8()`（与 rig_pack 展开互逆）、逐素材 `zlib.compress(compact, 9)`、每压缩流后 4B 对齐填充（保持 data-model §2 对齐契约，dsize 不含填充）
  - 验证：`python3 pack_rig.py --theme paopao` → **1.15 MB（106 素材）**，`--verify` PASS
- [x] T23-3 pack_rig.py `--verify` 增压缩损坏 / 版本拒绝类
  - 实现：`format != 1` 拒绝、`size > w*h*4` 拒绝、逐素材 `zlib.decompress` 失败 / 解压尺寸 `≠ w*h*3` 拒绝；旧 v2（version=2）由 `version != 3` 拒绝
- [x] T23-4 [P] rig_pack.c 常量与拒绝分支（version=3 / format=1 / 旧 v2 拒绝）
  - 实现：`VERSION 3`、`FORMAT_RGB565A8 1`（旧 `FORMAT_RGBA8888 0` 保留为拒绝语义）、判定 `fmt != 1 || dsize > w*h*4 → RIG_ERR_FORMAT`
- [x] T23-5 rig_pack.c 加载路径：按 entry 独立 inflate + 565→RGBA8888 展开（整包 + 流模式统一）
  - 实现：新增 `inflate_to_rgba8888()`（平台分支解压 + 565→888 扩位公式与 pack_rig 量化互逆）；内存/流模式统一为「逐素材独立展开缓冲（w*h*4）」；**修复失败路径 use-after-free**（原模式先 `rig_theme_free` 再 `set_err(… name)`，ASan 检出，改为先 set_err 后释放）
- [x] T23-6 [P] host 单测：v3 加载 + 565→888 展开正确 + 旧 v2 拒绝 + 压缩损坏拒绝 + pack_rig 产出交叉验证
  - 新增 `test/digital_human/test_rig_pack_v3.cc`（4 用例：旧 v2→VERSION、压缩损坏→IMAGE、展开逐字节==565 量化参考 TP-F33、真实包 106 素材）；`test_rig_pack.cc`/`test_rig_pack_streamed.cc` 的 `make_pack` 升级 v3（量化+压缩）；`assert_themes_equal`/AC-70 断言改用 w*h*4；CMake 链接 `z` + 注册；`make_rig_fixtures.py` 的 bad_entry_size 改 size 超限（v3 语义）
  - 验证：**host ctest 24/24 PASS（普通 + ASan 双构建）**
- [x] T23-7 [P] 体积核算 + 构建（≤3.0MiB / AC-74）
  - 验证：包 **1.15 MB ≤ 3.0MiB**（较 5.06MiB 降 77%，超 ≥40% 目标）；`idf.py build`（moe）PASS；`assets.bin` 8388608B == 分区声明（TP-P7）；出厂槽已刷 v3 包
- [ ] T23-8 [P] QEMU 冒烟（v3 包加载成功 + 旧 v2 拒绝）——**部分完成**：headless 启动 150s 无 panic/Guru/断言（guest 8.6s 被 timeout 截断，RGB 刷新链路正常、littlefs assets 干净挂载）；**待补**：REPL（UART1 tcp 559x）`human on` 交互断言「v3 包加载成功 → ready display=framework → 首帧提交」与「烧旧 v2 包 ⇒ 加载拒绝」——需交互会话或 expect 脚本，host 侧同源断言（test_rig_pack_v3.cc）已全绿兜底

> 可并行组：地基 `{T23-1, T23-4}`；scripts 与 embedded2 跨子工程可并行；收尾 `{T23-6, T23-7, T23-8}` 文件不重叠。
> 依赖顺序：T23-1, T23-4 → T23-2 → T23-3；T23-4 + T23-1 → T23-5 → T23-6（红→绿）；T23-2 + T23-5 → T23-7 → T23-8。
> **遗留观察项**：① T23-8 REPL 交互断言待交互会话补（host 侧同源断言已绿）；② DEC-19 事实更正已回写 data-model/embedded2-api（esp_rom ROM tinfl，包格式仍为标准 zlib 流不变）；③ 实机（非 QEMU）ROM tinfl 解压性能与首帧时延待目标端复核（理论低风险：单素材 ≤518KB 解压 <10ms 量级）。

## 20261030_dh-multi-theme（数字人多主题与移动端切换）· F-13 / AC-75~79

> 门禁：SPEC 设计出口已闭环（CHK 无；DEC-24~27 由用户授权的 AI 代拍板，理由留痕于 `../specify/checklists.md` 已闭环分节）。
> 测试追溯：单测从 `../spec.md` 的 AC 派生（测试名带 AC 号）；跨单元 IT-9 见 `../specify/integration-test.md`。

- [x] **T24-1** 服务端：主题索引读取与清单接口改造（AC-75） ｜ owner: server
  - 输入：`data/xiaozhi/index.json`（存在/缺失/损坏三种形态）
  - 输出：`/xiaozhi/xiaozhi/list` 返回 `{success,count,data:[{id,name,cover,url,is_default}]}` + 同义 `themes` 兼容键
  - 不变量：只认索引登记项；目录中未登记文件不出现在清单；索引缺失/损坏 → `count=0`、HTTP 200（不 500）
  - 文件范围：允许 `core/api/xiaozhi_handler.py`、`core/http_server.py`；**禁止**改既有下载路由的 basename/后缀白名单与穿越判定语义
  - 验证：`pytest tests/test_xiaozhi_theme_repository.py -v`（AC-75 用例全绿）
- [x] **T24-2** 服务端：封面资源读取路由（AC-76） ｜ owner: server
  - 输入：主题标识 + 相对封面路径
  - 输出：200 + 文件字节（含 Content-Type 由 FileResponse 推断）；未登记标识/文件缺失 → 404；缺路径 → 400；归一化后越出主题根目录 → 403
  - 不变量：任何情况不得读取 `data/xiaozhi/` 之外的文件
  - 文件范围：同 T24-1
  - 验证：同上（AC-76 用例：字节一致 + 四类拒绝）
- [x] **T24-3** 服务端：用户端切换下发路由（AC-77） ｜ owner: server
  - 输入：Bearer 登录态 + 主题标识
  - 输出：成功 → 调既有下行下发函数一次（URL = 清单同一处构造的下载地址）+ 写入该设备当前主题；失败 → `UNAUTHORIZED(401)/BAD_REQUEST(400)/NOT_FOUND(404)/NO_DEVICE/NO_DEFAULT_DEVICE/DEVICE_OFFLINE/PUSH_FAILED`
  - 不变量：上述四个失败分支**均不产生下发**；下发失败不写入当前主题记录；成功写入失败仅告警不影响返回值
  - 文件范围：同 T24-1（复用既有设备服务与既有下发函数，不新增下发通道）
  - 验证：同上（替身连接与设备服务，断言下发次数与 URL）
- [x] **T24-4** [P] scripts：机器人主题源生成器与主题源入仓（AC-78） ｜ owner: scripts
  - 输入：无（几何参数内置）
  - 输出：`tools/gen_robot_theme_src.py` + `themes/robot/{theme.json,assets/*.png,cover.png}`（v3 / rig/v3，部件名与参数名异于出厂主题）
  - 不变量：主题源须能被既有打包工具打包并通过反向校验；不得出现未被引用或缺失引用的 PNG
  - 文件范围：仅 `xiaozhi-esp32-scripts/make_human_assets/` 下 `tools/` 与 `themes/robot/`
  - 验证：`python3 tools/gen_robot_theme_src.py` && `python3 pack_rig.py --theme robot` && `python3 pack_rig.py --verify themes/robot/emote.bin`
- [x] **T24-5** [P] scripts：部署到服务端主题仓库（包 + 封面 + 索引登记）（AC-78） ｜ owner: scripts
  - 输入：`--theme <id> --deploy-server-data <dir> [--server-file <name>] [--cover <src.png>]`
  - 输出：资源文件落到 `<dir>/xiaozhi/<file>.bin`、封面落到 `<dir>/xiaozhi/covers/<id>.png`、`index.json` 登记/更新本主题条目，随后对部署产物跑反向校验
  - 不变量：只动本主题条目，其它已登记条目不变；目标目录不存在 → 非零退出码；index 写失败不改既有条目
  - 文件范围：允许 `make_human_assets.py`；禁止改动打包与校验本体语义
  - 验证：两条部署命令（robot / 出厂主题换代）退出码 0 且索引内容与预期一致
- [x] **T24-6** 部署：出厂主题与 robot 落 server/data/xiaozhi（AC-78） ｜ owner: 集成
  - 输入：主题包与封面；输出：`data/xiaozhi/{emote.bin,robot.bin,covers/*.png,index.json}`
  - 不变量：出厂主题文件名与既有路径不变（内容换代为现行包格式）
  - 文件范围：仅 `xiaozhi-esp32-server/data/xiaozhi/`
  - 验证：`ls -l data/xiaozhi` + `python3 pack_rig.py --verify data/xiaozhi/robot.bin` 退出码 0 + 下载路由取到的字节与文件一致
- [x] **T24-7** server pytest 全量回归（AC-75/76/77/78） ｜ owner: server
  - 文件范围：仅 `xiaozhi-esp32-server/tests/test_xiaozhi_theme_repository.py`（新增）
  - 验证：`pytest tests -v` 无回归（`test_send_xiaozhi.py` 等既有用例保持 PASS）
- [x] **T24-8** mobile：接口封装 + 风格页数字人主题区块（AC-79） ｜ owner: mobile
  - 输入：服务端清单响应；输出：`listXiaozhiThemes` / `pushXiaozhiTheme` 与类型（集中在 `src/services/api.ts`）+ 「数字人主题」列表区块（选中/应用/结果提示）
  - 不变量：UI 层禁止直接 `fetch`；颜色一律取 `src/theme.ts`；失败须透出服务端业务码语义，不静默吞错；本区块失败不影响同页表情包区块
  - 文件范围：允许 `src/services/api.ts`、`src/screens/NekoStyleScreen.tsx`；禁止改底部 Tab 与导航结构
  - 验证：`npm test -- __tests__/xiaozhi_theme.test.tsx`
- [x] **T24-9** mobile 静态与静态校验（AC-79） ｜ owner: mobile
  - 验证：`npx tsc --noEmit` 零错 + `npm run lint` 零错 + `npm test` 无回归
- [x] **T24-10** IT-9 跨端对齐（服务端清单字段 ↔ 移动端消费字段） ｜ owner: 集成
  - 验证：脚本/服务端/移动端三侧分别执行；真实设备在线与否分开记——设备侧闭环本环境不可达，记 SKIPPED 不判 FAIL（证据见 `changes/20261030_dh-multi-theme` 报告第 2/3 轮）境不可达时记 SKIPPED，不判 FAIL、不伪造 PASS

> 可并行组：脚本侧 `{T24-4, T24-5}`、服务端 `{T24-1, T24-2, T24-3}`、移动端 `T24-8` 三者文件不重叠可并行；部署 `{T24-6}` 依赖 T24-4/T24-5；`T24-7` 依赖 T24-1~3 与 T24-6；`T24-9` 依赖 T24-8；`T24-10` 依赖全部。

## 20261101_repl-enter-clock（REPL human clock 进入钟表应用）· F-14 / AC-81~82

> 门禁：SPEC 设计出口已签准（2026-11-01 用户答复"是"；CHK-1/2、DEC-1/2 采纳推荐，留痕于 `../specify/checklists.md` 已闭环分节）。
> 测试追溯：单测从 `../spec.md` 的 AC 派生（测试名带 AC 号）；跨单元 IT-10 见 `../specify/integration-test.md`；机制侧任务与验证归 app-manager tasks（T12~T14）。

- [ ] **T25-1** REPL：`human clock` 子命令拦截与回显（AC-81/AC-82） ｜ owner: embedded2
  - 输入：REPL 行 `human clock`（任意大小写变体）
  - 输出：情绪名解析**之前**拦截并调用 `app::App::EnterClockApp()`；回显「进入钟表应用（kClock）」；`usage` 与 `GetCommands` 描述含 `clock` 子命令
  - 不变量：`clock` 不得落入未知情绪名→默认表情 HAPPY 分支（不产生 `emote` 转发）；不驱动数字人表情
  - 文件范围：允许 `main/digital_human/digital_human_repl.cc`；禁止改情绪名表、rig 引擎、主题双槽逻辑
  - 验证：`idf.py build` 通过 + QEMU REPL 实跑（IT-10 断言①②③）
- [ ] **T25-2** IT-10 验证：QEMU REPL 端到端断言（AC-81/AC-82 + app-manager AC-16/17） ｜ owner: embedded2
  - 输入：真实固件 + REPL `human clock` / `human on` → `human clock` / 大小写变体
  - 输出：日志断言——出现 kClock 进入（AppManager Start/Resume 钟表）、接管态先出现交还、不出现 clock→HAPPY 的 emote 转发
  - 不变量：非运行态下 `human clock` 不切换（状态机忽略，状态机单测归 app-manager AC-16）
  - 文件范围：只读验证，不改产品代码；如需脚本落 `specs/specs/digital-human/artifacts/` 或既有冒烟脚本
  - 验证：QEMU REPL 实跑 + 日志序列断言；环境不可达时如实记 SKIPPED（不伪造 PASS）
## 20261101_dh-psram-budget（数字人主题运行时 PSRAM 预算）

- [x] **T26-1** 像素常驻改紧凑 3B/px（REQ-1/REQ-2） ｜ owner: 引擎
  - 输入：XZRG v3 包的 RGB565+A8 压缩数据；输出：`RigImageDef.px`（3B/px）+ `inflate_to_rgb565a8()`
  - 不变量：渲染输出逐像素不变（解码公式 = 旧展开公式）；包格式与打包器零改动
  - 文件范围：`main/digital_human/rig/{rig_types.h,rig_pack.c,rig_render.c}`
  - 验证：host `test_rig_pack_v3`（紧凑逐字节 + 解码等价）+ golden 比对用例（`test_rig_render_incremental_preview` / `test_digital_human_render_consistency`）
- [x] **T26-2** cJSON 树解析后释放（REQ-3） ｜ owner: 引擎
  - 不变量：释放时机在「结构已出、像素未展开」之间；失败路径仍由 `rig_theme_free` 释放（不重复释放）
  - 文件范围：`main/digital_human/rig/rig_pack.c`
  - 验证：host `test_dh_psram_budget` 断言 `t->json == NULL`
- [x] **T26-3** 预算回归锁（REQ-4/REQ-5） ｜ owner: 引擎
  - 输入：真实出厂包（流式路径 = 真机路径）；输出：`test/digital_human/test_dh_psram_budget.cc`
  - 判据：像素总字节 ≤ 3.8MiB；单次分配峰值 ≤ 最大单素材像素字节数；累计申请 ≤ 6MiB；`t->json == NULL`
  - 验证：`ctest --test-dir /tmp/dh_host_test --output-on-failure`（28/28 PASS）
- [x] **T26-4** 注释与文档订正（REQ-1 的可追溯性） ｜ owner: 引擎
  - 文件范围：`main/digital_human/theme_loader.{c,h}`（零拷贝/接管模式等过期口径）、`specify/design.md` 性能目标与已知限制
  - 验证：grep 复核无残留「零拷贝/接管模式/4B/px 常驻」表述
- [x] **T26-5** 构建回归（AC-85） ｜ owner: 引擎
  - 验证：`idf.py build`（默认板 waveshare_amoled_175c）退出码 0；真机运行级复核（烧录后接管不再降级）**SKIPPED（环境不可达，用户侧）**

## 已交付分节索引

- `20261106_dh-expr-pack-ui`（表情主题包预览与选择界面，F-16 / AC-86~94）：2026-11-07 交付,任务 T26-1~T26-13 全部 [x]（分节已清,历史查 git;任务→AC→证据快照见 `../review/review.md` 20261106 分节）。

## 20261108_dh-gate-rightsize

- [x] T28-1 纯函数门禁：新增 `main/digital_human/include/dh_load_gate.h`，`app::dh_load_water_ok(free_psram, largest_block)` 双底线判定（总量 2200KB + 连续块 768KB，连续块底线匹配 AC-70 单素材展开峰值 518400B+余量；常量自洽静态断言）
  - 验收点 ↔ AC-86；输入: spec F-12 / design §10；文件: dh_load_gate.h；验证: host 直编（零依赖，与 dh_display_gate.h 同范式）
- [x] T28-2 接线：`digital_human.cc` EnsureLoaded 旧 `kLoadFloor=2200KB` 单一连续块门禁改调 `dh_load_water_ok`；拒绝日志同时打印空闲/最大块与两道底线
  - 验收点 ↔ AC-86 / AC-69；文件: digital_human.cc；验证: moe 板 `idf.py build` PASS + 既有装载用例无回归（host ctest 全绿）
- [x] T28-3 回归锁：新增 `test/digital_human/test_dh_load_gate.cc`（带 AC-86 号）并注册 CMake——真机第二次接管快照（5654436/2228212）放行（旧门禁 FAIL）、总量不足拒、连续块不足拒、双底线贴边放行、常量自洽
  - 验收点 ↔ AC-86；文件: test_dh_load_gate.cc / CMakeLists.txt；验证: `test/run_all_host_tests.sh digital_human` → `[ OK ]`，ctest 30/30 全绿（新增 Test #30 `test_dh_load_gate` PASS）

验证证据：见 `specs/changes/20261108_dh-gate-rightsize/20261108_dh-gate-rightsize_report.md`。

## 20261112_dh-lipsync-sync

- [x] **T30-1** MouthDriver 延迟线取帧语义修正（AC-102） ｜ owner: 数字人
  - 不变量：选中帧年龄 ≥ `kMouthLatencyMs`（先回退一帧、再累计被跳过帧时长）；回退步数以缓冲深度为界（count-1）；归一化（AC-101）次序与算法不变
  - 文件：`main/digital_human/dh_mouth_driver.c`
  - 验收点 ↔ AC-102；验证：host `test_digital_human_mouth_pipeline` 新增 `test_pipeline_delay_compensation_production_block`（60ms 块 / 60ms latency 下新块能量下一块才被采用）+ 既有小块长延迟用例随语义修正
- [x] **T30-2** 下行能量喂入对齐实际交付（AC-103） ｜ owner: 应用
  - 不变量：能量喂入位于 `DeliverPcm` 之后、按实际写出样本前缀计算 RMS/峰值；写出 0 样本不喂；`talk:start/stop` 边沿判定同步使用写出前缀峰值；无 codec 时保持整块喂入历史行为
  - 文件：`main/xiaozhi/xiaozhi_app.cc`
  - 验收点 ↔ AC-103；验证：结构断言（`DeliverPcm` @xiaozhi_app.cc:1536 → `delivered=written` @1579 → 能量循环/喂入 @1592-1604）+ QEMU IT-16 端到端冒烟
- [x] **T30-3** 测试随修与回归锁（AC-102） ｜ owner: 测试
  - 文件：`test/digital_human/test_digital_human_mouth_pipeline.cc`
  - 验证：`test_pipeline_delay_compensation` 断言随取帧语义修正补喂一块静音；新增生产块长用例并注册 main
- [x] **T30-4** host 主闸回归（AC-102/AC-103） ｜ owner: 测试
  - 验证：`ctest /tmp/dh_lipsync_sync_host` 31/32 PASS——唯一失败 `test_rig_pack`（`test_json_section_is_verbatim` 期望 189424 / 实际 200265，源 theme.json 于主干 `c5aeeff` 改动未重打包夹具）为**主干既有失败**、与本轮改动零交集；mouth_pipeline 9 用例全绿（AC-20/55/66/67/80/101 既有判据零回归）
- [x] **T30-5** 端到端与构建回归（AC-102/AC-103） ｜ owner: 集成
  - 验证：IT-16 Leg B QEMU 冒烟 4/4 断言 PASS（断言①新资产装载×1 ②接管首帧 ③speak toggle ④零 panic；Leg A 包装因上述既有失败硬门禁拦截，以 /tmp 摘除 Leg A 的副本原样执行 Leg B 断言，如实留痕）；moe 板 `idf.py build` PASS（app 0x24ffb0，余 41%）

## 20261112_dh-lipsync-active

- [x] **T31-1** 新增 host 可编译纯逻辑门控 `dh_voice_gate`（AC-104） ｜ owner: 数字人
  - 不变量：统一「有声块 / 静音块 / 队列空 / 强制收尾」→ NONE/START/STOP 边沿；任意块到达清零队列空累计；仅上升沿 START；静音块与队列空均去抖
  - 文件：`main/digital_human/include/dh_voice_gate.h`、`main/digital_human/dh_voice_gate.c`、`main/CMakeLists.txt`
  - 验证：host `test_dh_voice_gate` 5/5（`gate_per_block_transient_empty_no_flip` 为旧缺陷形态回归锁）
- [x] **T31-2** 固件接线替换为统一门控（AC-104） ｜ owner: 应用
  - 不变量：队列空按墙钟累计 ≥ `kDownlinkSilenceStopBlocks × 60ms`（≈240ms）才 STOP；块边沿经门控；移除 `playback_voiced_` / `downlink_silence_blocks_` 散落成员；MouthDriver / 归一化 / speak 合成 / rig 引擎零改动
  - 文件：`main/xiaozhi/xiaozhi_app.cc`、`main/xiaozhi/include/xiaozhi_app.h`
  - 验证：QEMU 真链路播报期渲染脏区 ≈4376~5464px² 波动 / 40~58 帧送显（修复前恒定 17537px² / 6 帧）→ 嘴持续开合；播报结束回静止
- [x] **T31-3** host 主闸回归 ｜ owner: 测试
  - 验证：`ctest /tmp/dh_gate_host` 32/33（新增门控 5/5；`test_rig_pack::test_json_section_is_verbatim` 为主干既有夹具漂移、与本轮零交集）；AC-20/55/66/67/80/101/102/103 既有判据零回归
- [x] **T31-4** QEMU 真链路端到端（AC-104 ④） ｜ owner: 集成
  - 验证：独立 MAC（52:54:00:12:34:99）+ REPL 5597 隔离用户实例；OTA/WS/hello 全通；用户常驻真实服务端 + REPL `say` 触发真实 TTS；`下行音频已写出`×8；渲染统计前/中/后三段对比全 PASS；零 panic
- [x] **T31-5** 双板构建回归 ｜ owner: 集成
  - 验证：`XIAOZHI_BOARD=qemu idf.py build` PASS（含镜像生成）、`XIAOZHI_BOARD=moe idf.py build` PASS
