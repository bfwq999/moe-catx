# 资源构建与烧录流水线需求台账（合并总工单 20261020_asset-build）

> 本工单聚合 asset-build 组件（`specs/specs/asset-build/`）2026-09-20 立项实现同源轮 + 2026-10-20 迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/asset-build/` 四文件的需求/契约/验收原文，不丢失追溯）；完成报告见 `20261020_asset-build_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/asset-build/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/asset-build/requirements.md`/`spec.md`/`design.md`/`tasks.md` + `.loop-state.json`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / 工程约束 / 基线归属。原文中 `tools/mkstorageimg/`、`QEMU 1MB`、`main/assets/README.md 占位` 等为历史事实（生成器后迁 `main/assets/mkstorageimg/`、QEMU 分区扩容、资源目录现装载多消费方实资源），现判据以组件 quickstart 为准。

## 20260920_asset-build 资源构建与烧录流水线（REQ-1~7）

- 需求 ID：`20260920_asset-build`
- 创建时间：2026-09-20
- 状态：done（结构/构建/host/负向面；设备运行级 TP-3/QEMU 逐板 TP-4 当时待补，收敛回写旧 T16 未执行 → 迁移轮据实定 implementing）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：constitution 同源判定=全新能力（不并入 REQ-38 存储门面）
- 组件现状入口：`specs/specs/asset-build/spec/spec.md`（F-1~F-6 + 基线 AC-3/4 + 工程约束）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 已通过 REQ-38 在 `framework::storage` 提供统一存储门面，并把 littlefs 分区 `assets` 挂载到 `/assets`。但现状 `tools/mkstorageimg/mkstorageimg.c` 只格式化**空**镜像，且几何写死 8MB（与 QEMU 板 `assets`=1MB 不符）。`/assets` 分区烧进去是空的，资源只能运行时才出现。

原 `xiaozhi-esp32-embedded` 用中央单体脚本 `build_default_assets.py` 打包单一二进制——因容器是单体二进制而必须"统一工程"。本需求在 embedded2 上改为：**所有资源统一放在 `main/assets/` 单一目录**，构建期直接把该目录烤进 `assets` littlefs 分区，随 `idf.py build`/`idf.py flash` 自动固化（不分两步、不在运行期填充）。littlefs 是真实文件系统，目录即资源集合，无需单体打包。

> 经用户决策（D1 落定）：**不搞各组件分散声明/合并**，统一收敛到 `main/assets/`。故去掉"各组件自描述 + 通用合并"复杂度，机制简化为"单源目录 → 烤进分区"。

#### 范围（原文留档）

- 在范围内：所有资源统一放 `main/assets/`（应用资源包）；构建期把其内容（类型零知识、通用拷贝）写入 `assets` littlefs 镜像；几何由本板 `partitions.csv` 的 `assets` 大小推导（禁止写死，修复 QEMU 板 8MB 误写死）；镜像经现有 `esptool_py_flash_to_partition(flash assets …)` 接入 flash 流程（QEMU merge / 真机 `idf.py flash`）；分区内布局默认扁平（`main/assets/foo.png` → `/assets/foo.png`）。
- 不在范围内（非目标）：运行期填充（不引入 OTA/USB/串口写 `assets` 分区路径，运行期只读）；资源内容业务语义（emoji 长相、模型精度）——归各资产源 spec；多语言资源模型；分区大小 / 各板 Flash 容量规划（沿用现有 `partitions.csv`）。

#### 原始需求（原文留档）

- **REQ-1（统一资源目录）**：系统须把所有构建期内嵌的资源统一放在 `main/assets/` 单一目录（应用资源包），由应用侧维护；不要求各组件分散声明，不引入中央资源脚本。
- **REQ-2（构建期通用拷贝进分区）**：系统须在构建期把 `main/assets/` 的内容写入 `assets` 分区 littlefs 镜像；写入步骤对资源类型零知识（通用拷贝，不识别字体/模型/emoji）。
- **REQ-3（littlefs 填充且几何一致）**：镜像须在 host 端生成，其几何（`read_size`/`prog_size`/`block_size`/`block_count`/磁盘版本）与运行时 `esp_littlefs` 挂载一致；`block_count` 由本板 `partitions.csv` 的 `assets` 大小推导，**禁止**写死常量。
- **REQ-4（随 `idf.py build` 自动化 & 构建期固化）**：镜像随 `idf.py build` 自动生成，并经现有 `esptool_py_flash_to_partition(flash assets …)` 接入 flash 流程（QEMU merge / 真机 `idf.py flash`），设备启动即挂载到**已含资源**的 `/assets`；不分两步、不在运行期填充。
- **REQ-5（分区内扁平布局，D1 落定）**：`main/assets/<file>` → `/assets/<file>` 扁平放置（单源目录天然无跨组件冲突）。
- **REQ-6（范围：多板通用）**：机制对多板通用（QEMU 1MB / 1.75C 8MB 均正确）；`main/assets/` 为空时仍产出合法空 littlefs 镜像（不报错）。
- **REQ-7（降级与健壮性）**：几何与分区不符 / 资源超容时 `idf.py build` 须**显式失败**（非零退出），不得产出错误空/错镜像；运行期挂载失败降级沿用 REQ-38（不阻断启动）。

#### 决策落定项（原文留档）

- **D1（已落定）**：统一收敛到 `main/assets/` 单一目录，不做各组件分散加载/合并；分区内扁平布局。
- **D2（已落定）**：随 `idf.py build` 自动生成 + 随烧写固化进 flash 镜像（用户「直接固化、烧进去」）。

#### 与 multilingual 的关系（原文留档，维持裁定不改动）

`multilingual` 默认资源走 `EMBED_FILES` **内嵌进固件 app 分区**（运行期从固件二进制读，与 `/assets` 分区无关），`/assets/locales/` 仅作**运行期可选覆盖层**（服务端/OTA 下发）。本流水线只把 `main/assets/` 在**编译期**烤入 `/assets` 分区。两者介质/时机不同、无共同源，**不存在双源漂移、无需改动 multilingual**。撤销旧 tasks 原 T18"同源追加 multilingual"设想。

#### 关键现状 / 设计契约 C1~C7（原文留档，现 embedded2-api.md 承载）

- **C1**：复用现有 flash 接线（`esptool_py_flash_to_partition(flash assets ${ASSETS_IMG})` + `add_dependencies(flash assets_img)`），流水线只让镜像有内容且几何正确。（REQ-4）
- **C2**：几何从分区表推导（`partition_table_get_partition_info(assets_size …)` + `math block_count`）；`mkstorageimg` 接收 `--size <bytes>`；`read_size=prog_size=128`、`block_size=4096`、磁盘版本与运行期一致。（REQ-3，修复写死）
- **C3**：统一资源源 `main/assets/`。（REQ-1）
- **C4**：`mkstorageimg.c` 增 `--src <dir>` 递归（`lfs_mkdir`/`lfs_file_open`/`lfs_file_write`）扁平保留相对子路径；无 `--src`/空目录退化为仅格式化。（REQ-2/REQ-5）
- **C5**：CMakeLists `assets_img` 目标 `mkstorageimg --size … --src main/assets`，全部 ALL 目标随 `idf.py build` 自动。（REQ-4）
- **C6**：几何异常 / src 超容时 `mkstorageimg` 显式非零退出使构建失败。（REQ-7）
- **C7**：`main/assets/` 不存在或为空仍产出合法空 littlefs 镜像，构建不报错。（REQ-6）
- **测试计划 TP-1~TP-4**：TP-1 结构断言；TP-2 构建 + 几何一致（assets.bin 大小==分区）；TP-3 行为 QEMU（端口避开 5555/5557）；TP-4 多板几何推导。

#### 追加轮 changelog（原文留档）

- 2026-09-20：constitution 同源判定 → 新建 `asset-build` spec（全新能力，不并入 REQ-38）。
- 2026-09-20：经用户决策 D1 落定——放弃各组件分散加载/通用合并，统一收敛到 `main/assets/` 单源目录；精简 REQ-1/REQ-2/REQ-5 与 design（去组件扫描、去 merge 脚本）。

## 20261020_asset-build 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_asset-build`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing，运行级/缺陷收口未完成）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「把旧四文件规格 `specs/asset-build/` 迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/asset-build/`，并新建需求台账 `specs/changes/20261020_asset-build/`」——范围=**迁移 + 重新对齐实现**：逐条对照当前代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；REQ-1~7 映射 F-1~F-6 + F-7 补录；AC-1~7 原号保留，新增 AC-8；TP-1~4 原号保留，新增 TP-5~7。
- 对齐修正（口径变更点，代码为事实源）：① 生成器落点 `tools/mkstorageimg/` → `main/assets/mkstorageimg/`（旧记载废止，embedded2-api 偏差②）；② 多板几何实测值更新（QEMU assets 由旧 1MB 举例随数字人扩容至 0x9E0000、新增 moe 板 0x7A0000，机制不变、举例修正，偏差③）；③ 补录 `main/assets/` 现装载 clock/font/xiaozhi 三类消费方实资源为 F-7/AC-8（旧清单仅承载占位 README）。
- 新发现已知缺陷登记：`--src main/assets` 递归拷贝自包含 `main/assets/mkstorageimg/` 工具子目录，与 `main/assets/README.md`「构建工具不进设备」声明不符，无排除分支 → spec F-2 已知缺陷 / TP-7 / tasks V1，迁移不改码、如实登记（checklist DEC-2）。
- 状态校正：旧 `.loop-state` 停留 draft、旧 converge T16 未执行，但 REQ-1~7 已落地并经构建/host/负向验证 → 据实定 implementing；`specs/README.md` 记 draft 差异记 migration_note（禁编辑共享索引）。

#### U-x 假设（迁移时点核实依据，仅 grep/read/wsl.exe git log 只读）

- U-1：以 `xiaozhi-esp32-embedded2/CMakeLists.txt`（assets 接线）+ `main/assets/mkstorageimg/mkstorageimg.c`（`--size`/`--src`/递归/清理）+ `main/assets/mkstorageimg/build.sh` 现码为行为事实源逐项核实。
- U-2：三板 `components/board_{qemu,waveshare_amoled_175c,moe}/partitions.csv` 的 `assets` size 互异（0x9E0000 / 8M / 0x7A0000），既有 `build/assets.bin`=10354688==QEMU 声明（几何推导现状证据，非本轮重跑构建）。
- U-3：framework `components/framework/storage/storage.cc` `kStoragePartitionLabel="assets"`/`kStorageBasePath="/assets"`、`Storage::file()` → `FileBackend`（fopen 只读消费）为运行期对端；本组件仅引用。
- U-4：消费方运行时语义——digital-human 双槽热替换（AC-22~24）、clock-theme `esp_mmap_assets`（AC-11）、font-render `/assets/font`（批次 C）——引用其组件全路径、不重复其契约。
- U-5：git 追溯生成器落点迁移（`git log --name-status` 见 `tools/mkstorageimg/*` 于 commit `db1f1d4 小猫数字人` 删除、`main/assets/mkstorageimg/` 现存）。
- U-6：迁移轮严禁执行构建/测试/运行（并行 agent 共用构建目录）；运行级 TP-3/逐板 TP-4 记 SKIPPED(env)，不伪造。

#### 完成报告

见同目录 `20261020_asset-build_report.md`。

## 验收标准原文留档（AC-1~7，旧 `spec.md` 逐条命令原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/asset-build/plan/quickstart.md`；本节保留旧文原始命令作追溯。`tools/mkstorageimg` 为历史路径（生成器首轮落点，后迁 `main/assets/mkstorageimg/`）。

- **AC-1（绑 REQ-1）**：资源统一在 `main/assets/` 单一目录，无各组件分散声明、无中央资源脚本。验证：TP-1（根 `CMakeLists.txt` 引用 `${CMAKE_CURRENT_LIST_DIR}/main/assets`；`tools/` 下无中央资源打包脚本）+ TP-3（放文件后构建出现在 `/assets/`）。
- **AC-2（绑 REQ-2）**：写入步骤对资源类型零知识。验证：TP-1（`mkstorageimg.c` 的 `--src` 分支不按类型区分）+ TP-3（任意扩展名文件正确写入镜像）。
- **AC-3（绑 REQ-3）**：`assets.bin` littlefs 几何与运行期 `esp_littlefs` 一致、从分区表推导（非写死）。验证：TP-2（镜像字节大小==分区大小）+ TP-4（切板大小随之变、无 `BLOCK_COUNT 2048` 写死）+ TP-3（启动挂载不报 `Corrupted dir pair`）。
- **AC-4（绑 REQ-4）**：镜像随 `idf.py build` 自动生成并随烧写固化，无手动脚本。验证：TP-2（`build/flash_args` 含 assets 行、`build/qemu_flash.bin` 含该分区）+ 全程未手动执行资源脚本即得含资源镜像。
- **AC-5（绑 REQ-5）**：分区内扁平布局、子目录保留相对路径（`hello.txt`→`/assets/hello.txt`；`sub/x.png`→`/assets/sub/x.png`）。验证：TP-3（`fopen` 两路径读回）。
- **AC-6（绑 REQ-6）**：多板通用 + 空目录兼容（`main/assets/` 空/不存在时仍产出合法空镜像、不报错）。验证：TP-4（双板构建通过）+ 清空 `main/assets/` 后构建不报错（C7）。
- **AC-7（绑 REQ-7）**：几何不符/超容时构建显式失败。验证：构造超容 src 执行 `idf.py build`，`mkstorageimg` 非零退出使构建失败、不产出错误空镜像。

> 新增（20261020_asset-build）：**AC-8** 多消费方实资源（clock/font/xiaozhi 子路径）随构建烤入、相对路径正确、出厂镜像大小==分区声明（判据见 quickstart §3）；联动 digital-human AC-22 / clock-theme AC-11。
