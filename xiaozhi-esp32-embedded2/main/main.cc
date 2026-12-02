#include <cstdio>
#include <cstring>
#include <sstream>

#include <esp_err.h>
#include <esp_log.h>   // esp_log_level_set / ESP_LOG_WARN（关闭 esp_event 内部调试日志）

#include "application.h"        // app::App（应用入口：重载 framework::App，REQ-32 / REQ-34）
#include "app_device_context.h" // app::DeviceCtx（业务字段经派生引用访问，REQ-28③）
#include "app_states.h"         // app::ToString（二级业务态名）
#include "device/board.h"       // framework::Board（板级聚合根 / 板型名）
#include "device_context.h"     // framework::DeviceCtx（唯一上下文）
#include "main_state.h"         // framework::ToString / framework::PrimaryStateOf（一级状态）
#include "state_machine.h"      // framework::StateMachine（主轴状态机）
#include "storage.h"            // framework::storage::Storage（REQ-38 统一存储门面）

// 应用入口（REQ-32⑦）：只做「创建入口实例 + Init()」—— 唯一上下文 / 主轴状态机（含自订阅）/
// 应用侧事件监听 / 板级初始化由入口基类按固定顺序装配（类的定义见 `main/include/application.h`）。
// 本文件按 REQ-33④ **不含任何类定义**。
extern "C" void app_main() {
    // 关闭 ESP-IDF 内部 esp_event 组件的调试噪声（tag="event"，消息如
    // "running post kAppEventBase:5"）。说明：本工程启用日志 v2 后端 + CACHE_AND_LINKED_LIST，
    // 该组件内部标准 ESP_LOGD 走 ESP_LOG_CONFIGS_DEFAULT 全局 config、不查 per-tag 运行时级别，
    // 故 esp_log_level_set("event", WARN) 在此组合下实测不生效。真正关闭依赖工程 CMakeLists
    // 编译期把 esp_event 的 LOG_LOCAL_LEVEL 降到 Warn（其 ESP_LOGD 直接不进二进制）。
    // 此行保留作兼容（若切换 v1 后端或该组件改用 per-tag 路径时仍生效），无副作用。
    esp_log_level_set("event", ESP_LOG_WARN);
        // 压制 SPI 总线加解锁的高频 DEBUG 噪声："spi_master: device0 locked the bus" /
    // "spi_master: device0 release bus"（esp_driver_spi 组件，IDF 6.x 的 spi_master 实现，
    // 每次面板收发命令/像素各打一条）。主手段是编译期把该组件的 LOG_LOCAL_LEVEL 降到
    // Warn（见工程根 CMakeLists），其 ESP_LOGD 不进二进制；此处按 tag 再压一次，
    // 用于兜住未来可能出现的其它 spi_master 实现来源。
    esp_log_level_set("spi_master", ESP_LOG_WARN);
    esp_log_level_set("sleep_audio", ESP_LOG_WARN);
    // esp-sr 预编译库空闲期会打 "Ringbuffer of AFE is empty" WARN（每 200ms 一条）。
    // 根治手段已落在 AfeAudioEngine：会话外空闲时不调用 fetch_with_delay，从源头不再产生该
    // WARN（见 afe_fetch_gate.h 与 afe_audio_engine.cc::FetchTask）。此行按 tag 压到 Error
    // 仅作兼容兜底：预编译库无法改编译期 LOG_LOCAL_LEVEL，且日志 v2 后端下 per-tag 设置实测
    // 可能不生效，故不作为主手段；真正 AFE ERROR 仍可见。
    esp_log_level_set("AFE", ESP_LOG_ERROR);

    // libstdc++ std::locale 一次性初始化（_S_initialize_once）在 FreeRTOS 双核下存在
    // 竞态（esp-idf#5150 / GCC#91057）：两个任务同时首次构造 C++ 流（实测为 OTA 任务
    // 与 clock_daily 并发走 HttpClient::BuildHttpRequest 的 std::ostringstream）会并发
    // 初始化 classic locale，facet 引用计数错乱后 delete 非法指针，触发
    // heap_caps_free "free() target pointer is outside heap areas" 断言重启。
    // 规避：趁此刻只有 app_main 一个任务在跑，单线程预热一次全局 locale；此后其它
    // 任务并发构造流只做引用计数原子递增，不再进入初始化竞态。必须放在任何
    // 应用任务创建之前。
    {
        std::ostringstream locale_warmup;
        locale_warmup << std::hex << 0;
    }

    auto* entry = new app::App();
    const esp_err_t err = entry->Init();
    if (err != ESP_OK) {
        printf("[framework-demo] app init failed: %d\n", static_cast<int>(err));
        return;
    }
}
