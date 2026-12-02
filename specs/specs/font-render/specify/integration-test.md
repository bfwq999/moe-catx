# 跨单元集成测试设计：font-render（字体资源与光栅化引擎 · embedded2）

> **20261028_specs-rewrite 注记**：自 plan/unittest.md 改写为跨单元集成测试设计（IP-n/IT-n）；旧 TP-n/UT-n 编号保留映射，见下。原 `unittest.md` 的 U-n/UT-n 承接版用例清单按新规范不再维护（单元测试从 `./spec.md` 各 AC 就地派生，测试名带 AC 号；历史版本看 git）。
> 宪法符合性：沿袭 design.md 门禁结论（通过）。
> 端到端运行命令与环境限制见 `./quickstart.md`，本份不复述命令。

## 分工与边界

- 单元测试：从 `./spec.md` 每条 AC 就地派生（测试名带 AC 号，grep 可定位）；判据命令唯一落点 `./quickstart.md`（§1 构建、§2 静态断言、§3 宿主 ctest、§5 容量与烤入核验）。
- 本份测什么（跨单元耦合）：① 应用层装配切口 ↔ framework 字体引擎加载接口 ↔ 框架装配时序（加载先于任何绘制、失败仅告警）；② 三板显示设备 ↔ 引擎光栅化模板 ↔ 既有送显通路（SetFontSize/resolve/blit/measure 接线、`DisplayDevice` 公开签名守恒）；③ 构建期资源烤入流水线（asset-build 域）↔ 运行期 `/assets/font` 读取（生产者—消费者资源契约）。
- 不测什么：单单元内部行为（UTF-8 解码、回落解析、堆预检纯函数、短读边界——归 AC 派生单元测试）；界面观感与真机目测（归人工验收）。
- 谁跑：结构与静态判据 ③ IMPLEMENT/④ CONVERGE 执行（quickstart §2/§5）；宿主 ctest 见 quickstart §3；运行级（IT-2/IT-4/IT-6）依赖空闲 QEMU 与端口纪律（5590–5599，避开用户 5555/5557），由 ④ CONVERGE 补跑（tasks V2）。
- 子工程分节：本组件仅涉 xiaozhi-esp32-embedded2（单子工程）；消费侧 clock-theme 的字集覆盖校验归其自身 AC-4，不在本份。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
|---|---|---|---|---|
| IP-1 | 应用层装配切口（`main/application.cc` `SetupEventListeners`）↔ framework 字体引擎（`display_font`）↔ 框架装配时序 | 步 0 storage 挂载 → 步 ③ 应用层双字体加载（主+回落，各含堆预检、失败仅 `ESP_LOGW`）→ 步 ④ 板级 Init → 首绘；时序契约=加载先于任何绘制 | 结构判据已落（quickstart §2 AC-12 行）；运行级日志序列待 V2 | IT-1, IT-2 |
| IP-2 | 三板显示设备（qemu/waveshare/moe `*_display.cc`）↔ 引擎光栅化模板 ↔ 既有送显通路 | 板级 BlitText 每次绘制前置 `SetFontSize(40)` → 逐码点 `resolve_font`（主→回落）→ `blit_glyph` A8 位图按板像素格式（RGB565/XRGB8888）alpha 合成 → `font_adv_px`/占位 8px 前进 → 既有送显通路（QEMU framebuffer / CO5300 draw_bitmap）；定位经 `measure_text_lvgl` 同一度量；`DisplayDevice` 公开签名守恒 | 结构接线判据已落（quickstart §2）；qemu 板点阵回落 4 处命中=AC-11 PARTIAL 实证；运行级上屏待 V2 | IT-3, IT-4 |
| IP-3 | 构建期烤入流水线（根 CMake assets 镜像，asset-build 域）↔ 运行期资源读取（引擎 `fopen` `/assets/font/`） | `main/assets/font/` 双套 TTF → littlefs `assets.bin` → `assets` 分区 → 运行时读入持久缓冲（引擎按指针引用不拷贝）；文件缺失/短读/超堆走降级 | 结构与容量判据已落（quickstart §2 AC-8 行 / §5）；运行级资源就绪观测待 V2 | IT-5, IT-6 |

### IP-1 应用层装配 ↔ 引擎加载 ↔ 框架装配时序（加载先于首绘）｜ P1 ｜ 判据：quickstart §2 AC-12 行（结构）+ §6（运行级）

- 链路：framework 装配序步 0 挂载 `/assets` → 步 ③ `App::SetupEventListeners()` 开头 `DisplayFontLoadFromFile`（主）+ `DisplayFontLoadCJKFromFile`（回落），各含堆预检、失败仅 `ESP_LOGW` → 步 ④ 板级 Init → 首绘（启动文案）。
- 真实依赖：无替身——装配时序由 framework `App::Init` 真实代码决定；运行级依赖 QEMU 实例（端口纪律 5590–5599）。
- 断言：IT-1（结构，已落）——三板显示实现中加载调用与字体路径字面量 0 命中；应用层唯一加载点（3 常量 + 2 调用）位于 `SetupEventListeners` 开头。IT-2（运行级，条件项 SKIPPED→V2）——主/回落两条 `tiny_ttf font ready` 日志均先于 display ready/boot screen；人为制造加载失败（空 assets/错误路径）时仅 W 告警、启动仍达 Running。
- 为什么单元测试抓不到：「加载确实发生在任何绘制之前、失败不阻断启动」是框架装配序与应用层切口串联后的时序性质，任一单元的单测全绿都证明不了。

### IP-2 板级显示设备 ↔ 引擎光栅化模板（三板接线与接口守恒）｜ P1 ｜ 判据：quickstart §2 AC-3/4/9、AC-11 行（结构）+ §6（运行级）

- 链路：三板 BlitText 每次绘制前置 `SetFontSize(40)` → 逐码点 `resolve_font`（主→回落）→ `blit_glyph` A8 位图按板像素格式（RGB565/XRGB8888）alpha 合成进帧缓冲 → `font_adv_px`/占位 8px 前进 → 既有送显通路；居中/定位经 `measure_text_lvgl` 同一度量。
- 真实依赖：无替身——模板与各板 blend 均为产品代码；运行级依赖 QEMU。
- 断言：IT-3（结构，已落）——三板接线符号命中；`lv_init/lv_display_create/flush_cb` 全仓 0 命中（F-7 未落地反证，命中即路线复活须回 design.md/spec.md 改状态）；`DisplayDevice` 公开绘制签名跨轮不变（AC-5 审查）；qemu 板 `kGlyphs/FindGlyph/Blit8x8Char` 4 处命中=AC-11 PARTIAL 实证（V1 清理后本判据改「三板皆空」）。IT-4（运行级，条件项 SKIPPED→V2）——中文+ASCII 混排上屏、字号切换对比无重叠堆叠（hello 重叠回归项）、缺字形占位前进不错位。
- 为什么单元测试抓不到：模板与各板像素格式 blend、送显通路的配合是跨单元接缝；签名守恒要靠消费方（钟表视图/演示文案）零改动编译运行来证，单板单测证不了三板一致。

### IP-3 资源烤入流水线 ↔ 运行期读取（/assets/font 生产者—消费者）｜ P1 ｜ 判据：quickstart §2 AC-8 行 + §5（结构/容量）+ §6（运行级）

- 链路：构建期 fonttools 子集化产物（`font_latin.ttf` ≈20KB + `font_cjk_common.ttf` ≈1MB；`font_puhui_subset.ttf` 为无引用残留，V4 清理对象）随 `main/assets/` 整目录烤入 littlefs `assets.bin` → 刷入 `assets` 分区 → 运行时 `fopen` 读入 `std::vector` 持久缓冲（引擎按指针引用不拷贝）。
- 真实依赖：烤入端归 `specs/specs/asset-build/`（已迁入五件套）流水线；运行端为引擎真实读文件；容量判据按各板分区表现值（qemu 0x9E0000≈9.87MB / 1.75C 8MB）。
- 断言：IT-5（结构/容量，已落）——资源目录双套在用 + mkstorageimg/flash_to_partition 烤入登记命中 + 旧编译期内嵌字体源 0 命中；`stat` 实测 vs 分区表比对。IT-6（运行级，条件项 SKIPPED→V2）——双字体 ready 日志出现（资源真实从 /assets 读入）、文件缺失时降级不 panic。
- 为什么单元测试抓不到：烤入在构建域、读取在运行域，镜像合成/分区布局/挂载路径任一环错位只有「真烤入 + 真读取」串起来才知道；短读/空文件边界虽属引擎内单测（UT-11/UT-10），其触发面在本链路的资源侧。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
|---|---|---|
| UT-14/TP-13 运行级全组（字号对比、hello 重叠复核、移除字体降级启动、日志序列） | 环境受限：需空闲 QEMU 实例与端口纪律（5590–5599）；迁移对齐轮与结构重写轮均禁跑构建/测试 | tasks V2 补跑（quickstart §6）；环境不满足记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS |
| UT-15/TP-15 F-7 全量 LVGL 显示栈断言 | 规划项：F-7 未落地、无 AC（旧路线已被替代管线达成业务目标） | F-7 经人工终局裁定（tasks V6）选择实施后启用；裁定废止则本条随 F-7 改「废止留档」 |
| 无 PSRAM 降级重启循环场景的 QEMU 复现 | 需 PSRAM 模拟关闭，成本高 | 以宿主单测（UT-6/UT-10，quickstart §3）承载判定验证；真机复现转人工验收 |

---

### 旧 TP/UT → 新落点映射

> 旧 `plan/unittest.md`（承接版：U-1~U-5 被测单元 / UT-1~UT-15 用例，源自原 spec/testpoints.md TP-1~TP-15）按新规范退役：单元测试从 AC 就地派生、不另立清单；用例清单不复制（历史看 git），跨单元断言要点已吸收进上方 IP 小节。

| 旧编号 | 内容要点 | 新落点 |
|---|---|---|
| TP-1/UT-1 | 双板构建主闸（AC-1/3/5/6） | AC 派生单元测试承载（quickstart §1） |
| TP-2/UT-2 | 引擎依赖与开关静态断言（AC-1/7） | 同上（quickstart §2） |
| TP-3/UT-3 | 资源落位与烤入（AC-8） | IP-3 / IT-5（quickstart §2 AC-8 行） |
| TP-4/UT-4 | 加载职责断言（AC-12） | IP-1 / IT-1（quickstart §2 AC-12 行） |
| TP-5/UT-5 | 多字体回落解析与同步缩放（AC-14） | AC 派生单元测试（引擎内，quickstart §2 AC-14 行） |
| TP-6/UT-6 | 堆预检宿主单测（AC-13） | AC 派生单元测试（quickstart §3） |
| TP-7/UT-7 | 字号与度量入口（AC-9） | AC 派生单元测试（quickstart §2 AC-9 行） |
| TP-8/UT-8 | 绘制通路与接口守恒（AC-3/5） | IP-2 / IT-3（quickstart §2 AC-3/4/9 行） |
| TP-9/UT-9 | 降级主路径占位前进（AC-4） | AC 派生单元测试（控制流）+ IP-2 断言吸收（IT-4 运行面） |
| TP-10/UT-10 | 堆预检判定边界（AC-13） | AC 派生单元测试（宿主，quickstart §3） |
| TP-11/UT-11 | 资源短读边界（AC-4/8） | AC 派生单元测试（引擎内） |
| TP-12/UT-12 | 点阵回落现状核查（AC-11） | IP-2 / IT-3 断言吸收（PARTIAL 实证；V1 清理后改「三板皆空」） |
| TP-13/UT-14 | QEMU 上屏与日志序列（AC-3/4/7/9/12 运行面） | IP-1/IP-2/IP-3 运行级 IT-2/IT-4/IT-6（条件项，V2） |
| TP-14/UT-13 | 体积比对 vs 分区（AC-6/10） | AC 派生单元测试承载（quickstart §5；旧 ≤121KB 目标超标如实留痕 V4） |
| TP-15/UT-15 | F-7 规划项断言（无 AC） | 本期不做表（V6 裁定后启用/废止） |

- 旧豁免登记（unittest.md「豁免」节）随映射承接：TP-13 环境受限→IT-2/4/6 条件项；TP-15 规划项→本期不做表。
- 旧「补充维度」：AC-2（lv_font_conv 历史口径）不设判据、不执行，原文留档 `specs/changes/20261020_font-render/requirement.md`；无量化性能 AC、无用户输入与权限面（字体仅来自只读资源分区）——维持不设。
