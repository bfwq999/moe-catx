// test_display_font_heap.cc — 字体缓冲堆预检（2026-10-14 补充测试点）。
//
// 背景：无 PSRAM 降级启动时 CJK 字体 vector resize 超堆 → operator new 失败 →
// -fno-exceptions stub abort（曾致启动重启循环）。预检逻辑抽至 display_font_heap.h
// （零依赖）后由本测试覆盖边界，防回归。
//
// 运行：ctest --test-dir <build> -R display_font_heap --output-on-failure

#include <unity.h>

#include "display_font_heap.h"

namespace {

// 正常装载：需求 <= 可用。
void font_fits_when_enough(void) {
    TEST_ASSERT_TRUE(display_font_fits_heap(1000, 1000));   // 恰好相等可装
    TEST_ASSERT_TRUE(display_font_fits_heap(1000, 1001));   // 有余量
    TEST_ASSERT_TRUE(display_font_fits_heap(1003812, 1003812));  // CJK 真实体积恰好
}

// 堆不足：需求 > 可用（复现事故场景：CJK 1MB vs 片内 256KB）。
void font_skipped_when_insufficient(void) {
    TEST_ASSERT_FALSE(display_font_fits_heap(1003812, 256348));
    TEST_ASSERT_FALSE(display_font_fits_heap(1, 0));        // 零堆
}

// 非法文件尺寸：<=0 一律否（与加载函数 ftell<=0 拒绝口径一致）。
void font_rejects_invalid_size(void) {
    TEST_ASSERT_FALSE(display_font_fits_heap(0, 1000000));   // 空文件
    TEST_ASSERT_FALSE(display_font_fits_heap(-1, 1000000));  // ftell 失败
}

// 大尺寸不溢出：long 上限值不因 size_t 转换回绕。
void font_handles_large_sizes(void) {
    TEST_ASSERT_TRUE(display_font_fits_heap(1000000, 4000000000u));  // 4GB 堆足够
    TEST_ASSERT_FALSE(display_font_fits_heap(4000000000u, 1000000));
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(font_fits_when_enough);
    RUN_TEST(font_skipped_when_insufficient);
    RUN_TEST(font_rejects_invalid_size);
    RUN_TEST(font_handles_large_sizes);
    return UNITY_END();
}
