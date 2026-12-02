# MOE-CAT XD（board_moe）分轮完成报告（20261020_board-moe）

> 对应工单 `requirement.md`（同目录）。组件现状入口：`specs/specs/board-moe/`。本报告按时间分轮记录完成情况，末节为本轮（结构迁移 + 实现对齐）。

## 第 1 轮 20261013_board-moe 初版批（选板 + 配置 + 显示 + 音频）

- 交付：新增 `components/board_moe/`（config.h / moe_devices.h / moe_board.cc / moe_display.cc / moe_codec.cc / CMakeLists.txt / idf_component.yml / partitions.csv / sdkconfig.defaults）；`main` REPL 依赖按 REQ-10 条件化（CMakeLists 两段自探测 + `XIAOZHI_BOARD_QEMU_REPL` 宏 + 四文件守卫）；工程根选板注释。
- VERIFY：AC-1~AC-10 全 **PASS**（构建级：moe 构建 + qemu 回归 + 结构/文件审查）；实机点亮 / 音频试听**未做**（无实物，QEMU 无 GC9B72/ES8311），归后续批次。
- 偏差留痕：① 须改 main（REQ-10 授权面）；② 组件 CMakeLists 首遍拿不到选板结果 → 两段自探测；⑧ es7210 配置字段按实头文件改写、`mic_selected` 仅 MIC1。
- 原文与逐条证据：见 `requirement.md` 第 1 节（changelog / AC 原文 / 首轮 VERIFY 留档）。

## 第 2 轮 20261014_board-moe-review 复核轮（静态核对 + 构建验证，未接硬件）

- 核对证据：R1 引脚 vs `board_pins.json` **22 项全等**；R2 GC9B72 上电表 **61=61 逐条一致**；R7 `sdkconfig_moe` 生效复核（moe 分区表 + 16MB + OCT 80M）；R8 moe + qemu 双构建 **PASS**。
- 修复 4 项（旧 design 偏差③~⑥）：按板 `sdkconfig_<BOARD>` 隔离 / 主 `sdkconfig.defaults` 固化 4 项工程开关 / OTA 槽扩至 0x420000（assets @0x860000 0x7A0000）/ `GetFramebuffer()` 恒 nullptr。偏差⑦（GPIO3 strapping）记已知受限项。
- 旧 status 置 `review`（旧口径=实现完成待复盘）；数字人真机渲染、网络/IMU/触摸/RGB/电源、实机验证仍受限。
- 原文与逐条证据：见 `requirement.md` 第 2 节（复核轮 changelog / R1~R8 原文 / 偏差处置）。

## 第 3 轮 20261020_board-moe 结构迁移 + 实现对齐（本轮）

- 性质：**只动规格资产，不动固件代码**；验证仅 grep/read（禁构建/烧录/测试命令，禁 git 写；历史查阅仅用只读 `git log --oneline -- specs/board-moe`，得 bb5ed53、795e5d4 两条提交，未写）。

### 交付（新建 14 件）

组件五件套 `specs/specs/board-moe/`：

1. `spec/spec.md` —— F-1~F-5 能力域 + REQ-1~10→F 映射表 + AC 就地挂载（AC-1~10 原号保留、漂移文本按现码修正并注记「20261020_board-moe 迁移对齐补录」；新增 AC-11~14）+ 组件契约不变量 + P-1/P-2 流程 + 未闭环候选 8 项 + 验收原则 + 验证状态汇总表；F 正文零符号。
2. `plan/unittest.md` —— TP-1~15（声明旧 §6 为 5 行手段表无原号；TP↔AC 全覆盖；TP-5 实机条件项未执行）。
3. `spec/checklists.md` —— 20261013 历史 CHK-1~4 摘要 + 迁移轮六处口径对齐留痕。
4. `plan/plan.md`、5. `plan/data-model.md`（§1 硬件契约表为 AC-4 现判据锚点；§5 工程级联动契约；§7 迁移回滚）、6. `plan/quickstart.md`（命令唯一落点；本轮构建命令**未执行**如实标注；§7 实机条件项）、7. `plan/checklist.md`（DEC-1~5 + 历史决策摘要）、8. `plan/embedded2-api.md`（MoeBoard/Gc9b72DisplayDevice/Es8311Es7210CodecDevice 契约 + 偏差①~⑧处置现状 + D-1~D-6/B-1~B-4 + REQ-23 双所指观察项）。
9. `tasks/tasks.md` —— 历史批次1 T1~T11、复核 R1~R8 原号原样归档 `[converged]`；迁移轮 T12~T16 `[← 20261020_board-moe]`；未闭环 V1~V7 如实登记。
10. `review/review.md` —— 首轮/复核轮/迁移轮三节 VERIFY 留档（旧 `.loop-state.json` 为依据）。
11. `.loop-state.json` —— status/alignment_findings/structure_asserts/last_verify/artifacts 全量。
12. `artifacts/MOE-CAT_XD_产品规格书_V1.3_主板原理图更新版.docx` —— 原样字节复制件。

需求台账 `specs/changes/20261020_board-moe/`：

13. `requirement.md` —— 合并总工单（三轮分节原文留档 + U-1~U-6 + 业务影响面）。
14. `20261020_board-moe_report.md` —— 本报告。

### docx 复制校验

- 双端 **601984 字节一致**；md5 **`5c15543df228b4df0f037ae7b1a70cb8` 全等**。源文件留 `specs/board-moe/` 原位未动（本轮禁改旧目录），**待主会话删除**。

### 对齐结论（逐条对照现码，全部注记溯源见组件 `.loop-state.json` alignment_findings）

- **漂移 6 条（D-1~D-6，原号保留、文本按现码修正）**：① 送显「逐行」→ 16 行分块 + 内部 SRAM 中转 + `esp_cache_msync`（AC-7 判据意图不变）；② 旧偏差⑥前提失效（dh_display 后端随 digital-human V20.5 删除），行为保留、理由改写为降级契约并升格 AC-12；③ 显示原语清单补全（DrawText 三式/Refresh/Render/Poll）；④ 初始化表精确化为表前/61 条表本体/表外收尾；⑤ REPL 守卫演进为宏 + 两段自探测（旧 CONFIG 符号残留扫描须为空）；⑥ 配置隔离由缺陷修复升格常驻契约 AC-14。
- **补录 4 条（已落地未承载，向后追加）**：AC-11 音量落 ES8311 寄存器；AC-13 采集增益 30dB + IN 失败不阻断播放；AC-14 按板 sdkconfig + 主 defaults 四开关；B-4 assets 镜像链登记 data-model §4（不另立 AC，asset-build 批次进行中）。
- **未落地 8 项（如实登记，旧文从未立 REQ → 不造 F 号，DEC-1）**：网络 Wi-Fi / IMU / 触摸 / RGB / 电源 / 按键输入归一（framework REQ-31 口径，本板当前无输入源）/ 数字人真机渲染通道（跨组件归 digital-human）/ 实机运行级验证。
- **状态口径统一**：旧双口径（`.loop-state.json`=review / `spec.md` 头=implementing）→ 统一 **`implementing`**（首批 REQ-1~10 已落地，但台账整体后续批次与运行级未闭环）。

### 静态复跑结果（grep/read，2026-10-20）

- 结构面复跑 PASS：AC-3/4/7/11/12/13/14（符号/常量/表条目数/分配参数/隔离开关逐项命中）；AC-6/8/9 结构 PASS（对仓外权威件的逐条比对为历史证据，现锚 data-model §1）。
- 构建级：AC-1/2/10 记「历史双构建 PASS（2026-10-13/14）+ 迁移轮 **SKIPPED(build-window)**」双轨；运行级从未执行——**不判 FAIL、不伪造 PASS**（诚实纪律）。
- 交叉一致性：framework 引用全路径 `specs/specs/framework/`（迁移进行中，旧目录尚存），REQ-31 口径与本板现码核对无冲突；`specs/board-waveshare-amoled-175c`（批次 C）引用旧路径作交叉说明并注「迁移进行中」；REQ-23 双所指观察项记 tasks V7 不改注释。

### 遗留与移交主会话收口

- V1~V7（组件 tasks 末节如实登记）：V1 实机运行级（TP-5 条件项）、V2 构建级复跑（禁构建窗口解除后）、V3 网络批次、V4 IMU/触摸/RGB/电源、V5 按键输入归一、V6 数字人真机渲染（跨组件）、V7 REQ-23 编号双所指对账。
- 主会话登记项：旧目录 `specs/board-moe/`（含源 docx）删除、共享索引更新（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`）——本轮纪律禁改，未触碰。

### 建议组件状态

**`implementing`**（首批能力域已落地并对齐；后续批次与运行级验证未闭环，板级台账继续演进）。
