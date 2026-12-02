// json_util.cc — 轻量 JSON 字段提取（零 ESP 依赖，可宿主机单测，AC-19③）。
//
// 仅做「定位 key → 取相邻值」的最小提取，不解析完整 JSON 结构。不引第三方 JSON 库。

#include "json_util.h"

#include <cstdlib>  // strtol

namespace framework {
namespace message {

size_t JsonSkipSpaces(const std::string& s, size_t pos) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r')) {
        ++pos;
    }
    return pos;
}

std::string JsonReadQuoted(const std::string& s, size_t qpos) {
    std::string out;
    size_t i = qpos + 1;
    while (i < s.size()) {
        const char c = s[i];
        if (c == '\\') {
            if (i + 1 < s.size()) {
                const char n = s[i + 1];
                switch (n) {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    case 'r': out.push_back('\r'); break;
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    default: out.push_back(n); break;
                }
                i += 2;
            } else {
                ++i;
            }
            continue;
        }
        if (c == '"') break;
        out.push_back(c);
        ++i;
    }
    return out;
}

std::string JsonGetString(const std::string& json, const std::string& key) {
    const std::string key_token = "\"" + key + "\"";
    const size_t pos = json.find(key_token);
    if (pos == std::string::npos) return {};
    const size_t colon = json.find(':', pos + key_token.size());
    if (colon == std::string::npos) return {};
    const size_t quote = json.find('"', colon);
    if (quote == std::string::npos) return {};
    return JsonReadQuoted(json, quote);
}

int JsonGetInt(const std::string& json, const std::string& key, int def) {
    const std::string key_token = "\"" + key + "\"";
    const size_t pos = json.find(key_token);
    if (pos == std::string::npos) return def;
    const size_t colon = json.find(':', pos + key_token.size());
    if (colon == std::string::npos) return def;
    const size_t start = JsonSkipSpaces(json, colon + 1);
    if (start >= json.size() || (json[start] != '-' && (json[start] < '0' || json[start] > '9'))) {
        return def;
    }
    return static_cast<int>(strtol(json.c_str() + start, nullptr, 10));
}

bool JsonGetBool(const std::string& json, const std::string& key, bool def) {
    const std::string key_token = "\"" + key + "\"";
    const size_t pos = json.find(key_token);
    if (pos == std::string::npos) return def;
    const size_t colon = json.find(':', pos + key_token.size());
    if (colon == std::string::npos) return def;
    const size_t start = JsonSkipSpaces(json, colon + 1);
    if (start >= json.size()) return def;
    if (json[start] == 't') return true;    // "true"
    if (json[start] == 'f') return false;   // "false"
    if (json[start] == '-' || (json[start] >= '0' && json[start] <= '9')) {
        return strtol(json.c_str() + start, nullptr, 10) != 0;
    }
    return def;
}

}  // namespace message
}  // namespace framework
