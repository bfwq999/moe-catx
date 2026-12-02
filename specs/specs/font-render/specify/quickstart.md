# quickstart.md — font-render 端到端验证指南（现状 · **命令唯一落点**）

> **测试追溯指针**：本文件中的 `UT-n`/`TP-n` 为旧 `unittest.md` 承接版编号（历史语境；单元测试现行从 `./spec.md` 各 AC 就地派生），旧编号 → 新落点映射见 `./integration-test.md` 文末表。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（integration-test.md 只留指针，不复制命令）。固件命令在 `xiaozhi-esp32-embedded2/` 目录内执行（AGENTS：所有 `idf.py` 命令必须在本目录）；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`（字体生成期需 Python + fonttools，**无需 Node/lv_font_conv**——旧工具链已废止）。
>
> ⚠ **本轮（20261020_font-render 迁移对齐）按任务纪律未执行任何构建/测试/运行命令**——仅 grep/read 静态核实；下文 §1/§2/§5/§6 标〔历史证据〕者为旧轮已跑结论的复现命令，§4 资源再生成命令为**依代码事实与旧 design 书写、未在当轮复跑**的流程命令（环境前提已注明）。

## 1. 构建主闸（AC-1/3/5/6 · UT-1）〔历史证据：2026-09-25 双板 PASS〕

```bash
cd xiaozhi-esp32-embedded2 && idf.py build                                # 默认板（工程根 CMake 设 BOARD=qemu；XIAOZHI_BOARD 环境变量可临时覆盖）
XIAOZHI_BOARD=waveshare_amoled_175c idf.py build                          # 1.75C 真机板
# 期望：退出码 0、产出镜像；moe 板可选回归：XIAOZHI_BOARD=moe idf.py build
```

## 2. 静态断言组（结构类 AC 判据；符号真源见 `xiaozhi-esp32-embedded2-api.md` / `data-model.md`）〔历史证据 + 2026-10-20 迁移轮 grep 复跑〕

```bash
cd xiaozhi-esp32-embedded2
# AC-1（UT-2）：依赖落 framework、仅引擎、无表情/资产三件套
grep -nE 'lvgl/lvgl:.*\^8' components/framework/idf_component.yml
grep -rnE 'esp_mmap_assets|esp_emote_gfx|esp_emote_assets|esp_lvgl_port' components main --include='*.yml' --include='*.txt' --include='*.cc' --include='*.h' 2>/dev/null   # 须为空（esp_lvgl_port 属 F-7 未落地项，出现即路线变更需回 design.md）
grep -nE 'REQUIRES.*lvgl' components/framework/CMakeLists.txt
# AC-7（UT-2）：引擎开关与创建/缩放调用
grep -nE 'CONFIG_LV_USE_TINY_TTF=y|CONFIG_LV_MEM_CUSTOM=y|CONFIG_LV_ASSERT_HANDLER_INCLUDE' sdkconfig.defaults
grep -nE 'lv_tiny_ttf_create_data|lv_tiny_ttf_set_size|lv_font_get_glyph_dsc|lv_font_get_glyph_bitmap' components/framework/display_font/display_font.cc components/framework/display_font/include/display_font.h
# AC-8（UT-3）：资源落位与烤入、无编译期内嵌
ls -la main/assets/font/                                                   # 期望 font_latin.ttf(≈20KB)+font_cjk_common.ttf(≈1MB)；font_puhui_subset.ttf 残留（V4 清理对象）
grep -nE 'mkstorageimg|esptool_py_flash_to_partition\(flash assets' CMakeLists.txt
grep -rnE 'font_puhui_basic_20_4|lv_font_conv' --include='*.c' --include='*.cc' --include='*.h' --include='*.txt' components main   # 须为空
# AC-12（UT-4）：加载职责在应用层（路径字面量 0 出板级）
grep -rnE 'DisplayFontLoadFromFile|DisplayFontLoadCJKFromFile|/assets/font/' components/board_qemu components/board_waveshare_amoled_175c components/board_moe   # 须为空
grep -nE 'kDisplayFontPath|kDisplayCJKFontPath|kDisplayFontBaseSize|DisplayFontLoadFromFile|DisplayFontLoadCJKFromFile' main/application.cc                       # 期望常量 3 + 调用 2，位于 SetupEventListeners 开头
# AC-13（TP-6/10）：堆预检在位
grep -nE 'display_font_fits_heap|heap_caps_get_free_size' components/framework/display_font/display_font.cc
# AC-14（UT-5）：双字体回落解析与同步缩放
grep -nE 'g_display_font_cjk|resolve_font' components/framework/display_font/include/display_font.h
grep -nE 'lv_tiny_ttf_set_size' components/framework/display_font/display_font.cc    # 期望主/回落两处
# AC-11（UT-12）：点阵回落移除——分板核查（qemu 现留 4 处命中=已知偏差，非判据达成）
grep -cE 'kGlyphs|FindGlyph|Blit8x8Char' components/board_waveshare_amoled_175c/waveshare_display.cc components/board_moe/moe_display.cc   # 期望均 0
grep -nE 'kGlyphs|FindGlyph|Blit8x8Char' components/board_qemu/qemu_display.cc        # 现状 4 处（V1 清理对象；清理后本行也须为空）
# AC-3/4/9（TP-7/8/9）：绘制接线与降级（代码审查锚点，非纯关键词）
grep -nE 'SetFontSize|FontAscent|blit_glyph|font_adv_px|measure_text_lvgl' components/board_qemu/qemu_display.cc components/board_waveshare_amoled_175c/waveshare_display.cc components/board_moe/moe_display.cc
grep -nE 'lv_init|lv_display_create|flush_cb' components/board_qemu components/board_waveshare_amoled_175c components/board_moe --include='*.cc'   # 须为空——F-7 未落地的反证（若命中即全量显示栈路线复活，回 spec F-7 改状态）
```

- 判定口径：断言以 grep 命中计数与「须为空」扫描为准；控制流类（占位前进、预检早退、加载先于绘制）以代码审查双锚，不接受人工目视关键词。

## 3. 宿主机单测（AC-13 · TP-6/TP-10）〔历史证据：2026-10-14 落地并通过；迁移轮未重跑，记 SKIPPED〕

```bash
cd xiaozhi-esp32-embedded2
cmake -S test/display_font -B /tmp/df_test
cmake --build /tmp/df_test -j"$(nproc)"
ctest --test-dir /tmp/df_test --output-on-failure          # 期望用例 display_font_heap 通过（Unity 取 IDF 自带源码，需 IDF_PATH 或默认 v6.0.2 路径）
```

## 4. 字体资源再生成（AC-8/14/10 · 构建期外流程；**未入库脚本，未在本轮复跑**；环境前提：Python3 + fonttools，`pip install fonttools`）

```bash
# 现状双套子集的再生成口径（依在用文件事实 + 旧 design §2b 命令改写；源字体机器上路径变更后须回本文件修订）：
# ① 中文常用字回落子集（源：Droid Sans Fallback）
pyftsubset <DroidSansFallback 路径> --unicodes=U+0020-7E,U+2000-206F,U+3000-303F,U+4E00-9FA5 \
  --layout-features='' --no-hinting --output-file=main/assets/font/font_cjk_common.ttf
# ② 拉丁主字体子集（源：Bitstream Vera 系）
pyftsubset <Vera 源字体路径> --unicodes=U+0020-007E --output-file=main/assets/font/font_latin.ttf
# ③ 字集覆盖校验（消费侧联动，clock-theme AC-4 同款判据）：
python3 -c "from fontTools.ttLib import TTFont; f=TTFont('main/assets/font/font_cjk_common.ttf').getBestCmap(); print(all(ord(c) in f for c in '周一二三四五六日'))"   # 期望 True；界面新增汉字后逐字复核
```

- 纪律：子集清单文件（旧文所记 `ui_glyphs.txt`）**未入库**——脚本化与清单固化转 tasks V5；改字体文件后必须重跑 §5 容量比对并回归 §2 AC-14/§6 运行观测。
- 旧 `lv_font_conv`（Node）命令为废止路线（REQ-2/AC-2 历史口径），不再提供。

## 5. 容量比对（AC-6/10 · UT-13）〔迁移轮 2026-10-20 已核实现值：≈20KB + ≈1,004KB < 各板分区；历史超标登记见 spec AC-10〕

```bash
stat -c '%n %s' xiaozhi-esp32-embedded2/main/assets/font/*.ttf
grep -E '^assets,' xiaozhi-esp32-embedded2/components/board_qemu/partitions.csv xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/partitions.csv
```

## 6. 虚拟板运行验证（条件项：AC-3/4/7/9/12 运行面 · UT-14）〔历史证据：2026-09-25 三轮 QEMU 30s 观测（单字体时代）PASS；双套字体后细节观测=原 T-13 遗留，迁移轮 SKIPPED〕

**前置**：空闲 QEMU 实例；**端口纪律（硬）**：5555/5557 为用户日常实例，AI 自启只用 **5590–5599** 段（AGENTS 红线，如串口/REPL 取 5595/5597）。

```bash
cd xiaozhi-esp32-embedded2
idf.py qemu            # 或按 docs/qemu.md 手启实例（自建实例端口改到 5590–5599）
# 期望日志序列（现状措辞）：
#   I ... display_font: tiny_ttf font ready, size=40 line_height=... ascent=...     ← 主（拉丁）字体
#   I ... display_font: cjk tiny_ttf font ready, size=40                            ← 回落（中文）字体
#   （两条均先于 display ready / boot screen；任何一条失败仅 W 告警、启动继续）
# 上屏观测：启动文案中文可见、无横向重叠堆叠（hello 重叠回归项）；
# 降级场景：换入空 assets 分区镜像（或改应用层路径常量指向不存在文件）重跑 ⇒ 无 panic/abort、文本占位前进、主轴状态达 Running。
```

- 环境不满足（端口被占/实例卡 boot 无输出）时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**（与 ota 组件同纪律；宿主已知劣化见 §7）。

## 7. 已知环境偏差

- 宿主 QEMU 多实例并存时 5555/5557/8088 常被用户实例占用，AI 侧实例偶发卡 boot 无输出（宿主环境劣化，与固件无关）。
- 无 PSRAM 降级场景曾触发字体缓冲分配失败 → 中止重启循环（2026-10-13 事故）——已由 §2/§3 的堆预检闭环；复现该场景需 PSRAM 模拟关闭，成本高，以 host 单测代替其判定验证。

## 变更记录

- 20261020_font-render 迁移新建：命令自旧 `design.md` 测试计划表 + 各 AC 内嵌判据 + 代码/注释事实（mkstorageimg 用法、test/display_font CMake 用法、AGENTS 构建/端口纪律）归集而成；§4 为依现状事实书写的未跑流程命令（环境前提显式标注）；F-7 未落地项不提供判据命令（仅留反证扫描线）。
