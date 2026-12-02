# 完成报告：20261101_dh-psram-budget 数字人主题运行时 PSRAM 预算

> 逐轮追加不覆盖。需求原文见同目录 `requirement.md`；组件现状见
> `specs/specs/digital-human/specify/`（spec.md F-14 / AC-83~83、design.md §8）。

## 第 1 轮 · 2026-11-01（implement + 验证）

- **落盘清单**：
  - `specs/changes/20261101_dh-psram-budget/requirement.md`（REQ-1~5）
  - `specs/changes/20261101_dh-psram-budget/20261101_dh-psram-budget_report.md`（本文件）
  - `specs/changes/changes.md`（索引行）
  - `specs/specs/digital-human/specify/spec.md`（F-14 + AC-83/82/83 + 20261101 状态段）
  - `specs/specs/digital-human/specify/design.md`（§2 性能目标口径修正 + §7 增量节 + 已知限制 #8）
  - `specs/specs/digital-human/tasks/tasks.md`（T26-1~T26-5）
  - `specs/specs/digital-human/review/review.md`（本轮分节）
  - `specs/specs/specs.md`（digital-human 组件索引修订记录）

- **代码落点**（子工程 `xiaozhi-esp32-embedded2`）：
  - `main/digital_human/rig/rig_types.h`：`RigImageDef.rgba` → `px`（RGB565+A8 紧凑 3B/px），
    注释写明「存储序为 b5 高位、送显序为 r 高位」；`RigTheme.json` 注释改为「仅解析窗口内有效」。
  - `main/digital_human/rig/rig_pack.c`：
    ① `inflate_to_rgba8888()` → `inflate_to_rgb565a8()`：**解压即常驻**（3B/px），去掉
    「解压→再展开 888」的全量转换循环（同时省一次全量遍历与一份 4B/px 缓冲）；
    ② 像素装载循环改分配 `px*3`，错误信息字节数同步；
    ③ 新增 `json_release()`（与 `json_parse_with_rig_hooks` 对称的 hooks 切换），
    在 `parse_commands()` 之后（即结构已出、像素未展开）释放 cJSON 树并置 `t->json = NULL`；
    ④ 加载注释与格式判定注释同步更新。
  - `main/digital_human/rig/rig_render.c`：`SrcImg.rgba` → `px`；新增 `sample_px()`
    （按存储序解 565+A8 → 888 分量，公式与旧展开一致）；两处采样点改用它。
  - `main/digital_human/theme_loader.c/.h`：注释订正（不再有「整包常驻 / 零拷贝 / 接管模式」）。
  - 测试：`test/digital_human/test_rig_pack_v3.cc`（紧凑 3B/px 逐字节 + 解码等价）、
    `test_rig_pack_streamed.cc`（整包==流式比较改 3B/px；分配峰值基准改 `px*3`）、
    `test_rig_render.cc`（底图比对改按送显序重组 565）；
    新增 `test/digital_human/test_dh_psram_budget.cc`（预算回归锁）。

- **验证证据**：
  - host 主闸：**ctest 28/28 PASS**（新增 `test_dh_psram_budget` 1 例，既有 27 例无回归；
    其中 `test_rig_render_incremental_preview` 与 `test_digital_human_render_consistency`
    仍与预览 golden 一致 ⇒ 渲染输出像素未变，REQ-2 成立）。
  - 预算回归锁实测（真实出厂包，流式路径 = 真机路径）：
    素材 106 个、像素常驻 **3,832,944B（3.66MiB）**、最大单素材 388,800B；
    加载累计申请 **5,816,683B（5.55MiB）**、单次峰值 **388,800B**（= 最大单素材，无整包级请求）。
    改前对照：像素 4.87MiB（+33%）、JSON 树 0.6MiB 常驻。
  - 构建：`idf.py build`（默认板 waveshare_amoled_175c）**PASS**，`embedded2.bin` 0x1fe010B，
    app 分区余量 49%。
  - 目标端复核：**未执行**（本环境无真机，烧录/复跑需用户侧）——不伪造 PASS。

- **偏差与遗留**：
  - 本轮只改**运行时占用**，不动包格式与画质；若真机复跑后仍余量不足（例如并发了更大的
    时钟皮肤或字体），下一步方向为素材分辨率瘦身（pack 侧），单独立项。
  - 「系统基线 ≈2.9MiB」为日志反推值，非精确测量；如需精确值可在真机打印分段占用。

- **VERIFY 判定**：host 与构建侧 **PASS**；真机运行级 **SKIPPED（环境不可达）**——
  目标端「接管不再降级、PSRAM 余量日志」需用户烧录后复核。
