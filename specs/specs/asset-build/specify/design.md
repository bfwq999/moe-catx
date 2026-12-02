# design.md — asset-build 公共·主纲（设计现状）

## SPEC 增量日志（需求↔设计回流）

（暂无增量；历史回流轨迹见「变更记录」与 changes 台账。）

## 0. 技术方案总览与设计思想

- **单源目录**：`main/assets/` 是应用侧唯一资源维护口，构建期整体烤进 `assets` littlefs 分区、随 `idf.py build`/`flash` 固化；消费方（clock/font/xiaozhi）零感知打包，只经统一文件接口读。
- **几何单源（核心修复点）**：镜像大小从各板 `partitions.csv` 的 `assets` 分区推导、严禁写死；构建接线读分区 `size` 传入生成器并复用既有分区烧写接线。
- **host 独立生成器**：`mkstorageimg` 复用 littlefs 纯主机源码（不依赖 IDF）编译，可在无网络/仅激活 IDF 的环境构建；运行期挂载与只读消费门面归 framework `Storage`（本组件仅引用不定义）。
- **健壮性闭环**：空源目录产出合法空镜像；超容/非块对齐显式失败、无残留半成品；运行期读失败只读降级。
- **已知缺陷（待收口）**：源目录内工具子目录自包含会被一并烤进分区（TP-7 登记，收口任务见 tasks 未闭环节）。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `design.md` 重排；章节编号沿袭原文，§0 为新增总览位。）

> 本文是资源构建与烧录流水线组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（构建接线/生成器 CLI 契约 + `Storage::file()` 读取接口对端 + 偏差记录）、`data-model.md`（资源目录→分区布局 / littlefs 镜像几何参数 / 各板分区声明，无数据库表）、`quickstart.md`（构建/镜像生成/校验命令的**唯一落点**）、`checklist.md`（决策确认区，临时，当前无未闭环 DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（分层 `main → board_<x> → framework`；框架/板级不引主工程头；存储经 `framework::storage::Storage` 门面，littlefs 挂 `/assets`；host 工具与 IDF 构建解耦）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C（主机端生成器 `mkstorageimg.c`）+ CMake（构建接线）；ESP-IDF v6.0.2 工程 |
| 目标平台 | ESP32-S3 系列多板（qemu / waveshare_amoled_175c / moe），资源数据分区名 `assets`、挂载点 `/assets`（三板同名共享框架挂载标签） |
| 主要依赖 | `joltwallet__littlefs`（managed_component，取其纯主机源码 `lfs.c`/`lfs_util.c`/`bd/lfs_filebd.c` 编译 host 生成器，不依赖 IDF）；ESP-IDF 构建系统 `partition_table_get_partition_info` / `esptool_py_flash_to_partition`；运行期挂载 `esp_littlefs`（framework storage） |
| 存储 | 本组件产出 littlefs 镜像（构建期）；运行期挂载与读写门面归 framework `Storage`（`kStoragePartitionLabel="assets"`、`kStorageBasePath="/assets"`），本组件仅引用、不定义 |
| 测试框架 | 结构断言（grep 静态扫描）+ `idf.py build` 主闸 + host 挂载 `assets.bin` 列目录 + 负向用例；设备运行级 fopen 读回为条件项（需空闲 QEMU/真机） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：镜像大小==分区声明、生成器一次全量擦除态填充（0xFF）后格式化 |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，生成器为 host 独立产物不进固件；② 几何禁写死、必从分区表推导；③ 运行期只读资源分区、不新增运行期写分区路径；④ 构建工具须可在无网络/无 conda（仅激活 IDF）环境构建 |
| 规模/范围 | 工程根 `CMakeLists.txt` 的 assets 镜像接线 + `main/assets/`（单源目录，含其内 `mkstorageimg/` 生成器）+ 各板 `partitions.csv` 的 `assets` 条目（沿用，非本组件定义）；各消费方资源内容与运行时加载语义归 digital-human/clock-theme/font-render 组件 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_asset-build/            # 需求台账（旧四文件原文 + 各轮 changelog 分节留档 + 完成报告）
│   └── specs/asset-build/                       # 本组件五件套
├── xiaozhi-esp32-embedded2/                     # 固件工程（唯一部署子工程）· 对应 xiaozhi-esp32-embedded2-api.md
│   ├── CMakeLists.txt                           # 选板开关 + assets 镜像接线（读分区 size → 调生成器 → 挂 flash target）
│   ├── main/assets/                             # ★ 统一资源源目录（应用侧维护）
│   │   ├── README.md                            # 目录规则与布局文档
│   │   ├── mkstorageimg/                        # host 端 littlefs 镜像生成器（build.sh + mkstorageimg.c + 编译产物）
│   │   ├── clock/clock.bin                      # 时钟皮肤容器（消费方：clock-theme）
│   │   ├── font/*.ttf                           # latin/CJK/subset 字体（消费方：font-render）
│   │   └── xiaozhi/0/emote.bin, 1/KEEP.md       # 数字人主题包活动/备份槽（消费方：digital-human）
│   ├── components/board_qemu/partitions.csv     # assets=0x9E0000（现值，扩容后）
│   ├── components/board_waveshare_amoled_175c/partitions.csv  # assets=8M @0x800000
│   ├── components/board_moe/partitions.csv      # assets=0x7A0000 @0x860000
│   └── components/framework/storage/            # 对端：Storage::Init() 挂载 /assets、Storage::file() 只读消费（契约归 framework，本组件引用）
└── xiaozhi-esp32-embedded/                       # 旧工程（历史中央单体打包脚本出处，仅作背景，不在本流水线范围）
```

- 未列目录（各消费组件 main/digital_human、main/clock、framework display_font 等）不属本组件；其运行时契约见各自 `specs/specs/<组件>/`。

## 3. 宪法符合性门禁（沿用迁移前核对结论）
- 分层：生成器为 host 独立编译产物（build.sh 重置 PATH 用真 host gcc，不触 xtensa 工具链）、不进固件、不引主工程头进框架——符合 embedded2 AGENTS 依赖方向红线。
- 几何单一真源：块数由分区表 `size` 推导，现码无写死常量（修复旧 bug 即立项动因，spec F-3/AC-3）。
- 复用第三方（总纲 §6.2）：littlefs 用成熟 `joltwallet/littlefs` 主机源码 + `esp_littlefs` 运行期挂载，无自研文件系统基础设施；镜像生成走 IDF 官方 `partition_table_get_partition_info` / `esptool_py_flash_to_partition` API，不自造烧录通道。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（生成器落点迁移与多板几何变化均为对齐现状，见 embedded2-api 偏差②③）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| host 端 littlefs 镜像填充生成器 | 需构建期把目录烤进 littlefs 分区并进入 flash 参数；littlefs 官方仅提供运行期挂载，无 IDF 集成的"离线目录→已填充镜像"工具 | 候选 `mkfs_littlefs`/`littlefs-python` 等第三方离线工具或需额外 Python 运行时（AGENTS 要求仅激活 IDF、无 conda），或几何参数与运行期 `esp_littlefs` 默认值对齐需精确控制——体量小（格式化 + 递归写文件 + 擦除态填充），自研面收敛在 `mkstorageimg.c`，直接复用 littlefs 库内核保证磁盘格式一致 |
| 生成器随资源源目录共存（工具子目录自包含） | 历史由 `tools/mkstorageimg/` 迁入资源源目录（数字人资源工程化时的一次搬迁） | **非设计选择、为现状遗留**：搬迁后递归拷贝会把工具子目录一并烤进分区（spec F-2 已知缺陷 / TP-7 / tasks V1）。收口候选：拷贝分支排除该子目录，或把工具移出被打包的源目录（回 `tools/` 或 `main/assets_build/` 之类非源目录）。迁移不擅自扩大改动、仅如实登记 |

- 可测性现状：生成器逻辑（整数倍校验 / 递归拷贝 / 擦除态填充 / 超容失败）为 host 独立程序、可 host 直接运行验证（优于需 QEMU 的组件）；设备侧读回为端到端条件项。

## 5. 变更记录

- 20261020_asset-build 自旧 `specs/asset-build/`（requirements REQ-1~7 / design C1~C7 + TP-1~4 / spec AC-1~7 / tasks T1~T17）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，构建接线与生成器 CLI/读取接口契约归 `xiaozhi-esp32-embedded2-api.md`（20261028_specs-rewrite 起更名，原 `embedded2-api.md`），目录布局/镜像几何参数/分区声明归 `data-model.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：生成器落点由 `tools/mkstorageimg/` 改记 `main/assets/mkstorageimg/`（偏差②）、多板几何实测值更新（QEMU 扩容 + 新增 moe，偏差③）、补录多消费方实资源为 F-7/AC-8、登记工具子目录自包含已知缺陷。设计口径变更点逐条见 `xiaozhi-esp32-embedded2-api.md` 偏差段。
