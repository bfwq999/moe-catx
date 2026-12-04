#pragma once

#include <string>

// 20261202_device-info-align 第二轮（device-reset）：恢复出厂上行帧载荷纯函数（host 可测）。
namespace app {

std::string BuildFactoryResetResult(bool accepted, const std::string& reason = "");

}  // namespace app
