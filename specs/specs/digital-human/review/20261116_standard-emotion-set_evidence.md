# 20261116_standard-emotion-set 交付证据快照（阶段 C 归档留证）

> 需求：标准表情清单与主题表情映射（F-17 / AC-105~113）。本快照在清 tasks 分节与删 `loop-state.json` 前落盘（implement skill 阶段 C「删前证据快照落 review/」）；任务历史查 git（分支 `xiaozhi-esp32-digital-human`）。

## 1. 任务 → AC → 证据（T38-1~T38-15 全部 [x]）

| 任务 | 交付 | 回链 AC | 机器证据 |
| --- | --- | --- | --- |
| T38-1 | 跨仓真源 `make_human_assets/data/standard_emotions.json`（6 档+23 兜底）+ pack_rig 卡校验 | AC-105/106 | scripts `test_pack_cards` 8/8（红→绿） |
| T38-2 | index.json 部署登记 cards[] 原样 | AC-112 | `test_deploy_cards_registration` 4/4（tmp 夹具） |
| T38-3 | paopao 20 卡 / robot 6 卡落盘 + 重打包双端部署（出厂槽/server bin/index）+ 夹具漂移顺带修复 | AC-105/112 | npm validate 2/2、`pack_rig --verify` 5/5、check_expr_previews 26/26、host 33/33（含 verbatim 夹具修复）；covers/previews 逐字节不变=渲染零变化 |
| T38-4 | server `expression_catalog`（真源直读/符号兜底/卡解析/清单渲染） | AC-106/107/108/109 | `test_expression_catalog` 12/12（红→绿） |
| T38-5 | 模板 `{{expression_list}}` 占位符 + prompt_manager 动态渲染（缓存键含 theme_id） | AC-107 | `test_agent_prompt_render` 14/14；模板 diff 单 hunk |
| T38-6 | textUtils 下发按卡解析 + `EMOJI_MAP` 删除 | AC-108/113 | `test_send_emote` 11 + `test_emote_per_sentence` 16 |
| T38-7 | 上行 `xiaozhi_theme_state` 受理 + 当前主题判定（上报为准→t_user_theme 回退）+ connection 渲染接线 | AC-107/108/110 | `test_xiaozhi_theme_state` 9/9；触碰面回归 36 passed |
| T38-8 | 退役口径契约测试改写扩面 + EMOJI_List 死变量清理 | AC-113/106/107 | 改写前红集 13+1 基线留痕；改写面 40 passed + 触碰面 50 passed |
| T38-9 | rig cards 解析/装载校验/`rig_theme_find_card` 别名原语 | AC-105/111 前置 | host 34/34（新 `test_rig_theme_cards` 5 用例）；分配/释放计数平衡零泄漏；idf build 0 |
| T38-10 | `dh_expr_resolver` 纯逻辑 + REPL 按主题动态解析（MISS 不兜底） | AC-111 | host 35/35（`test_dh_expr_resolver` 6 用例）；L2 REPL 冒烟 `sad -> WRONGED` |
| T38-11 | PushServerEmotion 直连直播 + `server_emotion_map.h` 删除 | AC-110 | host 35/35（retired 3 + downlink 3 用例）；main/ 退役标识符零命中；idf build 0 |
| T38-12 | 设备 WS 上行 `xiaozhi_theme_state`（装载/热替换/hello 三时机） | AC-107/110 | host 36/36（`test_theme_state_report` 5 用例）；idf build 0 |
| T38-13 | IT-17 `StandardEmotionContractIT`（7 方法）/ IT-18 `ThemeExpressionListPromptIT`（4 方法）落地回填 | IP-17/IP-18 | 11/11 passed；变异探针判红自检过；integration-test.md 回填 PASS + TC-CHA-03 done |
| T38-14 | 全量回归 + 静态扫描 + 双板构建 + AC 对账 | 交付闸门输入 | 见 §3 |
| T38-15 | 回归差异失败修复（fork 2 用例按冻结契约挂真实卡夹具 + AC-87 守卫指纹门） | 阶段 C 缺口回链 | fork 3/3 绿、ac87 skip；生产码零改动 |

## 2. AC 覆盖对账（带 AC 号测试定义，`grep` 可定位）

| AC | 测试定义数 | 主要落点 |
| --- | --- | --- |
| AC-105 | 20 | test_pack_cards.py、test_rig_theme_cards.cc、IT-17 |
| AC-106 | 12 | test_expression_catalog.py、test_standard_emotion_truth.py、IT-17 |
| AC-107 | 35 | test_agent_prompt_render.py、test_xiaozhi_theme_state.py、IT-18、test_theme_state_report.cc |
| AC-108 | 24 | test_send_emote.py、test_emote_per_sentence.py、test_expression_catalog.py、IT-17/18 |
| AC-109 | 3 | test_expression_catalog.py、IT-17 |
| AC-110 | 13 | test_server_emotion_retired.cc、test_digital_human_downlink.cc、run_boot_test.sh、IT-17 |
| AC-111 | 14 | test_dh_expr_resolver.cc、test_rig_theme_cards.cc |
| AC-112 | 7 | test_deploy_cards_registration.py（+T38-3 部署比对） |
| AC-113 | 12 | test_send_emote.py、test_server_emotion_sync.py、test_standard_emotion_truth.py |

六步取证：① 矩阵缺口 0（IP-17/IP-18 回填 PASS）② IT 测试类全部定位（11 方法实跑）③ 断言结构层未弱化（IT-17/18 变异探针判红自检）④ 装配同构（真源/主题卡跨仓直读禁 mock、渲染走生产 build_enhanced_prompt、解析走生产 get_emotion 链）⑤ 单测断言深度抽核（catalog/theme_state/downlink 断到值与结构层）⑥ AC 逐号对账如上表。

## 3. 全量回归证据（T38-14，2026-11-17 实跑）

- host `run_all_host_tests.sh digital_human`：exit 0，36/36 全绿（JUnit `tests="36" failures="0"`）。
- L2 启动链路（QEMU，REPL 5597 合规段）：21 项断言全 PASS（含「服务端情绪直连形象名（AC-110）」与 REPL 冒烟），exit 0；镜像经 `gen_qemu_flash.sh` 重建（含新出厂 bin）。
- 双板构建：`XIAOZHI_BOARD=qemu idf.py build` exit 0、`XIAOZHI_BOARD=moe idf.py build` exit 0。
- scripts pytest：14 passed（`test_pack_cards` 8 + `test_deploy_cards_registration` 4 + clock bin 2）；`test_build_clock_theme`/`test_release` 收集期失败=既有仓缺陷（`build_clock_theme.py` 从未入库 / `release.py` 路径漂移），零交集。
- server pytest（逐文件带超时实跑 84 文件）：本需求触碰面（catalog/theme_state/prompt/send_emote/per_sentence/rhythm_it/name_sync/emotion_sync/truth/role_prompt_it/it/）全绿；11 个非绿文件经 **master 基线逐名对照**（临时 worktree faebb28b）确认全部既有、零交集：ai_settings 1、auth_middleware_it 1、db_migration 1、tts_stream_config 4、tts_stream_it 2（assert6/7 Kokoro/Piper 配置模板漂移）、turn_end_eou_it 1、voiceprint_auto_enroll 11、voiceprint_local_priority 2；music/sleep 真实 e2e IT 为环境依赖 errors；`test_clock_package_import` 因缺 `build_clock_theme.py` 不可收集。**本分支相对 master 新增失败=0**（T38-15 修复前曾有 3 例测试前提过时，已按冻结契约/守卫原义收口）。环境补装（钉定）：edge_tts==7.2.6、openai==2.8.1（T38-5 先例）。
- 静态扫描：embedded2 `main/` 退役标识符零命中；server `core/` 无 `EMOJI_MAP`（`asr/utils.py::EMOTION_EMOJI_MAP` 为 ASR 上行「情绪标签→符号」注入、方向相反、其符号流经主题卡解析链，非下发语义源，已核清不触 AC-113）；`EMOJI_MAP` 仅存于退役守护测试。
- 真机复核：`SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。

## 4. 缺口四分类与登记

- missing / partial / contradicts：0（T38-15 收口后零新增失败、契约全落地）。
- unrequested（登记保留理由，交 ④ 复核）：① T38-11 退役连带等价改写——本地 ShowEmote/PushServerEmotion 字面量 8 处 5 文件（laughing→HAPPY、neutral→LISTENING、crying→WRONGED，与退役表同键同值）+ `run_boot_test.sh` L2 断言改直连口径 + `emotion_rgb_map.h` 注释清理（不清则 AC-110 零命中不可达、本地表情静默失效）；② `dh_theme_state_report.c` 的 main/CMakeLists.txt 显式登记行（该 CMake 用显式清单、不登记不编译）。均逐点留注释。
- 疑点（随提交/报告留痕）：上行消息字面名 `xiaozhi_theme_state` 为实现起的契约起点（SPEC 未钉死，沿 `xiaozhi_theme_progress` 先例）；`get_emotion` 首命中遇主题外符号按「忽略」跳过继续扫；paopao 无 😶 卡（ASR EMO_UNKNOWN 符号在该主题被忽略——符合 AC-108 忽略语义）。

## 5. 交付物清单

- 代码：scripts（真源/校验/登记/卡数据+bin）、server（catalog/device_theme/handler/connection/prompt_manager/textUtils/模板/索引）、embedded2（rig cards/REPL resolver/直连退役/上报）——见 git log 分支 15 个任务提交。
- 规格：spec.md F-17/AC-105~113、design.md §16、data-model §8/§9、三份 api 增量、integration-test IP-17/18（本 worktree 分支增量）。
- 测试：scripts 2 文件 12 用例、server 10+ 文件（含 tests/it/ 2 个 IT 类 11 方法）、embedded2 host 4 个新测试文件 19 用例 + L2 断言。
- 部署产物：server `data/xiaozhi/{emote,robot}.bin`+index.json、出厂槽 `embedded2/main/assets/xiaozhi/0/emote.bin`（三处 paopao bin 漂移归一 1209868B）。
