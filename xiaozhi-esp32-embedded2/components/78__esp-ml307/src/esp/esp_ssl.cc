#include "esp_ssl.h"
#include <esp_log.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include "receive_task_caps.h"
#include <cstring>
#include <new>
#include <unistd.h>

static const char *TAG = "EspSsl";

// 编译期锁死删除 API：ssl_receive 由 xTaskCreateWithCaps 创建，只能走 caps 版删除。
static_assert(decide_receive_task_delete_api(/*created_with_caps=*/true) ==
                  ReceiveTaskDeleteApi::kVTaskDeleteWithCaps,
              "WithCaps 创建的接收任务必须 vTaskDeleteWithCaps，否则栈/TCB 泄漏");

// ssl_receive 栈深与落域（与 EspTcp::tcp_receive 同源红线，2026-11-02 崩溃复盘）：
// ReceiveTask 经 stream_callback_ **同步**派发 WS 下行 handler（emote/llm 会读 littlefs
// 主题包 / NVS，spi_flash 关 cache 期间 PSRAM 不可访问），故栈必须落**片内 DRAM**。
// 栈深收口到 receive_task_caps.h（当前常态 8192 / 降级 6144，2026-11-22 降栈），
// 与 esp_tcp.cc 取同一函数，改一处全链路生效；降栈依据见该头的 HWM 实测注释。
static constexpr uint32_t kSslReceiveTaskStackDepth =
    decide_receive_task_stack_depth(/*degraded=*/false);
static constexpr uint32_t kSslReceiveTaskStackFallbackDepth =
    decide_receive_task_stack_depth(/*degraded=*/true);
static_assert(kSslReceiveTaskStackDepth > kSslReceiveTaskStackFallbackDepth,
              "常态接收栈必须大于降级栈（降级仅在常态创建失败时启用）");
static_assert(kSslReceiveTaskStackDepth > kSslReceiveTaskStackFallbackDepth,
              "常态接收栈必须大于降级栈（降级仅在常态创建失败时启用）");

// 栈落域（运行期，按上层 SetReceiveStackTouchFlash 声明决定），与 esp_tcp.cc 同款：
// · WS over TLS（默认声明碰 flash）：片内 DRAM 红线（下行 handler 同步读 littlefs/NVS）。
// · HTTPS（HttpClient 声明回调不碰 flash，OnTcpData 只做入队缓冲与协议解析）：栈落
//   PSRAM，省出片内连续块（2026-11-22 睡眠主题下载失败复盘）；PSRAM 不可用时回退片内。
constexpr uint32_t SslReceiveTaskStackCaps(bool touch_flash) {
    return decide_receive_task_stack_domain(touch_flash) == ReceiveTaskStackDomain::kInternal
               ? MALLOC_CAP_INTERNAL
               : (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
// 接收任务优先级：与 esp_tcp 接收任务对齐（5），必须高于可能自旋的应用任务，
// 否则被饿死 → 服务端已返回但设备端收不到任何字节（表现为 HTTP 读超时）。
static constexpr UBaseType_t kSslReceiveTaskPriority = 5;

// 接收任务退出前打 HWM：实测整棵下行 handler 树的栈峰值，用数据校验降级栈是否安全。
// 不触碰 this（断连回调链路上层可能 delete 本对象，见下方 Connect 退出序列注释）。
// 匿名 namespace 是必需的：esp_tcp.cc 有同名同签名模板，外部链接会被链接器按 COMDAT
// 合并，导致日志 TAG 与任务名错配并构成 ODR 违规（2026-11-07 真机复盘）。
namespace {
// 与 esp_tcp.cc 同款：退出段只用值传递的 event_group 句柄，不解引用本对象。
struct EspSslTaskArgs {
    EspSsl* ssl;
    EventGroupHandle_t exit_group;
};

template <uint32_t Depth>
void LogReceiveStackHwm(const char* name) {
    const UBaseType_t hwm = uxTaskGetStackHighWaterMark(nullptr);
    ESP_LOGI(TAG, "%s 退出 HWM=%u（栈深=%u，峰值用量≈%u）", name,
             static_cast<unsigned>(hwm), static_cast<unsigned>(Depth),
             static_cast<unsigned>(Depth > hwm ? Depth - hwm : 0u));
}
}  // namespace

EspSsl::EspSsl() {
    event_group_ = xEventGroupCreate();
}

EspSsl::~EspSsl() {
    Disconnect();

    if (event_group_ != nullptr) {
        vEventGroupDelete(event_group_);
        event_group_ = nullptr;
    }
}

NetworkResult<> EspSsl::Connect(const std::string& host, int port) {
    if (tls_client_ != nullptr) {
        ESP_LOGE(TAG, "tls client has been initialized");
        return Fail(NetworkError::ProtocolError());
    }

    tls_client_ = esp_tls_init();
    if (tls_client_ == nullptr) {
        ESP_LOGE(TAG, "Failed to initialize TLS");
        return Fail(NetworkError::TlsFailed());
    }

    esp_tls_cfg_t cfg = {};
    cfg.crt_bundle_attach = esp_crt_bundle_attach;

    int ret = esp_tls_conn_new_sync(host.c_str(), host.length(), port, &cfg, tls_client_);
    if (ret != 1) {
        NetworkError err = NetworkError::TlsFailed();
        esp_tls_error_handle_t tls_error;
        if (esp_tls_get_error_handle(tls_client_, &tls_error) == ESP_OK) {
            int error_code, error_flags;
            esp_err_t esp_err = esp_tls_get_and_clear_last_error(tls_error, &error_code, &error_flags);
            err = NetworkError::FromEsp(esp_err);
            ESP_LOGE(TAG, "Failed to connect to %s:%d: %s", host.c_str(), port, err.ToString().c_str());
        } else {
            ESP_LOGE(TAG, "Failed to get error handle");
        }
        esp_tls_conn_destroy(tls_client_);
        tls_client_ = nullptr;
        return Fail(err);
    }

    connected_ = true;

    xEventGroupClearBits(event_group_, ESP_SSL_EVENT_RECEIVE_TASK_EXIT);
    // 接收任务栈落域（运行期，见上方 SslReceiveTaskStackCaps 注释）：WS 默认声明碰
    // flash → 片内红线；HTTPS 声明不碰 flash → PSRAM（回退片内兜底）。
    // 创建失败须显式回滚并上报，不得静默（L4 check_task_caps）。
    // 与 tcp_receive 同款：常态与降级两个入口分开写；EXIT 位由任务入口在
    // ReceiveTask() **完全返回之后**置，避免主动 Disconnect() 提前放行导致对象被析构时
    // 接收任务仍在回飞断连回调（2026-11-07 Guru 复盘的同构修复）。
    auto* task_args = new (std::nothrow) EspSslTaskArgs{this, event_group_};
    if (task_args == nullptr) {
        ESP_LOGE(TAG, "SSL 接收任务参数分配失败，连接中止");
        connected_ = false;
        int sockfd;
        if (esp_tls_get_conn_sockfd(tls_client_, &sockfd) == ESP_OK && sockfd >= 0) {
            close(sockfd);
        }
        esp_tls_conn_destroy(tls_client_);
        tls_client_ = nullptr;
        return Fail(NetworkError::ConnectFailed());
    }
    const auto normal_entry = +[](void* arg) {
        auto* args = static_cast<EspSslTaskArgs*>(arg);
        EspSsl* ssl = args->ssl;
        const EventGroupHandle_t exit_group = args->exit_group;
        delete args;
        ssl->ReceiveTask();
        xEventGroupSetBits(exit_group, ESP_SSL_EVENT_RECEIVE_TASK_EXIT);
        LogReceiveStackHwm<kSslReceiveTaskStackDepth>("ssl_receive");
        vTaskDeleteWithCaps(xTaskGetCurrentTaskHandle());
    };
    const auto fallback_entry = +[](void* arg) {
        auto* args = static_cast<EspSslTaskArgs*>(arg);
        EspSsl* ssl = args->ssl;
        const EventGroupHandle_t exit_group = args->exit_group;
        delete args;
        ssl->ReceiveTask();
        xEventGroupSetBits(exit_group, ESP_SSL_EVENT_RECEIVE_TASK_EXIT);
        LogReceiveStackHwm<kSslReceiveTaskStackFallbackDepth>("ssl_receive(degraded)");
        vTaskDeleteWithCaps(xTaskGetCurrentTaskHandle());
    };

    // 与 tcp_receive 同款：常态栈先有界延迟重试（等 WithCaps 栈被 cleanup 回收），
    // 仍不足才降级，降级同样有界重试；声明 PSRAM（HTTPS）但整轮失败时回退片内再走
    // 一轮（无 PSRAM 板型 / PSRAM 耗尽兜底，片内是红线安全域）。
    TaskHandle_t created_task = nullptr;
    BaseType_t created = pdFAIL;
    uint32_t stack_caps = SslReceiveTaskStackCaps(receive_stack_touch_flash_);
    for (int round = 0; round < 2 && created != pdPASS; ++round) {
        if (round == 1) {
            if (stack_caps == static_cast<uint32_t>(MALLOC_CAP_INTERNAL)) {
                break;  // 已是片内（WS 红线路径）：不再有回退域
            }
            const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
            ESP_LOGW(TAG, "PSRAM 接收栈不可用（片内最大连续块=%uB），回退片内重试",
                     static_cast<unsigned>(largest));
            stack_caps = MALLOC_CAP_INTERNAL;
        }
        for (int attempt = 0; attempt <= kReceiveTaskCreateRetryCount; ++attempt) {
            if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(kReceiveTaskCreateRetryDelayMs));
            created_task = nullptr;
            created = xTaskCreateWithCaps(normal_entry, "ssl_receive",
                kSslReceiveTaskStackDepth, task_args, kSslReceiveTaskPriority,
                &created_task, stack_caps);
            if (created == pdPASS) break;
        }
        if (created == pdPASS) break;
        const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        ESP_LOGW(TAG, "%uB 片内栈不足（最大连续块=%uB），降级 %uB 重试",
                 static_cast<unsigned>(kSslReceiveTaskStackDepth),
                 static_cast<unsigned>(largest),
                 static_cast<unsigned>(kSslReceiveTaskStackFallbackDepth));
        for (int attempt = 0; attempt <= kReceiveTaskCreateRetryCount; ++attempt) {
            if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(kReceiveTaskCreateRetryDelayMs));
            created_task = nullptr;
            created = xTaskCreateWithCaps(fallback_entry, "ssl_receive",
                kSslReceiveTaskStackFallbackDepth, task_args, kSslReceiveTaskPriority,
                &created_task, stack_caps);
            if (created == pdPASS) break;
        }
    }
    if (created != pdPASS) {
        ESP_LOGE(TAG, "SSL 接收任务创建失败（栈分配不足），连接中止");
        delete task_args;
        connected_ = false;
        int sockfd;
        if (esp_tls_get_conn_sockfd(tls_client_, &sockfd) == ESP_OK && sockfd >= 0) {
            close(sockfd);
        }
        esp_tls_conn_destroy(tls_client_);
        tls_client_ = nullptr;
        return Fail(NetworkError::ConnectFailed());
    }
    receive_task_handle_ = created_task;
    return {};
}

void EspSsl::Disconnect() {
    connected_ = false;
    
    // Close socket if it is open
    if (tls_client_ != nullptr) {
        int sockfd;
        ESP_ERROR_CHECK(esp_tls_get_conn_sockfd(tls_client_, &sockfd));
        if (sockfd >= 0) {
            close(sockfd);
        }
    
        auto bits = xEventGroupWaitBits(event_group_, ESP_SSL_EVENT_RECEIVE_TASK_EXIT, pdFALSE, pdFALSE, pdMS_TO_TICKS(10000));
        if (!(bits & ESP_SSL_EVENT_RECEIVE_TASK_EXIT)) {
            ESP_LOGE(TAG, "Failed to wait for receive task exit");
        }

        esp_tls_conn_destroy(tls_client_);
        tls_client_ = nullptr;
    }
}

/* CONFIG_MBEDTLS_SSL_RENEGOTIATION should be disabled in sdkconfig.
 * Otherwise, invalid memory access may be triggered.
 */
int EspSsl::Send(const std::string& data) {
    if (!connected_) {
        ESP_LOGE(TAG, "Not connected");
        return -1;
    }

    size_t total_sent = 0;
    size_t data_size = data.size();
    const char* data_ptr = data.data();
    
    while (total_sent < data_size) {
        int ret = esp_tls_conn_write(tls_client_, data_ptr + total_sent, data_size - total_sent);

        if (ret == ESP_TLS_ERR_SSL_WANT_WRITE) {
            continue;
        }

        if (ret <= 0) {
            ESP_LOGE(TAG, "SSL send failed: ret=%d, errno=%d", ret, errno);
            return ret;
        }
        
        total_sent += ret;
    }
    
    return total_sent;
}

void EspSsl::ReceiveTask() {
    std::string data;
    while (connected_) {
        // 单次读取缓冲：1500 → 4096（2026-11-01），与 esp_tcp 接收任务同口径：
        // 一次可收下 MWS 级别的数据，减少大响应（主题包 / 固件）的读取往返轮数。
        data.resize(4096);
        int ret = esp_tls_conn_read(tls_client_, data.data(), data.size());

        if (ret == ESP_TLS_ERR_SSL_WANT_READ) {
            continue;
        }

        if (ret <= 0) {
            if (ret < 0) {
                ESP_LOGE(TAG, "SSL receive failed: %d", ret);
            }
            connected_ = false;
            // 退出位不在回调前置：否则主动 Disconnect() 提前放行，上层析构本对象时
            // 本函数仍在回飞断连回调（2026-11-07 Guru 复盘的同构修复）。EXIT 位统一由
            // 任务入口 lambda 在本函数完全返回之后置位。
            // 接收失败或连接断开时调用断连回调
            if (disconnect_callback_) {
                disconnect_callback_();
            }
            return;
        }
        
        if (stream_callback_) {
            data.resize(ret);
            stream_callback_(data);
        }
    }
    // 正常退出（Disconnect() 置 connected_=false）：EXIT 位由任务入口 lambda 在
    // 本函数返回后立即置位，Disconnect() 的 xEventGroupWaitBits 不会白等 10s；
    // 此处不再触碰 this，避免与上层析构竞态。
}

