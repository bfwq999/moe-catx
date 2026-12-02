// 统一任务创建门面（F-9 / AC-74~79）。
// 真源：framework/specify/embedded2-api.md §8、design.md §5.1。
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "task_decision.h"  // Placement / DecidePlacement
#include "task_spec.h"      // TaskSpec / TaskCriticality

namespace framework {
namespace task {

// 注册表条目（运行时，供监控遍历；总账静态聚合见 test/boot/check_task_caps.sh）
struct RegistryEntry {
    const char* name = nullptr;
    size_t stack_bytes = 0;
    TaskDomain domain = TaskDomain::kInternalFirst;
    TaskCriticality critical = TaskCriticality::kOptional;
    TaskHandle_t handle = nullptr;  // 外部登记任务为 nullptr
    bool is_external = false;       // 第三方 78__esp-ml307 仅登记不创建
};

// Launch：经本门面统一创建任务。
//   - 成功：返回 true，并注册句柄入运行时注册表（供 TaskMon 遍历）。
//   - 失败（DecidePlacement==kFail 或创建 API 返回非 pdPASS）：
//       ERROR 日志（任务名 + 片内/PSRAM 余量）+ 返回 false；**不中止、不重启**，
//       中止/降级由调用方按 spec.critical 决定（CHK-2）。
//   - 创建 API：xTaskCreatePinnedToCoreWithCaps（栈深以字节计，与既有 xTaskCreateWithCaps 一致）。
// 白名单外不得直接调用系统创建接口（design §5.1 收口判据；check_task_caps.sh 规则①）。
bool Launch(const TaskSpec& spec, TaskFunction_t entry, void* arg,
            TaskHandle_t* out_handle = nullptr);

// ── 开机片内静态栈预留池（常驻读 flash 任务专用）────────────────────────────
// 背景（2026-11-21 真机复盘）：wake_model_dl / ota 等常驻 worker 同步读 littlefs/NVS，
// 栈必须锁片内且不得回退 PSRAM（关 cache 期间 PSRAM 不可访问 → 断言复位）。运行时向
// 片内堆找 16~32KB 连续块易因碎片失败，故装配期（片内最充裕）一次性预留、之后复用。
// 本池只提供「预留 + 静态创建 + 释放」三件套，不自动回收：预留块归调用方所有。
struct StaticStackReservation {
    StackType_t* stack = nullptr;   // 片内静态栈（字节数见 stack_bytes）
    StaticTask_t* tcb = nullptr;    // 片内静态 TCB
    size_t stack_bytes = 0;         // 栈字节数（与 TaskSpec::stack_bytes 同口径）
    bool valid() const { return stack != nullptr && tcb != nullptr; }
};

// ReserveInternalStack：装配期一次性从片内 DRAM 预留栈 + TCB（**不创建任务**）。
// 失败返回 invalid 句柄（栈/TCB 均 nullptr）并打诊断日志，调用方须检查 valid()。
StaticStackReservation ReserveInternalStack(const char* name, size_t stack_bytes);

// LaunchReserved：用已预留块静态创建任务并登记总账。成功返回句柄；失败返回 nullptr，
// **不**释放预留块（块归调用方，由其决定复用或 Release，避免误释放正在使用的栈）。
// 栈深参数内部按 words 换算（xTaskCreateStatic 口径，与 Launch 的字节口径不同）。
// 静态创建不绑核（对齐 ota / wake_model_dl 现有 xTaskCreateStatic 语义）。
TaskHandle_t LaunchReserved(const TaskSpec& spec, const StaticStackReservation& reservation,
                            TaskFunction_t entry, void* arg);

// ReleaseStaticStackReservation：释放预留块并清零（未成功创建 / 析构上下文调用；
// 任务仍运行时严禁调用）。重复调用安全。
void ReleaseStaticStackReservation(StaticStackReservation& reservation);

// RegisterTask：仅登记进总账（不创建），用于静态栈任务（ota / sleep_audio）与
// 宿主系统任务（esp_event loop 等）的栈值登记，保持总账完整（AC-75）。
void RegisterTask(const TaskSpec& spec, TaskHandle_t handle = nullptr);

// 注册外部登记任务（第三方 78__esp-ml307 六任务），由门面初始化时调用一次。
void RegisterExternalTasks();

// UnregisterTask：任务退出前从运行时注册表注销本句柄（自删与跨任务删除均适用）。
// 必须在 vTaskDelete 之前、句柄仍有效时调用：注册表原本只增不减，任务一删条目里的
// TaskHandle_t 就悬垂，TaskMon 的 SampleTask 每周期解引用已释放 TCB → LoadProhibited
// （2026-11-05 真机 Guru Meditation 复盘）。同名重建任务（clock_face 每轮
// Pause/Resume 重建）也必须先注销旧条目，否则条目无限累积。
// 返回是否命中并移除；重复注销安全（返回 false）。
bool UnregisterTask(TaskHandle_t handle);

// Delete：删除「经本门面注册的任务」的唯一入口（跨任务删除场景；自删请用
//   vTaskDelete(nullptr) 并在任务体内先 UnregisterTask(xTaskGetCurrentTaskHandle())）。
// 实现 = UnregisterTask(handle) + vTaskDelete(handle)：**严格先注销、后删除**，保证
// TaskMon 永远不会在 TCB 释放后采样到悬垂 TaskHandle_t（2026-11-05 同类 Guru Meditation
// 复盘根因）。禁止在已注册任务上直接调用 vTaskDelete(handle)——务必走本封装，否则注册表
// 残留悬垂句柄 → SampleTask 解引用已释放 TCB → LoadProhibited。
// handle 为 nullptr 时直接返回（语义不同于 vTaskDelete(nullptr) 的自删）。
void Delete(TaskHandle_t handle);

// DeleteWithCaps：删除「经本门面 Launch 创建、栈/TCB 带 heap capabilities」的已注册任务
// 的唯一入口（跨任务删除场景）。实现 = UnregisterTask(handle) + vTaskDeleteWithCaps(handle)：
// 与 Delete 同样的「严格先注销、后删除」纪律，仅把删除 API 换成 caps 版（Launch 底层用
// xTaskCreatePinnedToCoreWithCaps 分配，须由 vTaskDeleteWithCaps 回收 TCB 与 PSRAM 栈）。
// 2026-11-06 真机 Guru Meditation 复盘：moe_wake（kPsramOnly）在 detection=off 时直接
// 调 vTaskDeleteWithCaps，注册表残留悬垂句柄，下一轮 TaskMon 采样即 LoadProhibited。
// 禁止在已注册任务上直接调用 vTaskDeleteWithCaps(handle)——务必走本封装。
// handle 为 nullptr 时直接返回。
void DeleteWithCaps(TaskHandle_t handle);

// 注册表遍历（供 TaskMon 采样）；返回遍历是否被中断（visitor 返回 false 即停）。
using RegistryVisitor = bool (*)(const RegistryEntry& entry, void* ctx);
bool ForEachRegisteredTask(RegistryVisitor visitor, void* ctx);
size_t RegisteredTaskCount();

}  // namespace task
}  // namespace framework
