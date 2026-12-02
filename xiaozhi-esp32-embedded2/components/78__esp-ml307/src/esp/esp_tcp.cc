#include "esp_tcp.h"
#include "receive_task_caps.h"

#include <esp_log.h>
#include <esp_heap_caps.h>
#include "freertos/task.h"
#include <unistd.h>
#include <cstring>
#include <new>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <errno.h>

static const char *TAG = "EspTcp";

// 编译期锁死删除 API：tcp_receive 由 xTaskCreateWithCaps 创建，只能走 caps 版删除。
static_assert(decide_receive_task_delete_api(/*created_with_caps=*/true) ==
                  ReceiveTaskDeleteApi::kVTaskDeleteWithCaps,
              "WithCaps 创建的接收任务必须 vTaskDeleteWithCaps，否则栈/TCB 泄漏");

// 接收任务单次 recv 的等待上限（REQ-21 / AC-21 / T21）。
// 设成有限值后 ReceiveTask 能周期性回到循环顶部检查 connected_ 退出条件，
// 不会永久阻塞在 recv()；Disconnect 置 connected_=false 后任务即可自行退出。
static constexpr int kReceiveTimeoutMs = 500;

// 接收任务栈深（REQ-21 / AC-21 / T21）：栈深常量已收口到 receive_task_caps.h 的
// decide_receive_task_stack_depth()，本处只取用（改一处全链路生效）。
// 历史：4096→8192→16384（旧版整棵下行 handler 树下 8192 曾 stack overflow）。
// 2026-11-22 降栈回 8192（降级 6144）：handler 重构后真机 HWM 峰值仅 2332~3660B，
// 16KB 87% 浪费且 WS 重连时新旧两栈并存需 32KB 撑爆片内连续块；详见 receive_task_caps.h。
static constexpr uint32_t kReceiveTaskStackDepth =
    decide_receive_task_stack_depth(/*degraded=*/false);
static constexpr uint32_t kReceiveTaskStackFallbackDepth =
    decide_receive_task_stack_depth(/*degraded=*/true);
static_assert(kReceiveTaskStackDepth > kReceiveTaskStackFallbackDepth,
              "常态接收栈必须大于降级栈（降级仅在常态创建失败时启用）");

// 栈落域（运行期，按上层 SetReceiveStackTouchFlash 声明决定）：
// · WS（默认声明碰 flash）：片内 DRAM——下行 emote/llm 回调在本任务上同步执行，会读
//   littlefs 主题包 / NVS（关 cache 期间 PSRAM 不可访问），栈放 PSRAM 会命中关 cache
//   断言并复位（2026-11-02 崩溃复盘，红线见 receive_task_caps.h）。
// · HTTP（HttpClient 声明回调不碰 flash，OnTcpData 只做入队缓冲与协议解析；flash 落盘
//   都在调用方 Read 循环的任务上下文执行）：栈落 PSRAM——2026-11-22 睡眠主题下载失败
//   复盘：进入睡眠瞬间片内最大连续块仅 5620B，8KB/降级 6KB 接收栈均分配失败，HTTP 连接
//   无须占片内，落 PSRAM 释放该压力。
constexpr uint32_t ReceiveTaskStackCaps(bool touch_flash) {
    return decide_receive_task_stack_domain(touch_flash) == ReceiveTaskStackDomain::kInternal
               ? MALLOC_CAP_INTERNAL
               : (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}


// 接收任务优先级：必须高于可能长时间自旋的应用任务（数字人渲染 prio 3、
// 主题更新 prio 5），否则接收任务被饿死 → 数据滞留 socket 缓冲、
// 上层读超时。取 5 与主题更新任务对齐，仍低于 FreeRTOS 内核任务
// （LWIP tcpip 18 / WiFi 23）。
static constexpr UBaseType_t kReceiveTaskPriority = 5;

// 接收任务退出前打 HWM：实测整棵下行 handler 树的栈峰值，用数据校验降级栈是否安全。
// 模板参数 Depth 与创建时的栈深同源，避免把降级任务误当成 16KB 解读；本函数运行在
// 任务自身上下文且不触碰 this（被动断连回调可能已同步 delete 本对象）。
// 必须放匿名 namespace：esp_ssl.cc 有同名同签名模板，外部链接会被链接器按 COMDAT
// 合并成一份，导致日志 TAG 与任务名错配（2026-11-07 真机出现 "EspSsl: tcp_receive
// 退出 ..."），且属 ODR 违规的未定义行为。
namespace {
// 接收任务参数：把「本对象指针」与「退出事件组句柄」以值形式带进任务。
// 退出段只用拷到栈上的 exit_group，不再解引用 EspTcp —— 被动断连回调可能让上层
// 走完 Close/析构流程，对象随时可能失效（2026-11-07 Guru 复盘）。
struct EspTcpTaskArgs {
    EspTcp* tcp;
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

EspTcp::EspTcp() {
    event_group_ = xEventGroupCreate();
}

EspTcp::~EspTcp() {
    Disconnect();

    if (event_group_ != nullptr) {
        vEventGroupDelete(event_group_);
        event_group_ = nullptr;
    }
}

NetworkResult<> EspTcp::Connect(const std::string& host, int port) {
    // 确保先断开已有连接
    if (connected_) {
        Disconnect();
    }

    struct sockaddr_in server_addr;
    bzero(&server_addr, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    // host is domain
    struct hostent *server = gethostbyname(host.c_str());
    if (server == NULL) {
        ESP_LOGE(TAG, "Failed to get host by name");
        return Fail(NetworkError::FromHErrno(h_errno));
    }
    memcpy(&server_addr.sin_addr, server->h_addr, server->h_length);
    ESP_LOGI(TAG, "Resolved %s -> %s", host.c_str(), inet_ntoa(*(struct in_addr *)server->h_addr));

    tcp_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_fd_ < 0) {
        ESP_LOGE(TAG, "Failed to create socket");
        return Fail(NetworkError::FromErrno(errno));
    }

    // 有限接收超时（REQ-21 / AC-21 / T21）：没有它，ReceiveTask 会无限期阻塞在 recv()，
    // 即使 close(fd) 也无法可靠唤醒，导致 Disconnect 等待接收任务退出必然超时、
    // 每次建连失败都泄漏一个任务 + 一个 socket（累积后设备永久不可连）。
    struct timeval rcv_timeout = {};
    rcv_timeout.tv_sec = kReceiveTimeoutMs / 1000;
    rcv_timeout.tv_usec = (kReceiveTimeoutMs % 1000) * 1000;
    if (setsockopt(tcp_fd_, SOL_SOCKET, SO_RCVTIMEO, &rcv_timeout, sizeof(rcv_timeout)) < 0) {
        ESP_LOGW(TAG, "Failed to set SO_RCVTIMEO (errno=%d), recv may block indefinitely", errno);
    }

    int ret = connect(tcp_fd_, (struct sockaddr*)&server_addr, sizeof(server_addr));
    if (ret < 0) {
        auto err = NetworkError::FromErrno(errno);
        ESP_LOGE(TAG, "Failed to connect to %s:%d: %s", host.c_str(), port, err.ToString().c_str());
        close(tcp_fd_);
        tcp_fd_ = -1;
        return Fail(err);
    }

    connected_ = true;

    xEventGroupClearBits(event_group_, ESP_TCP_EVENT_RECEIVE_TASK_EXIT);
    // 接收任务栈落域（运行期）：按上层声明走片内红线 / PSRAM，见上方 ReceiveTaskStackCaps
    // 注释。创建失败须显式回滚并上报，不得静默（L4 check_task_caps）。
    // 两个入口分开写：常态与降级的栈深是编译期常量，HWM 日志据此标注；二者都在
    // Connect() 成员作用域内定义，可访问 private ReceiveTask()。
    // 退出位由任务入口在 ReceiveTask() **完全返回之后**置：原实现把 EXIT 位置位放在
    // ReceiveTask() 内部（被动断连时甚至在 DoDisconnect(false) 之前），主动 Disconnect()
    // 等到该位即返回，上层 HttpClient 随即析构释放本对象，而被动路径还在
    // DoDisconnect(false) 里访问 callback_mutex_ → LoadProhibited（2026-11-07 真机
    // addr2line 定位）。置位所需的事件组句柄以值形式随任务参数带入，退出段不再
    // 解引用 this。
    auto* task_args = new (std::nothrow) EspTcpTaskArgs{this, event_group_};
    if (task_args == nullptr) {
        ESP_LOGE(TAG, "接收任务参数分配失败，连接中止");
        connected_ = false;
        close(tcp_fd_);
        tcp_fd_ = -1;
        return Fail(NetworkError::ConnectFailed());
    }
    const auto normal_entry = +[](void* arg) {
        auto* args = static_cast<EspTcpTaskArgs*>(arg);
        EspTcp* tcp = args->tcp;
        const EventGroupHandle_t exit_group = args->exit_group;
        delete args;
        tcp->ReceiveTask();
        // 此后不得再解引用 tcp：被动断连回调可能已让上层走完析构流程。
        // 同时置 CB_DONE：主动方走 else 分支时等的是 EXIT 且 CB_DONE。
        xEventGroupSetBits(exit_group, ESP_TCP_EVENT_RECEIVE_TASK_EXIT |
                                       ESP_TCP_EVENT_DISCONNECT_CB_DONE);
        LogReceiveStackHwm<kReceiveTaskStackDepth>("tcp_receive");
        // WithCaps 创建的任务必须只用 caps 版删除（IDF 硬性约束）：静态分配的片内栈
        // + TCB 不会被 idle 回收，裸自删会让每次建连泄漏一块片内内存。
        vTaskDeleteWithCaps(xTaskGetCurrentTaskHandle());
    };
    const auto fallback_entry = +[](void* arg) {
        auto* args = static_cast<EspTcpTaskArgs*>(arg);
        EspTcp* tcp = args->tcp;
        const EventGroupHandle_t exit_group = args->exit_group;
        delete args;
        tcp->ReceiveTask();
        xEventGroupSetBits(exit_group, ESP_TCP_EVENT_RECEIVE_TASK_EXIT |
                                       ESP_TCP_EVENT_DISCONNECT_CB_DONE);
        LogReceiveStackHwm<kReceiveTaskStackFallbackDepth>("tcp_receive(degraded)");
        vTaskDeleteWithCaps(xTaskGetCurrentTaskHandle());
    };

    // 常态栈：分配失败多为**瞬时**碎片——上一个连接的 WithCaps 栈由 IDF cleanup
    // task 异步回收，等 50ms 往往就能拿到连续块。先有界重试常态栈、再降级，避免直接
    // 降级后仍失败（2026-11-07 高频压测 largest=6388B 时 12KB 也拿不到）。
    // 落域：按上层声明选 caps；声明 PSRAM（HTTP）但整轮失败时回退片内再走一轮
    // （无 PSRAM 板型 / PSRAM 耗尽兜底，片内是红线安全域，正确性不受影响）。
    TaskHandle_t created_task = nullptr;
    BaseType_t created = pdFAIL;
    uint32_t stack_caps = ReceiveTaskStackCaps(receive_stack_touch_flash_);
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
            created = xTaskCreateWithCaps(normal_entry, "tcp_receive",
                kReceiveTaskStackDepth, task_args, kReceiveTaskPriority, &created_task, stack_caps);
            if (created == pdPASS) break;
        }
        if (created == pdPASS) break;
        // 片内 DRAM 总量够、但最大连续块被并发建连切碎时常态栈会失败（历史真机
        // free=27887B / largest=15348B 恰差 1036B 拿不到 16KB；降栈后该压力已减半）。
        // 降级栈同样有界重试，仍失败才中止连接。
        const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        ESP_LOGW(TAG, "%uB 片内栈不足（最大连续块=%uB），降级 %uB 重试",
                 static_cast<unsigned>(kReceiveTaskStackDepth),
                 static_cast<unsigned>(largest),
                 static_cast<unsigned>(kReceiveTaskStackFallbackDepth));
        for (int attempt = 0; attempt <= kReceiveTaskCreateRetryCount; ++attempt) {
            if (attempt > 0) vTaskDelay(pdMS_TO_TICKS(kReceiveTaskCreateRetryDelayMs));
            created_task = nullptr;
            created = xTaskCreateWithCaps(fallback_entry, "tcp_receive",
                kReceiveTaskStackFallbackDepth, task_args, kReceiveTaskPriority, &created_task, stack_caps);
            if (created == pdPASS) break;
        }
    }
    if (created != pdPASS) {
        ESP_LOGE(TAG, "接收任务创建失败（栈分配不足），连接中止");
        delete task_args;
        connected_ = false;
        close(tcp_fd_);
        tcp_fd_ = -1;
        return Fail(NetworkError::ConnectFailed());
    }
    receive_task_handle_ = created_task;
    return {};
}

void EspTcp::Disconnect() {
    // 不论 connected_ 状态，都确保接收任务连同其断连/数据回调彻底退出后再返回——
    // 否则上层 HttpClient 析构时可能与仍在回飞的 OnTcpDisconnected 竞态，踩坏 mutex_
    // （use-after-free，2026-11-02 崩溃复盘）。原实现在 !connected_ 时直接返回，导致
    // 被动断连后 HttpClient 析构未等待接收任务，触发悬空回调。
    DoDisconnect(true);
}

void EspTcp::DoDisconnect(bool wait_for_task) {
    // 同一 EspTcp 的主动/被动断连可能并发（如 HttpClient 析构的主动 Disconnect 与
    // 接收任务 recv 致命失败的被动断连同时发生）。disconnecting_ 保证「关 fd + 触发回调」
    // 只由一个调用方执行，其余调用方转为等待方，避免重复 close / 重复触发 / 并发重入。
    bool am_disconnecting = false;
    {
        std::lock_guard<std::mutex> lk(callback_mutex_);
        if (!disconnecting_) {
            disconnecting_ = true;
            am_disconnecting = true;
        }
    }

    if (am_disconnecting) {
        connected_ = false;

        if (tcp_fd_ != -1) {
            // 先 shutdown 再 close（REQ-21 / AC-21 / T21）：主动唤醒可能正阻塞在 recv() 的
            // 接收任务，配合 SO_RCVTIMEO 让它尽快走到循环顶部的 connected_ 检查并自行退出。
            // 仅靠 close(fd) 在 lwIP 上无法可靠唤醒另一任务里阻塞的 recv，这正是
            // 「Failed to wait for receive task exit」的成因。
            int fd = tcp_fd_;
            tcp_fd_ = -1;
            shutdown(fd, SHUT_RDWR);
            close(fd);

            // 只有主动断开时才需要等待接收任务退出
            // 被动断开时，当前就是接收任务，不需要等待（且不可等待，会死锁）
            if (wait_for_task && receive_task_handle_ != nullptr) {
                auto bits = xEventGroupWaitBits(event_group_, ESP_TCP_EVENT_RECEIVE_TASK_EXIT,
                                                pdFALSE, pdFALSE, pdMS_TO_TICKS(10000));
                if (!(bits & ESP_TCP_EVENT_RECEIVE_TASK_EXIT)) {
                    ESP_LOGE(TAG, "Failed to wait for receive task exit");
                }
                receive_task_handle_ = nullptr;
            }
        }

        // 取出并清空断连回调（互斥保护：确保恰好一次调用，且与被动路径的接收任务不重入/
        // 不并发；同时杜绝 HttpClient 析构后回调仍持有其 mutex_ 的 use-after-free）。
        std::function<void()> cb;
        {
            std::lock_guard<std::mutex> lk(callback_mutex_);
            cb = std::move(disconnect_callback_);
            disconnect_callback_ = nullptr;
        }
        if (cb) {
            cb();  // 锁外调用，避免回调内再触发 Disconnect 造成死锁
        }
        // 标记断连回调已执行完毕，主动 Disconnect() 的等待方据此确认回调生命周期结束。
        xEventGroupSetBits(event_group_, ESP_TCP_EVENT_DISCONNECT_CB_DONE);
    } else {
        // 已有其它调用方正在断连：本调用只需等待其完成（仅在需要等待时）。
        // 必须等 EXIT「且」CB_DONE（xWaitForAllBits=pdTRUE）：被动路径先置 EXIT 再回飞
        // 回调，若只等任一(EXIT)会在回调尚未执行完时就把等待方(如 ~HttpClient)放行，
        // 导致其在本对象仍被回调引用期间销毁 → use-after-free 堆踩踏（InstrPIFAddrError）。
        if (wait_for_task) {
            xEventGroupWaitBits(event_group_,
                                ESP_TCP_EVENT_RECEIVE_TASK_EXIT | ESP_TCP_EVENT_DISCONNECT_CB_DONE,
                                pdFALSE, pdTRUE, pdMS_TO_TICKS(10000));
        }
    }
}

int EspTcp::Send(const std::string& data) {
    if (!connected_) {
        ESP_LOGE(TAG, "Not connected");
        return -1;
    }

    size_t total_sent = 0;
    size_t data_size = data.size();
    const char* data_ptr = data.data();

    while (total_sent < data_size) {
        int ret = send(tcp_fd_, data_ptr + total_sent, data_size - total_sent, 0);

        if (ret <= 0) {
            ESP_LOGE(TAG, "Send failed: ret=%d, errno=%d", ret, errno);
            return ret;
        }

        total_sent += ret;
    }

    return total_sent;
}

void EspTcp::ReceiveTask() {
    std::string data;
    while (connected_) {
        // 单次 recv 缓冲：1500 → 4096（2026-11-01）。
        // 1500 只能勉强装一个 MSS(1440)，大响应（主题包 / 固件）要二十几轮 recv+解析；
        // 4096 一次可收下 MWS 级别的数据，显著降低往返轮数与每次的分包开销。
        // 该缓冲是堆分配（std::string 容量复用），不占任务栈。
        data.resize(4096);
        int ret = recv(tcp_fd_, data.data(), data.size(), 0);
        if (ret < 0) {
            // 非致命：接收超时或暂无可读数据。回到循环顶部重新检查 connected_ —— 这样
            // Disconnect 置 connected_=false 后本任务能自行退出，不再永久阻塞在 recv()
            // （REQ-21 / AC-21 / T21）。注意 lwIP 下 SO_RCVTIMEO 超时 errno 是 ETIMEDOUT
            // （不是 EAGAIN），POSIX 下才多为 EAGAIN/EWOULDBLOCK；三者在收到对端数据前都
            // 应视为「再等等」，绝不能当致命错误去 DoDisconnect（否则会把正常的接收空闲
            // 误判为连接断开，破坏 HttpClient 等依赖长空闲接收的协议）。
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT) {
                continue;
            }
            // 诊断埋点：先留存 errno，ESP_LOGE 内部调用可能改写它；打印错误码与文本
            // 以区分 ECONNRESET / ENETUNREACH / EHOSTUNREACH 等被动断连原因。
            const int saved_errno = errno;
            ESP_LOGE(TAG, "TCP receive failed: %d errno=%d(%s)", ret, saved_errno,
                     strerror(saved_errno));
            // 被动断开，不需要等待接收任务退出（当前就是接收任务）。
            // 退出位**不在这里置**：早期置位会让主动 Disconnect() 提前放行，上层随即
            // 析构本对象，而本函数接下来还要在 DoDisconnect(false) 里访问
            // callback_mutex_ → use-after-free（2026-11-07 Guru Meditation 复盘）。
            // EXIT / CB_DONE 统一由任务入口 lambda 在本函数完全返回之后置位。
            DoDisconnect(false);
            return;
        }
        if (ret == 0) {
            // 对端关闭连接（EOF）：同上 —— 退出位由任务入口 lambda 在返回后置位。
            DoDisconnect(false);
            return;
        }

        // 在互斥保护下拷贝回调再于锁外调用：与 OnStream/OnDisconnected/teardown 的写入互斥，
        // 避免读到被并发改写（如 CloseTransport 摘回调）的 std::function 导致野指针调用
        // （2026-11-02 InstrPIFAddrError 崩溃）。
        std::function<void(const std::string&)> stream_cb;
        {
            std::lock_guard<std::mutex> lk(callback_mutex_);
            stream_cb = stream_callback_;
        }
        if (stream_cb) {
            data.resize(ret);
            stream_cb(data);
        }
    }
    // 正常退出（connected_ 被另一任务的 Disconnect() 置 false）：EXIT / CB_DONE 由
    // 任务入口 lambda 在本函数返回后立即置位，主动 Disconnect() 的 xEventGroupWaitBits
    // 不会白等 10s；此处不再触碰 this，避免与上层析构竞态。
}

