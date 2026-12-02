# 接口设计：xiaozhi-esp32-embedded2 子工程 · font-render 组件（现状）

- 契约来源：本文件即字体光栅化引擎对外接口契约的定义处（其余子工程文档只引用；资源/度量口径看 `data-model.md`）。渲染**目标接口**（`DisplayDevice` 公开绘制原语）契约本体归 framework 组件五件套（`specs/framework/`〔旧目录，批次 A 迁移进行中——其回流后本文件引用改指 `specs/specs/framework/`〕），本文件承载字体引擎侧契约与三板接线现状。
- 落点：`xiaozhi-esp32-embedded2/components/framework/display_font/`（`display_font.cc` + `include/display_font.h` 裸名头 + `include/display_font_heap.h` 零依赖预检头）；裸名头经 framework `INCLUDE_DIRS`（PUBLIC）向依赖方传递，各板 `#include "display_font.h"` 零改动。
- 历史落位演进：独立 `components/display_font/` 组件（2026-09-25 一轮）→ 同日并入 framework（T-14 / loop-state 决策，撤销独立组件）——旧 AC 判据路径以现路径为准。

## 1. 对外契约接口（framework 字体引擎子模块）

### `DisplayFontLoadFromFile(path, base_size) -> bool` —— 主（拉丁）字体文件加载  [覆盖 AC-8, AC-12, AC-13]  [稳定性：契约不变]
- 入参：`path`（运行时 `/assets` 内 TTF 路径）、`base_size`（初始字号 px）；出参：是否成功创建字体
- 失败语义：文件打不开/空文件/短读/**堆预检拒绝**/引擎创建失败 ⇒ 返回 false + 错误日志；**不抛不中止不阻断启动**（调用处契约）
- 处理逻辑：`fopen` → `ftell` 取大小 → **堆预检**（`display_font_fits_heap(sz, 当前可用堆)`，不足即告警跳过）→ 读入持久缓冲 → `DisplayFontInit` → 回落链登记（现状为空操作，见 §3）
- 兼容策略：`data`（TTF 映像）须在字体生命周期内持续有效——缓冲由本模块 static 持有
- 变更记录：
  - 20261020_font-render 迁移登记（2026-09-25 REQ-12 落地时仅单套主字体；堆预检分支 2026-10-13 事故修复补录）

### `DisplayFontLoadCJKFromFile(path, base_size) -> bool` —— 中文回落字体加载  [覆盖 AC-12, AC-14]  [稳定性：契约不变]
- 入参/出参/失败语义：同上（独立缓冲、独立引擎创建；成功日志 `cjk tiny_ttf font ready`）
- 处理逻辑：同主字体流程，产出回落字体对象并登记入显式回落序列
- 变更记录：
  - 20261020_font-render **迁移对齐补录**（2026-09-26 落码、旧四文件未承载——REQ-14/AC-14 由此建立）

### `DisplayFontInit(data, len, base_size)` —— 从内存映像创建字体  [覆盖 AC-7]  [稳定性：契约不变]
- 入参：TTF 内存映像 + 长度 + 初始字号；失败（空/零长/引擎返回空）记错误日志、字体保持空
- 处理逻辑：`lv_tiny_ttf_create_data` → 刷新运行度量（行高/上升量）
- 变更记录：
  - 20261020_font-render 迁移登记（REQ-7 原口径）

### `SetFontSize(px)` —— 运行时任意缩放  [覆盖 AC-7, AC-9, AC-14]  [稳定性：契约不变]
- 入参：目标像素字号；对主/回落两字体**同步** `lv_tiny_ttf_set_size` 并刷新度量；字体未加载时静默无操作
- 变更记录：
  - 20261020_font-render 迁移登记（REQ-9；"同步作用于回落字体"为现状补记）

### `FontLineHeight() / FontAscent() -> int` —— 运行时排版度量  [覆盖 AC-9]  [稳定性：契约不变]
- 出参：当前字号下行高/上升量；字体未加载返回兜底常量（≈旧 20px 点阵口径 25/19）
- 变更记录：
  - 20261020_font-render 迁移登记（替代旧编译期常量口径，代码已落地、旧文未显式承载，本次补录）

### 头文件内联模板与解析函数（各板共用绘制词汇表）  [覆盖 AC-3/4/5/9/14]
- `utf8_next`：UTF-8 逐码点解码（非法首字节跳字节防死循环）。
- `resolve_font(cp)`：显式两元素序列（主→回落）逐字体查非占位符字形；**本工程 LVGL 8.x 线 `lv_font_t` 无 `next` 成员，回落不靠 next 链**（旧 design 若后文提及 next 链均为口径偏差，见 §4 偏差③）。
- `font_has_glyph` / `font_adv_px`：字形存在性与前进宽度（⚠ 本工程 tiny_ttf 度量按**像素直存**、非 1/16 定点——排版不得右移 4 位；缺字体/缺字形返回占位宽 8px×scale）。
- `blit_glyph<Pixel, BlendFn>` / `draw_text_lvgl` / `measure_text_lvgl`：A8 字形位图按调用方 blend 仿函数合成进 RGB565 或 XRGB8888 帧缓冲；整串绘制（缺字形占位前进）与宽度测量（居中/定位用）。
- 变更记录：
  - 20261020_font-render 迁移登记（模板机制自旧 design §2b-5"零改动切换"结论落实现状归档）

### `display_font_fits_heap(file_size, free_bytes) -> bool` —— 分配前堆预检  [覆盖 AC-13]  [稳定性：契约不变 · 零依赖纯函数]
- 判据：`file_size <= 0` ⇒ false（空文件/获取失败拒载）；`file_size > free_bytes` ⇒ false；否则 true。
- 根因约束：固件 `-fno-exceptions`，`std::vector::resize` 失败经 `__wrap___cxa_allocate_exception` stub 直接 abort——无预检即重启循环（2026-10-13 事故）。
- 宿主机单测：`test/display_font/test_display_font_heap.cc`（Unity+CTest，独立 cmake，见 quickstart §3）。
- 变更记录：
  - 20261020_font-render **迁移对齐补录**（REQ-13/AC-13 由此建立）

## 2. 板级接线（三板同构，非新增对外契约）

三板显示设备私有 `BlitText(origin_x, origin_y, text, color)` 内部（现状）：

```
if (!usable_ || fb == nullptr || text == nullptr) return;         // 帧缓冲未就绪静默（REQ-5 语义）
SetFontSize(板级目标字号 40);                                       // 每次绘制前置（F-3）
baseline = origin_y + FontAscent();
for 每个 UTF-8 码点 cp:
    if resolve_font(cp) 命中: blit_glyph(cp, pen, baseline, color, scale=1, fb, ...) ; pen += font_adv_px(cp)
    [仅 board_qemu] else if cp < 128 且点阵表含该字符: Blit8x8Char(...); pen += 旧点阵步进    // ← 已知偏差④（AC-11 部分达成）
    else: pen += 8;                                                  // 缺字形占位前进（F-5）
居中/定位绘制（DrawTextCentered / DrawTextCenteredAt）经 measure_text_lvgl 同字体度量计算。
```

- 板级**只**做：调用 `SetFontSize` + 光栅化模板接自家帧缓冲 + 自家 blend 仿函数（像素格式相关）；**不得**出现加载调用与字体路径字面量（REQ-12，quickstart §2 扫描线）。
- 送显仍走各板既有通路（QEMU framebuffer 同步 / CO5300 `esp_lcd_panel_draw_bitmap`）——不经 LVGL 显示对象（F-7 反证）。
- 变更记录：
  - 20261020_font-render 迁移登记（P-2 流程的代码形态；qemu 点阵分支如实入图）

## 3. 装配时序与应用层职责（现状）

`framework::App::Init()` 装配序：**步 0** Storage 挂载 `/assets` → **步 ③** `App::SetupEventListeners()` 开头 = 应用层字体加载唯一切口（先于任何绘制含启动文案）：`DisplayFontLoadFromFile(主字体常量)` + `DisplayFontLoadCJKFromFile(回落字体常量)`，各自失败仅 `ESP_LOGW` 告警 → **步 ④** 板级 Init → `OnBoardReady` 首绘。更换字体只改 `main/application.cc` 常量一处。
- 时序约束来源：framework 装配顺序决定（旧 design §2d 结论，现码未变）；`SetupEventListeners` 同时是"片内连续堆最充足"的任务预创建切口（联动 digital-human 主题更新任务，非本组件契约）。

## 4. 偏差与对齐记录（20261020_font-render 迁移对齐 · 代码为事实源）

- **偏差①（依赖落位与版本线）**：旧 requirements/design §1 记「`lvgl/lvgl ≥9.x` + `esp_lvgl_port` 声明在各板组件」；现状为 `lvgl/lvgl ^8.3.0` 声明在 **framework** 组件（随 T-14 并帧决策）、`esp_lvgl_port` 未引入。tiny_ttf 在 8.x 线可用（`src/extra/libs/tiny_ttf`），9.x 口径废止。AC-1 判据按现状修订，`esp_lvgl_port` 半句转入 F-7 未落地承载。
- **偏差②（全量显示栈未实施）**：旧 design §3 承诺各板创建 LVGL 显示 + flush_cb 后端 + `lv_draw_label`/`lv_canvas` 绘制；现状三板 `lv_init/lv_display/flush_cb` 0 命中，工程根构建脚本注释显式纪律"LVGL 仅当字体引擎、不启用显示驱动/控件/动画/主题"。业务目标经"借引擎 + 既有帧缓冲 blit"替代管线达成（AC-3 注记）。旧文写了未落地——**保留**于 spec F-7 待人工裁定（checklist DEC-1），不伪造达成、不静默删除。
- **偏差③（双套字体回落，2026-09-26）**：旧文单套 `font_puhui_subset.ttf` 口径；现状主（拉丁 20KB）+ 回落（中文常用字 ~1MB）两套，`resolve_font` 显式序列回落（非 next 链——所用 LVGL 线无该成员）。补录 REQ-14/AC-14；`font_puhui_subset.ttf` 成为无引用残留（偏差⑦）。**过程留痕（如实）**：该轮改动未记 `.loop-state.json`、requirements.md 亦未追加对应 REQ——实现先行于 spec，违反 §2.1 顺序铁律的后半段（spec 未回补）；本次迁移以后补录方式闭环，不追溯改写历史。
- **偏差④（qemu 板点阵回落残留）**：REQ-11/AC-11 要求移除三板 `kGlyphs`/`Blit8x8Char`/`FindGlyph`；现状 waveshare/moe 已移除（0 命中），**board_qemu 保留**（`qemu_display.cc` 4 处命中，作为拉丁子集缺 ASCII 字形时的兜底）。AC-11 判 PARTIAL，清理转 tasks V1；spec F-5 正文如实记载。
- **偏差⑤（体积目标超标 + 分区口径过时）**：REQ-10 目标"单套 ≤ ~121KB 量级"，现状双套合计 ~1,024KB（超出 8 倍，动因 GB2312 常用字全覆盖取舍）；REQ-6 所记"QEMU assets 1MB"已因分区表演进至 ≈9.87MB（非本组件决策，归 asset-build/板级域）。AC-10 按"≤ 分区容量"判 PASS、按"≤121KB 目标"如实登记未达成（V4 缩减候选）；AC-6 体积判据按现分区复算。
- **偏差⑥（堆预检与运行度量补录，2026-10-13/14）**：`display_font_fits_heap` + host 单测、`FontLineHeight/FontAscent` 运行时度量均已落码，旧四文件无载——补录 REQ-13/AC-13 并入 AC-9 判据。此为 2026-10-13 无 PSRAM 降级启动重启循环事故的机制级修复（事故背景见接口条目 §1 与 quickstart §7）。
- **偏差⑦（残留资源）**：`font_puhui_subset.ttf`（47KB）仍在资源目录并随流水线烤入分区，代码零引用（仅 `display_font.h` 文件头注释残留旧路径措辞）；清理转 tasks V4（涉资产流水线联动，`specs/specs/asset-build/`（已迁入五件套）域）。
- **偏差⑧（历史决策编号冲突留痕）**：旧 `.loop-state.json` 决策 id `D-FONT-05` 指"字体代码并入 framework"，而旧 `design.md` `D-FONT-05` 指"LVGL 内存走系统 malloc"（同双编号、不同内容；framework 并入决策在 design 中以 §2c 无编号承载）。归档口径：本套文档以**内容**为准引用——并帧决策记 T-14/loop-state 决策，内存策略记 `CONFIG_LV_MEM_CUSTOM`（data-model §3），不再复用歧义编号做判据。
- **历史偏差原文（D-FONT-01~07）**：自旧 design.md 原样归档于 `specs/changes/20261020_font-render/requirement.md` 与本组件 `review/review.md`（D-FONT-01 推翻 framework"不引入字体"决策——**其回写动作仍未执行**，见 tasks V3；D-FONT-02/03 路线定稿即被 04 推翻；04 矢量路线、05 内存策略、06 移除点阵（部分达成=偏差④）、07 加载上移应用层）。
