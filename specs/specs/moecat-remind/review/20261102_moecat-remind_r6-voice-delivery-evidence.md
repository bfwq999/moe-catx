# 交付证据快照：moecat-remind 第 6 轮 `20261114_remind-voice_fix`（DEC-13 播报形态升级）

> 需求 `20261102_moecat-remind` 增量 · 分支 `xiaozhi-esp32-moecat-remind`（worktree `/home/leiyf/esp/xiaozhi-esp32-moecat-remind`）· 冻结批 `20261114_remind-voice_fix`（F-CHA-07 / D-CHA-06 / TC-CHA-05，状态 `done`）· 2026-11-14
> 范围：仅 `xiaozhi-esp32-embedded2` 固件与 IT 断言；`xiaozhi-esp32-server`、`xiaozhi-esp32-mobile` 零改动（`git diff --stat a46636e7..HEAD -- <两目录>` 为空）。

## 1 任务清单

`tasks/tasks.md` 本需求分节 T6-1~T6-7 全部勾销后按阶段 C 清空；提交链：`eab791b7`（SPEC 出口收口）→ `bbbeaa7d`（阶段 A 派生任务）→ `8364e662`（T6-2~T6-6 实现 + 测试）→ `67aa6ba7`（T6-6 缺陷修复）→ 阶段 C 归档提交。

## 2 AC 按号对账（本轮受影响）

| AC | 判据 | 证据 | 状态 |
|---|---|---|---|
| AC-27 | 自定义提醒到点离线统一嘀嘀嘀 + 屏显文字 | `reminder_app.cc` 回退 `kToneBeep`；`reminder_it_online_offline_paths` PASS | covered |
| AC-37 | 闹钟到点响铃 / 提示音 / 状态迁移 | `alarm_app.cc` 16KB 分发任务 + `kAlarmRinging`；`alarm_it_ring_on_fire_tone_and_state` PASS | covered |
| AC-42 | 自定义提醒在线语音提醒（DEC-13） | `reminder_app.cc` `SendUserText(content)`；`reminder_it_online_offline_paths` PASS（`notify_sends+1`） | covered |
| AC-45 | 番茄钟阶段结束在线语音提醒（DEC-13 扩展） | `pomodoro_app.cc` 人文关怀模板 + 离线 `PhaseAlert` 回退；`pomodoro_it_phase_switch_alert_and_uplink` PASS | covered |
| AC-46 | `evt:pomodoro` 上行帧两路径均发送 | IT-11④ / `pomodoro_it_real_timer_alert` PASS（`uplinks+1` 严格断言） | covered |
| AC-38 / AC-39 / AC-21 | 贪睡 / 触摸关闭 / 屏显每秒重绘不回归 | `alarm_it_snooze_once_then_round_ends`、`pomodoro_it_screen_pixels`（像素级锁）PASS | covered |
| AC-1~26, AC-28~36, AC-40~44 | 前 5 轮与两轮真机缺陷修复覆盖 | `review/20261102_moecat-remind_r3-device-exec-evidence.md`；本轮 host 4 套件 + 全量 UT 53 Tests 0 Failures 零回归 | covered |
| AC-31 | app WS 多端推送 | 本期不做，带升级条件留档 | waived |

带号可 grep：`AC_27_37_42_45_tone_beep_render_offline`（`test/alarm/test_alarm_ring.cc:218/251`），其余 AC 号见既有 host/IT 用例注释。

## 3 机器证据

- host：`bash test/run_all_host_tests.sh alarm` → alarm 4 套件全绿，新增 `AC_27_37_42_45_tone_beep_render_offline` PASS。
- 生产构建：IDF v6.0.2，`idf.py build`（BOARD=moe）→ `Project build complete`，EXIT=0。
- QEMU IT：三条 IT 共用全量 UT 二进制，以 `test/boot/run_pomodoro_it11.sh` 最终复跑为统一证据 → `53 Tests 0 Failures 0 Ignored`；IT-9 八例 `alarm_it_*`、IT-10 九例 `reminder_it_*`、IT-11 八例 `pomodoro_it_*` 全 PASS；脚本 EXIT=0。端口 5590 / 5591 / 5592（5590–5599 纪律段，未占 5555 / 5557）；QEMU 进程测毕清理，无残留。
- 首次实跑：IT-9 / IT-10 汇总 `53 Tests 1 Failures`（同二进制数字人/睡眠用例为 QEMU 显示环境既有失败，脚本按既有口径不误判）；IT-11 首次 `pomodoro_it_real_timer_alert` FAIL → 两次修复循环 → 最终 0 Failures。

## 4 缺陷驱动补测与修复（先红 → 转绿）

- 现象：IT-11 `pomodoro_it_real_timer_alert` 期望 `uplinks=uplinks0+1`（3），现场 `alerts=5 uplinks=2 notify=3 ticks=5 trans=5`（首次）、`alerts=5 uplinks=4 notify=4 ticks=5 trans=5`（第一次修复后）。
- 根因：前序用例 DEC-13 离线嘀嘀嘀（1.44s codec 写）的异步 alert 任务延迟上行混入基线；且按异步 `phase_alerts` 轮询期间 1s 周期节拍跑数拍，在固定墙钟注入下累积额外阶段切换。属测试装配泄漏，非生产逻辑缺陷、非断言过严。
- 修复（`test/alarm/test_pomodoro_firmware_it.c`）：用例开场 `stop` + `pomodoro_it_app_pause()` + 2s 收敛等待；改按真实 `pomodoro_it_ticks()` 第一拍到达即 `Pause()`；`pomodoro_it_screen_pixels` 收尾补 pause 防泄漏；断言仍严格 `alerts+1` / `uplinks+1`，未放宽任何判据。
- 结果：先红（`/tmp/pomodoro_it11.LV4pX4.log`、`/tmp/pomodoro_it11.zR0cil.log`）→ 转绿（`/tmp/pomodoro_it11.8EgS5g.log`，`53 Tests 0 Failures 0 Ignored`）。

## 5 零回归与装配同构核验

- server / mobile 本轮零改动（静态 diff 为空）。worktree 内未激活 conda `esp` 环境、未安装 `node_modules`，定向 pytest / jest **未实跑**（环境缺口，如实记录，非代码失败）；主工作区 master 已含其它需求改动，不以其结果替代本轮基线。
- 装配同构：IT 为真实 ESP-IDF 固件 + fork QEMU，经真实 littlefs / NVS / 状态机 / esp_timer 回调路径；Force seam 仅作边界，另保留 `reminder_it_real_timer_callback`、`pomodoro_it_real_timer_alert` 两条真实回调回归锁。
- 构建副产物 `sdkconfig_qemu`（IDF 自动追加的 Unity 默认 Kconfig 段）两次还原，未入库。

## 6 阶段 C 收口

- 变更记录 F-CHA-07 / D-CHA-06 / TC-CHA-05 状态回写 `done`；批次 ID 统一 `20261114_remind-voice_fix`（原 `spec.md` 连字符写法与其余三处分裂，已统一并留痕）；`integration-test.md` 头部状态回填本轮实跑。
- `loop-state.json` 删除（等同 `codeLocation.state=merged`）；`tasks/tasks.md` 本需求分节清空；台账状态置回「已交付」。
- SPEC 回补（I-4.1 / I-4.4.1）：`design.md` §3.4 播报形态正文（原冻结提交只写变更记录、正文缺失）、`integration-test.md` TC-CHA-05 变更记录（原引用 `TC-CHA-04` 与第 4 轮撞号）、IT 回填结论不超前实跑。
- feedback 候选（均「待挑选」，未擅自回补 skill）：`FB-20261114-remind-spec-section-naming-drift`（本轮登记）、`FB-20261114-remind-spec-naming-drift`、`FB-20261114-remind-timer-callback-discipline`（既有）。

## 7 遗留与下一步

- ④ 代码审核、⑤ 用户验收测试在合并后主干进行（本轮不含这两节点）；`testcases.xlsx` 未生成。
- AC-31 waived 带升级条件留档；在线语音的实际听感 / 真机麦克风与网络条件下的会话协商待真机 UAT。
- `sdkconfig_qemu` Unity 段为 IDF 构建自动追加，后续跑 IT 会再次出现，收口时按本轮做法还原即可。
