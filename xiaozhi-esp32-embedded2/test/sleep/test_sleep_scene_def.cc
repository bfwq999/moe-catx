// test/sleep/test_sleep_scene_def.cc — 包内场景定义（scene.json）解析 host 单测（T-5）。
//
// 覆盖 F-1 AC-13（场景定义随包下发 → 服务端新增主题不改设备代码）：
//   · 合法场景定义解析成功（type / rect / p 缺项补零 / stars / keys 装配正确）
//   · 非法输入判失败（非法 JSON、缺 effects、effects 为空、effects 超引擎上限）
//   · Reset 后场景失效（内存释放，句柄不再可用）

#include <string>

#include "sleep_scene_def.h"
#include "unity.h"

using app::SleepSceneDef;

void setUp(void) {}
void tearDown(void) {}

static const char* kSceneJson = R"({
  "schema": 1,
  "id": "rain",
  "effects": [
    {"type": 20, "rect": [1, 2, 3, 4], "p": [10, 20, 30],
     "stars": [[5, 6, 700, 8, 200]], "keys": [[1000, 1, 2]]},
    {"type": 9, "rect": [0, 0, 10, 10], "p": []}
  ]
})";

// AC-13：合法场景定义解析成功
static void test_ac13_scene_def_parses(void) {
  SleepSceneDef def;
  std::string err;
  TEST_ASSERT_TRUE_MESSAGE(def.LoadFromJson(kSceneJson, &err), err.c_str());
  const sfx_scene_t* scene = def.scene();
  TEST_ASSERT_NOT_NULL(scene);
  TEST_ASSERT_EQUAL_STRING("rain", scene->id);
  TEST_ASSERT_EQUAL_INT(2, scene->effect_count);

  TEST_ASSERT_EQUAL_INT(20, static_cast<int>(scene->effects[0].type));
  TEST_ASSERT_EQUAL_INT16(1, scene->effects[0].rect.x0);
  TEST_ASSERT_EQUAL_INT16(2, scene->effects[0].rect.y0);
  TEST_ASSERT_EQUAL_INT16(3, scene->effects[0].rect.x1);
  TEST_ASSERT_EQUAL_INT16(4, scene->effects[0].rect.y1);
  TEST_ASSERT_EQUAL_INT(10, scene->effects[0].p[0]);
  TEST_ASSERT_EQUAL_INT(30, scene->effects[0].p[2]);
  TEST_ASSERT_EQUAL_INT(0, scene->effects[0].p[3]);  // 缺项补零

  TEST_ASSERT_EQUAL_INT(1, scene->effects[0].star_count);
  TEST_ASSERT_NOT_NULL(scene->effects[0].stars);
  TEST_ASSERT_EQUAL_INT16(5, scene->effects[0].stars[0].x);
  TEST_ASSERT_EQUAL_INT16(6, scene->effects[0].stars[0].y);
  TEST_ASSERT_EQUAL_UINT16(700, scene->effects[0].stars[0].period_ms);
  TEST_ASSERT_EQUAL_UINT8(200, scene->effects[0].stars[0].peak);

  TEST_ASSERT_EQUAL_INT(1, scene->effects[0].key_count);
  TEST_ASSERT_NOT_NULL(scene->effects[0].keys);
  TEST_ASSERT_EQUAL_UINT32(1000, scene->effects[0].keys[0].t_ms);
  TEST_ASSERT_EQUAL_UINT8(1, scene->effects[0].keys[0].eye);
  TEST_ASSERT_EQUAL_UINT8(2, scene->effects[0].keys[0].mouth);

  // 第二个效果：无附属表 → count 为 0、指针为空
  TEST_ASSERT_EQUAL_INT(9, static_cast<int>(scene->effects[1].type));
  TEST_ASSERT_EQUAL_INT(0, scene->effects[1].star_count);
  TEST_ASSERT_NULL(scene->effects[1].stars);
  TEST_ASSERT_EQUAL_INT(0, scene->effects[1].key_count);
  TEST_ASSERT_NULL(scene->effects[1].keys);
}

// AC-13：非法输入判失败（调用方回落内置同名场景 → 静态底图）
static void test_ac13_scene_def_rejects(void) {
  SleepSceneDef def;
  std::string err;

  TEST_ASSERT_FALSE(def.LoadFromJson("{not json", &err));
  TEST_ASSERT_NULL(def.scene());

  TEST_ASSERT_FALSE(def.LoadFromJson("{\"id\":\"x\"}", &err));
  TEST_ASSERT_NULL(def.scene());

  TEST_ASSERT_FALSE(def.LoadFromJson("{\"id\":\"x\",\"effects\":[]}", &err));
  TEST_ASSERT_NULL(def.scene());

  // effects 超出引擎上限（SFX_MAX_EFFECTS = 16）
  std::string many = "{\"id\":\"x\",\"effects\":[";
  for (int i = 0; i < 20; ++i) {
    if (i > 0) many += ",";
    many += "{\"type\":1,\"rect\":[0,0,1,1]}";
  }
  many += "]}";
  TEST_ASSERT_FALSE(def.LoadFromJson(many, &err));
  TEST_ASSERT_NULL(def.scene());
}

// 释放后场景句柄失效（内存释放，幂等）
static void test_ac13_scene_def_reset(void) {
  SleepSceneDef def;
  std::string err;
  TEST_ASSERT_TRUE(def.LoadFromJson(kSceneJson, &err));
  TEST_ASSERT_TRUE(def.valid());
  def.Reset();
  TEST_ASSERT_FALSE(def.valid());
  TEST_ASSERT_NULL(def.scene());
  def.Reset();  // 幂等
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_ac13_scene_def_parses);
  RUN_TEST(test_ac13_scene_def_rejects);
  RUN_TEST(test_ac13_scene_def_reset);
  return UNITY_END();
}
