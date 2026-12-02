# 任务清单：asset-build（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_asset-build/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。T-n 编号为本组件迁移新建号（旧 tasks 为 T1~T17 阶段式核对项，其逐项内容按轮归档于下，原号不沿）。

## 历史轮归档（2026-09-20，旧四文件时代的已闭环工作）[converged]

> 旧 `specs/asset-build/tasks.md`（T1~T17，constitution/specify/plan/implement/verify/converge 阶段式）按实现轮归档于此，逐条对应现 spec 的 F/AC 现状；证据细节见 `specs/changes/20261020_asset-build/20261020_asset-build_report.md` 与 `review/review.md`。

- [x] **T1 同源判定 + 骨架 + 需求**（旧 T1~T3 → F-1~F-6）：同源判定=全新能力（不并入 REQ-38 存储门面）；写 `requirements.md`（REQ-1~7，D1/D2 落定）。VERIFY：规格就位。
- [x] **T2 设计**（旧 T4 → plan 全套）：`design.md` 契约 C1~C7 + TP-1~4——复用现有 `esptool_py_flash_to_partition` hook、几何从分区推导、单源目录烤入分区（AC-1~7 判据设计）。
- [x] **T3 几何推导接线**（旧 T5 → F-3/AC-3）：根 CMakeLists `partition_table_get_partition_info(assets_size …)`。VERIFY：构建读分区 size 传生成器。
- [x] **T4 生成器扩展 + 去写死**（旧 T6 → F-2/F-3/F-5/F-6）：`mkstorageimg` 加 `--size`（base 0 解析十六进制）+ `--src`，删写死 `BLOCK_COUNT`（C2/C4/C6/C7）。VERIFY：UT-1 静态断言无写死 + 有 `--src`/`--size` 分支。
- [x] **T5 单源目录占位 + 接线**（旧 T7/T8/T10 → F-1/F-4）：创建 `main/assets/` 作统一资源源（早期 README 占位）；CMakeLists 接线 `assets_img → mkstorageimg --size … --src main/assets`，保留 `esptool_py_flash_to_partition(flash assets …)`。VERIFY：UT-2 构建 + flash_args 含 assets 行。
- [x] **T6 健壮性失败清理**（旧 T9 → F-6/AC-7）：几何异常/超容非零退出 + 失败 `unlink(out)` 不残留误导镜像。VERIFY：UT-2。
- [x] **T7 验证轮（结构 + 构建 + host + 负向）**（旧 T11~T15）：
  - UT-1 结构断言 PASS；UT-2 默认板构建 EXIT=0、`assets.bin`=8388608B==分区 8MB、`flash_args`/write-flash 含 assets（AC-1/3/4）；
  - UT-7 host 挂载 `assets.bin` 列目录得 `README.md`(1233B) 于根、扁平路径正确（AC-2/5）；**设备侧 QEMU 真机 fopen 读回当时"待补"**；
  - UT-6 机制证明几何==分区 size；1.75C=8MB 已实测，**QEMU 板当时"待补"（记需 rm sdkconfig 清缓存）**；
  - AC-6 空目录兼容（源不存在→合法空镜像）、AC-7 负向（2MB 塞 1MB 分区→exit 1 且 unlink 无残留）PASS。
- [x] **T8 一致性闭环**（旧 T17）：裁定**无需改动 multilingual**（默认走固件内嵌、`/assets/locales` 仅运行期覆盖层，介质/时机不同、无双源漂移）；撤销原 T18"同源追加 multilingual"。
- [ ] **（历史遗留，转本轮）旧 T16 converge 回写**：旧时代 T16（回写偏差 + 置状态）未勾选——本迁移轮承接（见下 T10/T11）。

## 20261020_asset-build 结构迁移 + 实现对齐 [converged]

- [x] **T9 五件套落位**：`spec/`（spec.md F-1~F-7 + 基线/约束、unittest.md TP-1~7、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、embedded2-api.md、quickstart.md、checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json` + `specs/changes/20261020_asset-build/`（requirement.md + report.md）。
- [x] **T10 实现对齐核实**（代码为事实源逐项核对，仅 grep/read，不跑构建）：
  - 生成器落点漂移 `tools/mkstorageimg/` → `main/assets/mkstorageimg/`（git `db1f1d4` 追溯，偏差②，DEC-1 登记）；
  - 几何推导现码成立（`--size`→`block_count`，无写死 `BLOCK_COUNT 2048`）+ 三板 `partitions.csv` assets 互异（0x9E0000 / 8M / 0x7A0000），既有 `build/assets.bin`=10354688==QEMU 声明（偏差③，对齐现状）；
  - 多消费方实资源在码（clock/font/xiaozhi 子路径）未在册 → 补录 F-7/AC-8 + data-model §1；
  - 工具子目录自包含缺陷（`--src` 递归拷入 `mkstorageimg/`、README 声明应排除、无排除分支）→ 如实标注 F-2/偏差④/UT-4，DEC-2 裁定登记不改码。
- [x] **T11 迁移自检 + 承接收敛**：REQ-1~7 全量映射 F-1~F-6 + F-7 补录（映射表见 spec.md 开头）；AC-1~7 编号零变更 + 新增 AC-8；TP-1~4 原号保留 + 新增 TP-5~7；命令归 quickstart、符号归 plan/embedded2-api/data-model（spec 主体无实现符号）；旧 README `draft` vs 现落地据实定 `implementing`（DEC-4，不编辑共享索引）；VERIFY：迁移轮静态/结构面 PASS、运行级 SKIPPED(env)。
- [ ] **T12 收口（越界禁改项，登记不执行）**：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径 + 旧 `specs/asset-build/` 四文件移除——本任务为批次收口编排（硬约束禁编辑共享索引/旧目录），本迁移轮**不执行**，转批次编排方（见未闭环节 V3）。

## 未闭环与下轮目标

- **V1 工具子目录自包含收口（缺陷）**：`--src main/assets` 会把 `main/assets/mkstorageimg/`（build.sh/.c/编译产物）烤进分区，与 README 声明不符。收口候选（二选一，§6.2 拍板）：生成器拷贝分支排除该子目录，或把工具移出被打包源目录（如回 `tools/` 或专用非源目录）。实现后补 UT-4 判据（列目录无 `/assets/mkstorageimg`）。**本轮不改码、如实登记**（checklist DEC-2）。
- **V2 运行级补跑（条件项，UT-7 / 逐板 UT-6）**：迁移轮严禁跑构建/运行。待空闲环境：
  1. 设备/QEMU 启动挂载 `/assets` 不报 `Corrupted dir pair`、`fopen` 读回源顶层与子目录文件（UT-7）；
  2. 逐板 `idf.py build`（sdkconfig 现已按板隔离，旧"rm sdkconfig 清缓存"顾虑已消解）产出 `assets.bin` 大小==各板声明（UT-6）；
  3. host 列目录（quickstart §3）核对多消费方实资源相对路径（UT-3）。记 `.loop-state.json`。
- **V3 批次收口索引同步**：specs.md/changes.md/README.md 索引改指新路径、旧目录移除（T12），由批次编排方统一执行（本 agent 禁改共享索引/旧目录）。
- **V4 与已迁/在迁组件对端核对**：digital-human AC-22「出厂镜像大小==分区声明」的对端即本组件产物；clock-theme AC-11 资源烤入、font-render `/assets/font`（批次 C）——收口/运行级验证时联动复核其路径口径一致（引用其组件文档，不在本组件重复契约）。

## 20261028_specs-rewrite

- [x] 落盘结构重写（承接上轮已完成主体，本轮收口）：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md）；api 份更名 xiaozhi-esp32-embedded2-api.md；specify 与 tasks/review 内全部旧路径引用改写；需求与判据零变更。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
