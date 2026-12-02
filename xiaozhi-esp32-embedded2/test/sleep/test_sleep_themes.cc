// test/sleep/test_sleep_themes.cc — 睡眠主题管理 host 单测（T-4）。
//
// 覆盖 F-1 AC-9（动态发现：清单解析 + 已下载枚举，不预制不硬编码）、
// AC-11（离线兜底：无任何已下载主题 → 纯时钟呈现判定）、UT-11/UT-16：
//   · 服务端清单解析（id/name/path/cover/pack/theme_pack_url）
//   · 已下载枚举：Find / Next 循环（正向、负向、未知 id、空集合）
//   · CRC32 与已知向量一致
//   · AssetPath 槽路径拼接
//
// 注：主题包**容器**（SLTP v1）判据单测见 test_sleep_theme_pack.cc
// （20261103_sleep-theme-package：旧 .stpk 归档形态与逐文件下载形态作废）。

#include "sleep_themes.h"

#include <cstring>
#include <string>
#include <vector>

#include "unity.h"

namespace {

using app::Crc32;
using app::SleepThemeRegistry;

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// CRC32 已知向量（"123456789" → 0xCBF43926）
static void test_crc32_vector(void) {
  const std::string s = "123456789";
  const uint32_t got = Crc32(reinterpret_cast<const uint8_t*>(s.data()), s.size());
  TEST_ASSERT_EQUAL_UINT32(0xCBF43926u, got);
  TEST_ASSERT_EQUAL_UINT32(0u, Crc32(nullptr, 0));
}

// 清单解析（含 theme_pack_url，AC-9）
static void test_parse_list(void) {
  SleepThemeRegistry reg;
  std::string err;
  const std::string json =
      R"({"success":true,"count":2,"data":[)"
      R"({"id":"rain","name":"雨夜","path":"rain","cover":"rain.gif","theme_pack_url":"http://h/xiaozhi/sleep/download/rain/"},)"
      R"({"id":"ocean","name":"海浪","path":"ocean","cover":"ocean.gif","theme_pack_url":"http://h/xiaozhi/sleep/download/ocean/"}]})";
  TEST_ASSERT_TRUE(reg.ParseList(json, &err));
  TEST_ASSERT_EQUAL_INT(2, static_cast<int>(reg.Entries().size()));

  const app::ThemeEntry* e = reg.EntryById("rain");
  TEST_ASSERT_NOT_NULL(e);
  TEST_ASSERT_EQUAL_STRING("雨夜", e->name.c_str());
  TEST_ASSERT_EQUAL_STRING("http://h/xiaozhi/sleep/download/rain/", e->pack_url.c_str());

  TEST_ASSERT_NULL(reg.EntryById("unknown"));
}

// 清单畸形：坏 JSON / 缺 data 不崩溃
static void test_parse_list_bad(void) {
  SleepThemeRegistry reg;
  std::string err;
  TEST_ASSERT_FALSE(reg.ParseList("{\"data\":[", &err));
  TEST_ASSERT_EQUAL_STRING("清单 JSON 解析失败", err.c_str());
  TEST_ASSERT_FALSE(reg.ParseList("{\"count\":0}", &err));
  TEST_ASSERT_EQUAL_STRING("清单缺少 data 数组", err.c_str());
}

// 已下载枚举（Find / Next 循环）
static void test_downloaded_enumeration(void) {
  SleepThemeRegistry reg;
  // 无任何已下载 → 离线兜底判定（AC-11）
  TEST_ASSERT_FALSE(reg.HasAny());
  TEST_ASSERT_EQUAL_STRING("", reg.Next("rain", 1).c_str());

  reg.SetDownloaded({"rain", "ocean", "forest"});
  TEST_ASSERT_TRUE(reg.HasAny());
  TEST_ASSERT_NOT_NULL(reg.Find("ocean"));
  TEST_ASSERT_NULL(reg.Find("unknown"));

  TEST_ASSERT_EQUAL_STRING("rain", reg.Next("unknown", 1).c_str());  // 未知 → 首个
  TEST_ASSERT_EQUAL_STRING("ocean", reg.Next("rain", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("forest", reg.Next("ocean", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("rain", reg.Next("forest", 1).c_str());  // 循环回首
  TEST_ASSERT_EQUAL_STRING("rain", reg.Next("ocean", -1).c_str());  // 反向
  TEST_ASSERT_EQUAL_STRING("forest", reg.Next("rain", -1).c_str());  // 反向循环回尾
}

// 槽路径拼接
static void test_asset_path(void) {
  TEST_ASSERT_EQUAL_STRING("/assets/sleep/0/sleep_rain.jpg",
                           SleepThemeRegistry::AssetPath(0, "rain", "jpg").c_str());
  TEST_ASSERT_EQUAL_STRING("/assets/sleep/1/sleep_ocean.fxz",
                           SleepThemeRegistry::AssetPath(1, "ocean", "fxz").c_str());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_crc32_vector);
  RUN_TEST(test_parse_list);
  RUN_TEST(test_parse_list_bad);
  RUN_TEST(test_downloaded_enumeration);
  RUN_TEST(test_asset_path);
  return UNITY_END();
}
