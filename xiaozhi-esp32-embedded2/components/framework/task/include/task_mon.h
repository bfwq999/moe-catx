// 常驻任务栈水位监控（F-9 / AC-77）。
// 真源：framework/specify/design.md §5.1、data-model.md §10（Kconfig 四键）。
#pragma once

namespace framework {
namespace task {

// 启动常驻监控任务（自持自登记经 Launch）。
//   - 周期（CONFIG_XZ_TASK_MON_PERIOD_MS）采样已登记任务高水位标记与片内/PSRAM 双堆水位；
//   - 低于 CONFIG_XZ_TASK_MON_*_MIN_BYTES 输出告警日志并节流（同域告警仅在新进入低水位时输出一次）；
//   - PSRAM 域不存在（QEMU 无 PSRAM）时该段自动失效不误报；
//   - 采样不加锁于被监控任务、不阻塞其行为（只读 high-water-mark 与 heap_caps 快照）。
// 应在框架启动早期（App::Init 默认装配）调用一次；CONFIG_XZ_TASK_MON_ENABLE=n 时为空操作。
void StartTaskMonitor();

}  // namespace task
}  // namespace framework
