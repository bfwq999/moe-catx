// test/sleep/test_sleep_fx_render.cc — 睡眠表盘动画引擎渲染确定性 host 单测。
//
// 覆盖 F-1 AC-2（动画以默认帧率持续运行、每帧仅推送改动区域）与 UT-1：
// 引擎为「时间的纯函数」——同一 t_ms 两次渲染必须给出逐像素一致的结果，且脏矩形
// 集合稳定；这是设备端局部刷新（只推送改动区域）能够成立的前提，也是暂停/单步/
// 回放能复现设备帧的依据。
//
// 引擎 sleep_fx.c 纯 C、整数运算、零 IDF 依赖，故本用例无需板级环境即可编译运行。

#include "sleep_fx.h"

#include <string.h>

#include "unity.h"

namespace {

constexpr int kPixels = SFX_W * SFX_H;

// 底图（base）与两路帧缓冲（fb）：fb 渲染前须是 base 的副本。
uint16_t g_base[kPixels];
uint16_t g_fb1[kPixels];
uint16_t g_fb2[kPixels];

// 用确定的伪随机图案填充底图，避免全同色底图掩盖渲染差异。
void FillBase() {
  uint32_t x = 0x12345678u;
  for (int i = 0; i < kPixels; ++i) {
    x = x * 1664525u + 1013904223u;
    g_base[i] = static_cast<uint16_t>(x >> 13);
  }
}

}  // namespace

void setUp(void) { FillBase(); }
void tearDown(void) {}

// 同一 t_ms 两次渲染：帧缓冲逐像素一致 + 脏矩形集合（数量/内容/顺序）稳定。
static void test_render_same_time_is_deterministic(void) {
  const sfx_scene_t* scene = sfx_scene_rain();
  TEST_ASSERT_NOT_NULL(scene);

  sfx_res_t res;
  memset(&res, 0, sizeof(res));

  sfx_state_t st1;
  sfx_state_t st2;
  sfx_dirty_t d1;
  sfx_dirty_t d2;
  sfx_init(&st1, scene, &res);
  sfx_init(&st2, scene, &res);

  memcpy(g_fb1, g_base, sizeof(g_base));
  memcpy(g_fb2, g_base, sizeof(g_base));

  sfx_render(&st1, g_base, g_fb1, 1234u, &d1);
  sfx_render(&st2, g_base, g_fb2, 1234u, &d2);

  TEST_ASSERT_EQUAL_MEMORY(g_fb1, g_fb2, sizeof(g_fb1));

  TEST_ASSERT_EQUAL_INT(d1.count, d2.count);
  TEST_ASSERT_TRUE(d1.count >= 0 && d1.count <= SFX_MAX_RECTS);
  if (d1.count > 0) {
    TEST_ASSERT_EQUAL_MEMORY(d1.rects, d2.rects,
                             static_cast<size_t>(d1.count) * sizeof(sfx_rect_t));
  }
}

// 时间推进后画面确有变化（动画非静止退化）。
static void test_render_changes_with_time(void) {
  const sfx_scene_t* scene = sfx_scene_rain();
  sfx_res_t res;
  memset(&res, 0, sizeof(res));
  sfx_state_t st;
  sfx_dirty_t d0;
  sfx_dirty_t d1;
  sfx_init(&st, scene, &res);

  memcpy(g_fb1, g_base, sizeof(g_base));
  sfx_render(&st, g_base, g_fb1, 0u, &d0);
  memcpy(g_fb2, g_base, sizeof(g_base));
  sfx_render(&st, g_base, g_fb2, 5000u, &d1);

  int diff = 0;
  for (int i = 0; i < kPixels; ++i) {
    if (g_fb1[i] != g_fb2[i]) {
      ++diff;
    }
  }
  TEST_ASSERT_TRUE(diff > 0);
}

// 脏矩形须落在 360×360 画布内且非空（局部刷新边界）。
static void test_dirty_rects_within_bounds(void) {
  const sfx_scene_t* scene = sfx_scene_rain();
  sfx_res_t res;
  memset(&res, 0, sizeof(res));
  sfx_state_t st;
  sfx_dirty_t d;
  sfx_init(&st, scene, &res);

  memcpy(g_fb1, g_base, sizeof(g_base));
  sfx_render(&st, g_base, g_fb1, 3000u, &d);

  TEST_ASSERT_TRUE(d.count >= 0 && d.count <= SFX_MAX_RECTS);
  for (int i = 0; i < d.count; ++i) {
    const sfx_rect_t& r = d.rects[i];
    TEST_ASSERT_TRUE(r.x0 >= 0 && r.x0 < SFX_W);
    TEST_ASSERT_TRUE(r.y0 >= 0 && r.y0 < SFX_H);
    TEST_ASSERT_TRUE(r.x1 > r.x0 && r.x1 <= SFX_W);
    TEST_ASSERT_TRUE(r.y1 > r.y0 && r.y1 <= SFX_H);
  }
}

// 六个内置场景均可初始化并渲染（引擎移植完整性）。
static void test_all_builtin_scenes_render(void) {
  const sfx_scene_t* scenes[] = {
      sfx_scene_fireplace(), sfx_scene_ocean(), sfx_scene_purr(),
      sfx_scene_cafe(),      sfx_scene_forest(), sfx_scene_rain(),
  };
  sfx_res_t res;
  memset(&res, 0, sizeof(res));

  for (const sfx_scene_t* scene : scenes) {
    TEST_ASSERT_NOT_NULL(scene);
    sfx_state_t st;
    sfx_dirty_t d;
    sfx_init(&st, scene, &res);
    memcpy(g_fb1, g_base, sizeof(g_base));
    sfx_render(&st, g_base, g_fb1, 1000u, &d);
    TEST_ASSERT_TRUE(d.count >= 0 && d.count <= SFX_MAX_RECTS);
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_render_same_time_is_deterministic);
  RUN_TEST(test_render_changes_with_time);
  RUN_TEST(test_dirty_rects_within_bounds);
  RUN_TEST(test_all_builtin_scenes_render);
  return UNITY_END();
}
