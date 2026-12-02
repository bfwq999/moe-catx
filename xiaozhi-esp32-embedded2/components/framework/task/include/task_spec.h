// 任务描述符（六要素）与第三方外部登记声明。
// 真源：framework/specify/data-model.md §10、design.md §5.1。
#pragma once

#include <cstddef>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "task_decision.h"  // TaskDomain / Placement（本头复用其放置域枚举，自包含以避免脆弱依赖）

namespace framework {
namespace task {

// 放置域（见 task_decision.h，三值；实现期按真代码核对修正）
using TaskDomain = task::TaskDomain;

// 关键性：仅由调用方消费，门面只统一上报（CHK-2 定稿）
enum class TaskCriticality : uint8_t {
    kStartupCritical = 0,  // 启动关键：失败由调用方中止
    kOptional = 1,         // 运行期可选：失败降级继续
};

// 任务描述符（六要素）
struct TaskSpec {
    const char* name = nullptr;       // 唯一标识名（监控与总账按名索引）
    size_t stack_bytes = 0;           // 栈字节数
    UBaseType_t priority = 0;         // FreeRTOS 优先级
    BaseType_t core = -1;             // 绑核（-1 = tskNO_AFFINITY 不绑核）
    TaskDomain domain = TaskDomain::kInternalFirst;
    TaskCriticality critical = TaskCriticality::kOptional;
};

// 第三方 78__esp-ml307 外部登记条目（仅进总账，不创建；data-model §10）
struct ExternalTaskEntry {
    const char* name;
    size_t stack_bytes;
};

}  // namespace task
}  // namespace framework
