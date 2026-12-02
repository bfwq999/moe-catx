# 20261102_moecat-remind 第 5 轮交付证据快照（阶段 C 完工 · 2026-11-14）

> 本文件为第 5 轮范围升级批（`20261113_moecat_remind_b3_device_exec`，DEC-12a~d 用户裁定）
> 的交付证据快照：按「删 tasks 分节与 loop-state 前把任务→AC→证据落 review/」纪律留档，
> 供 ④ 代码审核在合并后的主干复核。过程数据（tasks 分节 / loop-state.json）随交付清除，
> 历史以本快照 + git 提交史为准。

## 1. 批次与范围

- 批：`20261113_moecat_remind_b3_device_exec`（frozenAt 2026-11-14；变更记录 F-CHA-06 / D-CHA-05 / DM-CHA-04 / API-CHA-05 / TC-CHA-03）。
- 范围：设备端三种提醒完整执行（AC-21 番茄钟 / AC-27 自定义提醒升级为交付，AC-41~AC-46 新增）+ 移动端滚轮时间选择器（DEC-10）+ 服务端三族下行接通（AC-40 口径收口）。
- worktree 分支：`xiaozhi-esp32-moecat-remind`（提交链：2ff97fa 冻结 → 97510a7/23eda57 主干同步与对齐 → 5d5ab8d T0-1 → 7b7aa54/6c7a0bd T1 → 3f61adb T2 → 62ab4e1 T3 → d1dfa58 T4 → 97d5e4b T5）。

## 2. 任务 → AC → 证据（第 5 轮 tasks 全量 [x]）

| 任务 | 回链 AC | 证据 |
| --- | --- | --- |
| T0-1 服务端三族下行工具常量 | AC-40/41/44 | 常量与 C-9/C-10 严格一致；test_remind 48 passed |
| T1-1 TimeWheelPicker 滚轮组件 | AC-5/AC-10 结构面 | host 单测 4 用例（结构边界 0-23/0-59、分列回调、选中态往返） |
| T1-2 EditorScreen 滚轮改造 | DEC-10、AC-7~13/24~25/28 | EditorScreen 单测 8 用例改滚轮口径 + IP-1⑥⑦ 适配；remind 域 671 用例全绿 |
| T2-1 番茄钟下行映射 | AC-21/44、AC-40 | IT-5 断言⑥：config/start/stop 下发映射 + 失败不阻断记告警 |
| T2-2 自定义提醒下行收口 | AC-27/41、AC-40 | IT-5 断言③⑤：skip_has_tool=True、C-9 参数形状、槽位回填；静默降级用例按新契约改写 |
| T2-3 就绪 reminder.sync | AC-42 | TestRemindSyncIT（AC-36+AC-42 就绪双同步 / 全量覆盖回填 / 失败不回填）；mcp_handler 钩子接线 |
| T3-1~3-3 固件自定义提醒 | AC-41~43/AC-27 | reminder_core host 16 用例全绿；IT-10 八断言 QEMU 实跑 PASS |
| T4-1~4-3 固件番茄钟 | AC-21/44~46 | pomodoro_core host 8 用例全绿；idf.py build moe PASS；IT-11 六断言 QEMU 实跑 PASS |
| T5 IT-5 扩 + IT-10/11 实跑 + 三端零回归 | AC-40~46 全链 | 见 §3 取证 |

## 3. 阶段 C 六步取证（测试侧）

1. **集成点矩阵缺口**：IP-1~IP-11 缺口 0（integration-test.md「缺口 0」声明复核；本期不做表 AC-31 一项带升级条件）。
2. **IT 测试类逐条定位**：IT-1~IT-8（第 2 轮交付 + IT-5 本轮重写 `TestRemindAlarmDownlinkIT` 6 断言 + `TestRemindReminderSlotDownlink`/`TestRemindSyncIT`/`TestRemindDownlinkAlert` 同批 PASS 55 用例）；IT-9（第 2 轮实跑 31 Tests，本轮同二进制复验 8/8 PASS）；IT-10（`ReminderFirmwareIT`，run_reminder_it10.sh 退出码 0，Unity 45 Tests 0 Failures，8/8 `reminder_it_*` PASS）；IT-11（`PomodoroFirmwareIT`，run_pomodoro_it11.sh 退出码 0，45 Tests 0 Failures，6/6 `pomodoro_it_*` PASS）。
3. **断言未降标准**：IT-5 ⑥断言 / IT-9 ⑧断言 / IT-10 ⑧断言 / IT-11 ⑥断言逐条对得上设计；固件 IT 断言到 littlefs 本体（cJSON 逐字段）+ 状态机迁移（Clock→kPomodoro→main_saved 恢复）+ wire 等待回包层。
4. **装配同构**：IT-10/11 真实固件（-DBUILD_TESTS=1 与交付同源构建）+ 真实 littlefs/NVS/状态机/排程 + 真实共享 QemuDisplayDevice；唯一替身 = 会话网络层（SendUserText）/ 呈现转发（PushServerEmotion）的 app::App 最小派生桩（sim 只替换服务端网络层，未桩固件任何生产逻辑）；时间注入仅 setofday（RTC 虚拟时钟）。
5. **单测断言深度抽核**：滚轮单测断言 accessibilityState 选中态与结构性边界（无越界节点）；server 下行断言到完整参数键集 + server_now_epoch_ms 类型/取值；sync 断言到条目数组逐字段 + 回填落库行。
6. **AC 按号对账**：AC-1~AC-46 中 45 条 grep 命中带号测试（三端）；**AC-31 为 spec.md 行内标注「本期不做」（理由+升级条件齐备）→ waived**。missing/partial/contradicts = 0。

## 4. 缺口四分类与 unrequested 留证（交 ④ 复核）

- missing / partial / contradicts：0 条。
- unrequested（登记不自删，保留理由）：① 番茄钟 pause/reset → self.pomodoro.stop 最小映射（设计未明写四动作到三工具的映射，取最小合理实现，疑点记提交说明 3f61adb）；② application.h SendUserText/PushServerEmotion virtual 化（IT 桩派发所需，生产无派生类行为不变，97d5e4b）；③ design.md §3.1/§3.2/§3.3 参数命名与文件清单笔误按实际落盘收口（C-9/C-10 冻结契约为准，2ff97fa/62ab4e1/d1dfa58）。

## 5. 实跑暴露并修复的生产缺陷（QEMU IT 价值实证）

- **self.reminder.sync 栈溢出**（IT-10 首轮实跑整机重启）：sync handler 的 10×Entry 数组 ×2 + Persist 的 2KB 编码缓冲叠加逼近 8KB mcp_worker 栈顶——真实设备上服务端下发 sync 同样会崩。修复：reminder_app.cc sync 两数组与 reminder_store.cc 编码缓冲堆化（nothrow + 失败按错误返回，AC-41 语义不变）；update/delete 的 snapshot 经验证在预算内未动。修复后 IT-10 全绿。

## 6. 三端零回归证据

- server：test_remind + test_remind_real_link_it **55 passed**；test_alarm 既有 14 条零回归；全量 pytest（排除双树共同既有的 test_clock_package_import 收集缺模块）失败集与 master 对齐（test_db_migration 2 条双树共同既有；test_sleep_real_three_end 全量会话内并发资源竞争 26 errors，单跑 12 全过——非代码问题）。
- mobile：tsc 32 行双树一致（零新增）；web:build 成功；remind 域静态扫描 S-1~S-6 0 命中；全量 686 用例失败集与 master 对齐（MoeCatHeaderIT 全量跑 1 挂为主干既有测试隔离问题，双树同挂；worktree 反而多 4 个全绿新用例）。
- 固件：host 统一入口 run_all_host_tests.sh alarm 模块 4 套件全绿（alarm_core/alarm_ring/reminder_core 16 用例/pomodoro_core 8 用例）；idf.py build moe PASS；L4 静态检查沿用（新任务仅 ReminderApp 播报任务，8KB 片内栈 + Launch 返回值检查，读 flash 任务片内纪律符合）。
- 端口纪律：IT-10/11 UART1 占位 5591/5592（5590-5599 段），未占用 5555/5557；测试库/镜像均临时隔离，测毕自清。


## 7. 缺陷修复轮补记（20261114_remind-timer-callback-fix · 2026-11-14）

- **缺陷**（用户真机报告：提醒配置后到点无响应）：`ReminderApp::OnTrigger` / `PomodoroApp::OnTick` 运行在 esp_timer 回调上下文（~4KB 浅栈任务），却在回调内同步执行重活——在线路径 `SendUserText→StartChat`（会话协商 16KB/24KB 级调用链）真机栈溢出重启；PhaseAlert 表情装载链读 littlefs + codec 阻塞写同理。
- **IT 漏检根因**：IT-10/11 的 ForceTriggerForTest/ForceTickForTest 从 Unity 主任务（大栈）直调，绕过真实 esp_timer 回调上下文——装配同构盲区。
- **修复**（沿 AlarmApp「esp_timer 任务栈浅禁重载」先例）：reminder 重活移入 16KB 片内栈分发任务（在线判定 + 离线播报）；pomodoro 提醒/上行移入 8KB alert 任务（rare-fire），回调内仅匹配/重排/显示原语/Launch。
- **缺陷驱动补测**：IT-10 增 `reminder_it_real_timer_callback`（真实一次性到期，不经 Force seam）、IT-11 增 `pomodoro_it_real_timer_alert`（经生产 Start() 拉起真实 1s 周期节拍）；IT 侧同步断言改有界轮询适配任务化。
- **修复验证**：host alarm 4 套件全绿；idf.py build moe PASS；IT-10 exit 0（45+1 用例）、IT-11 exit 0（**52 Tests 0 Failures**）。
- **提交链**：843a29a（建分支）→ 15f7a1b（修复 + 回归锁）→ 合并主干；worktree 已清理。
- **feedback 候选**：`FB-20261114-remind-timer-callback-discipline`（esp_timer 回调纪律未成规范 + IT Force-seam 装配同构盲区，待用户挑选）。


## 9. 缺陷修复轮补记（20261114_remind-screen-fix · 2026-11-14）

- **缺陷**（用户真机截图报告：番茄钟屏显样式错乱 + 倒计时不走）：① `OnTick` 在 `pomodoro::Tick` 事件分支之后才 `RenderFrame`——阶段未切换时 Tick 返回 false 直接 return，屏幕恒停 Start() 首帧（25:00 静止）；② `RenderFrame` 直绘板级 display **绕过 REQ-22 EmoteView 显示门面**，与 clock/数字人渲染管线并发写帧缓冲（文字截断 + 底部噪声条纹）。
- **像素级复现**：IT 探针（直读帧缓冲）在确定性环境复现两症状——逐行直方图定位「渲染整体落空」（fb 中仅 dh 预览残留帧 + 泄漏 dh 渲染任务在动），进一步定位 shim 门面装配误置 stub 创建守卫内（IT-10 先建 stub → 跳过 → 门面 GetDisplay 恒空）；排查实录留 shim 注释。
- **修复**：运行态每秒 RenderFrame（Tick 仅产出切换/终态事件）+ 经 EmoteView 事务绘制（BeginDraw→原语→EndDraw；表情持有/数字人接管态放弃本拍）+ `esp_timer_start_periodic` 返回值检查（L4）。
- **回归锁**：`pomodoro_it_screen_pixels` 直读帧缓冲像素级断言（整帧纯度 / 顶带中带文字 / 2.2s 倒计时字形变化）。
- **修复验证**：idf.py build moe PASS；host alarm 4 套件全绿；IT-10 exit 0、IT-11 exit 0（**53 Tests 0 Failures**，含 screen_pixels）。
- **提交链**：64bc7553（修复）→ 合并主干 → worktree 清理。
- **纪律对照**：esp_timer 回调纪律与 REQ-22 显示门面均属既有规范被违反（I-4.6 修本次即可，不登记 feedback）；IT 探针残留的诊断代码已收敛进断言消息。
