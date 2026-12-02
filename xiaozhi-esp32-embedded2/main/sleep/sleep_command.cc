// 睡眠命令解析实现（sleep 组件，spec F-3）。
//
// 两种输入形式等价（F-3 AC-4）：
//   JSON 对象：{"cmd":"volume","value":40} / {"cmd":"screen","on":false}
//   文本短形式：volume 40 / screen off
// 越界与坏输入一律返回错误码、不崩溃（UT-58~B7）。

#include "sleep_command.h"

#include <cJSON.h>

#include <cctype>
#include <sstream>

namespace app {
namespace {

constexpr int kPercentMax = 100;  // volume / brightness 上界
constexpr int kTimerMax = 1440;   // timer 上界（分钟）

std::string Trim(const std::string& s) {
  size_t b = 0;
  size_t e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

bool LookupCommand(const std::string& name, SleepCommandId* id) {
  if (name == "volume") {
    *id = SleepCommandId::kVolume;
  } else if (name == "brightness") {
    *id = SleepCommandId::kBrightness;
  } else if (name == "timer") {
    *id = SleepCommandId::kTimer;
  } else if (name == "screen") {
    *id = SleepCommandId::kScreen;
  } else {
    return false;
  }
  return true;
}

// 数值型命令的取值域校验（volume/brightness 0..100；timer 0..1440）
bool InRange(SleepCommandId id, int value) {
  const int upper = (id == SleepCommandId::kTimer) ? kTimerMax : kPercentMax;
  return value >= 0 && value <= upper;
}

// 短形式的整数参数解析（严格：整串须为十进制整数，含正负号）
bool ParseIntStrict(const std::string& s, int* out) {
  if (s.empty()) return false;
  size_t i = 0;
  bool neg = false;
  if (s[0] == '+' || s[0] == '-') {
    neg = (s[0] == '-');
    i = 1;
  }
  if (i >= s.size()) return false;
  long v = 0;
  for (; i < s.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    v = v * 10 + (s[i] - '0');
    if (v > 1000000) return false;  // 防溢出，后续由取值域拒绝
  }
  *out = neg ? -static_cast<int>(v) : static_cast<int>(v);
  return true;
}

}  // namespace

bool ParseSleepCommand(const std::string& line, SleepCommand* out, std::string* err) {
  if (out == nullptr) return false;
  *out = SleepCommand{};
  const std::string text = Trim(line);
  if (text.empty()) {
    if (err) *err = "bad_cmd";
    return false;
  }

  // ── JSON 对象形式 ──
  if (text[0] == '{') {
    cJSON* root = cJSON_Parse(text.c_str());
    if (root == nullptr) {
      if (err) *err = "bad_json";
      return false;
    }
    const cJSON* cmd_item = cJSON_GetObjectItemCaseSensitive(root, "cmd");
    if (!cJSON_IsString(cmd_item) || !LookupCommand(cmd_item->valuestring, &out->id)) {
      cJSON_Delete(root);
      if (err) *err = "bad_cmd";
      return false;
    }

    if (out->id == SleepCommandId::kScreen) {
      const cJSON* on_item = cJSON_GetObjectItemCaseSensitive(root, "on");
      if (cJSON_IsBool(on_item)) {
        out->on = cJSON_IsTrue(on_item) != 0;
        out->has_value = true;
      } else {
        out->has_value = false;  // 缺省即「切换」
      }
      cJSON_Delete(root);
      return true;
    }

    const cJSON* value_item = cJSON_GetObjectItemCaseSensitive(root, "value");
    if (!cJSON_IsNumber(value_item)) {
      cJSON_Delete(root);
      if (err) *err = "bad_value";
      return false;
    }
    const int value = static_cast<int>(value_item->valuedouble);
    cJSON_Delete(root);
    if (!InRange(out->id, value)) {
      if (err) *err = "bad_value";
      return false;
    }
    out->value = value;
    out->has_value = true;
    return true;
  }

  // ── 文本短形式：<cmd> <arg> ──
  std::istringstream iss(text);
  std::string cmd;
  std::string arg;
  std::string extra;
  iss >> cmd >> arg >> extra;
  // 多余 token 一律拒绝（含换行/多段命令等畸形行），避免静默只取前两段
  if (!extra.empty()) {
    if (err) *err = "bad_cmd";
    return false;
  }
  if (!LookupCommand(cmd, &out->id)) {
    if (err) *err = "bad_cmd";
    return false;
  }

  if (out->id == SleepCommandId::kScreen) {
    if (arg.empty()) {
      out->has_value = false;  // 缺省即「切换」
    } else if (arg == "on") {
      out->on = true;
      out->has_value = true;
    } else if (arg == "off") {
      out->on = false;
      out->has_value = true;
    } else {
      if (err) *err = "bad_value";
      return false;
    }
    return true;
  }

  int value = 0;
  if (!ParseIntStrict(arg, &value) || !InRange(out->id, value)) {
    if (err) *err = "bad_value";
    return false;
  }
  out->value = value;
  out->has_value = true;
  return true;
}

std::string MakeSleepResponse(bool ok, const char* error, const char* detail) {
  if (ok) {
    return std::string("{\"ok\":true}");
  }
  std::string s = "{\"ok\":false,\"error\":\"";
  s += (error != nullptr && *error != '\0') ? error : "bad_cmd";
  s += "\"";
  if (detail != nullptr && *detail != '\0') {
    s += ",\"detail\":\"";
    s += detail;
    s += "\"";
  }
  s += "}";
  return s;
}

}  // namespace app
