// FreeRTOS/ESP 桩实现：提供可被测试观测的计数，验证 Delete 封装确实走了
// 「UnregisterTask → vTaskDelete」顺序且只调一次 vTaskDelete。
#include "freertos/task.h"
#include "freertos/semphr.h"

extern "C" {

int g_vtaskdelete_count = 0;   // vTaskDelete 调用次数
void* g_last_deleted = nullptr;  // 最近一次 vTaskDelete 的句柄
int g_vtaskdeletewithcaps_count = 0;      // vTaskDeleteWithCaps 调用次数
void* g_last_deleted_with_caps = nullptr; // 最近一次 vTaskDeleteWithCaps 的句柄
int g_xtaskcreate_count = 0;   // xTaskCreate* 调用次数（本测试不触发 Launch）

SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void) {
    // 返回任意非空值即可，持有时任务能正常推进。
    return reinterpret_cast<SemaphoreHandle_t>(static_cast<uintptr_t>(1));
}

BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t) { return pdTRUE; }

BaseType_t xTaskCreatePinnedToCoreWithCaps(TaskFunction_t, const char*, uint32_t, void*,
                                           UBaseType_t, TaskHandle_t* out, BaseType_t,
                                           uint32_t) {
    ++g_xtaskcreate_count;
    static int sentinel = 0;
    ++sentinel;  // 每次创建返回唯一非空句柄
    if (out != nullptr) *out = reinterpret_cast<TaskHandle_t>(&sentinel);
    return pdPASS;
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t, const char*, uint32_t, void*,
                               UBaseType_t, StackType_t*, StaticTask_t* pxTaskBuffer) {
    ++g_xtaskcreate_count;
    // 真实 FreeRTOS 语义：静态任务句柄 == 传入的 TCB 缓冲地址（生产侧 OtaTaskExit
    // 据此判断是否跑在预留栈上），桩必须保持一致，否则单测与真机判定口径不符。
    return reinterpret_cast<TaskHandle_t>(pxTaskBuffer);
}

void vTaskDelay(TickType_t) {}  // host 侧无需真实延时（重试桩始终返回充足容量）

void vTaskDelete(TaskHandle_t h) {
    ++g_vtaskdelete_count;
    g_last_deleted = h;
}

void vTaskDeleteWithCaps(TaskHandle_t h) {
    ++g_vtaskdeletewithcaps_count;
    g_last_deleted_with_caps = h;
}

}  // extern "C"
