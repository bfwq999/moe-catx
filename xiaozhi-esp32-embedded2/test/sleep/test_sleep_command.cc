// test/sleep/test_sleep_command.cc — 睡眠命令解析 host 单测（T-5）。
//
// 覆盖 F-3 AC-1（命令集逐条可执行）/ AC-4（短形式与 JSON 等价）/ UT-58~B7：
//   · 四条命令（volume/brightness/timer/screen）的 JSON 与短形式等价对
//   · 取值域边界：volume/brightness 0..100、timer 0..1440（越界拒绝 bad_value）
//   · 坏输入：坏 JSON / 未知 cmd / 空行 / 缺参 / 非数字 / 超长行 / 控制字符均不崩溃
//   · 应答 JSON 结构（ok / error / detail）

#include "sleep_command.h"

#include <string>

#include "unity.h"

namespace {

using app::ParseSleepCommand;
using app::SleepCommand;
using app::SleepCommandId;

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 四条命令：JSON 对象形式解析
static void test_json_forms(void) {
  SleepCommand c;
  std::string err;

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"volume\",\"value\":40}", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kVolume), static_cast<int>(c.id));
  TEST_ASSERT_EQUAL_INT(40, c.value);
  TEST_ASSERT_TRUE(c.has_value);

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"brightness\",\"value\":0}", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kBrightness), static_cast<int>(c.id));
  TEST_ASSERT_EQUAL_INT(0, c.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"timer\",\"value\":1440}", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kTimer), static_cast<int>(c.id));
  TEST_ASSERT_EQUAL_INT(1440, c.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"screen\",\"on\":false}", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kScreen), static_cast<int>(c.id));
  TEST_ASSERT_FALSE(c.on);
  TEST_ASSERT_TRUE(c.has_value);
}

// 四条命令：文本短形式解析（与 JSON 等价）
static void test_short_forms(void) {
  SleepCommand c;
  std::string err;

  TEST_ASSERT_TRUE(ParseSleepCommand("volume 40", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kVolume), static_cast<int>(c.id));
  TEST_ASSERT_EQUAL_INT(40, c.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("brightness 100", &c, &err));
  TEST_ASSERT_EQUAL_INT(100, c.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("timer 0", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kTimer), static_cast<int>(c.id));
  TEST_ASSERT_EQUAL_INT(0, c.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("screen off", &c, &err));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(SleepCommandId::kScreen), static_cast<int>(c.id));
  TEST_ASSERT_FALSE(c.on);

  TEST_ASSERT_TRUE(ParseSleepCommand("screen on", &c, &err));
  TEST_ASSERT_TRUE(c.on);

  // screen 不带参数 = 切换（has_value=false）
  TEST_ASSERT_TRUE(ParseSleepCommand("screen", &c, &err));
  TEST_ASSERT_FALSE(c.has_value);
}

// JSON 与短形式等价（AC-4）
static void test_json_and_short_equivalent(void) {
  SleepCommand a;
  SleepCommand b;
  std::string err;

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"volume\",\"value\":75}", &a, &err));
  TEST_ASSERT_TRUE(ParseSleepCommand("volume 75", &b, &err));
  TEST_ASSERT_EQUAL_INT(a.id == b.id, true);
  TEST_ASSERT_EQUAL_INT(a.value, b.value);

  TEST_ASSERT_TRUE(ParseSleepCommand("{\"cmd\":\"screen\",\"on\":true}", &a, &err));
  TEST_ASSERT_TRUE(ParseSleepCommand("screen on", &b, &err));
  TEST_ASSERT_EQUAL_INT(a.on, b.on);
}

// 取值域边界（越界拒绝 bad_value，原值不受影响）
static void test_range_boundaries(void) {
  SleepCommand c;
  std::string err;

  // volume / brightness：0..100
  TEST_ASSERT_TRUE(ParseSleepCommand("volume 0", &c, &err));
  TEST_ASSERT_TRUE(ParseSleepCommand("volume 100", &c, &err));
  TEST_ASSERT_FALSE(ParseSleepCommand("volume 101", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());
  TEST_ASSERT_FALSE(ParseSleepCommand("volume -1", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());
  TEST_ASSERT_FALSE(ParseSleepCommand("brightness 101", &c, &err));

  // timer：0..1440
  TEST_ASSERT_TRUE(ParseSleepCommand("timer 0", &c, &err));
  TEST_ASSERT_TRUE(ParseSleepCommand("timer 1440", &c, &err));
  TEST_ASSERT_FALSE(ParseSleepCommand("timer 1441", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());
  TEST_ASSERT_FALSE(ParseSleepCommand("timer -1", &c, &err));
}

// 坏输入：坏 JSON / 未知 cmd / 空行 / 非数字参数
static void test_bad_inputs(void) {
  SleepCommand c;
  std::string err;

  TEST_ASSERT_FALSE(ParseSleepCommand("{\"cmd\":\"volume\",", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_json", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("foo", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_cmd", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_cmd", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("   ", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_cmd", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("volume", &c, &err));  // 缺参
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("volume abc", &c, &err));  // 非数字
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("{\"cmd\":\"volume\"}", &c, &err));  // JSON 缺 value
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());

  TEST_ASSERT_FALSE(ParseSleepCommand("screen maybe", &c, &err));
  TEST_ASSERT_EQUAL_STRING("bad_value", err.c_str());
}

// 超长行与控制字符：不崩溃（通道层截断后传入；此处验证解析不越界）
static void test_hostile_input_no_crash(void) {
  SleepCommand c;
  std::string err;

  const std::string long_line(8192, 'a');
  TEST_ASSERT_FALSE(ParseSleepCommand(long_line, &c, &err));

  const std::string ctrl = std::string("volume ") + std::string("\x01\x02\x03", 3);
  TEST_ASSERT_FALSE(ParseSleepCommand(ctrl, &c, &err));

  TEST_ASSERT_FALSE(ParseSleepCommand("volume 40\nvolume 41", &c, &err));
}

// 应答 JSON 结构
static void test_response_json(void) {
  TEST_ASSERT_EQUAL_STRING("{\"ok\":true}", app::MakeSleepResponse(true).c_str());

  const std::string bad = app::MakeSleepResponse(false, "bad_value", "volume 越界");
  TEST_ASSERT_TRUE(bad.find("\"ok\":false") != std::string::npos);
  TEST_ASSERT_TRUE(bad.find("\"error\":\"bad_value\"") != std::string::npos);
  TEST_ASSERT_TRUE(bad.find("\"detail\":\"volume 越界\"") != std::string::npos);

  // detail 为空时省略该字段
  const std::string no_detail = app::MakeSleepResponse(false, "bad_cmd", nullptr);
  TEST_ASSERT_TRUE(no_detail.find("detail") == std::string::npos);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_json_forms);
  RUN_TEST(test_short_forms);
  RUN_TEST(test_json_and_short_equivalent);
  RUN_TEST(test_range_boundaries);
  RUN_TEST(test_bad_inputs);
  RUN_TEST(test_hostile_input_no_crash);
  RUN_TEST(test_response_json);
  return UNITY_END();
}
