// 统一任务创建门面实现（F-9 / AC-74~79）。
#include "task_launcher.h"

#include <algorithm>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace framework {
namespace task {

namespace {
const char* kTag = "task_launcher";

// 片内碎片多为瞬时（WithCaps 栈由 IDF cleanup task 异步回收）：决策前等待 + 创建失败
// 重试共用这组有界参数，避免高频建连时把一个短窗口放大成永久创建失败。
constexpr int kLaunchRetryCount = 4;
constexpr uint32_t kLaunchRetryDelayMs = 50;

// 运行时注册表（仅已创建任务 + 外部登记任务；静态栈任务经 RegisterTask 登记）。
std::vector<RegistryEntry> g_registry;

// 注册表互斥锁：必须用递归互斥锁而非 portMUX 自旋锁。
// 原因：ForEachRegisteredTask 的遍历回调（如 task_mon 的 SampleTask）会调用
// ESP_LOG*，其底层 localtime_r 需获取 picolibc 递归锁；而 portENTER_CRITICAL 会关中断，
// 在关中断状态下获取可能阻塞的锁会直接 abort（2026-11-02 激活 wake 后重启根因）。
// 互斥锁允许持有时进行日志/内存分配等阻塞操作，从根上消除此冲突。
SemaphoreHandle_t RegistryMutex() {
    static SemaphoreHandle_t mutex = [] {
        return xSemaphoreCreateRecursiveMutex();
    }();
    return mutex;
}

struct RegistryLockGuard {
    RegistryLockGuard() { xSemaphoreTakeRecursive(RegistryMutex(), portMAX_DELAY); }
    ~RegistryLockGuard() { xSemaphoreGiveRecursive(RegistryMutex()); }
    RegistryLockGuard(const RegistryLockGuard&) = delete;
    RegistryLockGuard& operator=(const RegistryLockGuard&) = delete;
};

// 第三方 78__esp-ml307 外部登记（data-model §10，六任务，零源码改动）
const ExternalTaskEntry kExternalTasksImpl[] = {
    {"modem_receive", 2048},
    {"modem_event", 6144},
    {"tcp_receive", 8192},
    {"udp_receive", 3072},
    {"ssl_receive", 4096},
    {"(MQTT internal)", 4096},
};

uint32_t CapsOf(Placement p) {
    switch (p) {
        case Placement::kInternal:
            return MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        case Placement::kPsram:
            return MALLOC_CAP_SPIRAM;
        default:
            return 0;
    }
}

// 登记条目入运行时总账（Launch 与 LaunchReserved 共用，避免重复记账逻辑）。
void RegisterEntry(const TaskSpec& spec, TaskHandle_t handle) {
    RegistryEntry e{};
    e.name = spec.name;
    e.stack_bytes = spec.stack_bytes;
    e.domain = spec.domain;
    e.critical = spec.critical;
    e.handle = handle;
    e.is_external = false;
    RegistryLockGuard guard;
    g_registry.push_back(e);
}

}  // namespace

bool Launch(const TaskSpec& spec, TaskFunction_t entry, void* arg,
            TaskHandle_t* out_handle) {
    if (spec.name == nullptr || entry == nullptr || spec.stack_bytes == 0) {
        ESP_LOGE(kTag, "Launch 参数非法（name/entry/stack_bytes）");
        return false;
    }
    const size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    // 真实可分配量取**最大连续块**而非总量：2026-11-07 moe 高频压测出现
    // 「片内余 11475B 但 clock_upd(4096B) 创建失败」——总量够、连续块被 16KB 接收栈
    // 反复切碎。DecidePlacement 的入参口径本就由调用方选定（见 task_decision.h 注释）。
    size_t internal_largest =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    Placement place = DecidePlacement(spec.domain, spec.stack_bytes,
                                      internal_largest, psram_largest);
    // kInternalFirst 任务（clock_upd / clock_face / xiaozhi_upd / sleep_theme_dl）多在关
    // cache 期间读 littlefs/NVS，PSRAM 栈会触发断言（AGENTS.md 红线）。片内连续块瞬时
    // 不足时**不得**立即改投 PSRAM：先等待其它 WithCaps 栈被 cleanup task 回收再重试。
    for (int attempt = 0;
         spec.domain == TaskDomain::kInternalFirst &&
         place != Placement::kInternal && place != Placement::kFail &&
         attempt < kLaunchRetryCount;
         ++attempt) {
        vTaskDelay(pdMS_TO_TICKS(kLaunchRetryDelayMs));
        internal_largest =
            heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (internal_largest >= spec.stack_bytes) {
            place = Placement::kInternal;
            break;
        }
    }
    if (place == Placement::kFail) {
        ESP_LOGE(kTag,
                 "任务 %s 创建失败：两域连续块均不足（需 %uB，片内 %uB/%uB，PSRAM %uB/%uB）",
                 spec.name, static_cast<unsigned>(spec.stack_bytes),
                 static_cast<unsigned>(internal_largest), static_cast<unsigned>(internal_free),
                 static_cast<unsigned>(psram_largest), static_cast<unsigned>(psram_free));
        return false;
    }
    TaskHandle_t handle = nullptr;
    // SMP FreeRTOS 下 tskNO_AFFINITY 并非 -1（原值平移中 -1 表示"不绑核"），必须经宏转换为
    // 合法哨兵，否则 taskVALID_CORE_ID 断言失败（2026-11-01 启动崩溃根因：StartTaskMonitor 以
    // core=-1 直传触发 freertos_tasks_c_additions.h:299 断言，bootloop）。
    const BaseType_t core = (spec.core < 0) ? tskNO_AFFINITY : spec.core;
    // 创建本身也做有限延迟重试：DecidePlacement 与 xTaskCreate*WithCaps 之间可能有别的
    // 任务抢先分配，碎片是瞬时的，等一轮 cleanup 往往就够。
    BaseType_t created = pdFAIL;
    for (int attempt = 0; attempt <= kLaunchRetryCount && created != pdPASS; ++attempt) {
        if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(kLaunchRetryDelayMs));
        handle = nullptr;
        created = xTaskCreatePinnedToCoreWithCaps(
            entry, spec.name, static_cast<uint32_t>(spec.stack_bytes), arg,
            spec.priority, &handle, core, CapsOf(place));
    }
    if (created != pdPASS || handle == nullptr) {
        ESP_LOGE(kTag,
                 "任务 %s 创建失败（DecidePlacement=%s，需 %uB，片内连续块 %uB/余 %uB，PSRAM 余 %uB）",
                 spec.name,
                 place == Placement::kInternal ? "internal" : "psram",
                 static_cast<unsigned>(spec.stack_bytes),
                 static_cast<unsigned>(internal_largest),
                 static_cast<unsigned>(internal_free),
                 static_cast<unsigned>(psram_free));
        return false;
    }
    RegisterEntry(spec, handle);
    if (out_handle != nullptr) *out_handle = handle;
    return true;
}

StaticStackReservation ReserveInternalStack(const char* name, size_t stack_bytes) {
    (void)name;  // 仅用于失败诊断日志（host 桩下 ESP_LOGE 为空宏）
    StaticStackReservation r{};
    r.stack_bytes = stack_bytes;
    r.stack = static_cast<StackType_t*>(
        heap_caps_malloc(stack_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    r.tcb = static_cast<StaticTask_t*>(
        heap_caps_malloc(sizeof(StaticTask_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!r.valid()) {
        ESP_LOGE(kTag,
                 "片内静态预留失败 %s（栈 %uB）：片内余 %uB 最大块 %uB",
                 name == nullptr ? "?" : name, static_cast<unsigned>(stack_bytes),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                 static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
        // 只释放成功申请的一半，避免泄漏（另一半为 nullptr，free 安全）。
        heap_caps_free(r.stack);
        heap_caps_free(r.tcb);
        r.stack = nullptr;
        r.tcb = nullptr;
        r.stack_bytes = 0;
    }
    return r;
}

TaskHandle_t LaunchReserved(const TaskSpec& spec, const StaticStackReservation& reservation,
                            TaskFunction_t entry, void* arg) {
    if (!reservation.valid() || entry == nullptr || spec.name == nullptr ||
        reservation.stack_bytes != spec.stack_bytes) {
        ESP_LOGE(kTag, "LaunchReserved 参数非法或预留块无效（%s）",
                 spec.name == nullptr ? "?" : spec.name);
        return nullptr;
    }
    // 静态创建不绑核：与 ota / wake_model_dl 既有 xTaskCreateStatic 语义一致，
    // 避开 WithCaps 变体的 core 校验；栈深按 words 换算。
    TaskHandle_t handle = xTaskCreateStatic(entry, spec.name,
        static_cast<uint32_t>(reservation.stack_bytes / sizeof(StackType_t)),
        arg, spec.priority, reservation.stack, reservation.tcb);
    if (handle == nullptr) {
        ESP_LOGE(kTag, "LaunchReserved 静态创建失败 %s（栈 %uB）",
                 spec.name, static_cast<unsigned>(spec.stack_bytes));
        return nullptr;  // 不释放预留块：块归调用方，避免误释放
    }
    RegisterEntry(spec, handle);
    return handle;
}

void ReleaseStaticStackReservation(StaticStackReservation& reservation) {
    if (reservation.stack != nullptr) {
        heap_caps_free(reservation.stack);
        reservation.stack = nullptr;
    }
    if (reservation.tcb != nullptr) {
        heap_caps_free(reservation.tcb);
        reservation.tcb = nullptr;
    }
    reservation.stack_bytes = 0;
}

void RegisterTask(const TaskSpec& spec, TaskHandle_t handle) {
    RegistryEntry e{};
    e.name = spec.name;
    e.stack_bytes = spec.stack_bytes;
    e.domain = spec.domain;
    e.critical = spec.critical;
    e.handle = handle;
    e.is_external = false;
    {
        RegistryLockGuard guard;
        g_registry.push_back(e);
    }
}

void RegisterExternalTasks() {
    RegistryLockGuard guard;
    for (const auto& ext : kExternalTasksImpl) {
        RegistryEntry e{};
        e.name = ext.name;
        e.stack_bytes = ext.stack_bytes;
        e.domain = TaskDomain::kInternalFirst;  // 第三方栈默认片内（78__esp-ml307 不含 PSRAM 栈）
        e.critical = TaskCriticality::kOptional;
        e.handle = nullptr;  // 不持有句柄（不运行期采样）
        e.is_external = true;
        g_registry.push_back(e);
    }
}

bool UnregisterTask(TaskHandle_t handle) {
    if (handle == nullptr) return false;
    // 与 ForEachRegisteredTask 共用同一把递归互斥锁：注销与遍历互斥，
    // 保证 TaskMon 不会在移除过程中拿到半失效的条目。
    RegistryLockGuard guard;
    const size_t before = g_registry.size();
    g_registry.erase(
        std::remove_if(g_registry.begin(), g_registry.end(),
                       [handle](const RegistryEntry& e) { return e.handle == handle; }),
        g_registry.end());
    return g_registry.size() != before;
}

// Delete：先注销总账条目再删除任务，杜绝悬垂句柄（见头文件注释）。
void Delete(TaskHandle_t handle) {
    if (handle == nullptr) {
        return;
    }
    UnregisterTask(handle);
    vTaskDelete(handle);
}

// DeleteWithCaps：caps 版删除，同样先注销再删（见头文件注释）。
void DeleteWithCaps(TaskHandle_t handle) {
    if (handle == nullptr) {
        return;
    }
    UnregisterTask(handle);
    vTaskDeleteWithCaps(handle);
}

bool ForEachRegisteredTask(RegistryVisitor visitor, void* ctx) {
    if (visitor == nullptr) return false;
    // 在递归互斥锁下直接遍历：回调中的日志/内存分配属于可阻塞操作，互斥锁持有期间允许。
    RegistryLockGuard guard;
    for (const auto& e : g_registry) {
        if (!visitor(e, ctx)) {
            return false;
        }
    }
    return true;
}

size_t RegisteredTaskCount() {
    RegistryLockGuard guard;
    return g_registry.size();
}

}  // namespace task
}  // namespace framework
