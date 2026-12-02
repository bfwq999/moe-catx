# xiaozhi-esp32-embedded2-api.md — asset-build（xiaozhi-esp32-embedded2）接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./embedded2-api.md` 平移；历史看 git。）

- 契约来源：本文件即 embedded2 侧「构建流水线对外契约」定义处——对上游是 CMake 构建接线与生成器 CLI，对下游是运行期读取门面对端引用。其余子工程文档只引用。
- 落点：工程根 `xiaozhi-esp32-embedded2/CMakeLists.txt`（assets 镜像接线）+ `tools/mkstorageimg/`（host 生成器源码 `mkstorageimg.c`）；运行期读取经 framework `Storage`（契约归 framework，本组件仅引用、不定义）。
- 分层：生成器为 host 独立产物（不进固件、不链 IDF）；构建接线只调 IDF 官方分区/烧录 API；运行期消费方经 framework 存储门面读 `/assets`。

## 1. 构建接线契约（工程根 CMakeLists.txt）  [覆盖 AC-1, AC-3, AC-4]  [稳定性：契约不变]

- **选板**：`set(BOARD "qemu")`，`XIAOZHI_BOARD` 环境变量临时覆盖；非 qemu 板用 `sdkconfig_<BOARD>` 隔离配置（切板无缓存冲突）。
- **几何推导**：`partition_table_get_partition_info(assets_size "--partition-name assets" "size")`（+ `assets_offset`）——把本板资源分区字节大小作为唯一几何输入（F-3）。
- **生成器编译与镜像生成（ALL 目标，随 `idf.py build` 自动）**：
  落点：`tools/mkstorageimg/mkstorageimg.c`（host 端源码，独立目录、不进资源源目录 `main/assets/`——彻底消除工具子目录被递归拷进分区的已知缺陷 V1）；已编译工具与镜像均落在 build 目录、不入库。
  ```
  # ① host 工具在 build 目录编译（绕开 IDF 环境的 PATH，避免 xtensa `as` 抢答 "--64"）
  find_program(HOST_CC gcc PATHS /usr/bin /bin NO_DEFAULT_PATH)
  set(LFS_SRC ${CMAKE_CURRENT_LIST_DIR}/managed_components/joltwallet__littlefs/src)
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/mkstorageimg
      COMMAND ${CMAKE_COMMAND} -E env "PATH=/usr/bin:/bin"
              ${HOST_CC} -O2 -Wall
              -I${LFS_SRC}/littlefs -I${LFS_SRC}/littlefs/bd
              ${LFS_SRC}/littlefs/lfs.c ${LFS_SRC}/littlefs/lfs_util.c ${LFS_SRC}/littlefs/bd/lfs_filebd.c
              ${CMAKE_CURRENT_LIST_DIR}/tools/mkstorageimg/mkstorageimg.c
              -o ${CMAKE_BINARY_DIR}/mkstorageimg
      VERBATIM)
  # ② 生成 assets.bin（资源目录内容作为依赖：仅资源变化才重生成，不重编工具）
  file(GLOB_RECURSE ASSETS_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/main/assets/*)
  add_custom_command(OUTPUT ${ASSETS_IMG}
      COMMAND ${CMAKE_BINARY_DIR}/mkstorageimg
              --size "${assets_size}" --src "${CMAKE_CURRENT_LIST_DIR}/main/assets" "${ASSETS_IMG}"
      DEPENDS ${CMAKE_BINARY_DIR}/mkstorageimg ${ASSETS_SRC}
      BYPRODUCTS ${ASSETS_IMG} VERBATIM)
  add_custom_target(assets_img ALL DEPENDS ${ASSETS_IMG})
  ```
  `ASSETS_IMG = ${CMAKE_BINARY_DIR}/assets.bin`。
- **烧录接线复用（不另起通道）**：`esptool_py_flash_to_partition(flash assets "${ASSETS_IMG}")` + `add_dependencies(flash assets_img)`——镜像自动进 `flash_args`（真机烧写 / QEMU 合并源）。
- **缺分区降级**：`if(assets_offset)` 为假 → `message(WARNING ...跳过 assets 镜像生成)`，构建继续、不伪造产物。
- 处理逻辑：`--size` 缺省/非整数倍即失败（见 §2）；生成器失败 → 自定义目标失败 → `idf.py build` 非零退出（F-6/AC-7）。
- 变更记录：
  - `20261020_asset-build` 迁移登记（现状接线在位；旧 design C1/C5 记 `tools/mkstorageimg/` 落点，曾迁入 `main/assets/mkstorageimg/`，见 §4 偏差②）。
  - `2026-11-05` 清理轮：生成器落点**迁回** `tools/mkstorageimg/`（移出资源源目录），编译改由 CMake `add_custom_command` 在 build 目录产出 host 工具（不再有 `build.sh` 与仓库内预编译二进制）；镜像生成加 `DEPENDS 资源文件`，实现增量重生成；V1 自包含缺陷随之闭环（§4 偏差④）。

## 2. 生成器 CLI 契约（`mkstorageimg`，host 端）  [覆盖 AC-2, AC-3, AC-5, AC-6, AC-7]  [稳定性：内部可变]

- **落点**：`tools/mkstorageimg/mkstorageimg.c`（源码）；由根 `CMakeLists.txt` 经 `find_program(HOST_CC ...)` + `add_custom_command` 在 build 目录用 host gcc 编译为 `${CMAKE_BINARY_DIR}/mkstorageimg`（绕开 IDF PATH），仅链 `joltwallet__littlefs` 纯主机源码（`lfs.c`/`lfs_util.c`/`bd/lfs_filebd.c`）；产物在 build 目录、不入库。CLI 契约本身与下方一致。
- 用法：`mkstorageimg [--size <bytes>] [--src <dir>] <out.img>`
- `--size <bytes>`：必填入参，`strtol(base 0)`（支持十进制与分区表返回的 `0x…` 十六进制）；`block_count = size / BLOCK_SIZE(4096)`；`size<=0` 或 `size % 4096 != 0` → 返回码 2 报错退出（F-3/F-6）。
- `--src <dir>`：递归遍历（含子目录）；`walk`→目录 `lfs_mkdir`（`ensure_dir` 逐级建父目录）、普通文件 `copy_file`（`lfs_file_open CREAT|WRONLY|TRUNC` + 分块 `lfs_file_write`）；**类型零知识**、**保留相对子路径**（`main/assets/a/b.png → /assets/a/b.png`，F-2/F-5/AC-5）。缺省/不存在/非目录 → 仅格式化产出合法空镜像（F-5/AC-6）。
- 擦除态填充：产出文件先整体写 `0xFF` 再 `lfs_format`（因 `lfs_filebd` erase 为 no-op，残留旧内容致叠写不确定）。
- 几何常量（须与运行期 `esp_littlefs` 一致，真源见 data-model §2）：`READ_SIZE=128`、`PROG_SIZE=128`、`BLOCK_SIZE=4096`、`CACHE_SIZE=512`、`LOOKAHEAD_SIZE=128`、`BLOCK_CYCLES=512`；`block_count` 推导非常量。
- 失败清理：`copy_file`/`walk` 返回非 0（含超容 `lfs_file_write failed`）→ `unlink(out)` 删除半成品 + 返回码 1（F-6/AC-7）。
- 编译（落点与方式见本节能约）：源码 `tools/mkstorageimg/mkstorageimg.c`，由根 `CMakeLists.txt` 在 build 目录用 host gcc 编译（无独立 `build.sh`；PATH 已绕开 IDF），仅链 `joltwallet__littlefs` 纯主机源码（`lfs.c`/`lfs_util.c`/`bd/lfs_filebd.c`）+ `mkstorageimg.c`。
- 变更记录：
  - `20261020_asset-build` 迁移登记（删除旧写死 `BLOCK_COUNT`、`--size`/`--src` 分支现状在位；工具子目录被 `--src` 一并递归拷入为已知副作用，见 §4 偏差④）。
  - `2026-11-05` 清理轮：编译方式由独立 `build.sh` 改为根 CMake `add_custom_command` 在 build 目录产出（删除仓库内 `build.sh` 与预编译二进制），落点自 `main/assets/mkstorageimg/` 迁回 `tools/mkstorageimg/`。

## 3. 运行期读取对端契约（引用 framework，非本组件定义）  [覆盖 AC-3, AC-5, AC-8]  [稳定性：引用]

- 挂载：framework `Storage::Init()` 按标签 `kStoragePartitionLabel="assets"` 挂载 littlefs 至 `kStorageBasePath="/assets"`（构建期烤入的镜像即在此挂载点可见）。
- 只读消费接口：`Storage::file()` → `FileBackend&`（`Open(path, mode)` 走 VFS `fopen`，mode 同 fopen，如 `"r"`；Read/Write/Seek/Close 流式）。本流水线在构建期把资源写入分区，运行期消费方经此只读读取自身相对路径（`/assets/<sub>/<file>`）。
- **消费方语义不在本组件**：数字人按 NVS 活动槽加载与双槽回滚见 `specs/specs/digital-human/specify/xiaozhi-esp32-embedded2-api.md` + spec F-7/AC-22~24；时钟容器 `esp_mmap_assets` 加载见 `specs/specs/clock-theme/`；字体加载见 `specs/specs/font-render/`（已迁入五件套）。本组件仅承诺"分区已含资源且几何可挂载"。
- 变更记录：
  - `20261020_asset-build` 迁移登记（对端引用 framework，不重复其契约）。

## 4. 偏差与对齐记录

- **偏差①（2026-09-20，立项）**：几何写死 8MB（2048）修复——`--size` 由分区表 `assets` size 推导 `block_count`，删除硬编码常量。REQ-3 落地即此，AC-3 判据指"无写死 + 大小==分区声明"。
- **偏差②（2026-10-20，迁移对齐 · 生成器落点）**：旧 `design.md` C1/C5 记 `tools/mkstorageimg/`；现码生成器落 `main/assets/mkstorageimg/`（git：`db1f1d4 小猫数字人` 自 `tools/` 迁入、原 `tools/mkstorageimg/*` 删除）。本次按实现对齐更新接线判据路径（§1）；AC-1「无中央打包脚本」判据不受影响（生成器非按资源类型定制的中央脚本，且已不在 `tools/`）。
- **偏差③（2026-10-20，迁移对齐 · 多板几何）**：旧 REQ-6 举例「QEMU 1MB / 1.75C 8MB」；现码 QEMU assets 已随数字人主题包扩容为 `0x9E0000`、175C 8M、新增 moe `0x7A0000`——三板容量互异，几何推导机制更强证据，判据不变（大小==分区声明）。分区配比调整真源在 digital-human 组件，非本组件。
- **偏差④（2026-10-20，迁移对齐 · 工具子目录自包含 · 已知缺陷 · 已于 `2026-11-05` 清理轮收口）**：生成器曾落 `main/assets/mkstorageimg/`，`--src main/assets` 递归拷贝会把工具子目录一并烤进 `/assets/mkstorageimg/*`，与 README"构建工具不进设备"声明不一致。清理轮将生成器源码迁回 `tools/mkstorageimg/`（移出资源源目录），`--src main/assets` 不再包含工具目录，自包含缺陷自然消除；tasks V1 闭环，不再判 FAIL。**收口方式取"移出源目录"而非"加排除分支"**（更彻底，且与历史 design C1/C5 落点一致）。
- **补录⑤（2026-10-20）**：资源源目录现装载三类消费方真实资源（clock/font/xiaozhi 子路径），旧清单仅承载占位 README——本次入 spec F-7/AC-8 与 data-model §1；运行时消费契约引用 digital-human/clock-theme/font-render 全路径、不重复。
