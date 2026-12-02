# 代码审核与验证留档：asset-build（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `../specify/quickstart.md`，每轮 VERIFY 明细见 `.loop-state.json`。

## 立项与实现轮（REQ-1~7，2026-09-20）VERIFY：结构 + 构建 + host + 负向 PASS（运行级部分待补）
- **背景/同源判定**：重构工程已具备 littlefs 数据分区（framework storage 挂 `/assets`），但离线镜像生成器只格式化空镜像、几何写死 8MB、无"目录拷进分区"能力——`/assets` 烧进去是空的。判定为全新能力（不并入 storage 门面 REQ-38），单源目录 → 烤进分区。D1/D2 用户落定。
- **AI 初审（实现，旧 tasks T5~T10）**：根 CMakeLists 复用既有 `esptool_py_flash_to_partition(flash assets …)` 接线 + `add_dependencies(flash assets_img)`；新增 `partition_table_get_partition_info(assets_size …)` 推导几何；`mkstorageimg` 加 `--size`（base 0）+ `--src` 递归拷贝、删写死 `BLOCK_COUNT`；`main/assets/` 建 README 占位；失败 `unlink(out)` 不残留。
- **VERIFY 逐条**：
  - UT-1 结构断言 PASS（有 `--src`/`--size` 分支、无写死 `BLOCK_COUNT`）→ AC-1/2/3/4。
  - UT-2 构建 + 几何一致 PASS（1.75C `idf.py build` EXIT=0；`build/assets.bin`=8388608B==分区 8MB；`flash_args` 含 `0x800000 assets.bin`；write-flash 命令行含之）→ AC-3/4。
  - UT-7 host 挂载列目录 PASS（得 `README.md`(1233B) 于根、扁平相对路径正确）→ AC-2/5；**设备侧 QEMU fopen 读回当时"待补"**。
  - UT-6 多板几何：机制证明（大小==分区 size），1.75C=8MB 实测；**QEMU 板当时"待补"（记需 rm sdkconfig 清缓存）**→ AC-3/6。
  - AC-6 空目录（源不存在→合法空镜像）+ AC-7 负向（2MB 塞 1MB 分区→exit 1 且 unlink 无残留）PASS。
- **一致性闭环（旧 T17）**：裁定不改动 multilingual（介质/时机不同、无共同源、无双源漂移）；撤销原 T18。
- **状态**：`.loop-state.json` 记 `current_step: verify`、`spec_status: draft`；**converge 回写（旧 T16）未执行**——旧时代未清运行级、未置 done/review，状态停留 draft。

## 组件演进背景（外部驱动，非本组件新需求，迁移时核实）
- **数字人（`20261011_digital-human`）**：主题包迁出固件 app 镜像、改由 assets 分区双槽提供，并把 QEMU 分区配比 ota 收到 3MiB、assets 扩至 9.87MiB；其"出厂镜像存在且大小==分区声明"（AC-22）判据即本流水线产物对端。
- **时钟皮肤（`20261020_clock-theme`）**：`clock/clock.bin` 随 `main/assets/` 烤入、`esp_mmap_assets` 文件系统模式加载。
- **字体（font-render，批次 C）**：`/assets/font/*.ttf` 经本流水线烤入。
- **生成器落点迁移**：commit `db1f1d4 小猫数字人` 把 `tools/mkstorageimg/` 整体迁入 `main/assets/mkstorageimg/`（删除原 `tools/` 三份文件）。

## 20261020_asset-build 结构迁移 + 实现对齐（2026-10-20）VERIFY：迁移自检 PASS（运行级 SKIPPED(env)）
- **AI 初审（对齐核实，代码为事实源，仅 grep/read，未跑构建）**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + `.loop-state.json`）+ `changes/20261020_asset-build/`（requirement + report）；REQ-1~7 全量映射 F-1~F-6 + F-7 补录，AC-1~7 原号零变更、新增 AC-8，TP-1~4 原号 + 新增 TP-5~7。
  - 生成器落点 `tools/`→`main/assets/` 漂移 ⇒ 偏差② 按现码更新接线判据（DEC-1）；`--src main/assets` 递归自包含工具子目录、与 README 声明不符 ⇒ 偏差④ / spec F-2 已知缺陷 / UT-4 / tasks V1（DEC-2 登记不改码）。
  - 几何推导现码成立（无写死 `BLOCK_COUNT 2048`）+ 三板 assets 互异（0x9E0000 / 8M / 0x7A0000）+ 既有 `build/assets.bin`=10354688==QEMU 声明 ⇒ AC-3/6 现状 PASS、旧"1MB"举例修正（偏差③）。
  - 多消费方实资源（clock/font/xiaozhi）在码未在册 ⇒ 补录 F-7/AC-8 + data-model §1（引用 digital-human/clock-theme/font-render 全路径、不重复其契约）。
  - 旧状态停留 draft、converge（T16）未执行 ⇒ 迁移据实定 implementing（DEC-4），与 README `draft` 差异记 `.loop-state.json` migration_note（不编辑共享索引）。
- **静态/结构复跑**：AC-1~8 quickstart §1/§2/§3/§4 判据 PASS（含 host 挂载列目录与既有产物大小==分区声明）；**AC-5/6/8 设备运行项 + TP-3/TP-4 逐板构建维持 SKIPPED(env)**，不伪装。
- **遗留（转 tasks 未闭环节）**：V1 工具子目录自包含收口、V2 运行级补跑、V3 批次收口索引同步、V4 与消费组件对端核对。
- **人工终审**：待用户复核本迁移（结构变更 + 三处对齐：生成器落点 / 多板几何 / 多消费方补录 + 一项已知缺陷登记；需求语义除现状对齐外无变更）。


## 20261028_specs-rewrite 迁移快照

> 自 `spec/spec.md`「验证状态汇总」原文照抄迁移（不校真伪）；现行规范下覆盖状态以 changes 报告与测试代码为准。

| 组 | 状态 |
| --- | --- |
| AC-1、AC-4（结构/构建接线） | PASS（2026-09-20 落地；2026-10-20 迁移复看接线在位） |
| AC-2、AC-5（类型零知识 / 相对路径） | PASS（host 挂载列目录）；工具子目录自包含副作用记 V1；设备读回条件项记 V2 |
| AC-3、AC-6（几何推导 / 多板 / 空目录） | PASS（构建产物 `build/assets.bin` == QEMU 分区声明；三板分区容量互异为机制更强证据）；逐板运行级构建为条件项（本迁移轮未跑，环境前提见 quickstart） |
| AC-7（健壮失败 / 降级） | PASS（2026-09-20 负向：超容 → 非零退出 + unlink 无残留）；运行期降级引用 framework |
| AC-8（F-7 多消费方实资源，补录） | PASS（现码资源目录实含数字人/时钟/字体三子路径 + 产物大小==分区声明；设备运行读回条件项） |
| TP-3（设备侧 fopen 读回） | SKIPPED(env)（历史即"待补"，本迁移轮未跑运行级，不伪造） |
| 未闭环 | V1 工具子目录自包含收口 / V2 逐板运行级补跑（见 tasks 未闭环节） |
