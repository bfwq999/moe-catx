#pragma once

#include <string>

// 20261202_device-info-align 第二轮（ota F-7）：维护命令上行帧载荷构造单点纯函数。
// 零 ESP-IDF 依赖，host 可直接单测；非法输入（空阶段 / 越界进度）返回空串 ⇒ 不出帧。
namespace app {

std::string BuildOtaTriggerResult(bool accepted, const std::string& reason = "");
std::string BuildOtaProgress(const char* stage, int progress);
std::string BuildOtaResult(const char* status, const std::string& reason = "");

// 版本号数值段比较：a 严格高于 b 返回 true（缺段按 0 处理；空版本视为最低）。
bool IsHigherVersion(const std::string& a, const std::string& b);

}  // namespace app
