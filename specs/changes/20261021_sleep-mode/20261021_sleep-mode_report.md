# SPEC 完成报告：20261021_sleep-mode 睡眠模式（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

> **20261028_specs-rewrite 归位注记**：本文件由原散落于各组件目录的组件级完成报告（`specs/specs/<组件>/spec/<需求ID>_report.md`）合并归位而来；各组件视角分节仅把原文一级/二级标题降一级，其余逐字保留。原文中的相对路径为归位前旧口径：`../plan/` 现对应该组件 `specify/`（unittest.md 已并入 integration-test.md），兄弟组件报告现并入本文件对应分节。原始需求见同目录 `requirement.md`。


## sleep 组件视角

> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

### 第 1 轮 · 2026-10-21~22（新建 · 澄清卡点已闭环）
- 落盘清单：`changes.md` 本需求行；`specs.md` 组件索引行（**新建组件 sleep**）；`changes/20261021_sleep-mode/requirement.md`（U-1~U-9 全部定稿）；本组件 `spec/spec.md`（F-1~F-6 + P-1~P-3 + SC-1~3 + 契约/基线/工程约束/验收原则/验证汇总）、`plan/unittest.md`（UT-18~TP-F39 / UT-56~TP-B11 / UT-68~TP-P4 / UT-72~TP-S3 / UT-78~TP-X3）、`spec/checklists.md` 本需求分节（已闭环删除，占位留痕）；影响聚合根 4 个（本组件新建，board-moe/framework/xiaozhi-service 为修改）
- 执行摘要：AI 自查自改多轮 + 人工裁断层 + 澄清全闭环。关键演进：① CHK-1 答复「音乐都来自服务器、无本地音乐」→ 音频由本地白噪音改为服务端音乐流唯一音源，本地白噪音能力/命令/双击手势/TP 组整体撤销，级联裁剪 board-moe（去双击）/framework（只增 kSleepToggle 一项）/xiaozhi-service（撤销 AC-52）；② 人工裁断层：命令集由 18 条收敛为 volume/brightness/timer/screen 四条（呈现/场景/效果/帧率/关机/低功耗类命令移除，切场景仅经手势，帧率降级内部参数），AC-2/3/5/6 删除不重编号；③ CHK-2 时间文字改为底部居中叠加（AC-8）；④ CHK-4 定时统一 0..1440；⑤ CHK-6 双入口互斥（退出优先+幂等）且本地状态自动同步服务端（F-5 新口径 + AC-8 扩展 + UT-10）；⑥ CHK-3/5/7 按答复落定。
- 回写触及清单：F-1（时间文字/AC-8/帧率内部化）、F-2（整条重写）、F-3（命令集收敛 + timer 0..1440）、F-4（退出目标态）、F-5（本地同步口径/AC-2 回落/AC-5 指针/AC-8 扩展）、F-6（去双击/手势等价输入/同步上报）、P-1~P-3、关键业务实体、SC-3、跨功能性基线、工程约束非目标、unittest（UT-18~TP-F39 重排 + UT-59 + UT-10）
- 下一步就绪：**澄清门禁已闭环（7/7 答复回写、分节已删）**，可进 plan

### 第 2 轮 · 2026-10-22（增轮 · 语音/定时/主题扩展/移动端控制）
- 落盘清单：`changes/20261021_sleep-mode/requirement.md`（新增「2.5 增轮原始需求」原文留档）；本组件 `spec/spec.md`（F-1 改主题清单驱动 + AC-9；F-5 标题与正文扩展为「外部协议面（原协议兼容 + 云端工具入口）」+ AC-10~12；新增 F-7 睡眠配置与定时进入（AC-1~4）；新增 P-2.5；F-6 补语音入口指针句；关键业务实体「睡眠场景」改名「睡眠主题」+ 新增「睡眠配置」）、`plan/unittest.md`（+TP-F40~46、TP-B12~15）、`spec/checklists.md`（新增增轮分节，已闭环删除留痕）
- 执行摘要：AI 自查自改 1 轮通过；CHK-8~11 由用户授权「自动进入设计阶段」采纳推荐：主题清单驱动（可扩展）、新增设备侧 MCP 工具且原协议不动、定时进入为每日固定时刻 + NVS 持久化（会话态跳过）、语音切音乐=切主题并上报（换曲需服务端配合、服务端不动则音乐不变记为已知限制）；无需求语义复述、AC 与 TP 回链一致
- 回写触及清单：F-1（输入/界面元素/AC-1/AC-3/AC-9）、F-5（标题/输入/同步口径/语音切音乐/AC-10~12）、F-6（界面行为指针句）、F-7（新增）、P-2.5（新增）、关键业务实体（主题/配置）、unittest（11 条）
- 下一步就绪：**澄清门禁已闭环**，进入 plan 增轮

### [plan] 第 1 轮 · 2026-10-22（设计增轮 · 契约冻结）
- 落盘清单：`plan/plan.md`（设计思想/技术上下文/规模增轮）、`plan/data-model.md`（NVS 5 键 + 主题清单 themes.json 契约 + 分区几何）、`plan/embedded2-api.md`（新增 1.12 self.sleep.config / 1.13 云端可调用工具 / 1.14 主题清单枚举 / 1.15 定时进入服务；流程 2.2.5；状态机表补定时进入行；任务模型补调度 tick；内部模块补充）、`plan/quickstart.md`（增轮能力验证段）、`plan/checklist.md`（DEC 分节已闭环删除留痕）；影响聚合根 4 个（sleep 主组件 + board-moe/framework/xiaozhi-service），子工程 1（embedded2）；分支 feat/20261021_sleep-mode
- 执行摘要：宪法符合性产出前通过、冻结后复检通过（分层/纯逻辑 host 可编译/注释中文）；DEC-1~6 全部采纳推荐并回写设计、NEEDS CLARIFICATION 清零；基础设施均为第三方/平台内置（esp_new_jpeg / ROM tinfl / cjson / 既有音频通路），复杂度表 N/A；自检清单（接口齐备/AC 覆盖/变更记录/多份交叉一致/quickstart 可跑）全项通过
- 下一步就绪：**embedded2-api.md + data-model.md 契约已冻结**，可进 tasks（board-moe 的 PWM 背光 AC-17 规格已先行补齐，作为 brightness 命令实现前置）

### [tasks] 第 1 轮 · 2026-10-22（任务拆分）
- 落盘清单：`tasks/tasks.md` 新建 `## 20261021_sleep-mode` 分节（T-1~T-18，含准备/地基纯逻辑/表盘呈现/状态机编排/外部协议面与音频/收尾六段，六要素齐全、逐条回链 AC 与 TP；可并行组 {T-3,T-4,T-5,T-6}）；跨组件依赖分节：board-moe（T25 分区几何、T26 PWM 背光）、framework（T-164 输入语义）、xiaozhi-service（T40 门控与 TTS 守卫）
- 执行摘要：自检通过——每条 AC 至少 1 个任务覆盖、无孤立任务、并行任务文件范围不重叠、任务引用的接口/清单/NVS 键均在 plan 四份中存在、对照宪法无越界任务（业务语义不沉框架、纯逻辑 host 可测、注释中文）；测试任务与纯逻辑实现任务同批（先写失败用例）
- 下一步就绪：**可进 implement**（建议首批 T-1→T-2 依赖与资产，再 T-3~T-6 纯逻辑并行）

### [implement][converge] 第 3 轮 · 2026-11-01（实现缺口回流 · 主题资源运行期下载落地）
- 触发：现场现象「睡眠模式中背景图片没显示出来」→ 日志 `SleepDial: 资产不存在: /assets/sleep/0/sleep_rain.jpg` → `场景 'rain' 呈现失败（资源缺失/损坏）`。
- 根因：设备端**从未把主题资源下载落盘**——T-4 只落地纯逻辑（其证据行自述「IO 部分（HTTP 下载/写槽/翻槽/NVS）待后续任务接入」），睡眠态只能走 T-25 的纯时钟兜底；服务端侧资源与路由均已就位（六场景 jpg/fxz 齐备且符合 §5.2 格式，`GET /xiaozhi/sleep/download/{scene_id}/{filename}` 可按「场景 + 文件名」取件），缺的是设备端下载落地。
- 用户决策：2026-11-01 在「A 设备端运行期下载 / B 出厂预置 / C 组合」三方案中选定 **A**，并采纳推荐触发时机（睡眠态发现资源缺失 → 后台异步下载，期间纯时钟兜底，到货后热替换）。
- 落盘清单：`specify/spec.md`（F-1 变更记录 + 组件不变量「主题资源不预制 + 下载不阻断」）、`specify/data-model.md`（§5.2 落地形态「成对文件逐文件下载」+ 4:4:4 采样兼容性实测、§5.4 服务端现状回写、变更记录）、`specify/xiaozhi-esp32-embedded2-api.md`（§1.14 下载落地形态与校验口径、§2.6 任务模型、§3.1/§3.2 代码落点、变更记录）、`specify/xiaozhi-esp32-server-api.md`（§1.4 设备端逐文件调用形态，**服务端零改动**）、`specify/integration-test.md`（IP-10 + IT-10 + 覆盖对账表 + 回填测试类）、`tasks/tasks.md`（`## 2026-11-01 增轮` 分节 + T-26）、本报告、`changes/changes.md` 本需求行状态。
- 实现落点：`main/sleep/sleep_theme_download.{h,cc}`（新增：HTTP 4KB 分块下载 → 临时文件 → 校验 → `rename` 落名 → 翻 NVS `sleep_theme_slot` → 回调热替换）、`main/sleep/sleep_themes.{h,cc}`（纯逻辑判定：origin 推导 / 地址拼装 / 备用槽 / JPEG 头解析含 4:4:4 判定 / SFXZ 头校验）、`main/sleep/sleep_app.{h,cc}`（呈现失败且资源缺失 → 后台下载；到货 → 翻槽重绘）、`main/CMakeLists.txt`（源登记）、`test/sleep/test_sleep_theme_download.cc` + `test/sleep/CMakeLists.txt`（host 单测）、`main/test/test_sleep_dial_qemu.cc` + `main/test/test_dh_render_preview_qemu.cc` + `main/test/sleep_test_jpeg.h`（QEMU 目标端用例，测试资源用**服务端真实 4:4:4 底图**）。
- AC 覆盖表（本轮实际落点 → 验证手段）：

  | AC | 本轮落点 | 验证手段与结果 |
  | --- | --- | --- |
  | F-1 AC-9（主题包服务端下发、设备运行期下载后动态可用与呈现） | `SleepThemeDownloader`（下载/校验/落名/翻槽）+ `SleepApp` 触发与热替换 | host 单测 6 例全绿；QEMU 目标端「资源在位 → 背景图真实解码并呈现」PASS |
  | F-1 AC-11（无主题包/离线 → 纯时钟兜底进入） | `ShowDial` 失败分支：纯时钟兜底呈现 + 后台下载；失败**不翻槽**、保留旧主题 | 既有 QEMU 用例（纯时钟兜底）PASS；host 覆盖「失败不翻槽」判定 |
  | F-1 AC-5（资源缺失/损坏不崩溃、部分缺失退静态底图） | 下载校验不通过 → 保留旧槽；动画资源缺失 → 仅静态底图 | host 覆盖 4:2:0 拒收；既有 QEMU 用例（资源缺失降级）PASS |

- 验证记录：① host 单测 `test_sleep_theme_download` 6/6 绿；② QEMU 端到端 UT（`test/boot/run_dh_render_ut.sh`）新增用例 PASS；③ 固件构建（默认板）exit=0。
- 如实登记（未通过/未执行项）：① QEMU UT 中 `sleep_mode_render_task_stops_and_heap_intact_on_release` 与 `sleep_mode_render_task_keeps_rendering_when_not_released` 两例失败——**既有问题**，二者在本轮新增用例之前执行、与本轮改动无因果路径（未触及数字人渲染任务代码），本轮不判 PASS，留待单独排查；② 设备 ↔ 真实服务端**网络下载全链路**未执行（QEMU 无网络，需真机联网）——条件项，升级条件：真机可达服务端时执行；③ `.stpk` 归档形态未切换（服务端打包工具未做，当前走逐文件形态，服务端零改动）；④ 服务端主动推送热更新（T-20）本次未做，本轮只落地「睡眠态按需下载」路径。
- 下一步就绪：待真机验证背景图呈现；若需服务端推送式热更新，走 T-20。

### [implement] 第 4 轮 · 2026-11-07（缺陷修复 · 主题下载基址改为服务端下发地址）
- 触发：运行日志 `sleep: 主题资源下载基址：http://10.0.2.2:8099`；用户纠偏「主题下载由服务器返回地址，怎么还拼接呢」。
- 根因：T-26 落地时设备端在 `SleepApp::Init()` 用项目级 OTA 基址 `CONFIG_OTA_URL` 字符串截取拼出下载 origin——OTA host/port 与资源服务器未必一致（现场 `10.0.2.2:8099` 即 OTA 口径），违背「主题下载地址由服务器下发」契约：服务端 `handle_play` 经 MCP `self.sleep.start` 下发的 `url`（manifest 直链）本就携带真实可达地址，设备却弃之不用、自行拼接。
- 处置（服务端零改动）：① 删除 `Init()` 的 OTA 基址拼接；② `self.sleep.start` 处理器收到服务端 `url` 后从中推导 origin（`scheme://host:port`，复用 `DeriveSleepDownloadOrigin`，输入语义改为通用地址截取）并注入 `SleepThemeDownloader`——`EnterSleep → ShowDial → EnsureThemeDownloaded` 在同一处理器内、于 origin 注入之后执行，下载使用服务端地址；③ 下载地址拼装口径 `<origin>/xiaozhi/sleep/download/<scene>/sleep_<scene>.<ext>` 不变；④ 未收到过服务端地址前 origin 为空 → 不下载，维持纯时钟兜底（F-1 AC-11 不变）。
- 落盘清单：`specify/spec.md`（F-1 变更记录）、`specify/xiaozhi-esp32-embedded2-api.md`（§1.14 基址来源改写 + 变更记录）、`specify/xiaozhi-esp32-server-api.md`（§1.4 调用形态改写 + 变更记录）、`specify/integration-test.md`（IP-10 断言①口径）、`specify/design.md`（变更日志）、`specify/data-model.md`（§5.2 基址来源修正注）、`tasks/tasks.md`（T-27）、本报告、`changes/changes.md` 本需求行状态。
- 实现落点：`main/sleep/sleep_app.cc`（Init 删拼接 / start 注入服务端 origin）、`main/sleep/include/sleep_themes.h` + `sleep_theme_download.h`（注释口径同步）。
- 验证记录：host 纯逻辑单测 `ctest --test-dir /tmp/sleep_host` 6/6 PASS（基址推导纯函数行为未变，用例零改动）；固件构建与 QEMU/真机联网下载全链路本轮未复跑（同第 3 轮条件项登记，待真机验证）。


## board-moe 组件视角

> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

### 第 1 轮 · 2026-10-21（修改 · 关联需求 20261021_sleep-mode）
- 落盘清单：`changes.md` 本需求行（与 sleep 组件同行，不重复建组件索引）；本组件 `spec/spec.md`（REQ→F 映射表追加 REQ-11→F-6；新增 F-6 按键输入（BOOT 手势归一）+ AC-15/AC-16；未闭环候选按键项标记已立 REQ）、`plan/unittest.md`（+TP-16/TP-17）、`spec/checklists.md` 本需求分节（无待澄清项留痕）
- 执行摘要：AI 自查自改 2 轮全过——第 2 轮按 CHK-1 答复「设备无本地音源」将 keymap 由三手势（含双击白噪音切换）裁剪为单击/长按两项，AC-15/16、TP-16/17、checklists 同步；AC 编号顺延 AC-15/16，无撞号
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 CHK-4/6/7 答复闭环后可随主需求进 plan

### 第 2 轮 · 2026-10-22（增轮 · DEC-4 配套 PWM 背光）
- 落盘清单：本组件 `spec/spec.md`（F-4 增补 AC-17：圆形屏背光 0..100 级 PWM 调节 + 框架亮度设置入口覆写）、`plan/unittest.md`（+UT-18）、`spec/checklists.md`（本需求分节补充 PWM 背光落点说明）
- 执行摘要：按「需求变更先改 spec」纪律，DEC-4（brightness 命令落地）采纳推荐后先补板级规格再实现；AC 编号顺延 AC-17（F-4 域，与 F-6 的 AC-15/16 不冲突）
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 clarify/DEC 均已闭环，可随主需求进 tasks


## framework 组件视角

> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

### 第 1 轮 · 2026-10-21（修改 · 关联需求 20261021_sleep-mode）
- 落盘清单：`changes.md` 本需求行（与 sleep 组件同行，不重复建组件索引）；本组件 `spec/spec.md`（F-3 新增 AC-73：板级输入语义集合追加睡眠切换意图一项，事件名映射覆盖、既有语义零改判）、`plan/unittest.md`（+UT-76，覆盖对照表补 AC-73→UT-76）、`spec/checklists.md` 本需求分节（无待澄清项留痕）
- 执行摘要：AI 自查自改 2 轮全过——第 2 轮按 CHK-1 答复「设备无本地音源」将新增语义由两项（睡眠切换/白噪音切换）裁剪为一项（睡眠切换），AC-73/UT-76/checklists 同步；AC-9 设备 EventId 文件计数不受影响（Board 单文件内增 id，不新增设备基类头）
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 CHK-4/6/7 答复闭环后可随主需求进 plan


## xiaozhi-service 组件视角

> **测试追溯指针**：本文件的 `UT-n` 指向 `../plan/unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta，其他受影响组件见各自组件 `spec/<需求ID>_report.md`。

### 第 1 轮 · 2026-10-21（修改 · 关联需求 20261021_sleep-mode）
- 落盘清单：`changes.md` 本需求行（与 sleep 组件同行，不重复建组件索引）；本组件 `spec/spec.md`（F-10 追加睡眠态 TTS 门控指针句，判据归 sleep 组件 F-5/AC-7 单一归宿；F-6 初稿的本地音源入队能力与 AC-52 因 CHK-1 答复撤销，变更记录留痕）、`plan/unittest.md`（UT-10 未落盘即撤销，无新增）、`spec/checklists.md` 本需求分节（无待澄清项留痕）
- 执行摘要：AI 自查自改 2 轮——第 2 轮按 CHK-1 答复撤销本地音源入队能力（睡眠态音乐流走既有下行音频入队通路，无需新能力）；睡眠态 TTS 门控只挂指针句不重复判据（单一归宿）；最终本组件净增量仅 F-10 一句指针 + 一条变更记录
- 下一步就绪：本组件无未闭环 CHK；sleep 组件 CHK-4/6/7 答复闭环后可随主需求进 plan
