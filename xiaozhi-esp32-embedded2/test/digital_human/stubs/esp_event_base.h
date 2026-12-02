#ifndef STUB_ESP_EVENT_BASE_H_
#define STUB_ESP_EVENT_BASE_H_

/* host 单测最小 ESP 桩（仅 test_display_flush_rect 使用）：
 * esp_event_base_t 与 ESP-IDF 一致（const char*，按指针比较）。 */
typedef const char* esp_event_base_t;

#endif  // STUB_ESP_EVENT_BASE_H_
