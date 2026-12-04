#include "ota_report_policy.h"

#include <cctype>
#include <cstdlib>
#include <vector>

namespace app {
namespace {

// 仅保留安全字符，避免手写 JSON 转义（reason 为机器侧短原因串）。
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

std::vector<int> SplitVersion(const std::string& v) {
    std::vector<int> parts;
    std::string cur;
    for (char c : v + ".") {
        if (c == '.') {
            parts.push_back(cur.empty() ? 0 : std::atoi(cur.c_str()));
            cur.clear();
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            cur.push_back(c);
        }
    }
    return parts;
}

}  // namespace

std::string BuildOtaTriggerResult(bool accepted, const std::string& reason) {
    std::string json = std::string("{\"status\":\"") + (accepted ? "accepted" : "rejected") + "\"";
    if (!accepted && !reason.empty()) {
        json += ",\"reason\":\"" + Sanitize(reason) + "\"";
    }
    return json + "}";
}

std::string BuildOtaProgress(const char* stage, int progress) {
    if (stage == nullptr || progress < 0 || progress > 100) return "";
    const std::string s(stage);
    if (s != "downloading" && s != "verifying" && s != "writing") return "";
    return "{\"stage\":\"" + s + "\",\"progress\":" + std::to_string(progress) + "}";
}

std::string BuildOtaResult(const char* status, const std::string& reason) {
    if (status == nullptr) return "";
    const std::string s(status);
    if (s != "success" && s != "failed" && s != "no_update") return "";
    std::string json = "{\"status\":\"" + s + "\"}";
    (void)reason;
    return json;
}

bool IsHigherVersion(const std::string& a, const std::string& b) {
    auto pa = SplitVersion(a);
    auto pb = SplitVersion(b);
    const size_t n = pa.size() > pb.size() ? pa.size() : pb.size();
    for (size_t i = 0; i < n; ++i) {
        const int x = i < pa.size() ? pa[i] : 0;
        const int y = i < pb.size() ? pb[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

}  // namespace app
