// 20261201_opus-dec-lifecycle：OPUS 解码器生命周期并发安全 host 纯逻辑测试（AC-202）。
//
// 覆盖对象：main/xiaozhi/include/opus_dec_lifecycle.h（零 ESP 依赖 inline 头，host 经
// __has_include 分支用 std::mutex/std::thread，固件用 FreeRTOS 静态信号量，结构同构）。
// 集成点：integration-test.md IP-30/IT-30 断言①②③；行为级 handle(0) 断言④由
// test/boot/run_offline_prompt_e2e.sh QEMU 交错场景兜底。

#include "opus_dec_lifecycle.h"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include "unity.h"

namespace {

// ── AC-202①：离线提示重复唤起——旧任务退出等待决策（含超时降级） ──

void TestAc202RestartLaunchAfterPrevExit(void) {
    // 旧播报任务已确认退出 → 允许拉起新任务
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kLaunch,
                      app::opus_dec_lifecycle::DecideRestart(true, 0));
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kLaunch,
                      app::opus_dec_lifecycle::DecideRestart(true, 9999));
}

void TestAc202RestartWaitWhilePrevAlive(void) {
    // 旧任务仍在途且未超等待预算 → 继续等待，不得复用成员句柄拉新任务
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kWaitPrevExit,
                      app::opus_dec_lifecycle::DecideRestart(false, 0));
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kWaitPrevExit,
                      app::opus_dec_lifecycle::DecideRestart(false, 300));
}

void TestAc202RestartDegradeOnWaitTimeout(void) {
    // 等待超预算（旧任务迟迟不退出）→ 降级：跳过本轮播报、仅装载 10s 定时器（AC-197 降级支）
    const uint32_t budget = app::opus_dec_lifecycle::kPrevExitWaitBudgetMs;
    TEST_ASSERT_TRUE(budget > 0);
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kDegradeArmOnly,
                      app::opus_dec_lifecycle::DecideRestart(false, budget));
    TEST_ASSERT_EQUAL(app::opus_dec_lifecycle::RestartDecision::kDegradeArmOnly,
                      app::opus_dec_lifecycle::DecideRestart(false, budget + 500));
}

// ── AC-202③：会话解码器 close-重建 与 decode 同锁互斥（真线程并发审计） ──

void TestAc202SessionDecoderMutexSerializesOps(void) {
    app::opus_dec_lifecycle::SessionDecoderGuard guard;
    std::atomic<int> inside{0};
    std::atomic<int> reopen_count{0};
    std::atomic<int> decode_ok{0};
    std::atomic<bool> overlap{false};

    // 线程 A：反复 close-重建（持锁区间内 inside 必须独占）
    std::thread opener([&] {
        for (int i = 0; i < 200; ++i) {
            guard.Reopen([&](void* /*old*/) {
                if (inside.fetch_add(1) != 0) overlap = true;
                std::this_thread::sleep_for(std::chrono::microseconds(20));
                inside.fetch_sub(1);
                ++reopen_count;
                return reinterpret_cast<void*>(static_cast<intptr_t>(0x1000 + i));  // 新句柄
            });
        }
    });
    // 线程 B：反复按句柄 decode（持锁区间内同样必须独占）
    std::thread decoder([&] {
        for (int i = 0; i < 200; ++i) {
            guard.WithDecoder([&](void* /*decoder*/) {
                if (inside.fetch_add(1) != 0) overlap = true;
                std::this_thread::sleep_for(std::chrono::microseconds(20));
                inside.fetch_sub(1);
                ++decode_ok;
            });
        }
    });
    opener.join();
    decoder.join();

    TEST_ASSERT_FALSE(overlap.load());           // 任一时刻至多一个操作在锁内（TOCTOU 关闭）
    TEST_ASSERT_EQUAL_INT(200, reopen_count);    // 每次 Reopen 的 fn 都执行（close+open 不丢）
    TEST_ASSERT_EQUAL_INT(200, decode_ok.load());  // 句柄有效期间 decode 不被静默丢弃
}

void TestAc202SessionDecoderDecodeRejectedWhenClosed(void) {
    // 句柄为空（未打开/已关闭）时 WithDecoder 不执行 fn 且返回 false——
    // 锁内检查与调用一次性完成，杜绝"过了空判但句柄已被别人关掉"的悬空调用。
    app::opus_dec_lifecycle::SessionDecoderGuard guard;
    bool called = false;
    TEST_ASSERT_FALSE(guard.WithDecoder([&](void*) { called = true; }));
    TEST_ASSERT_FALSE(called);

    // 打开后可 decode，关闭后再次拒绝
    guard.Reopen([&](void*) { return reinterpret_cast<void*>(0x2000); });
    TEST_ASSERT_TRUE(guard.WithDecoder([&](void* d) {
        TEST_ASSERT_EQUAL_PTR(reinterpret_cast<void*>(0x2000), d);
    }));
    guard.Reopen([&](void* old) {
        TEST_ASSERT_EQUAL_PTR(reinterpret_cast<void*>(0x2000), old);  // Reopen 收到旧句柄供 close
        return static_cast<void*>(nullptr);                            // 模拟打开失败 → 句柄清空
    });
    TEST_ASSERT_FALSE(guard.WithDecoder([&](void*) { called = true; }));
    TEST_ASSERT_FALSE(called);
}

// ── AC-202②：离线解码器生命周期收敛——open/decode/close 全部归播报任务上下文 ──
// 结构性保证（句柄不再以可跨任务写的成员形式共享），此处锁定其决策纯函数口径：
// 播报任务内允许 open/decode/close，事件/网络回调上下文一律拒绝（历史 panic 红线）。

void TestAc202OfflineDecoderContextPolicy(void) {
    using app::opus_dec_lifecycle::DecoderCtx;
    using app::opus_dec_lifecycle::MayTouchOfflineDecoder;
    TEST_ASSERT_TRUE(MayTouchOfflineDecoder(DecoderCtx::kPlaybackTask));   // 播报任务栈内
    TEST_ASSERT_FALSE(MayTouchOfflineDecoder(DecoderCtx::kEventTask));     // 事件任务（小栈）
    TEST_ASSERT_FALSE(MayTouchOfflineDecoder(DecoderCtx::kNetCallback));   // WS 回调（历史 panic）
}

}  // namespace

// Unity vanilla API：本套用例无共享夹具，空实现即可。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(TestAc202RestartLaunchAfterPrevExit);
    RUN_TEST(TestAc202RestartWaitWhilePrevAlive);
    RUN_TEST(TestAc202RestartDegradeOnWaitTimeout);
    RUN_TEST(TestAc202SessionDecoderMutexSerializesOps);
    RUN_TEST(TestAc202SessionDecoderDecodeRejectedWhenClosed);
    RUN_TEST(TestAc202OfflineDecoderContextPolicy);
    return UNITY_END();
}
