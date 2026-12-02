// DecidePlacement 定义：纯逻辑，无 FreeRTOS / ESP 依赖，host 单测可直接链接（AC-76）。
#include "task_decision.h"

namespace framework {
namespace task {

Placement DecidePlacement(TaskDomain domain, size_t stack_bytes,
                          size_t internal_free, size_t psram_free) {
    const bool internal_ok = internal_free >= stack_bytes;
    const bool psram_ok = psram_free >= stack_bytes;
    switch (domain) {
        case TaskDomain::kInternalFirst:
            if (internal_ok) return Placement::kInternal;
            if (psram_ok) return Placement::kPsram;
            return Placement::kFail;
        case TaskDomain::kPsramFirst:
            if (psram_ok) return Placement::kPsram;
            if (internal_ok) return Placement::kInternal;
            return Placement::kFail;
        case TaskDomain::kPsramOnly:
            if (psram_ok) return Placement::kPsram;
            return Placement::kFail;
        default:
            return Placement::kFail;
    }
}

}  // namespace task
}  // namespace framework
