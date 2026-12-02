# design.md — font-render 公共·主纲（设计现状）

> 本文是字体资源与光栅化引擎组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（渲染接口契约 + 板级接线 + 偏差记录）、`data-model.md`（字体资源格式 / 度量数据 / 构建产物契约——本组件无数据库表）、`quickstart.md`（命令唯一落点：字体生成/构建/校验/运行观测）、`integration-test.md`（跨单元集成测试设计）；决策确认历史闭环留痕见 `checklists.md`（当前无待答 CHK/DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **已生成**（版本 1.0.0，批准 2026-10-20——晚于旧四文件时代，旧 design 未曾对照，本次迁移补记）：ESP-IDF v6.0.2 / C++ / spec-plan 职责边界红线均满足；子工程事实以 `xiaozhi-esp32-embedded2/AGENTS.md` 为准（依赖方向 `main → board_<x> → framework`、host 优先可测性设计、QEMU 端口纪律 5590–5599 严禁 5555/5557、`test/<module>/` 宿主机 Unity+CTest 约定）。
>
> **宪法符合性：通过**（2026-10-20 迁移时点按现行 constitution + AGENTS 核对；联动项：framework 组件已于 2026-10-21 迁入五件套（`specs/specs/framework/`），其分层口径把 `display_font` 归属指向本组件、与本轮核实一致，无出入）。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2）；字体引擎代码归 framework 组件（框架级基础设施子模块） |
| 目标平台 | ESP32-S3；三板显示实现共用同一光栅化路径（board_qemu / board_waveshare_amoled_175c / board_moe〔board-moe 组件迁移进行中，只登记〕） |
| 主要依赖 | `lvgl/lvgl ^8.3.0`（**仅作 tiny_ttf 矢量取字引擎**，经 framework `idf_component.yml` 声明、`REQUIRES lvgl` 随框架传递；不启用 LVGL 显示栈/控件/动画——F-7 未落地条列为其反证）；无 `esp_lvgl_port`、无 `esp_mmap_assets`/`esp_emote_gfx` |
| 构建配置 | `CONFIG_LV_USE_TINY_TTF=y`、`CONFIG_LV_MEM_CUSTOM=y`（引擎内存走系统 malloc，全程不调 `lv_init`，内置 TLSF 池不初始化——2026-09-25 D-FONT-05 崩溃修复）、`CONFIG_LV_ASSERT_HANDLER_INCLUDE="stdint.h"`（覆盖组件默认空串否则编译失败）；真源见 `data-model.md` §3 |
| 字体资源 | 双套 TTF 子集（拉丁主字体 + 中文常用字回落），构建期 fonttools 子集化、随 `main/assets/` 整体烤入 littlefs `/assets/font/`（流水线归 `specs/specs/asset-build/`（已迁入五件套））；运行时 `fopen` 读入内存、`std::vector` 持久持有 |
| 存储 | 本组件**无 NVS 键、无数据库表**；字体只读自 `/assets`（挂载归 framework storage 能力） |
| 测试框架 | 结构断言（grep 静态扫描）+ 双板 `idf.py build` + 宿主机 Unity/CTest（堆预检纯函数 `test/display_font/`，天然可 host 测——符合 AGENTS"能 host 就不 QEMU"）+ QEMU 运行观测（条件项） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：字形 blit 为逐像素 alpha 合成（软件光栅），目标字号 40px 基线、板级按角色覆写 |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，字体路径字面量只在应用层（REQ-12）；② framework/display_font 不触达板级代码、不持有业务文案；③ `DisplayDevice` 公开绘制签名守恒（REQ-5）；④ 分配失败不得演变为中止——`-fno-exceptions` 环境下 new 失败经 stub abort（REQ-13 预检的根因约束） |
| 规模/范围 | framework 组件 `display_font/`（引擎与光栅化模板）+ 三板 `*_display.cc` 文字接线 + `main/application.cc` 加载点 + `main/assets/font/` 资源 + 根 CMake 烤入登记；消费侧联动 `specs/specs/clock-theme/`（皮肤叠加文本、字集覆盖判据）、`specs/specs/multilingual/`（已迁入五件套；文案资源解耦）、`specs/specs/digital-human/`（表情通路不经本引擎） |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_font-render/         # 需求台账（旧各轮原文分节留档 + 完成报告）
│   └── specs/specs/font-render/               # 本组件（specify/ 七份 + tasks/ + review/ + .loop-state.json）
├── xiaozhi-esp32-embedded2/                  # 固件工程（唯一部署子工程）· 对应 xiaozhi-esp32-embedded2-api.md
│   ├── components/framework/display_font/    # 引擎子模块：display_font.cc + include/display_font.h（裸名随框架传递）
│   │   └── include/display_font_heap.h       #   堆预检零依赖纯函数（host 可测）
│   ├── components/framework/CMakeLists.txt   # 源/头登记 + REQUIRES lvgl
│   ├── components/framework/idf_component.yml# lvgl ^8.3.0 依赖声明（framework 承担，非各板）
│   ├── components/board_qemu/qemu_display.cc # QEMU 板文字接线（XRGB8888；仍含点阵回落——AC-11 差异点）
│   ├── components/board_waveshare_amoled_175c/waveshare_display.cc  # 1.75C 板（RGB565；点阵已移除）
│   ├── components/board_moe/moe_display.cc   # moe 板（点阵已移除；规格已迁 `specs/specs/board-moe/`）
│   ├── main/application.cc                   # 应用层字体加载点（路径/基础字号常量，REQ-12）
│   ├── main/assets/font/                     # 双套在用 TTF + 一套残留待清理（data-model §1）
│   ├── main/assets/mkstorageimg/             # littlefs 镜像生成器（asset-build 批次域，只引用）
│   ├── CMakeLists.txt                         # assets 镜像烤入登记 + "LVGL 仅字体引擎"纪律注释
│   ├── sdkconfig.defaults                     # 引擎/内存/断言头三项配置
│   └── test/display_font/                    # 堆预检 host 单测（Unity + CTest，独立 cmake）
└── xiaozhi-esp32-server/                     # 服务端——本组件不涉及（零交集）
```

## 3. 宪法/门禁符合性核对

- 分层：引擎归 framework 基础设施子模块、路径字面量归应用层、板级仅调用——符合依赖方向红线（REQ-12/D-FONT-07 即该红线在字体域的落实）。
- 可测性：堆预检抽零依赖纯函数走 host ctest，符合 AGENTS L1"新逻辑默认抽零依赖纯函数"条款；光栅化模板依赖 LVGL 类型不可 host 编译（现状如实记录，改进候选见 tasks V7 附注，非任何 AC 判据）。
- 复用第三方（总纲 §6.2）：字体引擎直接复用 LVGL tiny_ttf + fonttools 子集化，无自研字体引擎/子集工具基础设施；自研部分仅为"字形 blit 进既有帧缓冲"的业务装配（见 §4）。
- 命令归宿：全部构建/校验/生成命令单点落 `quickstart.md`；integration-test.md 只留指针。
- 冻结后复检：2026-10-20 迁移对齐轮未改码，仅按现状修正文档口径（偏差①~⑧ 逐条见 `xiaozhi-esp32-embedded2-api.md` §4）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 字形 blit + 文本排版自研（光栅化模板：A8 位图 alpha 合成、前进宽度步进、占位、测量） | 工程显示管线是"帧缓冲 + 既有送显"形态，LVGL 显示栈未引入（F-7 未落地）；取字仍全复用 LVGL 字体 API（`lv_font_get_glyph_dsc/bitmap`），自研面仅剩"把字形写进自家像素格式"的薄层 | 候选 A：引入全量 LVGL 显示栈（旧 design §3 原案）——被现状事实否定：各板 flush 通路/内存/时序改造成本高、且用户接受 engine-only 路线持续工作至今（2026-09-26 起）；候选 B：esp_mmap_assets/esp_emote_gfx——spec 明令不引入。注意本工程 tiny_ttf 度量按像素直存（非 1/16 定点），照抄 LVGL 排版常数会致横向重叠（历史 hello 重叠 bug 根因，已在实现注记固化，见 xiaozhi-esp32-embedded2-api §3） |
| 双套 TTF（拉丁 20KB + 中文常用字 ~1MB） | 单套"界面用字子集"（旧 46KB 方案）覆盖不足，界面文案扩充后需 GB2312 级常用字兜底；拉丁单独紧凑子集避免为 ASCII 也拖 1MB 字形表 | 单套全量 CJK 字体 ~4MB+ 超分区余量；位图预烘焙多字号则回到点阵叠加老路（REQ-7 已废止）。体积超标 AC-10 如实登记，缩减候选（更小子集表/按模块分字集）转 tasks V4 |

## 5. 变更记录

- 20261020_font-render 自旧 `design.md`（背景约束 + §1~§4 + §2b/2c/2d + 偏差 D-FONT-01~07）拆分迁入：技术上下文/结构/门禁/自研举证归本文件；接口契约归 `xiaozhi-esp32-embedded2-api.md`；资源格式/度量/构建产物归 `data-model.md`；验证命令归 `quickstart.md`；历史决策摘要归 `checklists.md`。并**按当前实现对齐**：engine-only 现状口径（偏差①②）、双套字体与堆预检补录（偏差③⑥）、qemu 点阵回落残留与体积超标如实登记（偏差④⑤）、framework 回写未执行与残留资源转 tasks（偏差⑦）、loop-state 与设计文 D-FONT-05 编号冲突留痕（偏差⑧）。设计口径变更点逐条见 `xiaozhi-esp32-embedded2-api.md` §4。
