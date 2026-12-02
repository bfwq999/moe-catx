// test_dh_release_gate.cc — 交还超时兜底与完成事件幂等回归锁（2026-12-01 真机复盘）。
//
// 缺陷现象：moe 真机交还开始后渲染任务诊断 eTaskState=Blocked、render_idle=0，
// unloading_ 无人清理，kDigitalHumanReleased(id=10) 永不投递，钟表前台不恢复；
// 后续 wake 受理链被接管/释放等待拖住，服务端收不到 listen.detect，TTS“我在”不播。
//
// 本测试锁死：① 只有「交还在途 + 渲染未空闲 + 等待超时」才强制收尾；
// ② 正常空闲路径与超时兜底路径最多投递一次交还完成事件。

#include "unity.h"

#include <atomic>
#include <cstdint>

#include "dh_release_gate.h"

void setUp(void) {}
void tearDown(void) {}

// AC-99：渲染任务回不到空闲分支时，超时兜底必须触发；未超时/已空闲不得抢跑。
static void test_AC99_force_release_only_after_timeout_and_not_idle(void) {
    constexpr int64_t kTimeout = 1000000;
    TEST_ASSERT_FALSE_MESSAGE(app::dh_release_gate::ShouldForceRelease(
                                  false, false, kTimeout, kTimeout),
                              "未处交还态不得强制收尾");
    TEST_ASSERT_FALSE_MESSAGE(app::dh_release_gate::ShouldForceRelease(
                                  true, true, kTimeout, kTimeout),
                              "渲染已空闲应走正常释放路径，兜底不得抢跑");
    TEST_ASSERT_FALSE_MESSAGE(app::dh_release_gate::ShouldForceRelease(
                                  true, false, kTimeout - 1, kTimeout),
                              "未到阈值不得提前强制收尾");
    TEST_ASSERT_TRUE_MESSAGE(app::dh_release_gate::ShouldForceRelease(
                                 true, false, kTimeout, kTimeout),
                             "超时且渲染未空闲必须触发强制收尾");
    TEST_ASSERT_TRUE(app::dh_release_gate::ShouldForceRelease(
        true, false, kTimeout * 2, kTimeout));
}

// AC-99：正常完成与超时兜底并发时，完成事件只允许投递一次。
static void test_AC99_release_event_claimed_only_once(void) {
    std::atomic<bool> posted{false};
    TEST_ASSERT_TRUE(app::dh_release_gate::ClaimOnce(posted));
    TEST_ASSERT_FALSE_MESSAGE(app::dh_release_gate::ClaimOnce(posted),
                              "重复投递会触发两次 Resume，导致前台争屏");
    posted.store(false);  // 下一轮交还重置
    TEST_ASSERT_TRUE(app::dh_release_gate::ClaimOnce(posted));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC99_force_release_only_after_timeout_and_not_idle);
    RUN_TEST(test_AC99_release_event_claimed_only_once);
    return UNITY_END();
}
