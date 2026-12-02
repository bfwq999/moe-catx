// 睡眠配置与定时进入判定实现（sleep 组件，spec F-7）。
//
// 纯逻辑（校验 / HH:MM 解析 / 定时判定）零板级依赖，host 可单测；
// NVS 读写在 SLEEP_CONFIG_HOST_BUILD 下屏蔽（既有 MSG_CHANNEL_HOST_BUILD 同款惯例）。

#include "sleep_config.h"

#include <cctype>

namespace app {

bool ValidateDuration(int minutes) {
  return minutes >= 0 && minutes <= kSleepDurationMax;
}

bool ValidateBrightness(int brightness) {
  return brightness >= 0 && brightness <= kBrightnessMax;
}

bool ValidateTheme(const std::string& theme) {
  // 主题标识由服务端下发动态枚举，本地只做基本形态校验（非空、无空白与控制字符）
  if (theme.empty() || theme.size() > 64) return false;
  for (char c : theme) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (uc < 0x20 || uc == 0x7f) return false;  // 控制字符
    if (std::isspace(uc)) return false;         // 空白（含空格/制表）
  }
  return true;
}

bool ParseHhmm(const std::string& hhmm, int* hour, int* minute) {
  if (hour == nullptr || minute == nullptr) return false;
  if (hhmm.size() != 5) return false;
  if (hhmm[2] != ':') return false;
  for (size_t i = 0; i < hhmm.size(); ++i) {
    if (i == 2) continue;
    if (!std::isdigit(static_cast<unsigned char>(hhmm[i]))) return false;
  }
  const int h = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
  const int m = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
  if (h < 0 || h > 23) return false;   // 拒绝 24:00
  if (m < 0 || m > 59) return false;   // 拒绝 12:60
  *hour = h;
  *minute = m;
  return true;
}

bool ValidateConfig(const SleepConfig& cfg, std::string* err) {
  if (!ValidateDuration(cfg.duration)) {
    if (err) *err = "duration 越界（0..1440）";
    return false;
  }
  if (!ValidateBrightness(cfg.brightness)) {
    if (err) *err = "brightness 越界（0..100）";
    return false;
  }
  if (!ValidateTheme(cfg.theme)) {
    if (err) *err = "theme 非法";
    return false;
  }
  int h = 0;
  int m = 0;
  if (!ParseHhmm(cfg.auto_hhmm, &h, &m)) {
    if (err) *err = "auto_hhmm 格式非法（HH:MM）";
    return false;
  }
  return true;
}

int MinuteOfDay(int hour, int minute) { return hour * 60 + minute; }

bool ShouldAutoEnter(const ScheduleInput& in) {
  // 开关关闭 / 时间未校时 / 会话进行中：一律不触发（F-7 AC-2 / AC-3）
  if (!in.enabled || !in.time_valid || in.in_session) return false;

  int target_h = 0;
  int target_m = 0;
  if (!ParseHhmm(in.target_hhmm, &target_h, &target_m)) return false;

  const int now_min = MinuteOfDay(in.hour, in.minute);
  const int target_min = MinuteOfDay(target_h, target_m);
  if (now_min != target_min) return false;

  // 同一分钟只触发一次（分钟粒度判定，F-7 状态机口径）
  if (in.last_fired_minute == now_min) return false;
  return true;
}

}  // namespace app
