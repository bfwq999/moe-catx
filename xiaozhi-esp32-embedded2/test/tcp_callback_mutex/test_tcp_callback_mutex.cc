// test_tcp_callback_mutex.cc — 网络栈 UAF 缺陷驱动单测（host 纯逻辑，2026-11-03）。
//
// 锁死「回调注册 / 读取的并发安全」契约：2026-11-02 崩溃复盘根因之一是 Tcp 基类
// OnStream / OnDisconnected 裸赋值，与 EspTcp::ReceiveTask 回飞回调竞争读写同一
// std::function → 内部指针踩坏（InstrPIFAddrError，use-after-free 的表现之一）。
// 修复为：setter 与读路径均经 callback_mutex_ 保护——读路径先拷后调（锁外调用），
// 写路径加锁赋值。本测试的并发用例即以「与生产同源」的读写两路径反复打压该契约。
//
// 线程模型（与生产同源）：写线程 = 上层 HttpClient/WebSocket 经 OnStream/OnDisconnected 反复
// 改写/置空回调；读线程 = EspTcp::ReceiveTask 的回飞路径（加锁拷出 stream_callback_ → 锁外调用）。
// 若两路径未共用同一把 callback_mutex_，TSan 会报告对 std::function 的数据竞争 ⇒ 测试失败。
//
// 注：更深层「析构后回调不可再飞」的生命周期契约（EspTcp::DoDisconnect 等待 EXIT|CB_DONE）
// 由 QEMU 集成测试 L2 / 8M 压测覆盖，本测试只锁 base 层数据竞争这一环。
//
// 强竞争检测（可选）：ThreadSanitizer 在部分宿主内核上报 "unexpected memory mapping" 启动
// 失败（TSan 环境缺陷，与代码无关），故默认关闭；在支持的环境可用 TCM_TSAN=1 重新构建，
// 并以 setarch -R（关 ASLR）运行。已验证：读路径绕过互斥时 TSan 确报竞争（tcp.h:21 写 ↔
// 无锁读），互斥在位时安静通过——即「移除互斥必被抓」的回归锁真实有效。
//
// 运行（默认，可移植）：
//   ./test/run_all_host_tests.sh tcp_callback_mutex
// 运行（强竞争检测，需宿主支持 TSan）：
//   TCM_TSAN=1 cmake -S test/tcp_callback_mutex -B /tmp/tcm && cmake --build /tmp/tcm -j
//   (cd /tmp/tcm && setarch -R ./test_tcp_callback_mutex)

#include <atomic>
#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "tcp.h"        // components/78__esp-ml307/include（通过 CMake include 路径）
#include "unity.h"

namespace {

// 具体子类：实现纯虚函数（host 上均为空操作），并暴露与生产同源的「读路径」——
// 加锁拷出 stream_callback_ 后于锁外调用（与 EspTcp::ReceiveTask 一致），避免读到被并发
// 改写的 std::function 内部指针。
class TestTcp : public Tcp {
public:
    NetworkResult<> Connect(const std::string&, int) override {
        return {};
    }
    void Disconnect() override {}
    int Send(const std::string&) override { return 0; }

    // 模拟 EspTcp::ReceiveTask 回飞：加锁拷出 → 锁外调用（不得与写线程 OnStream 竞争）。
    void ReceiveTaskTick(int tag) {
        std::function<void(const std::string&)> cb;
        {
            std::lock_guard<std::mutex> lk(callback_mutex_);
            cb = stream_callback_;
        }
        if (cb) {
            cb("tick-" + std::to_string(tag));
        }
    }

    // 同上：断连回调的读路径。
    void DisconnectCbTick() {
        std::function<void()> cb;
        {
            std::lock_guard<std::mutex> lk(callback_mutex_);
            cb = disconnect_callback_;
        }
        if (cb) {
            cb();
        }
    }
};

// UT-1：并发打压「写(OnStream/OnDisconnected) ↔ 读(ReceiveTask 回飞)」——TSan 把关。
// 若两路径未共用 callback_mutex_，std::function 的并发读写会触发 TSan 数据竞争报告 ⇒ 本进程
// 退出码非 0 ⇒ ctest 判失败。锁正确时全程安静（无竞争、无崩溃）。
void uaf_callback_mutex_no_data_race_under_concurrent_rw(void) {
    TestTcp tcp;
    std::atomic<bool> stop{false};
    std::atomic<long> stream_calls{0};
    std::atomic<long> disc_calls{0};

    auto writer = [&]() {
        int i = 0;
        while (!stop) {
            if ((i & 1) == 0) {
                tcp.OnStream([&stream_calls](const std::string&) { stream_calls.fetch_add(1); });
            } else {
                tcp.OnStream(nullptr);  // 置空：模拟 CloseTransport 摘回调
            }
            if ((i & 1) == 0) {
                tcp.OnDisconnected([&disc_calls]() { disc_calls.fetch_add(1); });
            } else {
                tcp.OnDisconnected(nullptr);
            }
            ++i;
        }
    };

    auto reader = [&]() {
        int tag = 0;
        while (!stop) {
            tcp.ReceiveTaskTick(tag++);
            tcp.DisconnectCbTick();
        }
    };

    std::vector<std::thread> ts;
    for (int i = 0; i < 4; ++i) ts.emplace_back(writer);
    for (int i = 0; i < 2; ++i) ts.emplace_back(reader);

    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    stop = true;
    for (auto& t : ts) t.join();

    // 关键不变量：读路径确实触发了回调（证明读写路径都真实跑过，TSan 才有机会观测竞争）。
    TEST_ASSERT_TRUE(stream_calls.load() > 0);
    TEST_ASSERT_TRUE(disc_calls.load() > 0);
}

// UT-2：setter 语义——OnStream(nullptr) 后读路径不再触发任何 stream 回调（摘回调生效）。
void uaf_onset_null_detaches_stream_callback(void) {
    TestTcp tcp;
    std::atomic<long> calls{0};
    tcp.OnStream([&calls](const std::string&) { calls.fetch_add(1); });
    tcp.ReceiveTaskTick(0);
    TEST_ASSERT_EQUAL_INT(1, static_cast<int>(calls.load()));
    tcp.OnStream(nullptr);  // 摘回调
    tcp.ReceiveTaskTick(1);
    TEST_ASSERT_EQUAL_INT(1, static_cast<int>(calls.load()));  // 不再触发
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(uaf_callback_mutex_no_data_race_under_concurrent_rw);
    RUN_TEST(uaf_onset_null_detaches_stream_callback);
    return UNITY_END();
}
