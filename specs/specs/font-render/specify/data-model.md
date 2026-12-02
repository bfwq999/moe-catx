# 数据模型：font-render 组件（现状）

> 本组件**无数据库表、无 NVS 键、无实体状态机**（显示字体链路不落任何持久化状态——纯"构建期资源 + 运行期内存态"；持久化/分区机制本身归 `specs/specs/asset-build/`（已迁入五件套）与 framework storage 能力，本文件只声明本组件消费的资源与内存契约）。承载：① 字体资源文件格式与清单；② 度量数据口径；③ 构建产物契约（镜像/sdkconfig/依赖）。

## 1. 字体资源文件（构建期生成 → littlefs `/assets/font/`）

| 在用路径（运行时） | 仓库源文件 | 实际大小 | 内容/来源 | 角色 |
| --- | --- | --- | --- | --- |
| `/assets/font/font_latin.ttf` | `main/assets/font/font_latin.ttf` | 20,624 B | Bitstream Vera 系拉丁字体子集（ASCII/数字/标点） | 主字体（优先匹配） |
| `/assets/font/font_cjk_common.ttf` | `main/assets/font/font_cjk_common.ttf` | 1,003,812 B | Droid Sans Fallback 中文常用字子集 | 回落字体（中文） |
| `/assets/font/font_puhui_subset.ttf` | `main/assets/font/font_puhui_subset.ttf` | 47,144 B | 2026-09-25 首轮 46KB 界面用字子集（fonttools 生成） | **已不被代码引用**——双套方案接管后残留，待清理（tasks V4；清理前随流水线照常烤入，仅占分区空间） |

- 格式契约：标准 TTF（TrueType，cmap 可查询）；由 fonttools 子集化在**构建期外手工/脚本生成**、提交进仓库（子集清单文件未入库——生成命令见 quickstart §4，流程脚本化转 tasks V5）。
- 覆盖契约：界面用中文字集须为回落字体 cmap 子集（消费侧判据：`specs/specs/clock-theme/specify/spec.md` AC-4 以 fontTools 校验"周一二三四五六日"等字 ⊆ `font_cjk_common.ttf`）；界面文案扩充时**先验字集再上新字**（联动 `specs/specs/multilingual/`（已迁入五件套）文案资源）。
- 烤入去向：`main/assets/` 整目录 → `build/assets.bin`（littlefs 镜像）→ 刷入分区标签 `assets`（挂载点 `/assets`）。

**变更记录**
- 20261020_font-render 迁移登记：按现状修正——旧 design 只承载 `font_puhui_subset.ttf` 单套（46KB）；双套在用与残留文件为对齐补录（偏差③⑦）。

## 2. 度量数据口径（运行期内存态）

| 名称（真源见 xiaozhi-esp32-embedded2-api.md） | 类型/初值 | 含义 | 生命周期 |
| --- | --- | --- | --- |
| 主字体对象指针 | `lv_font_t*`，初空 | tiny_ttf 创建的拉丁字体 | 进程级（加载后持续） |
| 回落字体对象指针 | `lv_font_t*`，初空 | tiny_ttf 创建的中文回落字体 | 进程级 |
| 主/回落 TTF 数据缓冲 | `std::vector<uint8_t>` ×2 | 读入的完整 TTF 映像（引擎按指针引用**不拷贝**，缓冲须持续有效） | 进程级，只增不换（更换字体须整对替换） |
| 行高 / 上升量 | int，运行值；加载前兜底 25 / 19（≈旧 20px 点阵口径） | 随字号变化的排版度量（`line_height`、`line_height − base_line`） | 每次创建/缩放后刷新 |
| 码点前进宽度 | 每码点，引擎查询 | ⚠ 本工程 tiny_ttf 实现把 adv_w/ofs/box 一律按**像素**直存（非标准 LVGL 的 1/16 定点）——排版计算**不得**右移 4 位，否则横向重叠（历史 hello 重叠 bug 根因） | 查询即得 |
| 字形位图格式 | A8（每像素 1 字节 alpha 0..255） | blit 时右移归一到 0..15 复用语义（RGB565/XRGB8888 目标格式） | 查询即得 |
| 缺字形占位宽度 | 8px（×字号缩放语义） | 主/回落均无字形或字体未加载时前进量（F-5 降级） | 常量 |
| 板级目标字号 | 40px（三板现值一致） | 板级显示设备绘制时经缩放接口应用 | 每次 BlitText 前置 |
| 应用层基础字号 | 40px（常量承载） | 装配加载时的初始字号 | 启动期 |

- 多字体回落解析：显式两元素序列（主→回落）逐一查形；**非** LVGL `next` 链——本工程所用 LVGL 8.x 线 `lv_font_t` 无 `next` 成员（旧 design 注记同步按现状修正）。

**变更记录**
- 20261020_font-render 迁移登记：像素直存口径、A8 归一、运行度量与兜底值、双字体数组回落均为代码事实补录（旧文仅在代码注释中，未入文档）。

## 3. 构建产物契约（sdkconfig / 依赖 / 镜像）

| 契约项 | 现值 | 位置 | 约束 |
| --- | --- | --- | --- |
| 字体引擎开关 | `CONFIG_LV_USE_TINY_TTF=y` | `sdkconfig.defaults`（各板共用） | 仅开引擎、不开 LVGL FILE_SUPPORT（用内存模式 create_data） |
| 引擎内存策略 | `CONFIG_LV_MEM_CUSTOM=y` | 同上 | 引擎分配走系统堆（全程不调 `lv_init`，内置池未初始化必崩——2026-09-25 崩溃修复固化；池上限 2KB 亦不足） |
| 断言头覆盖 | `CONFIG_LV_ASSERT_HANDLER_INCLUDE="stdint.h"` | 同上 | 组件默认空串会被 `#include ""` 展开致编译失败 |
| LVGL 依赖声明 | `lvgl/lvgl ^8.3.0`（多 target rules） | `components/framework/idf_component.yml` | **落 framework 非各板**（偏差①）；随框架 `REQUIRES lvgl` 传递头与类型；`esp_lvgl_port` **不引入**（F-7 未落地） |
| assets 镜像 | `build/assets.bin`，几何由分区表推导（禁写死常量） | 根 `CMakeLists.txt`（`assets_img` target + `esptool_py_flash_to_partition`） | 流水线本体归 `specs/specs/asset-build/`（已迁入五件套）；本组件仅保证字体在 `main/assets/font/` 内 |
| assets 分区容量 | board_qemu：`0x9E0000`（≈9.87MB）；board_waveshare_amoled_175c：`8M`（moe 板见其组件） | 各板 `partitions.csv` | ⚠ 旧 requirements 所记"QEMU 1MB"已过时（分区表演进，非本组件决策）；体积判据按现值复算（AC-10） |
| 堆预检判据 | 文件字节数 >0 且 ≤ 当前可用堆（`MALLOC_CAP_DEFAULT`） | `framework/display_font/include/display_font_heap.h`（零依赖纯函数） | host 单测 `test/display_font/`（Unity+CTest，独立 cmake，不挂固件构建） |

**变更记录**
- 20261020_font-render 迁移登记：依赖落位/版本线、分区容量现值、预检契约均为对齐修正/补录项。

## 4. 迁移与回滚

- N/A：无库表/NVS 迁移。字体资源与配置均为构建期产物——改动随固件重编译 + assets 镜像重烤生效；回滚即回退资源文件、`sdkconfig.defaults` 三项与 framework 依赖声明（无数据兼容问题；旧版固件遇新版资源目录为无害冗余，残留文件不删除亦不影响运行）。
