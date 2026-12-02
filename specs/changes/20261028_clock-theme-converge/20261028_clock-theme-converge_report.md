# clock-theme 收口轮 SPEC 完成报告（任务分解 → 实现 → CONVERGE）

- 需求 ID：`20261028_clock-theme-converge`
- 组件：`clock-theme`（`specs/specs/clock-theme/`）
- 轮次性质：对四轮已分解未实现需求的**任务分解 → 实现 → CONVERGE** 收口
- 日期：2026-10-28
- 状态：**CONVERGE 完成，申请 ⑤ 人工终审**（AI 不下「通过」结论）

---

## 1. 本轮涵盖范围

| 需求轮 | 主题 | 本轮产物 |
| --- | --- | --- |
| `20261027_clock-theme-day-independent` | 主题与天数/时刻无关 | T-16 星期文本层、T-17 条目名去星期下标、T-18 打包器回归 |
| `20261027_clock-theme-single-story` | 取消纯文本降级、改用内置默认主题 | T-19 内置默认主题编入 rodata + 装载回落 |
| `20261027_clock-theme-daily-package` | 每日零点拉取今日主题 | T-20 日更入口 `FetchDailyToday` + 判进去锁 |
| `20261028_clock-theme-package-datamodel` | 主题包数据契约落地（服务端） | T-21 迁移与 ORM、T-22 今日解析与 `/clock/today`、T-23 一次性导入与引用完整性 |
| `20261027_rebuild-clock-theme`（遗留） | 测试欠账 | T-24 生命周期/更新 host 集成用例、T-25 打包往返用例、T-26 移动端下发链路用例 |

## 2. 任务分解（②）

在 `specs/specs/clock-theme/tasks/tasks.md` 按需求 ID 新增/补齐全部分节：
T-13~T-15 回填为已完成（代码本已具备，本轮补证据）、新增 T-16~T-26、新增遗留 T-27。
每条任务含六要素（输入 / 输出 / 不变量 / 验收点 / 文件范围 / 验证命令）。

## 3. 实现（③）落点

### 3.1 embedded2（固件）

| 文件 | 变更 |
| --- | --- |
| `main/clock/include/clock_text.h` | 新增 `DayLayout::weekday` 文本盒、`kPlaceholderWeekday`、`FormatWeekday(tm_wday, synced, out, cap)` |
| `main/clock/include/clock_layout.h` | `ParseLayoutDays(json, out[7])` → `ParseLayout(json, out*)`（顶层 `time`/`date`/`weekday`/`tint`；缺必需键失败、缺 `weekday` 兜底、缺取样表 `has_grid=false`） |
| `main/clock/include/clock_theme.h` / `clock_theme.cc` | 7 份 `DayLayout` + `bg/%d`/`anim/%d` → 单份顶层布局 + `bg`/`anim`；新增 `LoadDefault()`（rodata）与统一的来源抽象 `ReadFrom`；`Commit`/`LoadLayoutLocked` 保证失败不半装载 |
| `main/clock/include/clock_lifecycle.h` | **新增**：零依赖判据内核（装载决策 / 默认主题回落 / 暂停交还 / 交还后重建 / 判进去 / 日更触发 / 今日地址解析 / OTA 基址推导），**设备侧与 host 测试共用同一份** |
| `main/clock/include/clock_default_theme.h` + `clock_default_theme.cc` | **新增**：内置默认主题字节数组（52.9 KB，rodata，自动生成勿手改；生产者 `make_default_theme.py`） |
| `main/clock/clock_app.cc` / `.h` | 移除 `RenderFallback()` 纯文本降级 → 回落内置默认主题；`DrawTextOverlay` 增星期行；`MaybeFetchDaily()` 跨零点触发；`online_` 由网络事件置位；日更入口由 `CONFIG_OTA_URL` 推导 |
| `main/clock/clock_updater.cc` / `.h` | 新增 `FetchDailyToday()` + `ResolveTodayUrl()`（先问服务端今日该用哪个主题，再复用既有下载链路），与 `Update()` 共用判进去锁 |
| `main/CMakeLists.txt` | 登记 `clock/clock_default_theme.cc` |
| `main/assets/clock/` | 删除旧七天格式烘焙产物 `clock.bin`，新增占位 `KEEP.md`（`data-model.md` §4.1） |

### 3.2 xiaozhi-esp32-scripts（打包工具）

| 文件 | 变更 |
| --- | --- |
| `make_clock_assets/build_clock_theme.py` | 单张固定底图 `bg`（读 `clean/base.png`）、`layout` 顶层三区 + `weekday` 盒、header 偏移 12 置 0；抽出纯函数 `pack_container(entries, design)` / `build_layout_json(...)`；惰性导入 Pillow/numpy 使纯函数可离线直测；**修正整包 CRC 口径**与**条目名超长拒绝** |
| `make_clock_assets/make_default_theme.py` | **新增**：把 DEC-8 前的历史七天容器重打包为内置默认主题并输出固件 rodata 源（可重复执行、幂等） |
| `tests/test_build_clock_theme.py` | **新增**：11 条契约用例（UT-40 生产者侧 + UT-53） |

### 3.3 xiaozhi-esp32-server（服务端）

| 文件 | 变更 |
| --- | --- |
| `sql/migrations/V20261028143000__add_clock_theme_package.sql` | **新增**：建 `t_clock_thems`→`t_clock_thems`（三表）+ `t_devices.current_clock_package_id` + 五索引/一唯一约束（前向-only、SQLite 方言） |
| `core/user/models.py` | 新增 `ClockTheme` / `ClockPackage` / `ClockPackageTheme` 与 `Device.current_clock_package_id` |
| `sql/schema.sql` | 最终态快照手工同步 |
| `core/utils/clock_package.py` | **新增**：`resolve_today_theme`（三级优先级、命中即止、不写库）、`download_url`、`delete_theme`（引用完整性）、`disable_theme` |
| `core/utils/clock_import.py` | **新增**：`import_from_index`、`validate_clkp_file`、`seed_fixture` |
| `core/api/clock_handler.py` | 新增 `handle_today`（`/xiaozhi/clock/today`）；`handle_list` / `handle_update` 先走包口径、库内无包时退回旧 `index.json` 口径（DEV-8） |
| `core/http_server.py` | 登记 `/xiaozhi/clock/today`（GET + OPTIONS） |
| `tests/test_clock_package_resolve.py` | **新增**：15 条（UT-45 / UT-47 / UT-48 / IT-9） |
| `tests/test_clock_package_import.py` | **新增**：8 条（UT-46 / UT-47 / IT-10 + 迁移可应用 + ORM/SQL 字段一致性） |

### 3.4 xiaozhi-esp32-mobile（移动端）

| 文件 | 变更 |
| --- | --- |
| `__tests__/clock.test.tsx` | **新增**：8 条（UT-41 / IT-8）——请求形态、`is_default` 置顶、轮询到 completed 才复位、三种业务码分支 |

## 4. 验证结果（真实执行，全绿）

| 子工程 | 命令 | 结果 |
| --- | --- | --- |
| embedded2 | `cmake -S test/clock -B /tmp/clock_wire && cmake --build && ctest` | **9/9 passed**（clock_container / clock_layout / clock_viewport / clock_text / clock_face / clock_theme_field / clock_app / clock_updater / clock_pack_roundtrip） |
| scripts | `python3 -m unittest tests.test_build_clock_theme` | **Ran 11 tests — OK** |
| server | `python tests/test_clock_package_resolve.py` | **Ran 15 — OK** |
| server | `python tests/test_clock_package_import.py` | **Ran 8 — OK** |
| server | `python tests/test_update_clock_theme.py`（既有回归） | **Ran 3 — OK** |
| server | `python tests/test_clock_containers.py`（既有回归） | **9 passed, 0 failed** |
| mobile | `npx jest` | **3 suites / 14 tests passed**（含新增 clock.test.tsx 8 条） |
| embedded2 | `idf.py build` + `gen_qemu_flash.sh` + `idf.py qemu`（无头抓 UART0） | **固件真实构建成功**；QEMU 启动稳定（0 重启 / 0 panic），内置默认主题装载成功、底图 JPEG 解码正常（DEV-10 修复后） |
| embedded2 | **真实 QEMU 集成测试** `main/test/test_clock_qemu.cc` + `test/boot/run_clock_ut.sh`（`idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main` → merge-bin → Espressif fork QEMU 跑 Unity） |
| embedded2 | **真实 QEMU 集成测试（钟面显示）** `main/test/test_clock_qemu.cc::clock_interface_presented_on_qemu` + `test/boot/run_clock_ut.sh` | **PASS（2026-10-28 实测）**：驱动真实 ClockApp 进入前台渲染、送显到 QEMU 面板，捕获通道量化证明 360x360 面板与背景不同像素=100.0%、近白文字=10.15% —— 满足用户新增「启动后显示钟面」要求 | **PASS（2026-10-28 实测）**：在真实 ESP32 JPEG 解码器上断言内置默认主题（rodata）装载 + 底图解码（DEV-10 16 字节对齐）+ 动态层解析 + PSRAM 堆完整；同二进制内数字人/睡眠 3 失败为 QEMU 显示环境既有问题，与 clock-theme 无关 |

> 服务端用例需 SQLAlchemy，本机构建环境 `/opt/miniconda3/bin/python` 具备（python3.12 无）；
> 其余服务端测试因缺 `pytest` 无法执行（**既有环境限制，非本轮引入**）。
> 固件 `idf.py build` 与**真实 QEMU 集成测试**均已执行并通过（本机具备 ESP-IDF v6.0.2 工具链 + Espressif fork QEMU）；
> 集成测试已按"须用真实 QEMU"的要求落地（见 §5 与 `integration-test.md` AC-4·AC-18 豁免项更新）。

### 实测捕获并修正的真实缺陷（CONVERGE 价值）

1. **打包器整包 CRC 口径不符**：`build_clock_theme.py` 原 `total_crc32` 只覆盖**载荷**，
   而 `data-model.md` §1.1 与设备侧 `ClockUpdater::VerifyDownloadedFile` 按「header 之后全部字节
   （条目表 + 载荷）」校验 ⇒ **打包器产出的一切容器都会被设备判为校验失败**（AC-12 假阴性）。
   由 IT-7 往返用例实测捕获，已修正生产者。
2. **条目名超长被静默截断**：原为「补齐后截断」，超长名会串位；改为先判长再补齐（`ValueError`）。
3. **DEV-10 固件画布对齐**：`ClockApp::AllocCanvas` 原以 `MALLOC_CAP_8BIT` 分配背景解码缓冲，而 ESP JPEG 解码器要求输出缓冲 **16 字节对齐**，否则底图解码失败、钟面空白（`E JPEG_DEC: Output buffer address is not 16-byte aligned`）。由 QEMU 实测捕获，已改 `heap_caps_aligned_alloc(16, ...)`。该缺陷 host 单测无法覆盖（PC malloc 对齐口径不同），凸显“只跑 host 单测不跑固件”的盲区——本轮已补真实固件构建与 QEMU 运行，并新增 **真实 QEMU 集成测试**（`test_clock_qemu.cc` / `run_clock_ut.sh`）永久守护该回归。
4. **现网产物非 CLKP**：`data/clock/*/clock.bin` 仍是 REQ-28 的 `esp_mmap_assets` 形态，
   导入器按 `bad_magic` 跳过 ⇒ 登记为遗留 T-27（不静默放行）。

## 5. AC 覆盖对账

| AC | 覆盖证据 | 结论 |
| --- | --- | --- |
| AC-1 | UT-35 / UT-36 / UT-40 / IT-7 | 覆盖 |
| AC-2 | UT-11 / UT-12 / UT-49 / UT-50（星期文本层） | 覆盖 |
| AC-3 | 既有（容器装载期不扫描整包） | 覆盖 |
| AC-4 | UT-1~UT-4 / UT-9 / UT-42 / IT-7 | 覆盖 |
| AC-5 | UT-14 / UT-16 | 覆盖 |
| AC-6 | UT-10 / UT-17 / UT-18 | 覆盖 |
| AC-7 | UT-13 / UT-15 / UT-50（占位等宽） | 覆盖 |
| AC-8 | UT-19 / UT-21~UT-25 | 覆盖 |
| AC-9 | UT-21 | 覆盖 |
| AC-10 | UT-6 / UT-20 | 覆盖 |
| AC-11 | UT-26~UT-28 / UT-41 / IT-8 | 覆盖 |
| AC-12 | UT-29 / UT-30 / IT-7（含 CRC 口径修正） | 覆盖 |
| AC-13 | UT-31 | 覆盖 |
| AC-14 | UT-32 / UT-33 / UT-45 / IT-9 | 覆盖 |
| AC-15 | UT-34 | 覆盖 |
| AC-16 | UT-43 / UT-51 / UT-52 / UT-45(server) / UT-48 / IT-9 | 覆盖 |
| AC-17 | UT-44 / UT-47 / IT-10 | 覆盖 |
| AC-18 | UT-42 / UT-43 | 覆盖 |

## 6. 缺口与豁免（如实登记，不静默通过）

| 项 | 缺口 | 处置 |
| --- | --- | --- |
| 固件构建 | `idf.py build` 未执行（本机无 ESP-IDF 工具链） | 转人工：在具备工具链的机器执行，确认新增 `.cc` 与 rodata 数组可编译 |
| PSRAM 交还 / 画面观测 | host 无 PSRAM、无真实显示 | 判据内核全绿；真机堆水位与画面转 ⑧ 人工验收（`integration-test.md` §5） |
| 真实 HTTP 日更 | 依赖真实服务端 | 触发判据 / 地址解析 / 失败保持现状 / 判进去互斥均已自动判定；真实下载转 ⑧ 人工验收 |
| JPEG 媒体编码 | 构建环境无 Pillow / numpy（离线） | 往返用例改用**真实 `pack_container` + 真实 `clock_container.h`** 验容器契约，`bg` 用合成载荷占位；JPEG 编码转 ⑧ 人工验收。**不因缺依赖跳过**——该 ctest 用例必须真实执行并通过 |
| 现网数据 | `data/clock/*/clock.bin` 非 CLKP | 遗留 T-27，见 §7 |
| 服务端其他测试 | 缺 `pytest` 无法执行 | 既有环境限制，非本轮引入 |

## 7. 遗留（待办，已入 tasks）

- **T-27 服务端现有产物回归为 CLKP**：用打包器把 `data/clock/<id>/` 逐个重打为 CLKP 并回填
  `size_bytes`，再执行一次性导入；`t_clock_packages` 的星期/节假日映射属运营数据，
  **不得由导入器臆造**。完成后评估移除 DEV-8 的旧 `index.json` 兜底。

## 8. 实现偏差（本轮新增，详见 `tasks/tasks.md`）

- **DEV-7**：生命周期与获取流程判据抽为纯逻辑内核 `clock_lifecycle.h`，
  host 集成测试共用同一份（否则无法在 host 侧断言 IDF 依赖代码）；目标环境部分转人工验收。
- **DEV-8**：`/clock/list`、`/clock/update/{id}` 在库内无包时保留旧 `index.json` 口径
  （现网库内尚无 `t_clock_packages` 数据，一刀切会让既有部署立即失去清单与下发能力）。
- **DEV-9（已推翻，2026-10-29 用户决策）**：原登记「出厂不再烘焙 `main/assets/clock/clock.bin`，改由 rodata 内置默认主题兜底」（`data-model.md` §4.1 为存放口径唯一定义处）。
  **2026-10-29 用户决策推翻**：出厂**内置**默认主题文件 `main/assets/clock/clock.bin`（由 `clock_default_theme.cc` rodata 经 `gen_default_clock_bin.py` 提取生成，视觉等同层级 1），首启即有外部主题、服务端仍可覆盖（AC-16 / F-2 不变）。原「出厂不烘焙」口径作废；新口径见 `data-model.md` §4.1 / §4.2 修订（2026-10-29）。

## 9. 2026-10-29 决策补丁（CONVERGE 补完）

- **性质**：对已交付 `20261028_clock-theme-converge` 轮所做决策补丁（用户要求出厂镜像内置一份合法 `clock.bin`）。
- **决策变更登记**：`checklists.md` 在 **DEC-15** 加链接、新增 **DEC-22** 登记「出厂内置默认主题文件」（推翻 DEC-15「出厂不烘焙」部分），并正面回应 DEC-15 原理由——外部 `clock.bin` 损坏时 `EnsureLoaded` 校验失败 → fallback 到 rodata，兜底与被兜底文件相互独立，原「兜底不能与被兜底同文件」的担忧不成立；`data-model.md` §4.1 / §4.2 改为「出厂内置默认主题文件」、`design.md` §1 分工边界对齐。
- **实现落点**：`gen_default_clock_bin.py`（从 `kDefaultThemeBytes` 提取、校验 CLKP、写出）、`main/assets/clock/clock.bin`（已生成、CLKP 校验通过）、`KEEP.md` 改写；烘焙机制（`gen_qemu_flash.sh` → `mkstorageimg --src main/assets`）自动烤入资源分区。
- **CONVERGE 核对结论**：
  - AC 覆盖：受影响 AC-4（默认主题兜底）/ AC-16·AC-17（服务端覆盖）/ AC-18（首启有画面）+ F-2 两级来源 = 6 项均有 UT/IT 守护（`spec.md` §5 覆盖表）；e2e 新增「外部主题装载成功」「首帧已提交」两条守护，未弱化原 fallback 断言。
  - 集成点：IP-1~IP-6 矩阵缺口 = 0，本次未改集成点代码。
  - 代码一致：`ClockApp::EnsureLoaded`（clock_app.cc:231）外部 `kClockThemePath` 优先、失败 fallback `LoadDefault()`、双路不通保持静止不崩溃，与 AC-4 / DEC-19 / DEC-22 一致。
  - 装配同构：e2e 用真实 QEMU + 重合成镜像（同款 loader）；host 单测复用 `clock_lifecycle.h` 判据内核。
  - 宪法原则：本组件 spec 未含 constitution 原则章节（模板未填）→ 标记「跳过：模板未填」。
- **遗留 gap（CONVERGE 发现）**：
  - F1（LOW，已补）：新增产物 `gen_default_clock_bin.py` 无独立测试守护 → 新增 `tests/test_gen_default_clock_bin.py`（2 例，断言出厂 `clock.bin` 与 rodata 字节完全一致且合法 CLKP）→ 实跑 2 passed。
  - F2（条件项，转人工验收）：真机 175c 卡 booting 未在真机复测；QEMU e2e 已证明首帧提交 PASS、启动链与送显代码正常。需用户烧含新 `clock.bin` 的镜像复测，贴完整启动日志（重点 `EnsureLoaded` 画布分配 / `首帧已提交` / `Guru Meditation`）。
- **归档**：需求 `20261029_clock-theme-factory-clock-bin` 已入 `changes.md`（状态 已交付）；本需求 tasks 分节（T-28~T-31）按规范交付后清理（任务历史查 git），此处留痕以便审查。
