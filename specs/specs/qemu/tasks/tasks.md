# 任务清单：qemu（在途）

## 20261117_qemu-wake QEMU 虚拟板本地唤醒真检测 + MultiNet 称呼命令词检测

> 2026-11-18 已交付归档（T8~T15 全部 [x] 完成、交付闸门通过自动合并主干）：任务→AC→证据快照见 `../review/review.md` 20261117_qemu-wake 分节；实现细化 F-CHA-05（统一模型根 v3）/F-CHA-06（detect 仿真边界关断）见 `../specify/design.md` §5.7；AC-18/22 detect 运行级 BLOCKED(sim)（升级条件=真机验收 / qemu 底座 esp-sr 指令仿真回流，I-8.5）；本需求分节按 IMPLEMENT 阶段 C 清除（任务历史查 git：worktree 分支提交 51a7daf2）。

## 20261116_qemu-afe QEMU 板 AFE（AEC 参考通道 + 播放期 barge-in）

> 2026-11-17 已交付归档（T1~T7 全部 [x] 完成、交付闸门通过自动合并主干）：任务→AC→证据快照见 `../review/review.md` 20261116_qemu-afe 分节；实现细化回写 F-9-CHA-01 见 `../specify/design.md` §5/§7；本需求分节按 IMPLEMENT 阶段 C 清除（任务历史查 git：worktree 分支提交 50ce41ad）。

## 20261101_task-launcher
本需求目标：把本组件既有 2 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 2 个任务创建点经 TaskLauncher::Launch（原值平移：qemu_disp（16384B/优先级4/绑核1/内部，qemu_display.cc:241/292）、qemu_repl（16384B/优先级5/绑核0/内部，qemu_console_repl.cc:556））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 2 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 components/board_qemu/qemu_display.cc、components/board_qemu/qemu_console_repl.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1


> 〔2026-11-19 交付归档：本分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务→AC→证据快照见 `specs/changes/20261118_wakenet-switch/review/20261118-wakenet-switch-delivery-evidence.md`，任务历史查 git。〕

## 20261128_speaking-half-duplex-wake QEMU 连带回退
本需求目标：QEMU 板播报期上行抑制对齐主组件、AC-13 作废改写
本需求独立验证：QEMU 播报期上行帧计数 = 0、构建绿；AC-12/14/15 资产不回归
- [x] T16 QEMU 播报期半双工对齐断言 + 构建——随 xiaozhi-service/T69 通用门控生效后，QEMU 板播报期上行 = 0（不再因参考通道能力放行）、思考期 > 0；AC-13 原全双工断言作废改写；AC-12/14/15 参考通道/交织帧资产保留但不参与播报期（↔改写后 AC-13、AC-170）。不变量：QEMU 虚拟设备实现（参考旁路/交织）零改动、旧 QEMU 退化分支不变；文件范围：允许（核验为主）`specs/specs/qemu/specify/spec.md`（AC-13 状态回填）、`xiaozhi-esp32-embedded2/components/board_qemu/qemu_codec.cc`（若需去 AEC 放行分支）；验证命令：QEMU 仓构建 + 固件 moe/qemu 构建 + L1-QEMU UT 复跑；依赖：xiaozhi-service/T69
