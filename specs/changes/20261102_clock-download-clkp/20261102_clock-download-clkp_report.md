# SPEC 完成报告：20261102_clock-download-clkp 时钟下载路由返回 CLKP 容器（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

## 第 1 轮 · 2026-11-02（修改既有契约 · 缺陷驱动的契约纠正，契约即时冻结）

- **触发形态**：用户以真机/QEMU 运行日志提出（无前置需求草稿）→ 走 **设计先行回流**路径（constitution Part I「用户纠偏回流」+ I-4.1）：先做根因诊断与证据链核对，经用户两项拍板定范围，再改设计份契约 → tasks → implement → 测试实跑。设备侧（`xiaozhi-esp32-embedded2`）**代码与 F/AC 正文零改动**。

- **落盘清单**：
  - `specs/changes/changes.md`：追加本需求行（状态=已交付，含机器核验证据与既有失配项如实登记）。
  - `specs/changes/20261102_clock-download-clkp/requirement.md`：新建（用户日志原文 + 用户拍板口径 + 缺陷事实 1~7 + 需求要点 1~7 + 验收口径 + 范围外）。
  - `specs/changes/20261102_clock-download-clkp/20261102_clock-download-clkp_report.md`：本文件（SPEC 完成报告 + AC 覆盖表）。
  - `specs/specs/clock-theme/specify/data-model.md`（**修改**）：§5.5 路由表拆出 `download/{clock_id}` 与 `download/{clock_id}/{filename}` 两行、标明后者仅供展示资源与老固件消费；**新增 §5.5.1**「`download/{clock_id}`（无 `filename`）的容器定位判据」（定位顺序 3 条 / 响应体判据 / 失败语义不回退 / 下发侧一致性）。
  - `specs/specs/clock-theme/specify/xiaozhi-server-api.md`（**修改**）：§1.3 路由条目按 §5.5/§5.5.1 改写，删除「返回 `manifest.json`（设备端解析 bundle 映射）」这句老固件时代口径，改为「无 `filename`=容器字节 / 有 `filename`=包目录内文件」，并声明 `ClockItem.url` 与 `download_url` 都指无 `filename` 形态（不双写字段，回链 §5.5 为唯一真源）。
  - `specs/specs/clock-theme/specify/integration-test.md`（**修改**）：IP-5 链路延伸为「库表 → 文件 → **HTTP 响应**」；真实依赖补「真实 `handle_download` / `handle_update` 代码路径」；**新增 IT-12**（六组断言）；「为什么单元测试抓不到」补写 IT-11 的盲区正落在「地址 → 响应」那一跳。
  - `specs/specs/clock-theme/specify/quickstart.md`（**修改**）：§5 端到端步骤把「该包地址」改为显式容器地址 + 下发前 curl 自检口径；故障注入新增「地址返回的不是容器（误指 `manifest.json` / HTML 错误页）」一条。
  - `specs/specs/clock-theme/specify/spec.md`（**修改**）：末尾追加「20261102_clock-download-clkp 契约纠正」变更记录节（原始需求回链 / 方向=设计份修正 / 根因归位 / 变更项 ①~④ / **假绿归因**）。F/AC 正文零改动。
  - `specs/specs/clock-theme/specify/checklists.md`（**修改**）：追加本需求分节，CHK（缺陷归属）与 DEC-23~25 均已由用户拍板闭环（留痕一行，过程查 git）。
  - `specs/specs/clock-theme/tasks/tasks.md`（**修改**）：新增 `## 20261102_clock-download-clkp` 分节，T-28（测试先行，六组断言 + 旧实现下的预期 FAIL 分布）/ T-29（`handle_download` 服务容器）/ T-30（URL 单一构造点）三任务，各带六要素与验证命令；依赖顺序 T-28 → T-29 → T-30。
  - 影响聚合根 **1**（`clock-theme`）；涉及子工程 **1**（`xiaozhi-esp32-server`，实现 + 测试）；`xiaozhi-esp32-embedded2` 仅为本缺陷暴露侧，本轮不改。目标分支：未建独立分支（工作区当前分支直改，用户未要求建分支）。

- **执行摘要**：
  - 诊断证据链（落 `requirement.md` 缺陷事实）：566 字节 = `data/clock/default/manifest.json`（`index.json` 里 `monday → path: "default"`）；应下发的 `data/clock/default/clock.bin` = 52512 字节，与库表 `t_clock_themes`（`monday`）的 `bin_path`/`size_bytes` 一致；设备侧 `VerifyDownloadedFile → ParseHeader` 要求 magic=`CLKP`，JSON 必失败；已实测 7 个 `data/clock/*/clock.bin` 全为合法 CLKP。
  - AI 自查自改 1 轮（契约文本与实现/测试三者口径对账：`data-model.md` §5.5.1 四条判据 ↔ `handle_download` 实现分支 ↔ IT-12 六组断言，逐条可回指）。
  - CHK 1 条 / DEC 3 条（DEC-23 全量修、DEC-24 设备侧暂不加、DEC-25 保留老固件显式通路）：**全部由用户拍板采纳**，口径已回写设计份，NEEDS CLARIFICATION 清零。
  - 基础设施选型：不涉及（回退链复用既有 `_resolve_clock_dir` / `_resolve_package_theme` / `index.json` 文件口径，无第三方候选场景，未触发 I-8.2）。
  - 宪法/红线符合性：无 schema 变更、不动迁移链；不改跨子工程契约（`mobile-api.md` 无需改——`ClockItem.url` 字段形态不变，仅指向内容变化）；缺陷驱动补测为硬门禁（AGENTS.md「缺陷驱动补测」），已落地能精确复现本缺陷的用例。
  - **回写触及清单**：`data-model.md` §5.5 路由表 2 行 + 新增 §5.5.1；`xiaozhi-server-api.md` §1.3 路由条目 1 条；`integration-test.md` IP-5（链路/真实依赖/抓不到归因）+ 新增 IT-12；`quickstart.md` §5 步骤 2 + 故障注入 1 条；`spec.md` 变更记录 1 节（F/AC 无改动）；`tasks.md` T-28/T-29/T-30。
  - **实现暴露 SPEC 问题的同步反思（I-4.4.1）**：本缺陷到真机才暴露的根因是**测试设计规范缺判据**——IT 可停在「解析出的地址所指向的磁盘文件合法」，而「地址 → 提供方实际响应」那一跳无人核验。已实时回补规范源包 `speckit/skills/specify/SKILL.md`：① 反模式列表新增一条红线（同一路径按可选段/参数命中不同分支返不同文件；须调用真实提供方入口核验字节口径、须含「缺失不回退返他文件」负例、清单类接口须把自身给出的每项地址回喂提供方验一次；附本轮真实先例）；② 完成前自检清单的 `integration-test.md` 硬卡点项补同一判据。治理类文本按 I-8.1 豁免直接落地、不建 spec。

- **AC 覆盖表**（本需求触发 AC 全集；条目正文零改动，覆盖变化在「上游是否给对内容」）：

| AC | 本需求触发的判据（真源） | 承载任务/测试 | 冻结态 |
| --- | --- | --- | --- |
| AC-11 下发后不重启呈现新主题 | `data-model.md` §5.5.1 判据 1/2/4（容器定位 + 响应体字节 + 下发侧一致性）+ `xiaozhi-server-api.md` §1.3 | T-29 / T-30；IT-12 ①②③⑥ | 已冻结 |
| AC-12 校验不符保持当前主题 | §5.5.1 判据 3（失败语义：404 且**不回退**返 manifest，避免"设备只报校验失败、运维无处查因"）+ `quickstart.md` §5 新增故障注入 | T-29；IT-12 ④⑤ | 已冻结 |
| AC-16 零点日更取回即覆盖 | §5.5.1 判据 4（`handle_today` 的 `url` 走同一构造点）| T-30；IT-12 ⑥（`/list` 与下发 URL 直喂 `handle_download`） | 已冻结 |
| AC-17 日更失败保持呈现 | 本轮不改判定与设备行为，仅使其失败可归因（404 明确「容器缺失」而非 200+错内容）| 回归由既有 IT-11 / UT 承载 | 已冻结（正文零改动） |

  `integration-test.md` 集成点矩阵缺口数：**0**（IP-5 新增 IT-12 已接住「地址 → 响应」断言；运行级真机下发落 ⑥ 用户验收，非矩阵缺口）。

- **实现与验证证据**：
  - `pytest tests/test_clock_package_resolve.py -v` → **21 passed**（原 15 + IT-12 六组）。
  - 缺陷复现力（T-28 先落测试时的实测）：旧实现下 ①②③④⑥ **5 FAIL**（断言首帧即 `b'{"id' != b'CLKP'`，精确复现"拿到 JSON"）、⑤ **1 PASS**（老固件显式取 manifest 通路不丢）。
  - 全量回归 `pytest tests -q` → **249 passed / 2 failed**；2 例失败为 `tests/test_db_migration.py`，属**本需求外的既有失配**（迁移链已含 `20261028143000` 而用例基线仍断言 `{20260908200824}`；另一例为 `t_devices.current_clock_package_id` 列重复），本轮未触碰迁移链与 `models.py`，如实登记、另行处置，不判假绿、不放宽断言。
  - 跨子工程一致性：设备侧不动（`main/clock/` 无 manifest 解析链路，DEC-16/§5.7 口径成立），移动端 `url` 字段形态不变。

- **下一步就绪**：契约（§5.5.1 + `-api.md` §1.3 + IT-12）已冻结、机器判定已实跑全绿、I-4.4.1 规范回补同批完成 → 本需求停在 **⑤ 人工代码审核 / ⑥ 用户验收**卡点：⑥ 需真机/QEMU 复跑一次下发，期望日志出现「主题更新完成并已生效」而非「整包校验失败」（服务端侧可在下发前 `curl` 该地址自检前 4 字节 = `CLKP`）。

## 第 1 轮 · ④ CONVERGE 完工核验（同轮追加，2026-11-02）

- **AC 全覆盖**：AC-11 / AC-12 / AC-16 / AC-17 均有带编号的测试承载（`test_it12a`~`test_it12f` 对应 IT-12 ①~⑥），无未覆盖 AC；条目正文零改动，故无新增 AC。
- **集成点全覆盖**：`integration-test.md` IP-5 矩阵行的 IT 列表已含 IT-12，且「测试类」已回填为 `tests/test_clock_package_resolve.py::TestDownloadRouteServesContainer`（状态：已写、实跑通过）；集成点矩阵缺口 **0**。
- **任务证据**：`tasks/tasks.md` 本需求分节 T-28/T-29/T-30 全部置 `[x]` 并逐条附「完工证据（2026-11-02）」（含 T-28 的旧实现 5 FAIL/1 PASS 复现证据）。
- **设计/规格一致性**：`data-model.md` §5.5.1 四条判据 ↔ `clock_handler.py` 实现分支 ↔ IT-12 六组断言逐条可回指；`spec.md` 变更记录、`xiaozhi-server-api.md` §1.3、`quickstart.md` §5、`checklists.md` 分节、`changes.md` 台账行与本报告自洽（`[← 20261102_clock-download-clkp]` 回链已落到 §5.5 路由表两行）。
- **真实数据旁证（只读核验，未重启用户服务）**：以生产目录 + 生产库直接调新代码 `_resolve_container_path`：`monday → data/clock/default/clock.bin`（magic `CLKP`、52512 字节 = 库表 `size_bytes`，正是日志里该拿而未拿到的那个文件）、`wednesday → data/clock/wednesday/clock.bin`（`CLKP`、43788）；传不存在包 id 时给 WARNING 并返 None（→ 404，不回退）。
- **仍开放项（不属本轮缺口，逐条如实登记）**：
  1. **用户正在运行的 server 进程仍是旧代码**：实测 `GET http://192.168.1.3:8003/xiaozhi/clock/download/monday` 仍返 `200 / 566 字节 / {. "id": "monda…`（manifest）。修复要生效需**重启服务端**（属用户运行环境动作，AI 不代做）；重启后自检期望：同一条 curl 的前 4 字节 = `CLKP`、长度 = 52512。
  2. ⑤ 人工代码审核（`review/review.md` 留档）与 ⑥ 真机下发验收尚未执行——按宪法，**这两道是人工卡点，AI 不下“通过”结论**；因此 `changes.md` 的状态记为「已交付（机器侧收口；⑤/⑥ 待人工）」而非全量已交付。
  3. **另一处 URL 构造点（已核验、不属本需求）**：`core/utils/clock_package.py::download_url(base_origin, theme_id)` 与 T-30 的 `_theme_container_url(base_url, id)` 语义等价（后者 base_url 已含 `/xiaozhi/clock/download` 前缀），且前者已指容器、无 `/manifest.json` 拼接 → **无缺陷**；仅构成“单一真源”层面的重复，当前由其自有用例（`test_bound_device_gets_real_container`）覆盖。不顺手重构（越范围改动，T-30 文件范围只写 `clock_handler.py`），待后续需求将两处收口到一处。
  4. 全量回归中 `tests/test_db_migration.py` 2 例失败为**本需求外的既有失配**（迁移链已含 `20261028143000` 而用例基线仍只认 `20260908200824`；另一例 `t_devices.current_clock_package_id` 列重复），本轮未触迁移链与 `models.py`，需单独开一条需求处置（不属 unrequested 合理缺口，已登记）。
- **交付闸门结论**：机器可判定项（AC 全覆盖 / 集成点全覆盖 / IT 已落地且实跑通过 / 任务证据齐 / 文档自洽 / 规范回补同批）**全部成立**；人工项（⑤ 终审、⑥ 真机验收）**待用户执行**，本需求不得由 AI 自行判为已验收。
