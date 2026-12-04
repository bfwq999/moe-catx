# 任务清单：ota（在途）

## 20261101_task-launcher
本需求目标：把本组件既有 1 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 1 个任务创建点经 TaskLauncher::Launch（原值平移：ota 任务（16384B/优先级5/不绑核/内部，静态栈+TCB 特例保留原创建方式、经门面登记，行280/286））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 1 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 main/ota/ota_service.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1

## 20261202_device-info-align 第二轮（F-7 升级本体，batchId -03）
本需求目标：设备侧订阅 `ota_trigger` + esp_https_ota 升级本体 + 进度/终态帧。
本需求独立验证：host 单测 + QEMU（no_update/failed 不重启、帧序列）全绿。
- [x] T2 单测先红：AC-19~21 派生落 `test/test_ota/`（防重入/失败不重启/帧载荷纯函数），先跑失败；验收点↔AC-19~21；验证命令 host 定向。
- [x] T3 IT-20 先红：`test/test_ota/test_ota_trigger_it.cc`（accepted 先行/rejected/no_update/失败不重启/帧序列），先跑失败；验收点↔IP-20/IT-20；验证命令 QEMU 定向。
- [x] T4 实现入口+本体：`main/ota/` 命令触发入口 + `ota_upgrade.cc`（esp_https_ota 下载/校验/写分区/重启，共享 worker 红线），消费 firmware.url；验收点↔AC-19/20；依赖 T2/T3；验证命令 host+QEMU。
- [x] T5 上报策略+回填：`main/ota/include/ota_report_policy.h/.cc` 纯函数构造三类上行帧，回填 IT-20 测试类；验收点↔AC-21/IP-20；依赖 T4；验证命令全绿+回填。
