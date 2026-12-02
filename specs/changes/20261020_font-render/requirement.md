# 字体资源与光栅化引擎需求台账（合并总工单 20261020_font-render）

> 本工单聚合 font-render 组件（`specs/specs/font-render/`）2026-09-25 同日四段同源需求轮 + 2026-10-20 迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/font-render/requirements.md`/`spec.md` 的需求/验收原文，不丢失追溯）；完成报告见 `20261020_font-render_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/font-render/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构迁入时建立。**旧轮未建 `changes/` 需求 ID**（旧结构直接落组件目录），本台账按追加轮时间倒推命名分节（`20260925_font-render*`），REQ 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）。旧 `requirements.md` 文件修订时间戳为 2026-10-19（晚于其 changelog 末条 2026-09-25）——经逐字核对，其条目正文即本台账所录文本（2026-10-19 修订未新增 REQ 口径；双套字体/堆预检两次实现演进 2026-09-26/10-13 亦**未**回写旧需求文，本迁移补录）。原文中指向 `components/display_font/`（独立组件）等旧落点为历史事实（后并入 framework），现判据以组件 quickstart 为准。

## 20260925_font-render 初版规格 + 首轮路线（REQ-1~6，含背景/范围原文）

- 需求 ID：`20260925_font-render`（旧结构无 ID，本台账建立时按轮次命名）
- 创建时间：2026-09-25
- 状态：done（路线半句已被同日修正轮推翻；未落地半句由组件 F-7 如实承载）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：constitution 同源判定 → 新建 font-render spec（全新能力；clock-theme 推迟的渲染栈增量；推翻 framework "不引入字体"决策）
- 组件现状入口：`specs/specs/font-render/spec/spec.md`（F-1/F-3/F-4/F-6/F-7 + 工程约束）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 的显示抽象 `framework::DisplayDevice` 当前只有 `Clear / DrawText* / Refresh` 原语，板级实现内嵌一套 **8×8 点阵字形子集**（`waveshare_display.cc` 与 `qemu_display.cc` 的 `kGlyphs`），**只能画 ASCII + 数字 + 十六进制字母**，无中文、无真正字体。

`specs/framework` 的 `design.md` 第 2011 行**刻意决策**："不引入字体组件与资源分区，改为内嵌最小 8×8 点阵字形子集"。`specs/specs/clock-theme` 的 `plan/`（F-6~F-10 皮肤增量，2026-09-28）进一步把"皮肤 / 背景 / **渲染栈能力**"显式**推迟后又以 EAF 引擎引入正名**（`review/review.md` 偏差 D-REQ32-01）。

本 spec 即是 clock-theme 所推迟的那条"渲染栈增量"，目标：把 **LVGL 原生字体 + LVGL 显示栈** 引入 embedded2，使 `DisplayDevice` 能基于字体绘制**中文 + ASCII** 任意文本（可缩放、指定颜色），并替代现有 8×8 点阵绘制。

> ⚠️ 本 spec **推翻 `specs/framework` `design.md:2011` 的"不引入字体组件与资源分区"决策**——改为引入 LVGL（字体引擎 + 显示栈）。**回写动作（旧 T-9）截至迁移仍未执行**（framework 批次 A 迁移进行中，禁越界编辑；组件 tasks V3 登记联动）。

#### 范围（原文留档）

- 在范围内：引入 LVGL（`lvgl/lvgl` ≥9.x + `esp_lvgl_port`）作字体引擎与显示栈；LVGL 原生字体资源（`lv_font_conv` 生成，`.bin` 走 `/assets/font/` 或 `.c` 内嵌）；全量 LVGL 显示栈（各板创建 LVGL 显示、面板作 flush 后端）；降级兼容（退化为 8×8 点阵 `BlitText` 不阻断启动）。
- 不在范围内（非目标）：`esp_mmap_assets` / `esp_emote_gfx` / `esp_emote_assets` 不引入；emoji/图标/动画不取；多语言文案资源模型（见 `specs/multilingual/`〔旧目录，批次 C 迁移进行中〕，走 `EMBED_FILES`，与字体引擎解耦）。

#### 原始需求（原文留档）

- **REQ-1（引入 LVGL）**：系统须引入 `lvgl/lvgl`（≥9.x）+ `esp_lvgl_port` 作为字体引擎与显示栈，不引入 `esp_mmap_assets` / `esp_emote_gfx` / `esp_emote_assets`。
- **REQ-2（LVGL 原生字体资源）**：系统须提供 LVGL 原生字体（由 `lv_font_conv` 从开源中文字体 TTF 生成，`.bin` 经 asset-build 烤入 `/assets/font/` 或 `.c` 编译期内嵌），含 ASCII + 常用汉字子集，经 `lv_font_load` 加载可用。
- **REQ-3（全量 LVGL 显示栈）**：各板显示设备须创建 LVGL 显示并把各自面板作为 flush 后端；`DisplayDevice::DrawText*` 基于 LVGL 绘制中文 + ASCII、可缩放、指定颜色，输出到面板。
- **REQ-4（降级兼容）**：LVGL 初始化失败 / 字体加载失败 / 某字符无字形时，退化为现有 8×8 点阵 `BlitText`（保留旧代码路径作 fallback），不得崩、不得黑屏卡死、不阻断启动。
- **REQ-5（接口守恒）**：`DisplayDevice` 对调用方（`clock_view` / `application` 演示文案）的公开绘制接口（`Clear` / `DrawText` / `DrawTextCentered` / `DrawTextCenteredAt` / `Refresh` / `Width` / `Height`）保持签名不变，调用方零改动或仅微调。
- **REQ-6（多板通用）**：LVGL 显示栈对 QEMU 板（esp_lcd_qemu_rgb）与 1.75C 真机板（CO5300）均正确；字体资源体积受各板 `assets` 分区容量约束（QEMU 1MB / 1.75C 8MB），不写死几何。

> 后续修订（以组件 spec 现状为准）：REQ-2 工具链（lv_font_conv/`.c` 内嵌）被同日修正轮推翻（D-FONT-04）；REQ-1 依赖落位/版本线按现状修正为 framework + LVGL ^8.3.0、`esp_lvgl_port` 未引入（组件偏差①）；REQ-3"全量显示栈"手段从未落地、绘制目标经替代管线达成（组件偏差②/F-7）；REQ-4 降级手段改占位前进（REQ-11）；REQ-6 "QEMU 1MB" 分区口径过时（现 ≈9.87MB，偏差⑤）。

## 20260925_font-render 追加一：矢量字体路线修正（REQ-7~10，推翻 D-FONT-02/03）

- 需求 ID：`20260925_font-render-vec`（同上命名注记）
- 创建时间：2026-09-25（同日同源追加）
- 状态：done（已落地，AC-7/8/9 结构面 + AC-10 部分）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/font-render/spec/spec.md`（F-1/F-2/F-3/F-6）

#### 原始需求（原文留档）

- **REQ-7（矢量字体引擎，修正 REQ-2）**：系统须以 **LVGL `tiny_ttf` 矢量字体引擎**为核心，用 `lv_tiny_ttf_create_data(data, size, font_size)` 创建字体、用 `lv_tiny_ttf_set_size(font, n)` 在运行时切换**任意字号**字形，替代当前固定 20px 的 LVGL 原生点阵字体（由 `lv_font_conv` 生成）。不再依赖 `lv_font_conv` 预生成固定字号字体（推翻 D-FONT-02）。
- **REQ-8（TTF 资源放 storage 分区，修正 D-FONT-03）**：中文 TTF 子集须在构建期由 fonttools 子集化生成（只含界面用字），作为资源文件放入各板 `littlefs /assets` 分区（`/assets/font/xxx.ttf`）；运行时由显示组件读入内存后 `lv_tiny_ttf_create_data`，**不**编译期内嵌进 app Flash（与 asset-build 的 `/assets` 流水线一致）。
- **REQ-9（任意缩放接口守恒）**：`display_font` 组件须暴露字号选择能力（如 `SetFontSize(px)` 或按调用角色取预设字号），内部经 `lv_tiny_ttf_set_size` 切换；`DrawText*` 调用方接口（REQ-5）签名保持兼容，仅可新增可选字号参数，调用方零改动或仅微调。
- **REQ-10（空间约束）**：TTF 子集体积须受各板 `assets` 分区容量约束（同 REQ-6），且相比"每字号一套固定点阵"在**多字号场景**显著省空间；单套矢量资源体积可控（目标 ≤ 当前 20px 点阵 ~121KB 量级，按需子集化）。

#### 追加轮 changelog（原文留档）

- 2026-09-25：同源追加（路线修正）——字体引擎改矢量 `tiny_ttf`：一套中文 TTF 子集 + `lv_tiny_ttf_set_size` 运行时任意缩放，TTF 放 storage 分区（推翻 D-FONT-02 lv_font_conv、D-FONT-03 .c 内嵌倾向）；新增 REQ-7~10、AC-7~10、T-10~13。

> 现状注记：REQ-8 的"单套 xxx.ttf"已被双套回落扩展（组件 REQ-14/AC-14 补录）；REQ-10 的"≤121KB"目标未达成（~1,024KB 实测，组件 AC-10 如实登记 PARTIAL-PASS、tasks V4）。

## 20260925_font-render 追加二：移除点阵回落（REQ-11，修正 REQ-4）

- 需求 ID：`20260925_font-render-nofallback`（同上命名注记）
- 创建时间：2026-09-25（同日同源追加）
- 状态：done（部分达成——qemu 板残留，组件 AC-11 PARTIAL / tasks V1）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/font-render/spec/spec.md`（F-5）

#### 原始需求（原文留档）

- **REQ-11（移除点阵回落，修正 REQ-4）**：矢量字体（tiny_ttf）链路稳定后，移除板级内嵌 8×8 点阵字形子集（`kGlyphs` 表 / `Blit8x8Char` / `FindGlyph` 及配套常量）与回落绘制路径；`DrawText*` 统一走矢量字体，字体未加载或缺字形时按占位宽度前进，不崩、不黑屏卡死、不阻断启动（REQ-4 的"不阻断"目标保留，"点阵回落"手段废弃）。

#### 追加轮 changelog（原文留档）

- 2026-09-25：同源追加（移除点阵回落）——矢量字体上屏稳定后，用户要求「有字体后可以去掉点阵」。REQ-11 修正 REQ-4 的点阵回落手段；新增 AC-11。

## 20260925_font-render 追加三：字体加载上移应用层（REQ-12）

- 需求 ID：`20260925_font-render-applayer`（同上命名注记）
- 创建时间：2026-09-25（同日同源追加）
- 状态：done（已落地，AC-12 三轮 VERIFY PASS 含运行证据）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/font-render/spec/spec.md`（F-2）、`plan/embedded2-api.md` §3

#### 原始需求（原文留档）

- **REQ-12（字体加载上移应用层）**：板级显示设备**不得**内置具体字体文件路径的加载调用；`display_font`（framework）仅提供加载 / 缩放接口（`DisplayFontInit` / `DisplayFontLoadFromFile` / `SetFontSize`），由**应用层（main）**在启动装配时机（`/assets` 挂载后、首次绘制前）选定字体路径与基础字号并完成加载；后续更换字体只改应用层一处。

#### 追加轮 changelog（原文留档）

- 2026-09-25：同源追加（字体加载上移应用层）——新增 REQ-12 / AC-12 / T-15 / D-FONT-07；更换字体后续只改应用层。

## 20261020_font-render 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_font-render`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing——V1/V2 与 F-7 处置未闭环）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令要点）

「把旧四文件规格 `specs/font-render/` 迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/font-render/`，并新建需求台账 `specs/changes/20261020_font-render/`。范围=迁移+重新对齐实现：逐条对照当前代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。注意该组件 requirements.md 在 2026-10-19 仍有修订——以最新旧文为准。」

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；AC-1~12 原号保留（AC-2 历史口径不执行），新增 AC-13~14；TP-1~15 新建（旧文无 TP 原号）。
- 对齐修正（口径变更点）：① 引擎形态按现状改记 LVGL 8.x engine-only（≥9.x 全量显示栈拆出 F-7 未落地承载，不删）；② 双套 TTF 回落、堆预检降级、运行时度量三条已落码未在册能力补录（REQ-13/14）；③ AC-11 判 PARTIAL（qemu 点阵残留）、AC-10 超标如实登记、AC-6 分区口径更新；④ 旧两轮实施（2026-09-26、10-13/14）未记 loop-state/requirements 的过程缺陷在 review 如实留痕。
- 跨组件消费关系：`specs/specs/clock-theme/`（已迁，皮肤叠加文本 + 字集覆盖判据依赖本组件 cmap 契约）、`specs/multilingual/`（旧目录，批次 C，文案与字体解耦）、`specs/asset-build/`（旧目录，批次 B，字体烤入流水线只引用旧路径）、`specs/framework/`（旧目录，批次 A，显示抽象接口本体与 D-FONT-01 回写联动）、board-moe（旧目录，批次进行中，第三消费者只登记）。

#### U-x 假设（迁移时点核实依据）

- U-1：以现码为行为事实源逐项 grep/read 核实——`components/framework/display_font/{display_font.cc,include/display_font.h,include/display_font_heap.h}`、三板 `*_display.cc`（qemu 点阵 4 处残留 / waveshare、moe 0 命中）、`main/application.cc`（3 常量 + 2 加载调用 + 失败仅告警）、`framework/idf_component.yml`（lvgl ^8.3.0）、`framework/CMakeLists.txt`（源/头/REQUIRES）、根 `CMakeLists.txt`（"仅引擎"纪律注释 + assets 镜像烤入）、`sdkconfig.defaults`（三项）、`main/assets/font/`（stat 实测 20,624/1,003,812/47,144B）、`test/display_font/`（host 单测在位）。
- U-2：全量 LVGL 显示栈从未落地——三板 `lv_init/lv_display_create/flush_cb` 与 `esp_lvgl_port` 全仓 0 命中（F-7 标注的核实项）。
- U-3：双套字体与堆预检两轮的动因与日期以代码注释（"2026-10-13 修复重启循环"）、`test/display_font/CMakeLists.txt` 头注（2026-10-14）、git 提交（117d925 / 795e5d4）与 clock-theme AC-4 消费判据交叉印证；旧 `.loop-state.json` 无该两轮的记录本身即对齐发现（不追溯改写，留痕于 review）。
- U-4：framework 批次 A 进行中，`specs/framework/design.md:2011` 原句仍在未回写——本迁移禁越界编辑（tasks V3 交接）。
- U-5：分区容量现值取自两板 `partitions.csv` 实文（qemu assets `0x9E0000`；1.75C 8M）；分区口径变更属 asset-build/板级域决策，本组件仅改记引用。

#### 完成报告

见同目录 `20261020_font-render_report.md`。

## 验收标准原文留档（AC-1~12，旧 `spec.md` 逐条原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/font-render/plan/quickstart.md`；本节保留旧文原始措辞作追溯（各 AC 的状态注记见组件 spec.md 挂载处）。

- **AC-1（绑 REQ-1）**：`idf.py build` 成功引入 `lvgl` + `esp_lvgl_port`；`grep` 确认 `idf_component.yml` 含二者、**不含** `esp_mmap_assets` / `esp_emote_gfx` / `esp_emote_assets`。
- **AC-2（绑 REQ-2）**：存在 LVGL 原生字体资源（`.c` 内嵌或 `.bin` 走 `/assets/font/`），经 `lv_font_load` 可加载；含 ASCII + 常用汉字子集。验证：单测 / 取字断言（中文字码点 → 字形位图非空）。
- **AC-3（绑 REQ-3）**：各板显示设备创建 LVGL 显示并把面板作为 flush 后端；`DisplayDevice::DrawText*` 能基于 LVGL 绘制含中文与 ASCII 的文本、可缩放、指定颜色，上屏可见。验证：QEMU 上屏观测（避开 5555/5557）。
- **AC-4（绑 REQ-4）**：LVGL 初始化失败 / 字体加载失败 / 缺字形时不阻断启动与既有显示。（2026-09-25 起"回落 8×8 点阵"手段被 REQ-11/AC-11 废弃：降级 = 占位前进不崩。）验证：移除字体资源或置失败桩后启动仍正常。
- **AC-5（绑 REQ-5）**：`DisplayDevice` 对调用方的公开绘制接口签名不变；`clock_view` / `application` 演示文案零改动或仅微调仍能编译运行。
- **AC-6（绑 REQ-6）**：QEMU 板与 1.75C 真机板均 `idf.py build` 通过；字体资源体积不超各板 `assets` 分区容量、几何不写死。
- **AC-7（绑 REQ-7）**：`sdkconfig` 开启 `LV_USE_TINY_TTF`；代码存在 `lv_tiny_ttf_create_data` / `lv_tiny_ttf_set_size` 调用；`lv_font_get_glyph_dsc/bitmap` 从该矢量字体取字成功（中文字码点 → 位图非空），且 `lv_tiny_ttf_set_size(font, n≠20)` 后取字为矢量清晰字形（无固定 20px 放大伪影）。验证：取字断言 + 上屏观测。
- **AC-8（绑 REQ-8）**：构建产物含 `font_puhui_subset.ttf` 进 `/assets/font/`（littlefs）；运行时从 `/assets/font/` 读入内存经 `lv_tiny_ttf_create_data` 成功创建字体；app Flash 不再内嵌整字体（`grep` 确认 `font_puhui_basic_20_4.c` 已移除或不再被引用）。验证：分区镜像检查 + 启动日志。
- **AC-9（绑 REQ-9）**：`display_font` 暴露字号设置（如 `SetFontSize`）；切换字号后 `DrawText*` 输出对应大小中文；`DrawText*` 调用方接口签名不变仍编译运行（调用方零改动或仅微调）。验证：QEMU 上屏不同字号文本。
- **AC-10（绑 REQ-10）**：TTF 子集体积 ≤ 各板 `assets` 分区；多字号仅一套 TTF，相比多套固定点阵显著省空间（体积对比记录入验证报告）。验证：比对 `/assets/font/font_puhui_subset.ttf` 与各板 `partitions.csv` 的 `assets` 分区 size，并对照旧 20px 点阵 ~121KB。
- **AC-11（绑 REQ-11）**：板级显示实现不再包含 8×8 点阵字形表与回落分支（`grep` 确认 `kGlyphs` / `Blit8x8Char` / `FindGlyph` 已移除）；`idf.py build` 通过；字体未加载 / 缺字形时 `DrawText*` 不崩、按占位宽度前进。验证：构建退出 0 + grep 断言 + QEMU 运行观测。
- **AC-12（绑 REQ-12）**：两板显示实现（`qemu_display.cc` / `waveshare_display.cc`）中 `grep` 断言 `DisplayFontLoadFromFile` 与字体路径字面量 `font_puhui_subset.ttf` 均为 0 命中；应用层 `main/application.cc` 存在唯一的 `DisplayFontLoadFromFile` 加载调用（含路径与基础字号常量）；QEMU 板与 1.75C 板 `idf.py build` 均通过；QEMU 运行（避开 5555/5557）启动文案与中文上屏正常、日志出现 `tiny_ttf font ready`（应用层加载成功）。

> 新增（20261020_font-render）：**AC-13** 字体分配堆预检降级（空/超堆拒载不中止，host 单测覆盖）；**AC-14** 双套字体回落解析与同步缩放（拉丁优先、中文回落、缺字形占位前进）。旧文「验证手段口径」四行（构建判定/行为判定/构建环境/资源容量）已由 plan/quickstart.md 承接并扩充。
