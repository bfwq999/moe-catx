# tasks.md — wake 任务清单（按需求 ID 分节）

> **测试追溯指针**：本清单验收点中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_wake/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。**T 编号沿用旧 `specs/wake/tasks.md` 原号（T1~T52 不重排、不占用）**，本迁移轮新建任务自 **T53** 起；V1~V6 为旧测试计划原号（对应 TP-1~TP-6，见 `plan/unittest.md` 编号说明），本节沿用同一批 V 号。

## 历史轮归档（2026-09-22 ~ 2026-09-28，旧四文件时代的已闭环工作）[converged]

> 旧 `specs/wake/tasks.md` 的 A~J 分轮任务按轮归档于此，逐条对应现 spec 的 F/AC 现状；每轮 VERIFY 明细见 `review/review.md` 与 `specs/changes/20261020_wake/20261020_wake_report.md`。**旧任务文本中的路径/符号（`main/wake/`、`xiaozhi_service.*`、`EmoteId`/`SetEmote`、`kEmoteChanged`、`clock_view.*`）为当轮历史事实，现对应关系见 `plan/xiaozhi-esp32-embedded2-api.md` 开头废止对照表，不回溯改写。**

- [x] **T1~T5 一期 A·框架层**（REQ-2/3/18 → F-1）：新增唤醒检测设备抽象（含载荷结构与"只报硬件事实"边界注释）、采集接口追加、设备取用点默认空指针、唤醒事件基声明与定义、事件名字面映射（运行日志判定的可观测性前置）。VERIFY PASS（2026-09-23，V1 构建 0 + V5 静态分层）。
- [x] **T6~T7 一期 B·板级**（REQ-3/4/6 → F-1）：两款板各落一份**降级实现**（可用性恒假、开关空操作、永不产事件）+ 板内声明与聚合覆写 + 构建源登记。VERIFY PASS（V1/V2 两板构建 0）。
- [x] **T8~T16 一期 C·应用层**（REQ-4~16 → F-2/F-3/F-4）：应用事件枚举与会话服务改造、唤醒反馈与唤醒服务实现、30s 暂态表情回退定时器与取消点、检测开关随状态、状态机唤醒方向判定与失败回落分支、应用主类收敛入口与装配、构建清单调整。VERIFY PASS（V1/V5；V3/V4 运行项转待用户侧，本组件至今未闭环）。
- [x] **T18~T21 合并重构 D-wake-merge**（2026-09-25 → F-3/F-4）：唤醒响应上提到会话启动函数统一承担（本地反馈/上报/三分支/打断/暂态回退），删除独立反馈模块；顺带修复"引用了不存在的服务接口导致整文件编译不过"的历史断链，改用真实采集接口。VERIFY PASS（V1 构建 0）。
- [x] **T22~T26 收编重构 D-wake-absorb**（2026-09-25 用户拍板"彻底移除独立唤醒目录" → F-2）：表现端口并入会话模块、归一与检测开关并入应用主类、删除整个唤醒目录与构建条目、清理过时注释、V1 复跑。VERIFY PASS（V1 bin 0xfd620 + V5：旧符号仅存历史注释、`EmitWakeRequest` 两来源各 1 处调用）。
- [x] **T27~T30 会话态基线表情 D-wake-neutral**（REQ-19 / AC-19 → F-5）：两处进真实会话兑现点呈现中性基线 + 取消残留回退；顺带修复"再唤醒不复位空闲计时器"（纯 bug，豁免 spec，历史偏差记录留台账）。VERIFY PASS（V1 + AC-19③ 静态互斥走查；AC-19①② 运行项转待用户侧）。
- [x] **T31~T33 删冗余归一事件 D-wake-direct**（2026-09-25 → F-2/AC-5 当轮判据修订）：删除归一应用事件与载荷，收敛入口改为直接调用会话启动（**该语义后被 2026-10 状态编排改造推翻，见 plan 偏差①与 checklist DEC-1**）。VERIFY PASS（V1 bin 0xfcfb0；残留符号扫描 0 命中）。
- [x] **T34~T35 会话未就绪先重协商 D-wake-renegotiate**（REQ-20 / AC-20 → F-4）：不可用分支改为先尝试重新协商、发送失败才判失效；挂起监听占位覆盖再唤醒早退路径。VERIFY PASS（V1 + AC-20 静态侧；根因由服务端日志佐证）。
- [x] **T37~T42 表情文字上屏 D-wake-emote-screen**（2026-09-26，REQ-21 初版 / AC-21 初版）：引入呈现指令事件与表情枚举、新增共用表情视图组件做文字绘制、待机视图做抑制/恢复、装配与构建登记。VERIFY PASS（V1；AC-21 静态与副作用核对；V2 本轮未重跑；V6 运行项转待用户侧）。**该轮手段被下一轮推翻**（钟表应用不得识别表情名、不得有跨应用呈现事件），本体后经 T43~T47 拆除。
- [x] **T43~T48 表情呈现重构：共用视图门面 D-wake-view**（2026-09-28，REQ-21 修订 / REQ-22 / AC-22 → F-6）：门面升级为全画面唯一写者（互斥量短临界、表情持有与释放）、删除呈现指令事件与表情枚举、会话侧改按名呈现并在停会话时释放、待机侧删表情感知改走绘制事务、应用主类补 getter。VERIFY PASS（V1 bin 0x130a20 分区余 70%、AC-21/AC-22 静态走查 + grep 判定、V5 framework/板级零触碰；V2 未重跑；V6 转待用户侧）。

## 20261020_wake 结构迁移 + 实现对齐

- [x] **T53 五件套落位**
  - 做什么：建 `spec/`（spec.md：REQ→F 映射表 + F-1~F-6 + P-1~P-3 + SC + 基线 + 工程约束 + 验收原则 + 验证状态汇总；unittest.md：TP-1~22；checklists.md 迁移占位）+ `plan/`（plan.md / data-model.md / xiaozhi-esp32-embedded2-api.md / quickstart.md / checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json`。
  - 产物：上述 10 份文件。判据：文件齐套、路径为 `specs/specs/wake/**`。
  - 覆盖：全组件组织口径。依赖：无。验证手段：目录清单核对 + 交叉引用可达（引用一律用 `specs/specs/<组件>/` 新路径）。
  - **状态：done（2026-10-21）。**
- [x] **T54 实现对齐核实（代码为事实源逐项核对，只读）**
  - 做什么：对唤醒链路 8 处漂移取证（入口→启停改写、失败出口无生产者、表情/提示符号换代、换板判据范围、呈现运行锚点不可观测、状态迁移日志格式、事件枚举序号、能力查询无消费者），并核实"有需求无实现"（REQ-1 真检测）与"有实现无在册"（唤醒词透传、绑定前置 wake 侧、离线停留与超时回退、第三类板零分支降级）。
  - 产物：`../specify/xiaozhi-esp32-embedded2-api.md` §4 偏差①~⑧ + spec 新增 AC-23~AC-27 + data-model §1~§5 重建。
  - 覆盖：AC-5/11/15/19/20/21 判据修正。依赖：T53。验证手段：grep/read 取证记录（命中数与"须为空"清单）逐条对应偏差；不改代码、不跑构建。
  - **状态：done（2026-10-21）。**
- [x] **T55 交叉一致性对齐**
  - 做什么：核对 wake 侧条目与 `specs/specs/xiaozhi-service/`（F-7/AC-19 启停编排、F-8/AC-32/33/35 绑定前置）与 `specs/specs/digital-human/`（F-4/AC-5/AC-40 会话全程接管）口径一致；引用判据处一律指向对方组件而非本地重写；确保唤醒侧条目**不出现直接拉起会话的装配语义**。
  - 产物：spec F-2 正文与 AC-24/AC-25、P-1、`../specify/design.md` §3 交叉口径段。
  - 覆盖：AC-5, AC-24, AC-25。依赖：T54。验证手段：`grep -n "StartChat" main/application.cc` 命中 2 处且**均为过期注释、代码调用 0 处**（现码事实，命令见 `../specify/quickstart.md`）+ spec 全文无"直接调会话启动"类表述 + 引用路径逐条可打开。
  - **状态：done（2026-10-21，自证 PASS）。**
- [x] **T56 旧文件矛盾留痕校正**
  - 做什么：登记并校正旧四文件的自相矛盾（front-matter 计数与正文不符、`updated` 字段落后于 Changelog、分期表述与追加轮并存、design 保留已废止章节、REQ 号跨组件歧义、T49~T52 未勾选而其效果已在码、T52 判据与实际相悖、旧状态文件路径与 `current_step` 停滞）。
  - 产物：`../specify/checklists.md` 末段 + `review/review.md` 校正小节 + `.loop-state.json` `migration_note`/`contradictions` 字段。
  - 覆盖：无（文档一致性）。依赖：T53/T54。验证手段：逐条与旧文件对照（只读，不编辑旧文件）。
  - **状态：done（2026-10-21）。**
- [x] **T57 台账与索引收口（本轮不执行，交人工/后续收口轮）**
  - 做什么：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径；旧 `specs/wake/` 四文件 + `.loop-state.json` 的处置裁定。
  - 判据：三处索引 + 旧目录处置记录。依赖：T53~T56。验证手段：索引行核对。
  - **状态：done（2026-10-21 主会话收口轮）。**三处索引已改指 `specs/specs/wake/` 并登记 `20261020_wake` 台账行（含缺失的 `20261020_wake_report.md` 由主会话按 review/requirement 留档补写）；旧 `specs/wake/` 五文件经 `git ls-files` 确认全部处于 git 历史后从工作区删除。V5 构建回归不属本条判据，仍在未闭环节（V5）。

## 未闭环与下轮目标

- **V1 `kWakeFailed` 死路径处置裁定（checklist DEC-3）**：需人工在候选 A（保留现状并删除死代码 + 过期注释）与候选 B（恢复"失效即回退"，须先复核历史缺陷"会话界面闪现即被钟面覆盖"是否已以他法解决）之间选定。落码轮须同步回写：spec F-4/AC-11/AC-15/AC-26、`api.md` 偏差②、`data-model.md` §1 事件表。**本轮不动代码。**
- **V2 运行级 AC 全部待用户侧（TP-3/4/5/6 及派生，历史 V3/V4/V6）**：AC-2/6/7/8/10/12/13/14/15/19/20/21/25 的运行时侧自 2026-09-23 起即"待用户侧回贴日志"，迁移轮按现码锚点重述了期望日志序列（`plan/quickstart.md` §6），需在空闲虚拟板实例（AI 用 5590–5599）+ 服务端可达/不可达两场景下逐支观测后判定；环境不满足记 `SKIPPED(env)`。
- **V3 二期真检测（T17 / AC-18 / UT-20）**：仍未落地——真机板接入音频前端与唤醒词模型（依赖/模型/采样率/PSRAM 全落板级组件），据实返回可用性并在命中时产唤醒事件；框架与应用层零改动为其验收前提（AC-4/AC-23/AC-27 已把该契约钉住）。落地时须一并裁定"能力查询是否引入应用层消费点"（`api.md` 偏差⑧）。
- **V4 代码注释漂移清理（随 V1 顺带做，非 AC 判据）**：应用主类内两处"直调会话启动"字样（`main/application.cc` 分支注释与收敛入口段落标题）、会话侧对失效期语义的"投失败事件回待机"注释（`include/xiaozhi_app.h`）均与现实现不符；另 `include/xiaozhi_app.h` 中提示名转换函数声明重复两处。本轮只登记，落码轮处理。
- **V5 构建回归（T57 收口时执行）**：本组件历史上 V2（1.75C 切板）自 2026-09-23 后未再重跑，多轮标注"统一复验时补跑"；AC-17/AC-4/AC-27 的构建面须在一次收口内两板（含第三类板）复跑。**迁移轮为纯文档改动，未执行任何构建，历史构建值照旧留档。**
- **V6 可测性改进候选（非判据）**：把"唤醒方向判定"与"C 轴三分支选择"抽为零依赖纯函数走 host ctest（`plan.md` §4 说明项），随后续功能改动顺带做。
- **V7 旧目录处置**：已闭环（2026-10-21 主会话收口轮，随 T57 执行）——`specs/wake/` 经 git 历史确认后删除，三处索引改指新路径。

## 20261025_wake-model（REQ-23 / AC-28 · 本地唤醒模型出厂预置）

本需求目标：运行日志 `wake model not found: /assets/wake_word` → 模型权重从未进 assets 分区。按 sdkconfig 启用模型打包 srmodels.bin 置于 `main/assets/wake_word`（资源文件 + moe 分区扩容归 board-moe REQ-17 联动，见该组件 tasks）。
本需求独立验证：AC-28① 打包格式解析 + ② moe 构建（assets 镜像含模型、不超限）+ ③ 运行级用户侧（条件项）。

- [x] T58 打包并落盘唤醒模型资源：esp-sr 官方 `model/movemodel.py -d1 sdkconfig_moe -d2 managed_components/espressif__esp-sr -d3 /tmp` 生成 `srmodels.bin`，复制为 `main/assets/wake_word`（单文件、无扩展名）。输入：sdkconfig_moe 启用模型清单；输出：`main/assets/wake_word`（292,609 B）；不变量：零代码改动、`kModelPath` 不变；验收点：↔ AC-28①；文件范围：`main/assets/wake_word`（新增）、`main/assets/README.md`（布局表补行）；验证命令：Python 打包格式解析断言。依赖：board-moe REQ-17 分区扩容先行（构建级）
  - 进展（2026-10-25）：DONE——模型 `wn9l_nihaoxiaozhi_tts3` 打包含入，解析断言 PASS（model_num=1、wn9_data/wn9_index/_MODEL_INFO_ 齐备）。
- [x] T59 moe 构建 + assets 镜像验证：`idf.py -B build_moe build` 退出码 0，assets 镜像生成成功且含 `wake_word`。验收点：↔ AC-28②；依赖：T58。文件范围：无码改。
  - 进展（2026-10-25）：DONE——`Project build complete`，assets 镜像按扩容后几何生成成功；运行级（③）待用户烧录复核，记条件项。

## 未闭环与下轮目标（20261025_wake-model 增量）

- AC-28③ 运行级：用户烧录后复核启动日志（无 `wake model not found`、srmodel 加载成功锚点、`IsAvailable=true`）——环境不可达记条件项，不判 FAIL。
- AC-18（二期真检测运行闭环）：模型资源就绪后，真机说出唤醒词 → `[wake] detected` 的端到端运行级仍属后续轮（依赖麦克风采集链路真机验证）。

## 20261028_specs-rewrite
- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md）；unittest.md 按 IP/IT 改写；api/ui 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- 说明：20261025_wake-model_report.md 与 changes 台账同名文件不一致，移入 review/appendix_* 留档；checklists 保留既有待裁定项 DEC-3（如实留痕，非本轮新增）。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。


> 〔2026-11-19 交付归档：本分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务→AC→证据快照见 `specs/changes/20261118_wakenet-switch/review/20261118-wakenet-switch-delivery-evidence.md`，任务历史查 git。〕

## 20261128_speaking-half-duplex-wake 播报期开检测
本需求目标：会话态 TTS 播报二级态开板级裸麦 wake 检测，命中走待机唤醒语义
本需求独立验证：播报态 `[wake] detection=on`、其余会话子态 off；命中 `[wake] detected` + abort(wake_word_detected)；moe 构建绿
- [x] T60 检测白名单开播报态 + data-model 同步——`App::DetectionEnabledFor` 开集合增 `kAiChatting` 播报二级态（其余会话子态仍关），`wake/specify/data-model.md` 状态表同步（↔AC-30、AC-173）。不变量：AC-16 其余态判据零变更、空设备早退不变；文件范围：允许 `main/application.cc`、`specs/specs/wake/specify/data-model.md`；验证命令：moe 构建 + grep `[wake] detection=` 日志锚点；依赖：无
- [x] T61 收敛入口语义回退核验——播报期命中后复用待机 `EmitWakeRequest` 路径（abort(wake_word_detected)+本地反馈+listen.detect+重走 StartChat），20261125「不重走/不反馈」分支作废，与 xiaozhi-service/T73 对接（↔AC-30、AC-172）。文件范围：允许 `main/application.cc`（与 xiaozhi-service/T73 协调，串行）；验证命令：moe 构建 + 静态 grep（收敛入口调用点唯一）；依赖：T60
- 依赖顺序：T60→T61→（xiaozhi-service/T73）
