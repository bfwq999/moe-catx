# specify 完成报告：20261030_dh-multi-theme 数字人多主题与移动端切换（digital-human 组件）
> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta。

## 第 1 轮 · 2026-10-30（SPEC：需求 + 设计，含 AI 代拍板）
- 落盘清单：`changes.md` 本需求行；`changes/20261030_dh-multi-theme/requirement.md`；`../../specs/specs/digital-human/specify/spec.md`（新增 F-13 + AC-75~79）；`../../specs/specs/digital-human/specify/data-model.md §5`（主题仓库索引/封面/当前主题口径）；`../../specs/specs/digital-human/specify/xiaozhi-esp32-server-api.md §1.6~§1.8 + §2.2 + §4`；`../../specs/specs/digital-human/specify/xiaozhi-esp32-scripts-api.md §1.1/§1.6~§1.8`；**新建** `../../specs/specs/digital-human/specify/xiaozhi-esp32-mobile-ui.md`；`../../specs/specs/digital-human/specify/integration-test.md`（IP-9 / IT-9）；`../../specs/specs/digital-human/specify/design.md §6`（+ 已知限制 #7）；`../../specs/specs/digital-human/specify/quickstart.md §11`；`../../specs/specs/digital-human/tasks/tasks.md`（T24 分节）
- 执行摘要：用户授权「自行设计、不经人工卡点」，故本轮 CHK 不立、DEC-24~27 由 AI 代拍板并留痕于 `checklists.md` 已闭环分节（索引化登记而非子目录、程序化生成第二主题、出厂主题连带换代、移动端复用既有风格页区块）
- 下一步就绪：设计出口闭环 → tasks 就位 → 进 implement

## 第 2 轮 · 2026-10-30（IMPLEMENT：T24-1~T24-10）
- **代码落点**：
  - scripts（T24-4/T24-5/新增封面工具）：`make_human_assets/tools/gen_robot_theme_src.py`（零第三方依赖生成 robot 主题源：13 部件 / 6 参数 / 6 表情 + `covers/robot.png`）；`make_human_assets/tools/make_theme_cover.py`（从主题源合成封面，产出 360×360、83 部件）；`make_human_assets.py` 增 `--deploy-server-data / --server-file / --cover / --title` 与 `_register_theme()`（原子 `.tmp` + `os.replace`，只动本主题条目）
  - server（T24-1~T24-3/T24-7）：`core/api/xiaozhi_handler.py` 重写为主题仓库 handler（索引解析 + `handle_list` + `handle_asset` + `handle_update` + 既有 `handle_download` 语义不变）；`core/http_server.py` 注册 `/list`、`/asset/{theme_id}/{rel_path}`、`/update/{theme_id}` 三条路由及其 OPTIONS，并把 WebSocket 服务器注入 handler；新增 `tests/test_xiaozhi_theme_repository.py`（15 用例）
  - mobile（T24-8/T24-9）：`src/services/api.ts` 增 `XiaozhiThemeItem` 等类型与 `listXiaozhiThemes` / `pushXiaozhiTheme`；`src/screens/NekoStyleScreen.tsx` 增「数字人主题」区块（列表 + 选中 + 结果 banner + 切换按钮，与表情包区块状态互不干扰）；新增 `__tests__/xiaozhi_theme.test.tsx`（6 用例）
  - 部署（T24-6）：`xiaozhi-esp32-server/data/xiaozhi/{index.json, robot.bin 12,320B, emote.bin 1,211,120B, covers/{robot,paopao}.png}`
- **验证证据**：
  - scripts：`python3 pack_rig.py --theme robot` + `--verify` **PASS（12,320B）**；两条部署命令退出码 0
  - server：`pytest tests/test_xiaozhi_theme_repository.py -q` **15/15 PASS**；全量 212 passed（3 个失败经 `git stash` 对比确认为**既有**失败）
  - 真实服务端端到端：list → 2 项；asset 200/6401B；download 200/12320B 且与仓库文件 `cmp` 一致；无登录态 401；穿越 404
  - mobile：`npx jest` **4 suites / 20 tests PASS**；`npx tsc --noEmit` 零错；`npm run lint` 23 errors（== 基线，零新增）
- **执行摘要**：无需求偏差；实现期无返工轮次（仅两处测试写法修正：替身须注入已实例化的设备服务属性、FileResponse 取 `_path` 而非 `path`）

## 第 3 轮 · 2026-10-30（CONVERGE：完工检查与交付归档）
- **AC 覆盖表**（起点 = 本表，逐条对照代码与测试判定）：

| AC | 设计条目 | 落点/派生的测试 | 判定 |
| --- | --- | --- | --- |
| AC-75 清单只认索引登记项 | F-13 | `tests/test_xiaozhi_theme_repository.py::test_list_only_registered_themes_AC75`、`..._missing_or_corrupt_index_AC75`、`..._skips_registered_theme_without_file_AC75` | PASS（替身仓库 3 用例 + 真实仓库 ≥2 项） |
| AC-76 封面与读取受限 | F-13 | `...::test_asset_serves_registered_cover_AC76`、`..._unregistered_theme_and_missing_rel_AC76`、`..._rejects_path_traversal_AC76` | PASS（字节一致 + 404/403/400 + 真实起服务复核） |
| AC-77 切换语义齐全 | F-13 | `...::test_update_requires_login_AC77`、`..._unknown_theme_AC77`、`..._sends_once_with_registered_download_url_AC77`、`..._failure_branches_do_not_send_AC77`（3 参数） | PASS（成功下发一次且 URL 与清单同源；四失败分支无下发） |
| AC-78 第二主题可打包/部署/下载 | F-13 | `...::test_real_repository_has_two_themes_and_download_bytes_AC78` + scripts `pack_rig --verify` | PASS（12,320B 反向校验 PASS；下载字节 `cmp` 一致） |
| AC-79 移动端可见并可切换 | F-13 | `__tests__/xiaozhi_theme.test.tsx`（6 用例：两个主题名渲染、封面 URL、选中切换 + 切换请求、失败文案）+ `tsc` + `lint` | PASS（jest 6/6、全量 20/20、类型零错、lint 零新增 error） |

- **五件套与实现一致性**：`spec.md` F-13/AC 已回写 PASS 状态与轮次；`data-model.md §5`、`server-api.md §1.6~§1.8/§2.2/§4`、`scripts-api.md §1.1/§1.6~§1.8`、`mobile-ui.md`、`integration-test.md` IP-9/IT-9、`design.md §6`、`quickstart.md §11` 与代码一致；`checklists.md` 本需求分节已闭环删除
- **tasks 收口**：T24-1~T24-10 全部 `[x]`（证据见各任务条目下方「验证」行）
- **缺口分类（全部 LOW / 条件项）**：
  - SKIPPED（环境，非功能）：设备侧下载→校验→翻槽→热替换未在真实设备上闭环（无在线设备），已记 `design.md` 已知限制 #7 与 IT-9 小节，不伪造 PASS
  - 既有失败（与本次无关，证据：暂藏本改动后复跑仍失败）：`test_clock_containers.py::test_registered_theme_bg_containers_are_valid`、`test_db_migration.py` 两条
  - 未做（范围外）：「设备当前主题」持久化（需新增设备列 + Flyway 迁移），已在 spec 显式记录切入点
- **归档**：`changes.md` 本需求置 **已交付（VERIFY PASS + 条件项：设备侧实机切换待有设备环境补跑）**
- **反馈沉淀（复盘用）**：① 本次发现「服务端 data/xiaozhi 里的出厂主题包仍是旧 XZRG v2」——工具链已换代而运行数据未同步，属**缺少部署校验环节**；建议后续给 `make_human_assets.py` 加一条「部署产物 vs 当前版本号」的一致性检查，避免同类漂移再发生；② mobile 测试写「页面首个请求是 X」容易被同页并发请求打断，断言应写成「调用序列包含该请求」（本次已按此修正）。
