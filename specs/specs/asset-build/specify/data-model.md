# data-model.md — asset-build 公共·数据模型

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./data-model.md` 平移；历史看 git。）

> 本组件**无数据库表、无 NVS 键、无跨子工程共享库表**——它是"目录 → littlefs 分区镜像"的构建期数据变换契约。本文承载：资源源目录 → 分区内布局映射、littlefs 镜像几何参数、各板 `partitions.csv` 的 `assets` 分区声明、产物文件与烧录接线数据。

## 1. 资源源目录 → 分区布局映射（扁平保留相对子路径）

| 源路径（`main/assets/` 下，相对源目录） | 分区内路径（挂载 `/assets` 下） | 消费方（运行时语义不归本组件） |
| --- | --- | --- |
| `<file>`（顶层） | `/assets/<file>` | 通用（AC-5 顶层示例） |
| `clock/clock.bin` | `/assets/clock/clock.bin` | clock-theme（`esp_mmap_assets` 文件系统模式） |
| `font/font_latin.ttf`、`font/font_cjk_common.ttf`、`font/font_puhui_subset.ttf` | `/assets/font/<name>` | font-render（`specs/specs/font-render/`，已迁入五件套） |
| `xiaozhi/0/emote.bin` | `/assets/xiaozhi/0/emote.bin` | digital-human 活动槽（NVS `xiaozhi_slot` 决定） |
| `xiaozhi/1/KEEP.md`（占位，运行期不建目录） | `/assets/xiaozhi/1/` | digital-human 备份槽（空占位） |
| `mkstorageimg`（构建工具源码，**不进**资源源目录） | 落点 `tools/mkstorageimg/`（host 端生成器），不被 `--src main/assets` 递归拷入 `/assets` | host 端 littlefs 镜像生成器（在 build 目录编译，见 §2 / embedded2-api）；自包含缺陷已于 `2026-11-05` 清理轮随落点迁回 `tools/` 闭环 |

- 映射规则：生成器递归遍历源目录，目录→`lfs_mkdir`（逐级确保父目录存在）、普通文件→`lfs_file_open(CREAT|TRUNC|WRONLY)` 全量写入；**类型零知识**（不按扩展名分类）、**无二次容器化**（每个源文件独立入分区，非打包进单体文件）。
- 空源目录 / 源目录不存在：退化为仅格式化 → 合法空镜像（REQ-6/F-5）。

**变更记录**
- 20261020_asset-build 迁移登记：新增 clock/font/xiaozhi 三类实资源子路径（旧清单仅承载占位 README），登记 mkstorageimg 子目录自包含为已知缺陷行。
- 2026-11-05 清理轮：生成器落点自 `main/assets/mkstorageimg/` 迁回 `tools/mkstorageimg/`（移出资源源目录），映射表 `mkstorageimg` 行改为"不进资源源目录"，自包含缺陷随之闭环。

## 2. littlefs 镜像几何参数契约（生成器侧，须与运行期 `esp_littlefs` 挂载一致）

| 参数 | 取值 | 来源/口径 |
| --- | --- | --- |
| `read_size` | 128 | 生成器常量（host），与运行期 esp_littlefs 默认对齐 |
| `prog_size` | 128 | 同上 |
| `block_size` | 4096 | 对齐 `CONFIG_LITTLEFS_BLOCK_SIZE` |
| `block_count` | **= 分区字节 / 4096（推导）** | 由 `--size` 入参计算，**禁止写死**（F-3/AC-3） |
| `cache_size` | 512 | 与运行期一致 |
| `lookahead_size` | 128 | 与运行期一致 |
| `block_cycles` | 512 | 与运行期一致 |
| `name_max/file_max/attr_max` | 留 0（取库默认） | 与运行期一致 |
| `LFS_DISK_VERSION` | 库默认（`CONFIG_LITTLEFS_MULTIVERSION` 未开时 0x20001） | 与运行期一致 |

- 填充前置：产出文件先整体写 `0xFF`（模拟刚擦除的 flash），再 `lfs_format`——因 `lfs_filebd` 的 erase 为 no-op，残留旧内容会致叠写不确定。
- 校验：`--size` 必填、须 >0 且为 `block_size` 整数倍，否则返回码 2 显式失败（F-6/AC-7）。

**变更记录**
- 20261020_asset-build 迁移登记（原 design C2）；`block_count` 由旧写死 2048（8MB 板误用于其它板）改为分区表推导，修复口径不变。

## 3. 各板 `partitions.csv` 资源分区声明（几何单一真源，本组件只读不定义）

| 板 | 分区名 | 类型 | offset | size | 字节 | 推导 block_count |
| --- | --- | --- | --- | --- | --- | --- |
| board_qemu | `assets` | data/littlefs | （随表） | `0x9E0000` | 10354688 | 2528 |
| board_waveshare_amoled_175c | `assets` | data/littlefs | `0x800000` | `8M` | 8388608 | 2048 |
| board_moe | `assets` | data/littlefs | `0x860000` | `0x7A0000` | 7995392 | 1952 |

- 三板分区名/类型/挂载点一致（`assets` → `/assets`），共享 framework 挂载标签；**size 互异**即为 AC-3/AC-6"几何随分区表推导"的现码事实（禁止写死的直接证据）。
- QEMU 现值远大于旧清单举例的 1MB（因数字人单文件主题包扩容），分区配比调整真源在 digital-human 组件（`20261011_digital-human`），非本组件。
- 实测：默认板（BOARD=qemu）既有构建产物 `build/assets.bin` = 10354688 B == QEMU 分区声明（迁移轮 read 现状，非本轮重跑构建）。

**变更记录**
- 20261020_asset-build 迁移登记：修正旧 REQ-6「QEMU 1MB / 1.75C 8MB」举例为三板现值（含新增 moe 板）。

## 4. 产物文件与烧录接线数据

| 名称 | 类型/含义 | 口径 |
| --- | --- | --- |
| `build/assets.bin` | littlefs 镜像产物（`ASSETS_IMG`） | BYPRODUCTS 声明；大小==当前板资源分区声明 |
| `assets_offset` / `assets_size` | 构建期由 `partition_table_get_partition_info` 读分区表 | offset 缺失→告警跳过、不阻断构建；size 传入生成器 `--size` |
| `flash_args` | IDF flash 参数文件 | 资源分区行由 `esptool_py_flash_to_partition(flash assets …)` 自动注入 |
| `build/qemu_flash.bin` | QEMU 合并镜像 | `assets.bin` 经 flash_args 进入合并源 |

## 5. 迁移与回滚

- N/A：本组件无数据库/NVS 结构迁移；产物为构建期镜像，改动随构建重生成，回滚即回退生成器/接线与资源目录内容。分区容量调整由各板 `partitions.csv` 承载（非本组件定义）。
