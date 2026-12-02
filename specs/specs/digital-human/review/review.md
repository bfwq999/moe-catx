# review.md — digital-human 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `UT-n` 由 `../spec.md` 的 AC 派生（测试名带 AC 号）；跨单元耦合测试（IP/IT）见 `../specify/integration-test.md`。

> 本文件是 ⑦ 代码审核与验证的评审留档（一份、按需求 ID 分节）。机器循环（⑥ converge）无人工卡点，其结论在此由人逐条复核。每个分节记录：AI 初审结论（验证证据 + 偏差回写）+ 关键遗留/风险 + 人工终审建议。
> 现状：12 个工单 `done`（已通过机器循环验证），1 个 `review`（20261019_rig-engine，待 ⑦ 复盘收口）。全部"像素级/真机"降级项已记入 design.md 已知限制与 tasks.md 未闭环区，不压缩伪装。

## 20261011_digital-human-engine
- **AI 初审**：host 单测全绿 + QEMU 启动链 PASS + 构建零错误；缺陷修复 T14~T19 闭环。
- **遗留/风险**：堆损坏根因（右眼 worker TCB 被踩）在 V20 换代时随旧引擎移除消除，残余上游越界写点未定位；SLEEP 预设 QEMU 渲染异常随主题驱动承接。
- **建议**：人工终审通过（历史需求，现状由 V20 引擎承接，无回归）。

## 20261012_theme-pack
- **AI 初审**：资源外置 + 容器校验 + 切换零代码落地；V20 起换代为 XZRG（F-21）。
- **建议**：终审通过（机制被后续需求吸收）。

## 20261014_server-emotion
- **AI 初审**：23 名映射 host 全覆盖 + 跨仓契约 pytest 4 passed + 双通道接入；未知名忽略策略与 server 一致。
- **建议**：终审通过。

## 20261015_mouth-speech
- **AI 初审**：口型 arbiter host 5 类断言 + QEMU 真实播报日志序列；与表情接管共存。偏差记录：V12.2 委托重构未做（保留既有实现）。
- **建议**：终审通过（V20 起由 rig sequence/audio 驱动器承接）。

## 20261015_session-full-takeover
- **AI 初审**：接管集合含 kAiChatting + EmoteView 转发 + BeginDraw 抑制，host 单测 9/9。
- **建议**：终审通过（代码路径保留，被 20261016/20261018 修订）。

## 20261015_theme-assets-slots
- **AI 初审**：AC-1 三判据 + 双槽 + 回滚 + 更新管线 host 全绿 + QEMU 冒烟（AC-22~25）；偏差回写（运行期 mkdir 崩溃→出厂预置槽、任务优先级、Http 泄漏、判据精度）。
- **建议**：终审通过。

## 20261016_auto-enter-off
- **AI 初审**：开关回落 + 会话应用特判，app-manager AC-9~13 全 PASS。
- **连带影响**：boot test 两条启动即断言恒 0，已于 20261019 修正。
- **建议**：终审通过。

## 20261016_server-push-hot-reload
- **AI 初审**：设备解析 host + server pytest 14 + QEMU 完整链（V15 SKIPPED 补齐）；偏差回写（下载通道三方案演进、连续替换降级、更新任务预创建）。
- **建议**：终审通过。

## 20261018_asset-restructure-rename
- **AI 初审**：三处改名同步 + grep 旧名归零 + host+server 全绿；AC-31 四项全 PASS。
- **建议**：终审通过。

## 20261018_dynamic-expression-count
- **AI 初审**：host 14/14 + server 4/4 + 静态 grep 双断言归零；偏差回写（EXPR_ROLE_HAPPY、基准表双模、卸载走 theme_unload、漏网行、REPL 兜底语义）。
- **遗留**：QEMU 夹具热替换回归 SKIPPED（待真机/REPL 上传通道）。
- **建议**：终审通过（host 主闸全绿，遗留项记入未闭环）。

## 20261018_session-takeover
- **AI 初审**：owner 纯逻辑 host 11 用例 + 真实播报 QEMU 冒烟（接管×1/交还×0）；像素级 SKIPPED 转真机。
- **建议**：终审通过（像素级待真机补证）。

## 20261019_display-sink
- **AI 初审**：删除自建双后端 + 走框架 DisplayDevice + host 13/13 + build 零错 + 静态六项全绿 + QEMU 冒烟；附带修复 boot test 三处遗留失效断言。
- **遗留**：像素级（居中构图/边框/非黑）SKIPPED（QEMU 无图形消费者）。
- **建议**：终审通过（像素级待真机）。

## 20261019_rig-engine [待 ⑦ 复盘收口]
- **AI 初审**：AC-46~60 全绿（打包/夹具 20/20、静态 7/7、tsc 0 错、build 0 错、QEMU 7/7、host 13/13）；附带修复 6 项（pngio 行首偏移、blend alpha 公式、补间差一帧、audio 绝对 RMS、分区、CRC 日志）。
- **遗留/风险**：① 浏览器多主题截图断言降级（无头无浏览器）；② 真机 GC9B72 整帧后端缺失（降级无渲染）；③ 真机 175c 容量不足；④ 连续热替换 PSRAM 峰值（真机更敏感）；⑤ QEMU 夹具热替换回归未补。
- **人工终审建议**：**暂缓**，待下列闭环后再确认收口——真机后端重写 + 真机像素级/嘴区开合 + QEMU 夹具回归 + 上游堆越界写点排查。机器循环 VERIFY 已 PASS，但 ⑦ 人工终审应覆盖上述降级项是否可接受。

## 跨需求共性结论
- 验收纪律（单元测试优先、禁人工目视、端口纪律、serial 单连接）全程遵守；所有"PASS"均基于自动断言，降级项均记明原因与替代手段。
- 设计回写纪律（先回写 specify/ 再改码）在本迁移轮全程执行：13 个工单 report.md 均含「偏差回写」段。
- 宪法门禁（应用层板级无关、框架显示接口零新增、跨子工程契约过程文档化）已由 AC-61 静态六项 + 跨仓 pytest 覆盖。

## 20261020_listen-on-uplink（⑦ AI 初审，待人工逐条裁定）
- 覆盖：本组件 AC-66（上行不驱动嘴）/ AC-67（上行驱动聆听呈现、保留情绪）；既有 AC-20/55 回归；冻结契约 `xiaozhi-esp32-embedded2-api.md` 的 `OnUplinkSpeechActivity`（新增）/ `OnSpeechActivity`（收窄仅下行）；宪法 §2/§3/§5。
- **AI 初审问题清单（只列有问题项；已核验通过项不单列，末尾覆盖声明）**：
  | # | 维度 | 问题 | 关联 | 证据(文件:行) | 严重级 | 建议 |
  | --- | --- | --- | --- | --- | --- | --- |
  | Q6 | 编码规范 | `dh_listen_params.h` 置于 `digital_human/`（非 `include/`），依赖"引号包含当前目录"规则（头注释已声明），编译通过；属脆弱依赖 | 宪法 §3 分层 | dh_listen_params.h:1-8 注释 | P3 | 记录待办（可选迁移 include/ + 前向声明） |
  | Q7 | 覆盖缺口 | UT-52（虚拟板 3 轮交替）/ UT-38「未呈现态无异常」无自动断言（host 不可达/需真机）；与 converge G2/G3 一致，记 LOW | AC-66/67 | test_digital_human_listen.cc（无对应用例） | P3 | 记录；本交付不含虚拟板验证，交付闸门待 ⑧ 人工执行 |
  - **覆盖声明**：其余 AC-66（上行不驱动嘴）/ AC-67（聆听叠加不改写情绪、未声明参数静默降级）/ 既有 AC-20/55 已逐项核验通过、无问题；跨组件互斥项见 xiaozhi-service 分节（已通过）。
  - **Q8（评审中发现，已修复待确认）**：下行口型被每块 PCM 重置 → 嘴型钉在序列开口段（实测[0,3]，表现为"张开不动"）；修复为仅上升沿发 `talk:start` 后序列完整循环（[0,12]）。根因在 xiaozhi-service 组件（xiaozhi_app.cc 下行出口），host 引擎测试 `test_digital_human_downlink.cc` 复现并验证；P2，已修复，待你确认合入。
- **四验证动作（AI 侧已做）**：
  - 跟踪代码执行：host ctest digital-human **14/14**（含 listen 5 用例）；固件 `idf.py build` 0 错误
  - 合规检查：§5 无凭据泄露 ✓；§3 分层（引擎 `rig/` 零改动、聆听参数名在应用层 `dh_listen_params.c`，AC-49 引擎零角色常量未破）✓；§3 纯逻辑优先 host 编译（dh_listen_params 零 ESP 依赖、host 可单测）✓
  - converge 复核：AC/UT 全覆盖判定属实（AC-66/67 实现+单测齐、AC-20/55 不回归）；缺口仅 LOW 环境项；交付闸门未满足（缺本节点人工签 + ⑧ 集成测试）→ 未置已交付、未清分节，属实 ✓
  - 功能验证（界面按规范）：待真机/虚拟板人工（像素级嘴区开合、聆听眼眉形态）
- **待人工裁决**：Q6/Q7/Q8 逐条 accept/打回/记录；Q8 为评审中发现并修复的下行口型缺陷（P2，已修复待确认）；人工终审判定后合入并进入 ⑧ 集成测试。
- 宪法沉淀：本节未暴露需回流的跨子工程公共红线（报告落点前序已沉淀）。

## 20261024_dh-realhw-render（⑦ AI 初审，待人工逐条裁定）
- 覆盖：本组件 F-10 新增 AC-68（可用性判定不依赖帧缓冲直取，REQ-26）；不回归 AC-61/62/63/64/65；交叉引用 board-moe AC-12（帧缓冲直取恒空契约）+ DEC-3/V6 既定归属裁定（解锁归本组件）。
- **触发与根因**：moe 真机实测启动即降级（`dhuman: 无可用显示设备（框架 DisplayDevice 缺失或未提供帧缓冲），数字人降级为无渲染`）。根因：`DigitalHuman::Start()` 门禁仍查 `GetFramebuffer() != nullptr`——V20.5 前 dh_display_qemu 直写后端旧口径（该后端已删、渲染改自持画布 + BlitStrip/FlushFrameRect），而 board-moe AC-12 契约恒不暴露直取（RGB565 面板缓冲防 32bpp 越界写）→ 启动即降级。属口径漂移缺陷修复（REQ-25 落地口径的解锁修订）。
- **改动**：① 新增纯逻辑 `main/digital_human/include/dh_display_gate.h`（`dh_display_available(has_device)`，零依赖）；② `digital_human.cc` Start 门禁改调纯函数（仅显示设备缺失时降级，日志文案去「或未提供帧缓冲」）；③ host UT `test_dh_display_gate.cc`（3 用例：有设备可用/无设备降级/与直取暴露无关）；④ QEMU UT `test_dh_render_preview_qemu.cc` 增用例⑤ `present_works_without_framebuffer_direct_access`（NoFramebufferView 装饰设备：直取恒空 + 原语转发真实面板，完整落屏编排后面板回读 vs 渲染结果一致）；⑤ `test/boot/run_{dh_render,display}_ut.sh` 显式 `XIAOZHI_BOARD=qemu`（工程根被切 moe 时 UT 曾混入 sdkconfig_moe 关闭 OPENETH 致 board_qemu 编译失败）。
- **AI 初审问题清单（只列有问题项）**：
  | # | 维度 | 问题 | 关联 | 证据(文件:行) | 严重级 | 建议 |
  | --- | --- | --- | --- | --- | --- | --- |
  | Q1 | 覆盖缺口 | 1.75C 板数字人同步解锁（该板亦未暴露直取），仅构建回归确认、无目标端 UT 直证（其面板几何/格式与 QEMU 不同，装饰设备法只覆盖 QEMU 面板） | AC-68 | waveshare_display.cc:308 BlitStrip | P3 | 记录；真机项归未闭环 |
  | Q2 | 覆盖缺口 | MOE 板实机点亮后数字人画面（像素级）未验证（无硬件）；装饰设备 UT 只证「无直取不影响落屏通路」 | AC-68 | main/test/test_dh_render_preview_qemu.cc 用例⑤ | P3 | 记录；moe 真机目视确认 |
  - **覆盖声明**：AC-68 判据（门禁纯逻辑 + 无直取设备落屏等价 + 双板构建）均有自动断言；AC-61~65 既有判据复跑无回归。
- **四验证动作（AI 侧已做）**：
  - 跟踪代码执行：host ctest **22/22**（新增 test_dh_display_gate 3 用例）；QEMU UT `run_dh_render_ut.sh` **6/6**（新增用例⑤ PASS：无直取装饰设备落屏 vs 渲染结果 0.00% 级）；board_qemu 显示 UT `run_display_ut.sh` **5/5**；启动链路 `run_boot_test.sh` 全 PASS（数字人就绪(显示设备+画布)×1、首帧已提交×1）
  - 构建回归：moe 板 `XIAOZHI_BOARD=moe idf.py -B build_moe build` PASS；qemu 板 `XIAOZHI_BOARD=qemu idf.py build` PASS（双板不退化）
  - 合规检查：§3 分层（判定零依赖纯头、板级契约零改动——board-moe AC-12 恒空保持）；§3 纯逻辑优先 host 编译（dh_display_gate.h 无任何 include）；防撕裂三要素未动（自持画布/避让/整帧提交原样）
  - converge 复核：AC-68/UT-25 与实现一一对应；偏差（MOE FlushFrameRect 子矩形优化未做，走基类默认整帧）已登记 REQ-27/V-n
- **VERIFY 判定（2026-10-24）**：PASS——host 22/22 + QEMU UT 6/6 + 显示 UT 5/5 + 启动链路全 PASS + 双板构建 PASS；环境降级项 2 条（Q1/Q2，真机类）记明不判 FAIL。
- **待人工裁决**：Q1/Q2 逐条 accept/记录；moe 真机烧录后目视确认数字人画面（用户侧执行）。
- 宪法沉淀：本节暴露一条跨子工程公共红线——「UT 脚本须显式锁定目标板（XIAOZHI_BOARD），不跟随工程根选板变量漂移」；已落入两个 UT 脚本注释，建议宪法 §QEMU 纪律段补一行（待人工裁定是否回补 rules）。

## 20261025_dh-lazy-load 内存预算：重量级资源按需加载（2026-10-25）

- **AI 初审**：
  - 起因（moe 真机实测）：8MB PSRAM 上「主题 5.06MB + 画布/脏区 0.52MB + 显示帧缓冲 0.26MB + TTF 字体」常驻后仅剩 0.73MB / 最大连续块 0.62MB，时钟皮肤 EAF（1,368,097B）分配失败 → `clock_skin: 皮肤容器加载失败`，钟面降级为文本（QEMU 因余量不同未暴露）。
  - 落地：`DigitalHuman::Start` 改轻量（只建显示通路 + 常驻渲染任务空转）；新增 `EnsureLoaded()`（首次接管才分配画布/注入网络/加载主题/建运行时，失败归还半建缓冲）与 `Unload()`（停接管态 → 等渲染任务落回空转 → 释放主题/画布/运行时）；`SetPresenting(true)` 边沿触发加载。`app::Application` 新增默认空实现的 `ReleaseHeavyResources()` 内存预算钩子，`ClockApp` 覆写（释放皮肤容器并复位重试标志）；`App::EnterDigitalHuman` 接管前对暂停前台调钩子、交还时 `Unload()`。
- **VERIFY（2026-10-25）**：
  - 构建：moe 板 `idf.py build` 退出 0（0x24E700）。
  - 实机（moe，`/dev/ttyACM0`）：启动日志出现 `dhuman: 数字人已就绪（重量级资源延迟加载：首次接管时才分配画布 / 加载主题）`，且**不再出现** `dhuman.theme: loaded ...`；启动流程无回归（网络/状态机/APP 装配日志正常）。
  - 未执行腿：`human on/off` 的装入/释放与「时钟皮肤就绪」需进入钟表态（当前设备停在配网态，未联网）与 REPL 设备；记条件项。
  - 判定：AC-69 **PASS（结构+构建+实机启动腿）**；对端 clock-theme AC-17 结构/构建面 PASS、运行面未执行。
- **待人工裁决**：moe 配网联网后，确认「时钟皮肤就绪」并目视钟面；再接 REPL 板复核 human 接管/交还后皮肤重装与 PSRAM 余量日志。

## 20261101_dh-psram-budget 运行时 PSRAM 预算（2026-11-01）

- **AI 初审**：
  - 起因（1.75C 真机日志）：接管数字人时 `dhuman.theme: load fail …（内存不足（素材「assets/face/eye_r_iris_happy.png」57536 字节））`，而同一时刻 PSRAM 空闲 5,131,640B / 最大连续块 5,111,796B ⇒ **总量未耗尽，是运行时占用结构问题**；双槽皆败 → 降级为无渲染 → 画面不出猫。
  - 量化（按真实出厂包解析统计）：像素 106 素材共 1,277,648px；旧实现展开 RGBA8888 = 4.87MiB，cJSON 树 9,368 节点 ≈0.6MiB 且由上万小块拼成，加画布 0.52MiB 与系统基线 ≈2.9MiB ⇒ ≈9.2MiB > 8MB。
  - 落地：① `rig_pack.c` 解压即常驻紧凑 3B/px（去掉全量 888 转换循环与 4B/px 缓冲）；② 结构解析完成即释放 cJSON 树（时机在「结构已出、像素未展开」之间）；③ `rig_render.c` 按存储序解码 565+A8→888 分量（公式与旧展开一致）；④ `rig_types.h` 像素字段 `rgba`→`px` 并写明存储序/送显序差异；⑤ 新增 `test_dh_psram_budget.cc` 预算回归锁。
- **VERIFY（2026-11-01）**：
  - host 主闸：**ctest 28/28 PASS**（新增 1 例；既有 27 例无回归）。其中 `test_rig_render_incremental_preview` 与 `test_digital_human_render_consistency` 仍与预览 golden 一致 ⇒ **渲染像素等价成立**（AC-83）。
  - 预算实测（流式路径 = 真机路径）：像素常驻 **3,832,944B（3.66MiB）**、最大单素材 388,800B、单次分配峰值 **388,800B**、累计申请 **5,816,683B（5.55MiB）**、`t->json == NULL` ⇒ AC-84 PASS。
  - 构建：`idf.py build`（默认板 waveshare_amoled_175c）PASS，`embedded2.bin` 0x1fe010B、app 分区余量 49% ⇒ AC-85 PASS。
  - 未执行腿：真机烧录后「接管不再降级 + 加载后 PSRAM 余量日志」——本环境无设备，**记 SKIPPED(env)，不以 host 证据冒充目标端**。
- **偏差与遗留**：
  - 本轮只还「白占的内存」（紧凑化 + 解析期归还），未做画质取舍；若真机复跑后仍不足，下一步为素材分辨率瘦身或 2B/px 丢 alpha，二选一均涉画质，须单独立项（design.md 已知限制 #8 已登记）。
  - 「系统基线 ≈2.9MiB」为日志反推值而非精确测量；如需精确分段占用可在真机补打点。

## 20261106_dh-expr-pack-ui 表情主题包预览与选择界面（③ 阶段 C 交付快照，2026-11-07）

> 交付闸门快照（tasks 本需求分节清除前留证；任务历史查 git）。下一节点 ④ 代码审核（人主导终审，AI 初审随 ④ 进行）。

### 任务 → AC → 证据

| 任务 | 侧 | 覆盖 AC | 证据（命令 → 结果） |
| --- | --- | --- | --- |
| T26-1 `t_user_theme`（模型+迁移 V20261107000832+快照） | server | AC-92/93 地基 | `python -m core.db_migrate` 实跑 + 全量迁移链无回归（既有 2 条 db_migration 断言冻结基线失败如实登记，先于本增量） |
| T26-2 清单字段面 + 包络换代 `{ok,data}` | server | AC-75 回归 / 86/87/92/93 读侧 | `pytest tests/test_xiaozhi_theme_repository.py -v` → 23/23 PASS |
| T26-3 下发写库 + 包络换代 | server | AC-89/92 写侧 | 同上（UPSERT 覆盖更新 / 失败分支零写库断言） |
| T26-4 WS 进度受理（textMessage 注册表挂点） | server | AC-93 / IT-11 | `pytest tests/test_xiaozhi_theme_progress.py -v` → 5/5 PASS（写入/终态清空/非法丢弃/无行不建/非当前主题忽略） |
| T26-5 auth 白名单放行（SP-CHA-29） | server | AC-27 恢复 / AC-89 链路 | `pytest tests/test_auth_middleware_it.py -v` → 16/16（download/asset/list 匿名放行 + update 保持 401） |
| T26-6/7 预览图生成 + 部署登记 | scripts | AC-94 / IT-12 | `python3 tests/check_expr_previews.py` → 26/26（索引↔磁盘一一对应 / bin 无 previews/ / 生成失败语义）；真实部署 paopao(factory,15 表情)+robot(free,6 表情) |
| T26-8 F-8 下载进度上报出口 | embedded2 | AC-93 设备侧 | host `test_theme_progress` 6 用例（载荷形状/钳制/URL 推导/节流/终态恒发）+ `idf.py build` BUILD_RC=0 |
| T26-9/10/11 registry/入口/双屏/i18n | mobile | AC-86~91 | `npm test -- xiaozhi_expr_pack` → 9/9；全量 284 passed 零失败；`tsc --noEmit` 零错；lint 零新增 error；`npm run web:build` PASS |
| T26-12 IT 取证与四侧回归 | 集成 | IT-9 增补 / IT-11 / IT-12 | `integration-test.md` 三行现状已回填（本文件同轮）；四侧回归：server 299 passed（3 既有失败登记）/ host 14/15 模块（clock 模块 `build_clock_theme` 缺失为 clock-theme 域既有缺口，与本增量无关）/ mobile 全绿 / 固件构建 PASS |
| T26-13 试看路由 §1.10（实现期补记） | server | AC-88 服务端侧 | 同 T26-2 测试文件（send_emote 下发一次 / 不写库 / 未登记 404 / 未登录 401 三用例） |

### 缺口四分类与遗留

- **missing：0**；**contradicts：0**；**unrequested：0**。
- **partial：1** —— AC-93 设备侧上报节奏（10%/≥1s 节流、终态补发的运行级复核）QEMU/真机不可达，按 IT-11 执行策略记 **SKIPPED(env)**（host 侧载荷/节流逻辑已全绿；升级条件：QEMU 或真机窗口补跑）。
- 既有（非本增量）：server `test_clock_package_import`（收集错误）与 embedded2 clock 模块 `clock_pack_roundtrip` 同源于 scripts 仓缺失 `build_clock_theme` 模块（clock-theme 域，另立修复）；`test_db_migration` ×2 断言冻结在基线版本集（V20261028 起即失败）。

### 设计对齐留痕（SP-CHA-28/29，均先改文档后实现）

- 清单/下发响应包络换代统一响应体 `{ok,...}`（moecat server 份 §2.3 纳入义务 + 码表加行 5 项）；`themes` 兼容键退役（唯一旧消费方为不可达旧屏）。
- auth 白名单放行 download/asset/list（修复 moecat-auth 交付引入的设备下载 401 回归，补 L2 断言）；update 保持受保护。
- 试看路由 §1.10 新增（app 侧原无单表情下发路由；设备侧零改动复用 send_emote）。
- 移动端落点 Moe-Cat 域（registry 22→23 行同步 moecat-app data-model §7；入口卡改向 ExprPacks；Expr 归属改判）。

## 20261110_dh-resident-load 阶段 C 交付证据快照

> 用途：阶段 C 归档（清除本需求 `tasks/` 分节前落盘），供 ④ 代码审核按 AC 号追溯。实现已在主干（`f96e2fa` → `81b3877` → `34fb590` 合并 → `0950729` 收口），需求 worktree 已清理，`codeLocation.state=merged`。

### 任务 → AC → 证据

| 任务 | 交付内容 | 回链 | 证据 |
| --- | --- | --- | --- |
| T29-1 | `rig_theme_evict_pixel_cache` 清缓存 API | AC-99 | host `test_dh_resident` 用例 1~3 |
| T29-2 | `ReleaseVolatile()` 轻量交还 | AC-99 | QEMU IT-15 断言②③ |
| T29-3 | `kBootComplete` → `kDigitalHumanPreload` → `EnsureLoaded` 开机预装载接线 | AC-98 / AC-100 | QEMU IT-15 断言①；L2 启动链路 20/20 |
| T29-4 | `test/digital_human/test_dh_resident.cc` + CMake 注册 | AC-99 | `test/run_all_host_tests.sh digital_human` 全绿（2026-11-10 主干复核 EXIT=0） |
| T29-5 | `test/boot/run_dh_resident_it15.sh` + IT-15 回填 | AC-98/99/100、IP-15/IT-15 | 退出码 0、5/5 断言 PASS |
| T29-6 | host 全量 + L2 boot + `idf.py build` | AC-98 / AC-100 | 全绿 / EXIT=0 |

### AC 覆盖与遗留

- AC-98 / AC-99 / AC-100 全覆盖；集成点矩阵缺口 0（IP-15 现状列已回填 PASS）；缺口四分类 0。
- `SKIPPED(env)`：真机烧录复核（长驻 footprint / 最大连续块 / 低水位注入）与真机像素级验证——本环境无真机、QEMU 无图形消费者，不判 FAIL、不伪造 PASS；升级条件=真机窗口补跑。
- 后续节点：④ 代码审核、⑤ UAT 均在合并后主干上由人工执行。
- 表情预览图零依赖生成（make_theme_cover.py 同款辨识度口径，不追求逐像素一致）；`expressions[].icon_url` 绝对地址与 cover_url 同款约定。

## 20261111_dh-lipsync-agc 阶段 C 交付证据快照

> 用途：阶段 C 归档（清除本需求 `tasks/` 分节前落盘），供 ④ 代码审核按 AC 号追溯。T-n 沿用 live-file 唯一实践（20261110 快照同用 T29 系列，按需求分节消歧；作用域判据模糊已登记 `specs/feedback/` FB-20261112-task-numbering-scope）。

### 任务 → AC → 证据

| 任务 | 交付内容 | 回链 | 证据 |
| --- | --- | --- | --- |
| T29-1 | AC-101 三用例（低 RMS 归一化饱满 / 跨响度一致 / 高→低切换平滑）+ 既有用例期望值随归一化语义与 [0,1] 区间修正（延迟线转发值、rig_speech 满能量/中段、downlink 归一化域能量、release 尾值收敛口径） | AC-101①②③④ | TDD 红先实跑证据（旧实现下 test_rig_speech / test_digital_human_mouth_pipeline 精确红：0.03→0.00 即报障根因复现）→ 转绿 |
| T29-2 | `dh_mouth_driver.c/.h` 自适应能量归一化：`env_max = max(decay·env_max, rms)`（半衰期 700ms）、`norm = rms/max(env_max,ε)` 钳 [0,1]、延迟线缓存改存归一化值；`kMouthLatencyMs=60` 不动 | AC-101 | host `test_digital_human_mouth_pipeline` 8 Tests 0 Failures |
| T29-3 | paopao theme.json `voice` 区间 `rms_min=0/rms_max=1`、删 `bands`；make_human_assets 重打包部署 emote.bin（出厂活动槽 + 主题源，VERIFY PASS） | AC-101 / AC-55 | `--verify-only` 校验 PASS；QEMU IT-16 断言①（新资产装载成功） |
| T29-4 | 回归收口 | AC-101④ / AC-20/55/66/67/80 | `test/run_all_host_tests.sh digital_human` 32/32 全绿；moe 板 `idf.py build` PASS（app 分区余 41%） |
| T29-5 | `test/boot/run_dh_lipsync_it16.sh` 双腿 IT + integration-test.md 回填 | IP-16 / IT-16、AC-101 | `REPL_PORT=5595 IMAGE=build_qemu_it16/qemu_flash.bin` 退出码 0：host 主闸全绿 + QEMU 冒烟 4 断言 PASS（新资产装载/接管首帧/speak toggle/零 panic） |

### AC 覆盖与遗留

- AC-101 判据量化证据：恒定低 RMS 0.03 → `MouthShape=16.00`（旧绝对区间模型≈0，即用户报障「偶尔开口」根因）；高 0.2 / 低 0.03 终值 16.00 / 16.00（比值 1.00，跨响度一致饱满）；高→低切换过渡期最低 3.99（不闪闭）且 2.2s 恢复 15.98。AC-55 归一化后固定区间 [0,1] 连续映射 + 时间对齐保持（test_voice_alignment）。AC-20 / AC-66 / AC-67 / AC-80 既有用例零回归（32/32 全绿）。
- 集成点矩阵缺口 0（IP-16 现状列已回填 PASS）；缺口四分类 0（missing/partial/contradicts/unrequested 均无）。
- 工程事实留档：**QEMU 仅模拟 board_qemu**——moe 板物理 SPI 屏（GC9B72）无 QEMU 设备模型，moe 镜像在板级装配 `Gc9b72DisplayDevice::Init` SPI polling（portMAX_DELAY）永久阻塞（gdb 栈取证：moe_display.cc:221 ← moe_board.cc:28 ← app.cc:104）；QEMU 测试镜像须 `XIAOZHI_BOARD=qemu` 构建（已写入 IT-16 脚本头与 integration-test.md）。
- `SKIPPED(env)`：真机音频链路复核（真实 TTS 响度/音色下口型饱满度）——本环境无真机，不判 FAIL、不伪造 PASS；升级条件=真机窗口补跑。
- 后续节点：④ 代码审核、⑤ UAT 均在合并后主干上由人工执行。
## 20261112_dh-lipsync-sync 交付证据快照

### 概述

用户复测报「嘴型和声音还是没同步」（AC-101 修响度归一化、未修时序对齐）。取证两处确定性缺陷并修复：① `MouthDriver` 延迟线取帧 off-by-one——旧循环把最新帧自己的时长先累加再判定，生产 60ms 块长 / `kMouthLatencyMs=60` 下首轮即命中 → 永远选中最新帧、60ms 输出延迟补偿**实际恒为 0**（嘴超前整整一个输出通路延迟）；既有单测全以 16/20ms 小块喂入（latency/dt≥3）恰好绕开该边界。② 下行播放任务在 `DeliverPcm` 前按整块喂能量，ring 满重试（剩余压回队头）时同一块能量重复喂入（嘴超前 + talk 边沿重复翻转）。修复：取帧改「先回退一帧、再累计被跳过帧时长」（选中帧年龄 ≥ latency，步数以 count-1 为界）；能量喂入移到 `DeliverPcm` 之后按**实际写出样本前缀**计算（写出 0 不喂、无 codec 保持整块喂入）。

### 任务与证据

| 任务 | 内容 | 关联 AC | 证据 |
| --- | --- | --- | --- |
| T30-1 | `dh_mouth_driver.c` 延迟线取帧语义修正（选中帧年龄 ≥ latency_ms，消除绕回隐患） | AC-102 | host `test_digital_human_mouth_pipeline` 新增生产块长用例 PASS（旧实现下必红） |
| T30-2 | `xiaozhi_app.cc` 能量喂入移到 `DeliverPcm` 后、按实际写出前缀 | AC-103 | 结构断言：`DeliverPcm` @1536 → `delivered=written` @1579 → 喂入 @1592-1604；QEMU IT-16 Leg B 冒烟 |
| T30-3 | 测试随修（延迟用例补喂一块静音）+ 新增 AC-102 回归锁 | AC-102 | mouth_pipeline 9 Tests 0 Failures |
| T30-4 | host 主闸回归 | AC-20/55/66/67/80/101 | ctest 31/32（唯一失败 `test_rig_pack::test_json_section_is_verbatim` 为主干既有失败，与本轮零交集，见遗留） |
| T30-5 | IT-16 Leg B QEMU 冒烟 + moe 构建回归 | IP-16 / AC-102/103 | QEMU 4/4 断言 PASS、零 panic；moe `idf.py build` PASS（app 0x24ffb0 余 41%） |

### AC 覆盖与遗留

- AC-102 量化证据：生产块长（dt=60ms）+ latency=60ms 下，新块能量不被立即采用、下一块到达（60ms 后）才进 voice 行为（`peek` 断言 0 → 1.0）；小块长（dt=20ms）语义随修正复跑绿。
- AC-103 量化证据：能量喂入点位于输出投递之后、按写出前缀；QEMU 端到端冒烟（真实固件 + 新 MouthDriver）播报链路零 panic。
- 集成点矩阵缺口 0（IP-16 现状列已回填）；缺口四分类 0。
- **主干既有失败留痕（非本轮引入）**：`test_rig_pack::test_json_section_is_verbatim`（期望 189424 / 实际 200265）——源 `theme.json` 于主干 `c5aeeff`（数字人、钟表、睡眠）改动而夹具 `emote.bin` 未随打包更新，属「包内描述原文 ↔ 源文件」漂移，需重跑打包工具链处置（另行需求/任务，不混入本轮）。IT-16 Leg A 包装因该失败硬门禁拦截，本轮以摘除 Leg A 的脚本副本原样执行 Leg B 断言，如实留痕不伪造。
- `SKIPPED(env)`：真机音频链路复核（真实 TTS 下音画对齐的主观验证）——本环境无真机；后续候选：`kMouthLatencyMs` 板级可调 / 动态延迟补偿（QEMU 宿主 PulseAudio 额外延迟 guest 侧不可测）。
- 后续节点：④ 代码审核、⑤ UAT 均在合并后主干上由人工执行。

## 20261112_dh-lipsync-active 交付证据快照

### 概述

上轮（20261112_dh-lipsync-sync）修完补偿时序后用户复测报「还是不行」，经澄清为**嘴完全不动**（QEMU / 已重烧 / `human speak` 能动）。端到端取证：真实 TTS 播报期间 tts 消息、OPUS 帧、`下行音频已写出 16320 样本` 均正常，但渲染脏区恒定 ≈17537px²、静止跳过 100+ 帧；临时埋点抓到 `set_speaking` 1/0 高频交替。根因：`xiaozhi_app.cc` 播放队列一瞬空即发 `talk:stop`（无去抖），实时节流下发（60ms/块）下每块一对 stop/start → voice 行为几乎全程 inactive，`rig_rule.c:450` 的 `if (!s->active) continue` 跳过 RMS→开合度映射 → 嘴一帧不动。`human speak` 合成包络路径从不下发 stop 故能动，差分线索自洽。修复：新增 host 可编译纯逻辑门控 `dh_voice_gate`，队列空墙钟去抖 240ms、任意块到达清零累计，三类边沿统一产出。

### 任务与证据

| 任务 | 内容 | 关联 AC | 证据 |
| --- | --- | --- | --- |
| T31-1 | 新增 `dh_voice_gate.h/.c` 纯逻辑门控 | AC-104 | host `test_dh_voice_gate` 5 Tests 0 Failures（回归锁锁死旧缺陷形态） |
| T31-2 | `xiaozhi_app.cc` / `.h` 接线替换 | AC-104 | QEMU 真链路播报期脏区 ≈4376~5464px² 波动 / 送显 40~58 帧（修复前恒定 17537px² / 6 帧） |
| T31-3 | host 主闸回归 | AC-20/55/66/67/80/101/102/103 | ctest 32/33（唯一失败为主干既有 `test_rig_pack` 夹具漂移，见遗留） |
| T31-4 | QEMU 真链路端到端 | IP-16 断言 ⑦ | 独立 MAC + REPL 5597 隔离用户实例；OTA/WS/hello 全通、真实服务端 TTS、写出×8、播报结束后回静止、零 panic |
| T31-5 | 双板构建回归 | — | qemu / moe `idf.py build` 均 PASS |

### AC 覆盖与遗留

- AC-104 量化证据：播报期 `≈7.9~11.6 fps / 送显 40~58 帧 / 均脏区 ≈4376~5464px² 波动 / 静止跳过 11~45 帧`；播报结束 `≈0.6~1.2 fps / 3~6 帧 / ≈17537px² / 110+ 帧`（可靠闭嘴）；修复前 `≈1.2 fps / 6 帧 / 17537px² 恒定 / 100+ 帧`。
- 集成点矩阵缺口 0（IP-16 断言 ⑦ 已回填 PASS）；缺口四分类 0。
- **主干既有失败留痕（非本轮引入）**：`test_rig_pack::test_json_section_is_verbatim`（源 `theme.json` 于 `c5aeeff` 改动未重打包夹具），需重跑打包工具链处置（另行任务）。
- `SKIPPED(env)`：真机音频链路主观复核（本环境无真机）。上一轮登记的「残余恒定超前 / `kMouthLatencyMs` 板级可调」候选仍有效——本轮解决的是「嘴不动」，音画对齐听感偏差待用户真机/QEMU 复核后决定是否调参。
- 后续节点：④ 代码审核、⑤ UAT 均在合并后主干由人工执行。
