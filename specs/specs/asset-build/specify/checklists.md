# 确认区（CHK 澄清 + DEC 决策）：asset-build（资源构建与烧录流水线）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。
> **20261028_specs-rewrite 注记**：按新规范（specify/ 单目录）由旧 `spec/checklists.md` + `plan/checklist.md` 合并落盘；历史 CHK/DEC 已全部闭环回写，无待答项。

（暂无待澄清/待决策分节。历史闭环留痕摘要：）

- **立项期 D1 单源目录（2026-09-20 用户落定）**：统一收敛到单一应用资源源目录、分区内扁平（保留相对子路径）布局；放弃"各组件分散声明 + 通用合并"，去中央打包脚本。（回写：`./spec.md` F-1/F-2 与工程约束）
- **立项期 D2 随构建固化（2026-09-20 用户落定）**：镜像随 `idf.py build` 自动生成 + 随烧写固化进 flash 镜像（用户「直接固化、烧进去」），不分两步、不运行期填充。（回写：`./spec.md` F-4）
- **与 multilingual 不耦合（已裁定）**：二者介质/时机不同、无共同源、无双源漂移，不改动 multilingual（撤销旧"同源追加 multilingual"设想，原 T18 不成立）。（回写：工程约束）
- **20261020_asset-build 迁移对齐 DEC-1 生成器落点漂移（`tools/` → `main/assets/`）处置**：迁移核实现码生成器已随数字人资源工程化（git `db1f1d4`）由 `tools/mkstorageimg/` 迁入 `main/assets/mkstorageimg/`。裁定：**按实现对齐登记**（api 偏差②），AC-1 判据"无中央打包脚本 + 引用单源目录"仍成立；不回退路径（迁回 `tools/` 属新改动、超迁移范围）。
- **20261020_asset-build 迁移对齐 DEC-2 工具子目录自包含（README 声明 vs 拷贝逻辑不一致）处置**：现状 `--src main/assets` 递归把 `mkstorageimg/` 也烤进分区，与 README「构建工具本身不进设备」不符。裁定：**如实登记为已知缺陷、不在迁移轮擅自改实现**——spec F-2 正文标注、UT-4 观察项、tasks V1 收口候选；收口二选一（加排除分支 / 把工具移出被打包源目录）留待实现轮按候选对比再拍板。（回写：`./spec.md` F-2/AC-2 注记、`./xiaozhi-esp32-embedded2-api.md` 偏差④、`./design.md` §4 复杂度表、`../tasks/tasks.md` 未闭环节 V1）
- **20261020_asset-build 迁移对齐 DEC-3 逐板运行级 / 设备侧读回是否本轮补跑**：迁移为文档对齐，并行 agent 共用构建目录，严禁本轮执行构建/运行。裁定：运行级 UT-7/逐板 UT-6 记 `SKIPPED(env)`（quickstart §5 标环境前提），host 列目录 + 既有产物大小==分区声明作现状判定；不伪造 PASS、不判 FAIL。
- **20261020_asset-build 迁移对齐 DEC-4 组件状态口径**：旧 README 记 draft，而现码 REQ-1~7 已落地并经构建/host/负向验证。裁定：迁移后组件状态据实定为 **implementing**（落地为主、收敛/运行级/缺陷收口未完），与 README 的 draft 差异记入 `.loop-state.json` migration_note，不编辑共享索引。
- **20261020_asset-build 结构迁移轮（无待澄清项）**：旧四文件 → 聚合根五件套仅组织重切（REQ→F 映射表见 `./spec.md` 开头）与实现符号分层下沉；三处现状对齐（生成器落点迁入源目录、多板几何实测值随分区演进、补录多消费方实资源 F-7/AC-8）均属人工批准的迁移范围，未引入新能力、未删减任何 REQ/AC；核查结论：AC-1~7 编号全保留，新增 AC-8 有既有落码行为与跨组件台账支撑，未闭环项（V1/V2）如实标注。（过程看 git 与 `specs/changes/20261020_asset-build/`）
