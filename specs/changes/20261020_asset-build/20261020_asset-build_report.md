# 资源构建与烧录流水线完成报告（合并总工单 20261020_asset-build）

> 本文件聚合 asset-build 组件的需求/增轮完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/asset-build/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260920_asset-build

#### [specify→plan→implement→verify] 2026-09-20（VERIFY：结构/构建/host/负向 PASS；运行级部分待补）

- **实现**：同源判定=全新能力（不并入 REQ-38 存储门面）。根 `CMakeLists.txt` 复用既有 `esptool_py_flash_to_partition(flash assets ${ASSETS_IMG})` + `add_dependencies(flash assets_img)` 脚手架，新增 `partition_table_get_partition_info(assets_size …)` 从本板分区表推导几何；扩展 host 端 `mkstorageimg` 加 `--size <bytes>`（`strtol` base 0 支持 `0x…`）与 `--src <dir>`（递归 `lfs_mkdir`/`lfs_file_write` 扁平保留相对子路径、类型零知识），删除写死 `BLOCK_COUNT`；创建 `main/assets/` 单源目录（早期 README 占位）；健壮失败（size 非 4096 整数倍 / 超容 → 非零退出 + `unlink(out)` 不残留）；空/缺源目录退化为合法空镜像。
- **验证**：TP-1 结构断言 PASS；TP-2 默认板（1.75C）`idf.py build` EXIT=0、`build/assets.bin`=8388608B==分区 8MB、`flash_args` 含 `0x800000 assets.bin`（AC-1/3/4）；TP-3 host 挂载列目录得 `README.md`(1233B) 于根、扁平相对路径正确（AC-2/5）；TP-4 机制证明（大小==分区 size，1.75C=8MB 实测）；AC-6 空目录兼容 + AC-7 负向（2MB 塞 1MB 分区→exit 1 且 unlink 无残留）PASS。
- **待补（当轮遗留）**：设备侧 QEMU `fopen` 读回（TP-3 运行项）、QEMU 板 `idf.py build`（TP-4，记"需 rm sdkconfig 清缓存"）；converge 回写（旧 T16）未执行。
- **一致性裁定（旧 T17）**：无需改动 multilingual（默认走固件内嵌、`/assets/locales` 仅运行期覆盖层，介质/时机不同、无双源漂移）；撤销原 T18"同源追加"。
- **偏差**：① 几何写死 8MB 修复为分区表推导（REQ-3 落地即此）。

## 组件演进背景（外部驱动，迁移时核实，非本组件新需求）

#### 2026-10-11_digital-human / 资源工程化搬迁

- 数字人主题包迁出固件 app 镜像、改由 assets 分区双槽提供（活动/备份槽 + NVS `xiaozhi_slot` + 下载-校验-翻槽），其"出厂镜像==分区声明"判据（AC-22）即本流水线产物对端；QEMU 分区配比 ota→3MiB、assets→0x9E0000（9.87MiB，因单文件主题包 ~5.06MiB + 时钟 + 字体）。
- commit `db1f1d4 小猫数字人`：生成器整体由 `tools/mkstorageimg/` 迁入 `main/assets/mkstorageimg/`（删原 `tools/` 三份），引入 `--src` 递归自包含工具子目录的副作用。
- 时钟（`20261020_clock-theme`）`clock/clock.bin`、字体（font-render，批次 C）`font/*.ttf` 陆续进入 `main/assets/`。

## 20261020_asset-build 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS；运行级 SKIPPED(env)）

- **交付**：旧四文件（`specs/asset-build/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/asset-build/`（spec 七条 F（F-1~F-6 + F-7 补录）+ 基线/约束 + P-1/P-2；unittest TP-1~7；plan 五份：plan.md/data-model.md/embedded2-api.md/quickstart.md/checklist.md；tasks T1~T12 + 未闭环 V1~V4；review 三轮归档；`.loop-state.json` 迁移轮）+ 本合并总工单（requirement.md + 本报告）。
- **对齐修正**（代码为事实源，仅 grep/read/wsl.exe git log 只读，未跑构建）：
  1. 生成器落点 `tools/mkstorageimg/` → `main/assets/mkstorageimg/`（git `db1f1d4` 追溯，偏差②，embedded2-api §1 接线判据按现路径更新；DEC-1）；
  2. 多板几何更新：QEMU assets 由旧"1MB"举例随数字人扩容至 `0x9E0000`、新增 moe `0x7A0000`、175c 8M——三板互异，`build/assets.bin`=10354688==QEMU 声明为几何推导现状证据（偏差③，AC-3/6 判据不变、举例修正）；
  3. 补录多消费方实资源（clock/font/xiaozhi 子路径）为 F-7/AC-8 + data-model §1 + TP-5（旧清单仅承载占位 README）；运行时消费契约引用 digital-human/clock-theme/font-render 全路径、不重复。
- **新发现已知缺陷登记**：`--src main/assets` 递归拷贝自包含 `main/assets/mkstorageimg/`，与 README「构建工具不进设备」声明不符、无排除分支 ⇒ spec F-2 已知缺陷 / 偏差④ / TP-7 / tasks V1，迁移不改码（DEC-2）。
- **状态校正**：旧停留 draft、旧 converge T16 未执行，但 REQ-1~7 已落地并经构建/host/负向验证 ⇒ 据实定 implementing；`specs/README.md` draft 差异记 migration_note（禁编辑共享索引，DEC-4）。
- **验证**：静态/结构判据按 quickstart §1~§4 复看 PASS（AC-1~8，含 host 列目录与既有产物大小==分区声明）；AC-5/6/8 设备运行项 + TP-3/逐板 TP-4 维持 SKIPPED(env)，不伪装。
- **遗留（转 tasks 未闭环）**：V1 工具子目录自包含收口、V2 运行级/逐板补跑、V3 批次收口索引同步、V4 与消费组件对端核对。
