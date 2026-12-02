// test/sleep/test_sleep_scene_map.cc — 场景标识推导 host 单测（T-11）。
//
// 覆盖 F-5 AC-2（场景标识从 manifest 地址推导并映射到本地场景；无法映射时回落默认场景，
// 不拒绝进入）/ UT-36：
//   · 标准地址（.../download/<id>/manifest.json 与 .../download/<id>/）取到主题标识
//   · 缺 /download/ 段、空串、非法字符（空格 / 控制字符 / 斜杠外不安全字符）→ 回落 rain
//   · 合法字符集（字母 / 数字 / 下划线 / 连字符）保留
//   · 带查询串的地址仍取首段

#include "sleep_themes.h"

#include <string>

#include "unity.h"

namespace {

using app::SceneIdFromManifestUrl;

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 标准形态：/download/<id>/manifest.json 与 /download/<id>/
static void test_standard_urls(void) {
  TEST_ASSERT_EQUAL_STRING("rain", SceneIdFromManifestUrl(
      "http://192.168.1.3:8003/xiaozhi/sleep/download/rain/manifest.json").c_str());
  TEST_ASSERT_EQUAL_STRING("forest", SceneIdFromManifestUrl(
      "http://192.168.1.3:8003/xiaozhi/sleep/download/forest/").c_str());
  TEST_ASSERT_EQUAL_STRING("fireplace", SceneIdFromManifestUrl(
      "https://example.com/xiaozhi/sleep/download/fireplace/manifest.json").c_str());
}

// 20261105 纠正：无法推导或标识非法 → 返回空串（由各调用方决定回落默认场景或拒绝，
// 不再由本函数静默回落 kDefaultSceneId，修复 UpdateThemeFromUrl 拒绝分支不可达）。
static void test_fallback_default(void) {
  TEST_ASSERT_EQUAL_STRING("", SceneIdFromManifestUrl("").c_str());
  TEST_ASSERT_EQUAL_STRING("", SceneIdFromManifestUrl("not-an-url").c_str());
  TEST_ASSERT_EQUAL_STRING("",
                           SceneIdFromManifestUrl("http://host/xiaozhi/sleep/list").c_str());
  // 标识含空格 → 非法 → 空串
  TEST_ASSERT_EQUAL_STRING("", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/bad id/manifest.json").c_str());
  // 标识含不安全字符 → 空串
  TEST_ASSERT_EQUAL_STRING("", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/..%2fetc/manifest.json").c_str());
  // 空标识（/download/ 后紧跟 /）→ 空串
  TEST_ASSERT_EQUAL_STRING("", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download//manifest.json").c_str());
}

// 合法字符集与查询串
static void test_valid_chars_and_query(void) {
  TEST_ASSERT_EQUAL_STRING("Ocean_2", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/Ocean_2/manifest.json").c_str());
  TEST_ASSERT_EQUAL_STRING("purr-1", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/purr-1/manifest.json?token=abc").c_str());
}

// 无目录段（.../download/rain）与文件名形态
static void test_tail_forms(void) {
  TEST_ASSERT_EQUAL_STRING("rain", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/rain").c_str());
  TEST_ASSERT_EQUAL_STRING("cafe", SceneIdFromManifestUrl(
      "http://host/xiaozhi/sleep/download/cafe/manifest").c_str());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_standard_urls);
  RUN_TEST(test_fallback_default);
  RUN_TEST(test_valid_chars_and_query);
  RUN_TEST(test_tail_forms);
  return UNITY_END();
}
