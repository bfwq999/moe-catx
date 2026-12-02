// 放置域决策纯函数（无 FreeRTOS 依赖，供 host 单测 AC-76 直接调用）。
// 真源：framework/specify/design.md §5.1、data-model.md §10。
#pragma once

#include <cstddef>
#include <cstdint>

namespace framework {
namespace task {

// 放置域枚举（与 TaskSpec::domain 严格一致）
enum class TaskDomain : uint8_t {
    kInternalFirst = 0,  // 片内(8bit可执行)优先，失败回退 PSRAM
    kPsramFirst = 1,     // PSRAM 优先，失败回退片内（仅 fw_ws_conn 现有语义）
    kPsramOnly = 2,      // 仅 PSRAM，不回退（dhuman / moe_wake）
};

// 决策结果
enum class Placement : uint8_t {
    kInternal = 0,  // 落片内（MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT）
    kPsram = 1,     // 落 PSRAM（MALLOC_CAP_SPIRAM）
    kFail = 2,      // 两域均不足，创建应失败上报
};

// DecidePlacement：给定放置域与两域可用量，决定落点或失败。
//   - internal_free / psram_free：调用方传入的「当前可用字节」（含 largest-block 口径由调用方选定）
//   - stack_bytes：任务栈字节数
// 纯函数、无副作用，host 测试四路径（AC-76）：
//   ① kInternalFirst 片内足 → kInternal
//   ② kInternalFirst 片内不足、PSRAM 足 → kPsram
//   ③ 双域均不足 → kFail
//   ④ kPsramOnly 片内足但不回退 → 仍 kPsram（或 kFail 若 PSRAM 不足）
Placement DecidePlacement(TaskDomain domain, size_t stack_bytes,
                          size_t internal_free, size_t psram_free);

}  // namespace task
}  // namespace framework
