// FreeRTOS 类型/常量桩（host 单测用，仅覆盖 task_launcher.cc 编译所需符号）。
// 真实行为由 IDF 提供；此处只为在 PC 上编译 task_launcher.cc 以验证注册表不变量。
#pragma once
#include <cstddef>
#include <cstdint>

typedef void* TaskHandle_t;
typedef void* QueueHandle_t;
typedef void* SemaphoreHandle_t;
typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;
typedef int BaseType_t;
typedef uint32_t StackType_t;              // 与 Xtensa ESP32-S3 一致（4 字节/字）
typedef struct { uintptr_t dummy; } StaticTask_t;  // 静态 TCB 占位

#define pdPASS (1)
#define pdFAIL (0)
#define pdTRUE (1)
#define pdFALSE (0)
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define tskNO_AFFINITY (-1)
#ifndef configNUM_CORES
#define configNUM_CORES 2
#endif
