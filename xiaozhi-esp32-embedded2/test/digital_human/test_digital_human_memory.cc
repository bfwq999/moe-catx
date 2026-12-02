// test_digital_human_memory.cc — 内存分配回退路径（T-UT6 / AC-14，绑 基线（内存安全））。
//
// host 纯逻辑测试：直接包含纯分配辅助 dh_caps_alloc.h（分配器可注入），用 mock 分配器
// 模拟「PSRAM 申请失败 → INTERNAL 兜底」「双向失败返回 NULL」「相同 caps 不重复尝试」
// 「DMA 显示源反向优先（INTERNAL → PSRAM）」等路径。对应 design §10.4 第 5 项。
// 固件侧 blink_runtime / mouth_runtime / dh_display_qemu 的回退点均走同一函数。
//
// 运行：ctest --test-dir <build> -R digital_human_memory --output-on-failure

#include <stddef.h>
#include <stdint.h>

#include "unity.h"

#include "dh_caps_alloc.h"

namespace {

// 测试用 caps 占位值（与 ESP 实际位值无关；固件侧的 MALLOC_CAP_* 来自 esp_heap_caps.h，
// 本测试只验证 dh_caps_alloc 的首选/兜底传参语义）。
constexpr uint32_t kCapSpiram = 0x10000000u;
constexpr uint32_t kCapInternal = 0x20000000u;
constexpr uint32_t kCap8Bit = 0x00000008u;

// mock 分配器：记录最近若干次调用的 size/caps，按脚本（g_fail[i]）决定第 i 次调用是否失败。
uint32_t g_caps_seen[8];
size_t g_size_seen[8];
bool g_fail[8];
unsigned g_calls;

void mock_reset(void) {
    g_calls = 0;
    for (unsigned i = 0; i < 8; ++i) {
        g_caps_seen[i] = 0;
        g_size_seen[i] = 0;
        g_fail[i] = false;
    }
}

void* mock_alloc(size_t size, uint32_t caps) {
    const unsigned i = g_calls++;
    if (i < 8) {
        g_caps_seen[i] = caps;
        g_size_seen[i] = size;
        if (g_fail[i]) return NULL;
    }
    return reinterpret_cast<void*>(0x1000 + (i % 8));  // 每次返回不同非空指针
}

// 首选 caps 成功：只调一次，caps 与 size 原样透传，不发生兜底。
void memory_primary_caps_success_no_fallback(void) {
    mock_reset();
    void* p = dh_caps_alloc(mock_alloc, 4096, kCapSpiram | kCap8Bit, kCapInternal | kCap8Bit);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_UINT(1u, g_calls);
    TEST_ASSERT_EQUAL_HEX32(kCapSpiram | kCap8Bit, g_caps_seen[0]);
    TEST_ASSERT_EQUAL_UINT(4096u, g_size_seen[0]);
}

// PSRAM 首选失败 → INTERNAL 兜底成功（current_buffers / neutral_q / rgba / qemu_stage 路径）。
void memory_psram_failure_falls_back_to_internal(void) {
    mock_reset();
    g_fail[0] = true;  // PSRAM 首选失败
    void* p = dh_caps_alloc(mock_alloc, 97280, kCapSpiram | kCap8Bit, kCapInternal | kCap8Bit);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_UINT(2u, g_calls);
    TEST_ASSERT_EQUAL_HEX32(kCapSpiram | kCap8Bit, g_caps_seen[0]);    // 第一次：首选
    TEST_ASSERT_EQUAL_HEX32(kCapInternal | kCap8Bit, g_caps_seen[1]);  // 第二次：兜底
    TEST_ASSERT_EQUAL_UINT(97280u, g_size_seen[1]);                    // size 不变
}

// 双向失败 → 返回 NULL（调用方据此判定 ESP_ERR_NO_MEM）。
void memory_both_fail_returns_null(void) {
    mock_reset();
    g_fail[0] = g_fail[1] = true;
    TEST_ASSERT_NULL(dh_caps_alloc(mock_alloc, 259200, kCapSpiram, kCap8Bit));
    TEST_ASSERT_EQUAL_UINT(2u, g_calls);
}

// 相同 caps 不重复尝试（避免无意义重试）。
void memory_same_caps_no_retry(void) {
    mock_reset();
    g_fail[0] = true;
    TEST_ASSERT_NULL(dh_caps_alloc(mock_alloc, 1024, kCapSpiram, kCapSpiram));
    TEST_ASSERT_EQUAL_UINT(1u, g_calls);
}

// 分配器为 NULL → 直接返回 NULL（不崩溃）。
void memory_null_allocator_returns_null(void) {
    TEST_ASSERT_NULL(dh_caps_alloc(NULL, 1024, kCapSpiram, kCapInternal));
}

// DMA 显示源反向优先（frame_buffers 路径）：INTERNAL 优先、失败 PSRAM 兜底。
void memory_dma_source_internal_first(void) {
    mock_reset();
    void* p = dh_caps_alloc(mock_alloc, 14952, kCapInternal | kCap8Bit, kCapSpiram | kCap8Bit);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_UINT(1u, g_calls);
    TEST_ASSERT_EQUAL_HEX32(kCapInternal | kCap8Bit, g_caps_seen[0]);
    mock_reset();
    g_fail[0] = true;  // 片内失败 → PSRAM 兜底
    p = dh_caps_alloc(mock_alloc, 14952, kCapInternal | kCap8Bit, kCapSpiram | kCap8Bit);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_UINT(2u, g_calls);
    TEST_ASSERT_EQUAL_HEX32(kCapSpiram | kCap8Bit, g_caps_seen[1]);
}

// 零尺寸原样透传（是否可分配由分配器决定）。
void memory_zero_size_passthrough(void) {
    mock_reset();
    void* p = dh_caps_alloc(mock_alloc, 0, kCapSpiram, kCapInternal);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_UINT(0u, g_size_seen[0]);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(memory_primary_caps_success_no_fallback);
    RUN_TEST(memory_psram_failure_falls_back_to_internal);
    RUN_TEST(memory_both_fail_returns_null);
    RUN_TEST(memory_same_caps_no_retry);
    RUN_TEST(memory_null_allocator_returns_null);
    RUN_TEST(memory_dma_source_internal_first);
    RUN_TEST(memory_zero_size_passthrough);
    return UNITY_END();
}
