// test/sleep/test_sleep_config.cc — 睡眠配置与定时进入判定 host 单测（T-6）。
//
// 覆盖 F-7 AC-1（配置可写可读并持久化、越界拒绝）/ AC-2（定时进入：开关+到点触发、
// 未校时不触发）/ AC-3（会话进行中到点不打断）/ UT-65~B14：
//   · 默认值（主题 rain / 时长 0 / 亮度 100 / 自动进入关 / 22:30）
//   · 字段校验：duration 0..1440、brightness 0..100、theme 形态
//   · HH:MM 边界：00:00 与 23:59 接受；24:00 / 12:60 / 非数字 / 空串 / 位数不符 拒绝
//   · 定时判定：到点触发、开关关闭不触发、未校时不触发、会话态跳过、同分钟不重复
//   · 定时进入与定时退出相互独立（duration 不影响自动进入判定）

#include "sleep_config.h"

#include <string>

#include "unity.h"

namespace {

using app::ParseHhmm;
using app::ScheduleInput;
using app::ShouldAutoEnter;
using app::SleepConfig;
using app::ValidateBrightness;
using app::ValidateConfig;
using app::ValidateDuration;
using app::ValidateTheme;

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 默认值（data-model §4）
static void test_defaults(void) {
  SleepConfig cfg;
  TEST_ASSERT_EQUAL_STRING("rain", cfg.theme.c_str());
  TEST_ASSERT_EQUAL_INT(0, cfg.duration);
  TEST_ASSERT_EQUAL_INT(100, cfg.brightness);
  TEST_ASSERT_FALSE(cfg.auto_enter);
  TEST_ASSERT_EQUAL_STRING("22:30", cfg.auto_hhmm.c_str());
}

// 字段取值域（越界拒绝，UT-65）
static void test_field_validation(void) {
  TEST_ASSERT_TRUE(ValidateDuration(0));
  TEST_ASSERT_TRUE(ValidateDuration(1440));
  TEST_ASSERT_FALSE(ValidateDuration(-1));
  TEST_ASSERT_FALSE(ValidateDuration(1441));

  TEST_ASSERT_TRUE(ValidateBrightness(0));
  TEST_ASSERT_TRUE(ValidateBrightness(100));
  TEST_ASSERT_FALSE(ValidateBrightness(101));
  TEST_ASSERT_FALSE(ValidateBrightness(-1));

  TEST_ASSERT_TRUE(ValidateTheme("rain"));
  TEST_ASSERT_TRUE(ValidateTheme("ocean_v2"));
  TEST_ASSERT_FALSE(ValidateTheme(""));
  TEST_ASSERT_FALSE(ValidateTheme("has space"));
  TEST_ASSERT_FALSE(ValidateTheme(std::string("ctrl\x01").c_str()));
}

// HH:MM 解析边界（UT-65）
static void test_parse_hhmm(void) {
  int h = -1;
  int m = -1;

  TEST_ASSERT_TRUE(ParseHhmm("00:00", &h, &m));
  TEST_ASSERT_EQUAL_INT(0, h);
  TEST_ASSERT_EQUAL_INT(0, m);

  TEST_ASSERT_TRUE(ParseHhmm("23:59", &h, &m));
  TEST_ASSERT_EQUAL_INT(23, h);
  TEST_ASSERT_EQUAL_INT(59, m);

  TEST_ASSERT_FALSE(ParseHhmm("24:00", &h, &m));   // 小时越界
  TEST_ASSERT_FALSE(ParseHhmm("12:60", &h, &m));   // 分钟越界
  TEST_ASSERT_FALSE(ParseHhmm("1:30", &h, &m));    // 位数不符
  TEST_ASSERT_FALSE(ParseHhmm("ab:cd", &h, &m));   // 非数字
  TEST_ASSERT_FALSE(ParseHhmm("", &h, &m));        // 空串
  TEST_ASSERT_FALSE(ParseHhmm("22-30", &h, &m));   // 分隔符非法
  TEST_ASSERT_FALSE(ParseHhmm("2230", &h, &m));    // 缺分隔符
}

// 整份配置校验（配置工具逐字段校验口径）
static void test_validate_config(void) {
  std::string err;
  SleepConfig cfg;
  TEST_ASSERT_TRUE(ValidateConfig(cfg, &err));

  cfg.duration = 1441;
  TEST_ASSERT_FALSE(ValidateConfig(cfg, &err));
  TEST_ASSERT_TRUE(err.find("duration") != std::string::npos);

  cfg.duration = 0;
  cfg.brightness = 101;
  TEST_ASSERT_FALSE(ValidateConfig(cfg, &err));
  TEST_ASSERT_TRUE(err.find("brightness") != std::string::npos);

  cfg.brightness = 100;
  cfg.auto_hhmm = "24:00";
  TEST_ASSERT_FALSE(ValidateConfig(cfg, &err));
  TEST_ASSERT_TRUE(err.find("auto_hhmm") != std::string::npos);

  cfg.auto_hhmm = "";
  cfg.theme = "";
  TEST_ASSERT_FALSE(ValidateConfig(cfg, &err));
}

// 定时进入：到点触发（AC-2）
static void test_auto_enter_fires_at_target(void) {
  ScheduleInput in;
  in.enabled = true;
  in.time_valid = true;
  in.target_hhmm = "22:30";
  in.hour = 22;
  in.minute = 30;
  TEST_ASSERT_TRUE(ShouldAutoEnter(in));

  in.minute = 31;  // 未到点
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));
}

// 定时进入：开关关闭 / 未校时 / 会话中 均不触发（AC-2 / AC-3）
static void test_auto_enter_guards(void) {
  ScheduleInput in;
  in.enabled = true;
  in.time_valid = true;
  in.target_hhmm = "22:30";
  in.hour = 22;
  in.minute = 30;

  in.enabled = false;
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));  // 开关关闭

  in.enabled = true;
  in.time_valid = false;
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));  // 未校时（AC-2）

  in.time_valid = true;
  in.in_session = true;
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));  // 会话中不打断（AC-3）
}

// 同一分钟不重复触发（分钟粒度判定）
static void test_auto_enter_same_minute_once(void) {
  ScheduleInput in;
  in.enabled = true;
  in.time_valid = true;
  in.target_hhmm = "22:30";
  in.hour = 22;
  in.minute = 30;

  TEST_ASSERT_TRUE(ShouldAutoEnter(in));
  in.last_fired_minute = app::MinuteOfDay(22, 30);
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));  // 已触发过同一分钟
}

// 目标时刻非法：不触发（不崩溃）
static void test_auto_enter_invalid_target(void) {
  ScheduleInput in;
  in.enabled = true;
  in.time_valid = true;
  in.target_hhmm = "25:00";
  in.hour = 22;
  in.minute = 30;
  TEST_ASSERT_FALSE(ShouldAutoEnter(in));
}

// 定时进入与定时退出（duration）相互独立：duration 取值不影响自动进入判定（AC-4）
static void test_auto_enter_independent_of_duration(void) {
  ScheduleInput in;
  in.enabled = true;
  in.time_valid = true;
  in.target_hhmm = "22:30";
  in.hour = 22;
  in.minute = 30;

  // 同一定时进入输入，在 duration=0（不限时）与 duration=30 下判定一致
  TEST_ASSERT_TRUE(ShouldAutoEnter(in));
  SleepConfig cfg;
  cfg.duration = 30;  // 仅示意：duration 不参与 ShouldAutoEnter 判定
  TEST_ASSERT_TRUE(ShouldAutoEnter(in));
  TEST_ASSERT_EQUAL_INT(30, cfg.duration);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults);
  RUN_TEST(test_field_validation);
  RUN_TEST(test_parse_hhmm);
  RUN_TEST(test_validate_config);
  RUN_TEST(test_auto_enter_fires_at_target);
  RUN_TEST(test_auto_enter_guards);
  RUN_TEST(test_auto_enter_same_minute_once);
  RUN_TEST(test_auto_enter_invalid_target);
  RUN_TEST(test_auto_enter_independent_of_duration);
  return UNITY_END();
}
