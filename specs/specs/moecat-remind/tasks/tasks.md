# 任务清单：moecat-remind（在途）

## 20261130_remind-voice-loop 闹钟提示词角色设定化 + 在线循环叫床

本需求目标：三类到点在线提示词改角色设定风格（AC-37/42/45），闹钟在线叫床新增设备端真循环——15s 重发、上限 5 分钟、唤醒词/触摸判停、失败回退离线响铃（AC-47）
本需求独立验证：固件 host 单测全绿（AC-47 判停纯函数 + AC-37/42/45 文案口径）+ `idf.py build` EXIT=0 + IT-9/10/11 QEMU 实跑全 PASS（含 IT-9 断言⑨⑩）

- [ ] T1 循环判停内核纯函数（header-only 零依赖内核 `alarm_loop.h`）+ host 单测先红
  - 输入: design.md §3.5 判停口径（15s 节奏 / 5 分钟上限 / 唤醒词·触摸·上限三判停）；输出: `AlarmLoopPolicy` 纯函数（OnResendTick(now_ms)→{Resend|Stop} / OnUserRespond()→停 / OnResendFail()→回退离线）+ 节奏/上限常量；不变量: 零 IDF 依赖、同一时刻单活跃循环、判停后步进恒 Stop；验收点: ↔ AC-47；文件范围: 允许 `main/alarm/include/alarm_loop.h`、`test/alarm/test_alarm_loop.cc`，禁止其它目录；验证命令: host ctest alarm_loop 套件
  - 依赖: 无（测试先行：先跑失败、T3 实现接线后转绿——T1 的纯函数本体实现与单测同任务交付，单测即验证本体）
- [ ] T2 三类角色设定提示词模板改造（固件文案单点）
  - 输入: design.md §3.4 模板终稿；输出: `alarm_app.cc` 叫床模板「你现在是一个闹钟，现在时间到了，请元气满满地大声叫主人起床(+label)」、`reminder_app.cc`「你现在是提醒助手，到点了，请提醒主人：(+content)」、`pomodoro_app.cc` 三阶段角色设定模板；不变量: 文案常量仍落各应用实现单点、发送路径（SendUserText）零改动、屏显/离线路径文案零改动；验收点: ↔ AC-37 / AC-42 / AC-45（文案口径）；文件范围: 允许 `main/alarm/alarm_app.cc`、`main/alarm/reminder_app.cc`、`main/alarm/pomodoro_app.cc` 及其既有测试中的文案断言；验证命令: host ctest alarm/reminder/pomodoro 套件
  - 依赖: 无
- [ ] T3 AlarmApp 在线循环接线（15s 周期 esp_timer + SubmitUrgent 前插重发 + 判停接线）
  - 输入: T1 的 `AlarmLoopPolicy` + 既有 DispatchLoop 在线分支；输出: 首叫成功启动循环（周期 esp_timer 15s，回调只做代数校验+判停+SubmitUrgent 前插投递）、唤醒词/触摸事件停循环、上限静默收尾、重发失败回退 FireRinging 离线路径、新到点停旧起新、单次闹钟 fired_once_ 口径保持；不变量: esp_timer 回调浅栈纪律（不跑 SendUserText）、响铃态（kAlarmRinging）路径零改动、同一时刻单活跃循环；验收点: ↔ AC-47（host 侧单测经判停纯函数与循环状态机覆盖）；文件范围: 允许 `main/alarm/alarm_app.cc`、`main/alarm/include/alarm_app.h`；验证命令: host ctest alarm 套件 + `idf.py build`
  - 依赖: T1, T2
- [ ] T4 IT-9 断言⑨⑩ QEMU 落地（shim 桥扩展 + C 测试体新用例）并实跑
  - 输入: integration-test.md IT-9 断言⑨⑩；输出: `test_alarm_it_shim.cc` 桥新增循环步进/判停观察口（真实 esp_timer 经代数校验 + 判停纯函数步进，时间注入走 settimeofday/墙钟）、`test_alarm_firmware_it.c` 新增 2 用例（15s 重发节奏+上限静默停 / 唤醒词·触摸停循环）；不变量: 不桩生产逻辑、时间注入仅走 RTC 虚拟时钟；验收点: ↔ IP-9 / IT-9 断言⑨⑩；文件范围: 允许 `main/test/test_alarm_it_shim.cc`、`test/alarm/test_alarm_firmware_it.c`、`main/test/CMakeLists.txt`；验证命令: `test/boot/run_alarm_it9.sh`（QEMU）
  - 依赖: T3
- [ ] T5 全量回归 + 证据回填
  - 输入: T1~T4 完成；输出: host 4 套件全绿 + `idf.py build` EXIT=0 + IT-9/10/11 三脚本 QEMU 实跑全 PASS + integration-test.md 测试类回填 + tasks 勾选与证据；不变量: IT-10/IT-11 零回归（模板文案断言随 T2 适配）；验收点: ↔ 全部 AC + IP-9/10/11；文件范围: 允许 `specs/specs/moecat-remind/specify/integration-test.md`、`specs/specs/moecat-remind/tasks/tasks.md`；验证命令: run_alarm_it9.sh / run_reminder_it10.sh / run_pomodoro_it11.sh
  - 依赖: T4

依赖顺序：T1 → T2 → T3 → T4 → T5（T1/T2 文件不重叠可并行）
