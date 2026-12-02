/* test_dh_stage_layout.cc — 数字人画布在面板中的居中布局纯函数单测（host CTest，
 * V20.5 REQ-25.2 / design §19.3 / AC-61 / AC-62）。
 *
 * 断言指向产出值（偏移量），覆盖：面板大于画布居中（QEMU 466 对 360 ⇒ 53）、
 * 面板等于画布置 0、面板小于画布置 0（越界由 BlitStrip 裁剪收敛）、奇数差向下
 * 取整、零/负尺寸置 0、输出参数为 NULL 不崩。 */
#include "unity.h"
#include "dh_stage_layout.h"

void setUp(void) {}
void tearDown(void) {}

/* 面板大于画布：QEMU 466×466 对引擎 360×360 ⇒ 偏移 (466-360)/2 = 53。 */
void panel_larger_than_canvas_centers(void) {
    int x = -1, y = -1;
    dh_stage_rect(466, 466, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(53, x);
    TEST_ASSERT_EQUAL_INT(53, y);
}

/* 面板等于画布：偏移 0（画布铺满面板）。 */
void panel_equal_canvas_zero_offset(void) {
    int x = -1, y = -1;
    dh_stage_rect(360, 360, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

/* 面板小于画布：偏移 0（不裁负、不居中越界；写入由设备 BlitStrip 收敛）。 */
void panel_smaller_than_canvas_zero_offset(void) {
    int x = -1, y = -1;
    dh_stage_rect(240, 200, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

/* 奇数差向下取整：面板 361×361 对画布 360×360 ⇒ 偏移 0（(361-360)/2 = 0）。 */
void odd_difference_floors(void) {
    int x = -1, y = -1;
    dh_stage_rect(361, 361, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

/* 非对称面板：宽高分别居中（如 480×360 对 360×360 ⇒ x=60, y=0）。 */
void asymmetric_panel_centers_per_axis(void) {
    int x = -1, y = -1;
    dh_stage_rect(480, 360, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(60, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

/* 非法尺寸（零 / 负）一律置 0，不产生负偏移。 */
void invalid_sizes_zero_offset(void) {
    int x = -1, y = -1;
    dh_stage_rect(0, 466, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
    dh_stage_rect(466, -1, 360, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
    dh_stage_rect(466, 466, 0, 360, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
    dh_stage_rect(466, 466, 360, -3, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

/* 输出参数为 NULL：不崩，仅跳过写入（本用例通过即证明无解引用）。 */
void null_output_params_safe(void) {
    dh_stage_rect(466, 466, 360, 360, NULL, NULL);
    int x = -1;
    dh_stage_rect(466, 466, 360, 360, &x, NULL);
    TEST_ASSERT_EQUAL_INT(53, x);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(panel_larger_than_canvas_centers);
    RUN_TEST(panel_equal_canvas_zero_offset);
    RUN_TEST(panel_smaller_than_canvas_zero_offset);
    RUN_TEST(odd_difference_floors);
    RUN_TEST(asymmetric_panel_centers_per_axis);
    RUN_TEST(invalid_sizes_zero_offset);
    RUN_TEST(null_output_params_safe);
    return UNITY_END();
}
