#pragma once
// 主机侧单测桩：esp_err_t 仅作返回码，无需 ESP-IDF 即可编译 AppManager / Application。
#include <cstdint>

typedef int32_t esp_err_t;
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_NOT_FOUND = 0x105;
