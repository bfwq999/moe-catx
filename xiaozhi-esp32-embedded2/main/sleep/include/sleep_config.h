// 睡眠配置与定时进入判定（sleep 组件，spec F-7）。
//
// 纯逻辑部分（默认值 / 字段校验 / HH:MM 解析 / 定时进入判定）零板级依赖，
// host 可直接编译单测（定义 SLEEP_CONFIG_HOST_BUILD 屏蔽 NVS 读写实现）。
// NVS 键与默认值见 ../plan/data-model.md §4。

#ifndef SLEEP_CONFIG_H_
#define SLEEP_CONFIG_H_

#include <cstdint>
#include <string>

namespace app {

// 睡眠配置（持久化；缺省值即 data-model §4 的默认列）
struct SleepConfig {
  std::string theme = "rain";   // 默认睡眠主题标识
  int duration = 0;             // 时长分钟 0..1440（0 = 不限时）
  int brightness = 100;         // 亮度 0..100
  bool auto_enter = false;      // 自动进入开关
  std::string auto_hhmm = "22:30";  // 自动进入时刻 HH:MM
};

// 常量（与 spec / data-model 一致）
constexpr int kSleepDurationMax = 1440;
constexpr int kBrightnessMax = 100;

// 字段校验：越界或时刻格式非法返回 false（原值保持不变由调用方保证）
bool ValidateDuration(int minutes);
bool ValidateBrightness(int brightness);
bool ValidateTheme(const std::string& theme);

// HH:MM 解析：成功写入 hour/minute 并返回 true；
// 拒绝 24:00 / 12:60 / 非数字 / 空串 / 长度不符（spec F-7 AC-1、UT-65）
bool ParseHhmm(const std::string& hhmm, int* hour, int* minute);

// 整份配置合法性（用于配置工具逐字段校验）
bool ValidateConfig(const SleepConfig& cfg, std::string* err);

// ── 定时进入判定（分钟粒度，纯函数）──
struct ScheduleInput {
  int hour = 0;         // 当前系统时间（24 小时制）
  int minute = 0;
  bool time_valid = false;   // 系统时间是否已校时（未校时不触发，F-7 AC-2）
  bool in_session = false;   // 是否处于会话态（会话中不打断，F-7 AC-3）
  bool enabled = false;      // 自动进入开关
  std::string target_hhmm;   // 目标时刻
  int last_fired_minute = -1;  // 上次触发的「当日分钟数」，-1 = 未触发（同分钟不重复）
};

// 当日分钟数（hour*60+minute）；用于同分钟去重
int MinuteOfDay(int hour, int minute);

// 是否触发定时进入：开关开启 + 时间已校时 + 非会话态 + 到点 + 同一分钟未触发过
bool ShouldAutoEnter(const ScheduleInput& in);

}  // namespace app

#endif  // SLEEP_CONFIG_H_
