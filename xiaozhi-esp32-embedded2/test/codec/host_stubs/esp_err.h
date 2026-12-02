#pragma once
// host 单测桩：仅提供 framework CodecDevice 接口编译所需的最小 esp_err 类型与常量。
#include <cstdint>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NOT_SUPPORTED 0x100
#define ESP_ERR_INVALID_ARG 0x101
