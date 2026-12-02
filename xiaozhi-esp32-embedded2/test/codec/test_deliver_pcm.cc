// test_deliver_pcm.cc — 下行音频输出投递纯逻辑 host 单测（specs/xiaozhi-service plan/unittest.md UT-F26）。
//
// 覆盖：DeliverPcm 在 ring 有空间时把整段 PCM 完整写出；ring 满时经 yield_cb 退避并最终写全；
// 无 yield 且满时立即停（不死循环）；max_idle 护栏生效（codec 恒写不进时放弃剩余、不挂死）；
// 空指针 / 零样本安全返回 0。
//
// 仅依赖 framework::CodecDevice 抽象接口 + 三个极简 ESP 桩头（host 可编译，零 FreeRTOS 依赖）。
// 注意：所有涉及退避的用例都必须传**有界 max_idle**——否则投递被改坏（Write 恒返回 0）时
// 用例会无限退避挂死，回归应表现为"快速失败"而非"卡死"。
// 运行：cmake -S test/codec -B /tmp/codec_test && cmake --build /tmp/codec_test -j"$(nproc)" &&
//       ctest --test-dir /tmp/codec_test --output-on-failure

#include <cstdint>
#include <cstddef>

#include "device/audio_output.h"
#include "device/codec.h"

#include <unity.h>

namespace {

// 记录型 mock codec：模拟"播放 ring"，可设容量；Write 返回本次写入样本数（≤剩余容量）。
// 注意：StartOutput 由调用方（生产侧 output_started_ 守护）负责，DeliverPcm 不调用它，
// 故本 mock 的 StartOutput 仅作占位、不计入"样本写出"断言。
class MockCodec : public framework::CodecDevice {
public:
    long long total_written = 0;
    int ring_capacity = -1;   // -1 = 无限；0 = 满；>0 = 剩余可写样本
    int write_calls = 0;

    esp_err_t StartOutput(framework::AudioFrameCallback, void*) override { return ESP_OK; }
    void StopOutput() override {}
    // Device 基类纯虚实现（本测试不涉设备生命周期，占位即可）。
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    int Write(const int16_t* data, int samples) override {
        ++write_calls;
        if (ring_capacity == 0) return 0;            // ring 满
        const int n = (ring_capacity < 0)
                          ? samples
                          : (samples < ring_capacity ? samples : ring_capacity);
        ring_capacity -= n;
        total_written += n;
        (void)data;
        return n;
    }
};

// ④ 用的退避回调：每次让出后"宿主拉取"，ring 恢复空间。
MockCodec* g_codec = nullptr;
void YieldRefill() { if (g_codec != nullptr) g_codec->ring_capacity = 10; }

// ⑥ 用的退避回调：只计数、不恢复空间（模拟"一直写不进"，验证 max_idle 护栏不会挂死）。
int g_yield_count = 0;
void YieldCountOnly() { ++g_yield_count; }

}  // namespace

// ① ring 无限：整段 PCM 完整写出。
void deliver_writes_all_samples(void) {
    MockCodec c;
    c.ring_capacity = -1;
    int16_t pcm[100] = {0};
    for (int i = 0; i < 100; ++i) pcm[i] = static_cast<int16_t>(i);
    const int written = framework::DeliverPcm(&c, pcm, 100, nullptr);
    TEST_ASSERT_EQUAL_INT(100, written);
    TEST_ASSERT_EQUAL_INT64(100, c.total_written);
}

// ② 空指针 / 零样本安全返回 0，不崩溃、不调 Write。
void deliver_null_safe(void) {
    MockCodec c;
    TEST_ASSERT_EQUAL_INT(0, framework::DeliverPcm(nullptr, nullptr, 100, nullptr));
    TEST_ASSERT_EQUAL_INT(0, framework::DeliverPcm(&c, nullptr, 100, nullptr));
    TEST_ASSERT_EQUAL_INT(0, framework::DeliverPcm(&c, reinterpret_cast<const int16_t*>(1), 0, nullptr));
    TEST_ASSERT_EQUAL_INT(0, c.write_calls);
}

// ③ ring 满且无 yield：立即停，不死循环，返回已写（此处为 0）。
void deliver_no_yield_stops_when_full(void) {
    MockCodec c;
    c.ring_capacity = 0;
    int16_t pcm[100] = {0};
    const int written = framework::DeliverPcm(&c, pcm, 100, nullptr);
    TEST_ASSERT_EQUAL_INT(0, written);
    TEST_ASSERT_EQUAL_INT(1, c.write_calls);  // 仅探测一次满即停，不死循环
}

// ④ ring 受限 + yield 退避（每次让出后 ring 恢复空间）：最终写全。
// max_idle 给足上限（正常路径不触发），但仍是有限值 ⇒ 实现被改坏时快速失败而非挂死。
void deliver_ring_full_then_refill_writes_all(void) {
    MockCodec c;
    c.ring_capacity = 10;
    g_codec = &c;
    int16_t pcm[100] = {0};
    const int written = framework::DeliverPcm(&c, pcm, 100, &YieldRefill, 1000);
    g_codec = nullptr;
    TEST_ASSERT_EQUAL_INT(100, written);
    TEST_ASSERT_EQUAL_INT64(100, c.total_written);
}

// ⑤ 部分容量（不触发满）+ 无 yield：一次写满剩余即停。
void deliver_partial_capacity_no_yield(void) {
    MockCodec c;
    c.ring_capacity = 40;  // 只能写 40，yield 为空 ⇒ 写 40 后满即停
    int16_t pcm[100] = {0};
    const int written = framework::DeliverPcm(&c, pcm, 100, nullptr);
    TEST_ASSERT_EQUAL_INT(40, written);
}

// ⑥ max_idle 护栏：codec 恒写不进时，退避到上限即放弃剩余（防死循环卡死），不挂死。
void deliver_max_idle_guard_stops(void) {
    MockCodec c;
    c.ring_capacity = 0;  // 恒满 ⇒ Write 恒返回 0
    int16_t pcm[100] = {0};
    g_yield_count = 0;
    const int written = framework::DeliverPcm(&c, pcm, 100, &YieldCountOnly, 5);
    TEST_ASSERT_EQUAL_INT(0, written);            // 剩余样本被放弃
    TEST_ASSERT_EQUAL_INT(4, g_yield_count);      // 退避次数受 max_idle 约束（未达上限前让出）
    TEST_ASSERT_TRUE(c.write_calls >= 5);         // 确实反复尝试过
}

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(deliver_writes_all_samples);
    RUN_TEST(deliver_null_safe);
    RUN_TEST(deliver_no_yield_stops_when_full);
    RUN_TEST(deliver_ring_full_then_refill_writes_all);
    RUN_TEST(deliver_partial_capacity_no_yield);
    RUN_TEST(deliver_max_idle_guard_stops);
    return UNITY_END();
}
