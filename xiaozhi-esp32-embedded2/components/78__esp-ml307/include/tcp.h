#ifndef TCP_H
#define TCP_H

#include "network_error.h"

#include <functional>
#include <mutex>
#include <string>

class Tcp {
public:
    virtual ~Tcp() = default;
    virtual NetworkResult<> Connect(const std::string& host, int port) = 0;
    virtual void Disconnect() = 0;
    virtual int Send(const std::string& data) = 0;

    virtual void OnStream(std::function<void(const std::string& data)> callback) {
        // 互斥保护：与接收任务回飞回调（EspTcp::ReceiveTask）的读取互斥，避免 std::function
        // 被并发改写/读取导致内部指针踩坏（2026-11-02 InstrPIFAddrError 崩溃）。
        std::lock_guard<std::mutex> lk(callback_mutex_);
        stream_callback_ = callback;
    }

    virtual void OnDisconnected(std::function<void()> callback) {
        std::lock_guard<std::mutex> lk(callback_mutex_);
        disconnect_callback_ = callback;
    }

    // 接收任务栈落域声明（默认 no-op = 保守假定回调会碰 flash，栈落片内）。
    // 红线见 receive_task_caps.h：接收任务栈在**同步**执行会读 NVS/Flash 的回调时
    // （spi_flash 关 cache 期间 PSRAM 不可访问）必须落片内；仅当上层确定其 OnStream
    // 回调不触碰 flash 时可置 false，允许栈落 PSRAM，省出片内连续块
    // （2026-11-22 睡眠主题下载失败复盘：片内最大连续块仅 5620B，HTTP 接收栈
    // 8KB/降级 6KB 均分配失败）。WS 下行会同步派发读 littlefs/NVS 的 handler，不得改。
    virtual void SetReceiveStackTouchFlash(bool touch_flash) { (void)touch_flash; }

    bool connected() const { return connected_; }

protected:
    NetworkResult<> Fail(NetworkError err) {
        last_error_ = err;
        return std::unexpected(err);
    }

    std::function<void(const std::string& data)> stream_callback_;
    std::function<void()> disconnect_callback_;
    std::mutex callback_mutex_;  // 保护 stream_callback_/disconnect_callback_ 读写，避免与接收任务
                                // 回飞回调竞争（2026-11-02 InstrPIFAddrError 崩溃）。
    NetworkError last_error_{};
    bool connected_ = false;
};

#endif  // TCP_H
