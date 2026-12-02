// FreeRTOS task API 桩（声明；实现见 ../stubs.cc）。
#pragma once
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*TaskFunction_t)(void*);

BaseType_t xTaskCreatePinnedToCoreWithCaps(TaskFunction_t pxTaskCode,
    const char* pcName, uint32_t usStackDepthBytes, void* pvParameters,
    UBaseType_t uxPriority, TaskHandle_t* pxCreatedTask, BaseType_t xCoreID,
    uint32_t uxCapabilities);

TaskHandle_t xTaskCreateStatic(TaskFunction_t pxTaskCode, const char* pcName,
    uint32_t usStackDepth, void* pvParameters, UBaseType_t uxPriority,
    StackType_t* puxStackBuffer, StaticTask_t* pxTaskBuffer);

void vTaskDelay(TickType_t xTicksToDelay);
void vTaskDelete(TaskHandle_t xTaskToDelete);
void vTaskDeleteWithCaps(TaskHandle_t xTaskToDelete);

#ifdef __cplusplus
}
#endif
