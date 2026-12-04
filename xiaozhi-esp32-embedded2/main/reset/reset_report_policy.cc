#include "reset_report_policy.h"

#include <cctype>

namespace app {
namespace {

std::string Sanitize(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-') {
            out.push_back(c);
        }
        if (out.size() >= 64) break;
    }
    return out;
}

}  // namespace

std::string BuildFactoryResetResult(bool accepted, const std::string& reason) {
    std::string json = std::string("{\"status\":\"") + (accepted ? "accepted" : "failed") + "\"";
    if (!accepted && !reason.empty()) {
        json += ",\"reason\":\"" + Sanitize(reason) + "\"";
    }
    return json + "}";
}

}  // namespace app
