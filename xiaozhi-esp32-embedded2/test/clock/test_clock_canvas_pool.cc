// test/clock — 钟面画布预留池（main/clock/include/clock_canvas_pool.h）。
//
// 2026-11-27 真机回归：数字人长驻把 PSRAM 切碎后，回钟表现场分配两块 259200B 连续块
// 必然失败（空闲 336KB / 最大连续块 151KB）。改为 boot 期预留 + 运行期整轮借还。
// 本用例锁定：对齐、容量不足、重复借出拒绝、归还后可复用、归属性判定。

#include "unity.h"
#include "clock_canvas_pool.h"

#include <cstddef>

using app::clock::ClockCanvasAlignUp;
using app::clock::ClockCanvasPool;
using app::clock::ClockCanvasPoolBytes;

namespace {

// 模拟宿主预留的连续块（静态后备，避免依赖 malloc）
alignas(16) unsigned char g_storage[4096];

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 未登记：借出一律失败（调用方回退堆分配）
static void test_take_without_adopt_fails(void) {
    ClockCanvasPool pool;
    unsigned char* a = nullptr;
    unsigned char* b = nullptr;
    TEST_ASSERT_FALSE(pool.TakePair(1024, &a, &b));
    TEST_ASSERT_NULL(a);
    TEST_ASSERT_NULL(b);
    TEST_ASSERT_EQUAL_size_t(0, pool.capacity());
    TEST_ASSERT_FALSE(pool.in_use());
}

// 正常借出：两块互不重叠、各自 16 字节对齐、Owns 命中池范围
static void test_take_pair_aligns_and_splits(void) {
    ClockCanvasPool pool;
    pool.Adopt(g_storage, sizeof(g_storage));
    TEST_ASSERT_EQUAL_size_t(sizeof(g_storage), pool.capacity());

    unsigned char* a = nullptr;
    unsigned char* b = nullptr;
    // 1500 非 16 倍数：验证按 16 向上补齐
    TEST_ASSERT_TRUE(pool.TakePair(1500, &a, &b));
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_EQUAL_size_t(0, reinterpret_cast<size_t>(a) % 16);
    TEST_ASSERT_EQUAL_size_t(0, reinterpret_cast<size_t>(b) % 16);
    TEST_ASSERT_TRUE(b > a);
    TEST_ASSERT_TRUE(pool.Owns(a));
    TEST_ASSERT_TRUE(pool.Owns(b));
    TEST_ASSERT_EQUAL_size_t(ClockCanvasAlignUp(1500) * 2, pool.capacity() - pool.available());
    TEST_ASSERT_TRUE(pool.in_use());
}

// 未归还不能重复借出（整轮借还，防部分归还切碎池）
static void test_double_take_rejected_until_release(void) {
    ClockCanvasPool pool;
    pool.Adopt(g_storage, sizeof(g_storage));
    unsigned char* a = nullptr;
    unsigned char* b = nullptr;
    TEST_ASSERT_TRUE(pool.TakePair(512, &a, &b));

    unsigned char* c = nullptr;
    unsigned char* d = nullptr;
    TEST_ASSERT_FALSE(pool.TakePair(512, &c, &d));

    pool.ReleasePair();
    TEST_ASSERT_FALSE(pool.in_use());
    TEST_ASSERT_EQUAL_size_t(sizeof(g_storage), pool.available());
    // 归还后复用同一块（零分配）
    TEST_ASSERT_TRUE(pool.TakePair(512, &c, &d));
    TEST_ASSERT_EQUAL_PTR(a, c);
    TEST_ASSERT_EQUAL_PTR(b, d);
}

// 容量不足：拒绝并保持状态不变
static void test_insufficient_capacity(void) {
    ClockCanvasPool pool;
    pool.Adopt(g_storage, 1024);
    unsigned char* a = nullptr;
    unsigned char* b = nullptr;
    // 两块各 512 恰好占满 1024（512 已 16 对齐）
    TEST_ASSERT_TRUE(pool.TakePair(512, &a, &b));
    pool.ReleasePair();
    // 各 528 → 对齐后 528×2 = 1056 > 1024
    TEST_ASSERT_FALSE(pool.TakePair(528, &a, &b));
    TEST_ASSERT_FALSE(pool.in_use());
}

// 非法入参：block=0 / 空登记（Adopt(nullptr) 归一为 0 容量）
static void test_invalid_arguments(void) {
    ClockCanvasPool pool;
    pool.Adopt(g_storage, sizeof(g_storage));
    unsigned char* a = nullptr;
    unsigned char* b = nullptr;
    TEST_ASSERT_FALSE(pool.TakePair(0, &a, &b));

    pool.Adopt(nullptr, 1024);   // 空指针登记应归一为「未登记」
    TEST_ASSERT_EQUAL_size_t(0, pool.capacity());
    TEST_ASSERT_FALSE(pool.TakePair(64, &a, &b));
    TEST_ASSERT_FALSE(pool.Owns(g_storage));
}

// 360 圆屏口径：池总字节 = 2 × 259200（16 对齐后不变）
static void test_pool_bytes_360(void) {
    TEST_ASSERT_EQUAL_size_t(518400, ClockCanvasPoolBytes(360));
    TEST_ASSERT_EQUAL_size_t(0, ClockCanvasPoolBytes(0));
    // 非 16 倍数的边长向上补齐（例：3×3×2 = 18 → 32）
    TEST_ASSERT_EQUAL_size_t(64, ClockCanvasPoolBytes(3));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_take_without_adopt_fails);
    RUN_TEST(test_take_pair_aligns_and_splits);
    RUN_TEST(test_double_take_rejected_until_release);
    RUN_TEST(test_insufficient_capacity);
    RUN_TEST(test_invalid_arguments);
    RUN_TEST(test_pool_bytes_360);
    return UNITY_END();
}
