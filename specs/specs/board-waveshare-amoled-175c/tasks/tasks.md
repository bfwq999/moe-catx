# 任务清单：board-waveshare-amoled-175c（在途）

## 20261101_task-launcher
本需求目标：把本组件既有 2 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 2 个任务创建点经 TaskLauncher::Launch（原值平移：ws_touch（4096B/优先级4/不绑核/内部，waveshare_touch.cc:73）、ws175c_wake（4096B/不绑核/内部，waveshare_wake.cc:68））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 2 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 components/board_waveshare_amoled_175c/waveshare_touch.cc、components/board_waveshare_amoled_175c/waveshare_wake.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1
