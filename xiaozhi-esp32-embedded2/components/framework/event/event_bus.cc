// 事件总线单例定义（REQ-30）：全局唯一取用点，取代「在装配阶段注入总线指针」的方式。
//
// 语义边界：本文件只负责「唯一实例 + 取用点」；总线能力（多订阅者、载荷拷贝、背压、
// ISR 投递）仍由 EventBus 抽象与 EspEventBus 实现承载，未作任何改动（REQ-14）。

#include "event_bus.h"

#include "esp_event_bus.h"

namespace framework {

EventBus& EventBus::Instance() {
    // 函数内静态（Meyers 单例）：首次取用时构造、C++11 起线程安全、进程内唯一。
    // 默认参数与改造前主工程装配一致：队列 32 / 专属 task "fw_evt" / 优先级 5 / 栈 16384
    // （事件循环带专属 task ⇒ 订阅回调串行执行、无并发）。
    // 栈 4096 → 16384（20261027 修正）：接管数字人主题的分段装载（fopen + 流式读 5MiB
    // + cJSON 解析）在状态变更回调里同步执行，4KB 栈会溢出崩溃；放宽到 16KB 仅为止血，
    // **正确做法是把重型加载移出事件任务（异步化到数字人渲染任务），列为待重构债**。
    static EspEventBus bus;
    return bus;
}

}  // namespace framework
