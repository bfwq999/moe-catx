// 最小桩：仅提供 esp_err_t 类型，使 network_error.h 可在 host（无 IDF）编译。
// 生产构建由 IDF 提供真正的 esp_err.h，本桩不参与固件构建（仅在 host 单测 include 路径前置）。
#ifndef ESP_ERR_H_STUB_FOR_HOST_TEST
#define ESP_ERR_H_STUB_FOR_HOST_TEST
typedef int esp_err_t;
#endif  // ESP_ERR_H_STUB_FOR_HOST_TEST
