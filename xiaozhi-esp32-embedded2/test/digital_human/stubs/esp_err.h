#ifndef STUB_ESP_ERR_H_
#define STUB_ESP_ERR_H_

/* host 单测最小 ESP 桩（仅 test_display_flush_rect 使用）：
 * 满足 framework Device/DisplayDevice 头编译，不链接任何 ESP 实现。
 * 取值与 ESP-IDF 语义对齐（ESP_OK = 0）。 */
typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_TIMEOUT -1

#endif  // STUB_ESP_ERR_H_
