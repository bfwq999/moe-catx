// test/network — 框架弱网判定口径 host 单元测试（2026-11-01 新增）。
//
// 覆盖对象：components/framework/device/network_quality.h（纯逻辑、零 ESP 依赖）
//   - IsWeakSignal()：RSSI 分档判定（弱信号阈值 -75dBm，未知 0 不判弱）
//   - ResolveRequestTimeoutMs()：按链路质量分档选择请求超时（弱信号放宽）
//
// 背景：WiFi 已连上但信号差时，TCP 靠重传兜、响应时延被拉长；沿用固定短超时会把
// 「链路慢」误判成「服务不可达」。本测试锁定分档口径，防止阈值被改坏。

#include <unity.h>

#include "device/network_quality.h"

namespace {

// 弱信号判定：阈值边界与未知值。
void TestIsWeakSignal() {
    // 强 / 中等信号：不判弱
    TEST_ASSERT_FALSE(framework::IsWeakSignal(-50));
    TEST_ASSERT_FALSE(framework::IsWeakSignal(-65));
    TEST_ASSERT_FALSE(framework::IsWeakSignal(-74));
    // 阈值边界：-75 判弱（≤ 阈值）
    TEST_ASSERT_TRUE(framework::IsWeakSignal(-75));
    TEST_ASSERT_TRUE(framework::IsWeakSignal(-90));
    // RSSI 未知（0，以太网 / QEMU 板 / 未连接）：不判弱（避免误放宽超时）
    TEST_ASSERT_FALSE(framework::IsWeakSignal(framework::kRssiUnknown));
    TEST_ASSERT_FALSE(framework::IsWeakSignal(0));
}

// 超时分档：弱信号放宽到 weak 档，其余（含未知）用基础档。
void TestResolveRequestTimeoutMs() {
    constexpr int kBase = 10000;
    constexpr int kWeak = 20000;

    TEST_ASSERT_EQUAL_INT(kBase, framework::ResolveRequestTimeoutMs(kBase, kWeak, -50));
    TEST_ASSERT_EQUAL_INT(kBase, framework::ResolveRequestTimeoutMs(kBase, kWeak, -74));
    TEST_ASSERT_EQUAL_INT(kWeak, framework::ResolveRequestTimeoutMs(kBase, kWeak, -75));
    TEST_ASSERT_EQUAL_INT(kWeak, framework::ResolveRequestTimeoutMs(kBase, kWeak, -88));
    // 未知信号：按基础档（不误放宽）
    TEST_ASSERT_EQUAL_INT(kBase, framework::ResolveRequestTimeoutMs(kBase, kWeak, framework::kRssiUnknown));
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(TestIsWeakSignal);
    RUN_TEST(TestResolveRequestTimeoutMs);
    return UNITY_END();
}
