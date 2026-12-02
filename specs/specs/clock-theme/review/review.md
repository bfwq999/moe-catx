# 代码审核与验证留档：clock-theme 钟表组件

> 本文件是 ⑤ 代码审核与验证（人主导、AI 辅助）的留档，**按需求 ID 分节**；属过程审计、非现状五件套，交付不清除。
> 宪法口径（constitution I-1 / I-7）：⑤ 由人逐条裁定（accept / 打回 / 记录）、对业务与架构取舍做最终判断并下达合入审批；AI 不下「通过」结论。其复核对象含 ④ CONVERGE 的完工检查与交付判定（全覆盖判定属实 / 缺口分类合理 / 闸门与交付物成立）。

## 20261027_rebuild-clock-theme 重做钟表

- 状态：待 ⑤ 评审（IMPLEMENT 已落地，见 `tasks/tasks.md` 实现偏差记录 DEV-1~DEV-5；验证摘要见 `../.loop-state.json` 的 `last_verify`）。
- 评审结论：待回填。

## 20261028_clock-theme-converge 四轮需求收口（任务分解 → 实现 → CONVERGE）

- 状态：**CONVERGE 完成，待 ⑤ 人工终审**（AI 不下「通过」结论）。
- 完成报告：`../../changes/20261028_clock-theme-converge/20261028_clock-theme-converge_report.md`
- 验证摘要（真实执行）：embedded2 ctest **9/9**；scripts unittest **11**；server unittest **15 + 8 + 3 + 9**；mobile jest **14**。
- 实现偏差：DEV-7（判据内核 `clock_lifecycle.h`）/ DEV-8（库内无包时保留旧清单口径）/ DEV-9（出厂不烘焙 `clock.bin`）。
- 遗留：T-27（现网 `data/clock/*/clock.bin` 仍是 `esp_mmap_assets` 形态，非 CLKP）。

### 待人工裁定的评审问题清单（P0~P3，由人逐条 accept / 打回 / 记录）

**Q1（P0）固件构建未经编译器验证**

固件构建未执行（本机无 ESP-IDF 工具链）：新增 `clock_default_theme.cc`（rodata 52.9 KB）与改动的 `clock_theme.cc` / `clock_app.cc` / `clock_updater.cc` 尚未经编译器验证。

- **问**：是否接受「以 host 单测全绿 + 结构落点核对」暂存，转人工在具备工具链的机器补 `idf.py build`？
- **引用**：`main/clock/clock_default_theme.cc`；`main/CMakeLists.txt` L90~96；报告 §6

---

**Q2（P1）内置默认主题的可复现性水平**

内置默认主题（52.9 KB rodata）由 `make_default_theme.py` 从**已被删除的旧七天容器**重打包而来，该历史输入目前只存在于 git 历史。

- **问**：是否接受「生成器幂等可重跑 + 输入可从 git 取回」这一可复现性水平，还是要求把输入固化到 `xiaozhi-esp32-scripts` 作为 fixture（代价：仓库多一份 366 KB 二进制）？
- **引用**：`xiaozhi-esp32-scripts/make_clock_assets/make_default_theme.py`；DEV-9

---

**Q3（P1）生命周期判据抽层的测试层级**

DEV-7 把生命周期与获取流程的**判据**抽到 `clock_lifecycle.h`，host 测试断言的是判据而非 IDF 依赖的真实代码路径（画布分配、任务退出、HTTP）。

- **问**：是否接受此层级划分，把「真实 PSRAM 交还 / 真实画面 / 真实下载」转 ⑧ 人工验收？
- **引用**：`main/clock/include/clock_lifecycle.h`；`test/clock/test_clock_app.cc`；`integration-test.md`「本期不做与执行策略」

---

**Q4（P1）迁移期旧口径兜底**

DEV-8 让 `/clock/list` 与 `/clock/update/{id}` 在库内无包时退回旧 `index.json` 口径（现网库内尚无 `t_clock_packages`）。

- **问**：是否接受这份迁移期兜底，还是要求一刀切（代价：T-27 完成前现网清单与下发能力中断）？
- **引用**：`core/api/clock_handler.py`（`_package_items` / `_resolve_package_theme`）；DEV-8

---

**Q5（P1）T-27 数据回归未闭环**

T-27 未闭环：`data/clock/*/clock.bin` 仍为 REQ-28 的 `esp_mmap_assets` 形态，导入器按 `bad_magic` 跳过 ⇒ 现网主题**当前不会**进入 `t_clock_themes`。

- **问**：是否接受「判别逻辑已由用例覆盖、数据回归另立任务」，并要求排期？
- **引用**：`core/utils/clock_import.py`；`tasks/tasks.md` T-27

---

**Q6（P2）IT-7 往返用例底图缺 Pillow**

IT-7 的往返用例因环境无 Pillow，`bg` 用合成载荷占位（只验容器契约，不验 JPEG 解码）。

- **问**：是否接受，并要求在具备 Pillow 的环境补跑全量（含真实 `art/` 打包 + 底图解码）？
- **引用**：`test/clock/gen_pack_fixture.py`；`test/clock/test_clock_pack_roundtrip.cc`

---

**Q7（P2）日更入口同源同前缀假设**

日更入口由项目级 `CONFIG_OTA_URL` 推导（`/xiaozhi/` 前缀保留 + `/xiaozhi/clock/today`），未引入新配置项。

- **问**：是否接受这一「同源同前缀」假设（若部署把 OTA 与业务接口拆到不同域名/前缀，日更将不触发）？
- **引用**：`main/clock/include/clock_lifecycle.h`（`DeriveTodayEndpoint`）；UT-52

---

**Q8（P2）唯一约束的 NULL 语义跨库一致性**

`t_clock_package_themes` 的唯一约束 `uq_pkg_slot_weekday` 依赖「holiday 行 `weekday` 恒为 NULL、NULL 在唯一索引中互不冲突」的 SQLite 语义。

- **问**：切换 MySQL 时语义一致（MySQL 唯一索引同样允许多个 NULL），是否确认无需方言分支？
- **引用**：`sql/migrations/V20261028143000__add_clock_theme_package.sql`

---

**Q9（P3）遮罩槽位定值上限**

`ClockTheme::blocks_`（12 槽）为定值上限；若主题遮罩条目超过 12 条会溢出。

- **问**：是否登记为已知上限（当前默认主题 8 条，余量 4），还是改为动态容器？
- **引用**：`main/clock/include/clock_theme.h`

---

**Q10（P3）服务端测试用例形态统一**

服务端 `pytest` 缺失导致其余服务端测试无法执行（既有环境限制）。

- **问**：是否接受把「服务端测试用例统一到可独立自跑的 `unittest` 形态」登记为后续改进？
- **引用**：`xiaozhi-esp32-server/tests/`

## 20261102_moecat-expr-watch（Watch 屏并入 clock-theme · 交付归档快照）

> 交付闸门通过（2026-11-11）；本节为任务→AC→证据快照（tasks 本需求分节与 loop-state.json 随交付清除，历史查 git：分支 xiaozhi-esp32-clock-theme，提交 13565c3 / d94890e / fe0f974 / 576dabc）。

### 任务→AC→证据

| 任务 | 回链 AC | 证据（实测 2026-11-11） |
| --- | --- | --- |
| T1 索引真源回归（index.json） | AC-20/21/22 | server pytest `test_clock_package_resolve.py` 6/6 PASS |
| T2 package_type 分支 + list 输出 | AC-20/21/22 | `test_ac22_package_type_branch` / `test_ac22_unknown_package` + `test_it13_index_contract` PASS |
| T3 服务端单测（AC-20~22） | AC-20/21/22 | `test_ac20_normal_constant` / `test_ac21_week_*` 3 例 / `test_ac22_*` 2 例，带 AC 号 grep 可定位 |
| T4 IT-13 server 段 | AC-22/AC-24 | `tests/test_clock_contract_it.py` 三个 `test_it13_*` PASS（修复 str.read_text 误用 + handler 最小 config 缺失两处测试缺陷） |
| T5 Watch 屏接线（moecat） | AC-23 | `registry.ts` component=WatchScreen；tokens 直取 + watch.* i18n 8 键（zh/en/schema 全量必填）；tsc 零新增错误 |
| T6 统一请求封装上行 | AC-23 | `watch/api.ts` 经 comm.request 打 `/xiaozhi/clock/{today,list,update/{id}}`；页面零 cmd/net/sim 字面量 |
| T7 移动端单测 | AC-23 | `api.test.ts` 3 例 + `comm/__tests__/request.test.ts`；Jest 466 passed（3 失败套件为 master 既有） |
| T8 IT-13 mobile 段 | AC-23/24 | `__tests__/it/WatchClockThemeIT.test.tsx` 4 例 PASS（真 WatchScreen + 真 comm/request + sim 通道 fixture） |
| T9 圆形有效区 | AC-19 | `clock_face.h::MaskOutsideCircle`（合成末尾圆外写 kRoundBackdrop565）；host UT-37/38 + test_clock_face（采样点圆内化）全绿 |
| T10 QEMU 像素断言 | AC-19 | `clock_round_viewport_on_qemu` 真实 QEMU PASS（UT 面板 466、画布区圆外==背景/圆内有底图与文字；近白最大半径 ~157px 打印诊断） |
| T11 IT-13 embedded2 段 | AC-19/24 | `run_clock_ut.sh` 三时钟用例全 PASS（真实 QEMU）；IP-7 回填更正为真实类名 |

### 闸门三项

- AC 全覆盖：AC-19~24 全部有带 AC 号测试（grep 对账通过）
- 集成点全覆盖：IP-7 三段落地实跑 PASS；矩阵缺口 0
- 交付物清单：三端代码 + CLKP 索引真源 + i18n 登记 + 测试三段 + 文档增量齐备

### 遗留与观察（转 ④）

1. host `clock_pack_roundtrip` 与 server `test_clock_package_import` 因打包器 `build_clock_theme.py` 未在仓（从未入库的未跟踪文件，工作区迁移遗失）无法运行——20261028 轮既有基础设施缺口，建议另立工具重建需求
2. mobile 3 个失败套件为 master 既有问题（`CommonActions.popToTop` API 不匹配 ×2 + `DeviceApiIT` 类型），与本轮无关，转 ④ 另案
3. 默认主题近白最大半径实测 ~157px > 默认安全半径 144px（§0.2 默认值）——属主题美术落点，建议 ④ 核对或美术调稿
4. CMake QEMU 钩子已传 `BUILD=CMAKE_BINARY_DIR`（修 -B 构建目录场景），④ 复核
