// 消息信封编解码实现（specs/transport REQ-8 / REQ-9 / REQ-12）。
//
// 轻量 JSON 处理（工程不引第三方 JSON 库，与 main/ota、main/xiaozhi 既有取舍一致）：
//   - 键匹配防前缀误命中（"xtype" 不得命中 "type" —— xiaozhi_theme_field.h 同款教训）；
//   - 空格容忍：服务端 json.dumps 默认带空格（"type": "x"），键/冒号/值两侧空白均跳过；
//   - payload 括号配对提取：嵌套对象 / 字符串字面量内的括号均不干扰深度计数。

#include "message_envelope.h"

#include <cstdio>
#include <cstring>

namespace framework {
namespace message {
namespace {

// 最小 JSON 字符串转义：仅转义 `"` `\` 与 ASCII 控制字符（< 0x20）；
// UTF-8 多字节序列（如中文）按原样保留（JSON 字符串允许直接内嵌 UTF-8）。
void AppendEscaped(std::string* out, const std::string& s) {
    for (const unsigned char c : s) {
        if (c == '"') {
            *out += "\\\"";
        } else if (c == '\\') {
            *out += "\\\\";
        } else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", c);
            *out += buf;
        } else {
            *out += static_cast<char>(c);
        }
    }
}

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

size_t SkipSpaces(const char* s, size_t pos, size_t len) {
    while (pos < len && IsSpace(s[pos])) ++pos;
    return pos;
}

// 在 JSON 对象里查找键 key 的值起始位置（冒号后第一个非空白字符）。
// 键判定：引号包裹且前一个非空白字符为 '{' 或 ','（对象键位置），防值内文本 /
// 前缀键（"xtype"）误命中。返回 len 表示未找到。
size_t FindKeyValuePos(const char* s, size_t len, const char* key) {
    if (s == nullptr || key == nullptr) return len;
    const size_t klen = std::strlen(key);
    size_t pos = 0;
    while (pos + klen + 2 <= len) {
        while (pos < len && s[pos] != '"') ++pos;   // 找下一个引号
        if (pos + klen + 1 >= len) return len;
        if (std::strncmp(s + pos + 1, key, klen) != 0) {
            ++pos;
            continue;
        }
        const size_t after = pos + 1 + klen;
        if (after >= len || s[after] != '"') {
            ++pos;
            continue;
        }
        // 键位置判定：前一个非空白字符必须是 '{' 或 ','
        size_t prev = pos;
        while (prev > 0 && IsSpace(s[prev - 1])) --prev;
        if (prev == 0 || (s[prev - 1] != '{' && s[prev - 1] != ',')) {
            pos = after + 1;
            continue;
        }
        const size_t colon = SkipSpaces(s, after + 1, len);
        if (colon >= len || s[colon] != ':') {
            pos = after + 1;
            continue;
        }
        return SkipSpaces(s, colon + 1, len);
    }
    return len;
}

// 从起始引号处读字符串值（处理 \" \\ \/ \n \t \r 等基本转义），返回消费到的位置。
size_t ReadStringValue(const char* s, size_t qpos, size_t len, std::string* out) {
    out->clear();
    size_t i = qpos + 1;
    while (i < len) {
        const char c = s[i];
        if (c == '\\') {
            if (i + 1 < len) {
                const char n = s[i + 1];
                switch (n) {
                    case 'n': *out += '\n'; break;
                    case 't': *out += '\t'; break;
                    case 'r': *out += '\r'; break;
                    case '"': *out += '"'; break;
                    case '\\': *out += '\\'; break;
                    case '/': *out += '/'; break;
                    default: *out += n; break;
                }
                i += 2;
            } else {
                ++i;
            }
            continue;
        }
        if (c == '"') return i + 1;
        *out += c;
        ++i;
    }
    return len;   // 未闭合
}

// 从 pos（指向 '{' 或 '['）做括号配对，返回闭括号的下一位置；未配对返回 len。
// 字符串字面量内的括号不计深度；处理 \" 转义。
size_t SkipBalanced(const char* s, size_t pos, size_t len) {
    if (pos >= len || (s[pos] != '{' && s[pos] != '[')) return len;
    int depth = 0;
    bool in_string = false;
    for (size_t i = pos; i < len; ++i) {
        const char c = s[i];
        if (in_string) {
            if (c == '\\') {
                ++i;   // 跳过被转义的字符
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            --depth;
            if (depth == 0) return i + 1;
        }
    }
    return len;   // 未配对
}

// 提取 JSON 标量值（数字 / true / false / null）：读到值终止符为止并 trim 尾空白。
size_t ReadScalarValue(const char* s, size_t pos, size_t len, std::string* out) {
    size_t end = pos;
    while (end < len && s[end] != ',' && s[end] != '}' && s[end] != ']') ++end;
    size_t trim = end;
    while (trim > pos && IsSpace(s[trim - 1])) --trim;
    out->assign(s + pos, trim - pos);
    return end;
}

}  // namespace

std::string BuildEnvelope(const std::string& session_id, const std::string& type,
                          const std::string& payload_json) {
    std::string out;
    out.reserve(session_id.size() + type.size() + payload_json.size() + 40);
    out += "{\"session_id\":\"";
    AppendEscaped(&out, session_id);
    out += "\",\"type\":\"";
    AppendEscaped(&out, type);
    out += "\",\"payload\":";
    out += payload_json;
    out += "}";
    return out;
}

bool ParseEnvelope(const char* json, size_t len, IncomingMessage* out) {
    if (out == nullptr) return false;
    out->type.clear();
    out->payload.clear();
    if (json == nullptr || len == 0) return false;

    // 仅接受 JSON 对象（跳过前导空白）。
    const size_t start = SkipSpaces(json, 0, len);
    if (start >= len || json[start] != '{') return false;

    // type：字符串值（容忍冒号/值两侧空格变体）。
    const size_t type_pos = FindKeyValuePos(json, len, "type");
    if (type_pos < len && json[type_pos] == '"') {
        ReadStringValue(json, type_pos, len, &out->type);
    }

    // payload：括号配对 / 字符串 / 标量；键缺失 ⇒ 整条透传（双模，REQ-9）。
    const size_t payload_pos = FindKeyValuePos(json, len, "payload");
    if (payload_pos < len) {
        const char c = json[payload_pos];
        if (c == '{' || c == '[') {
            const size_t end = SkipBalanced(json, payload_pos, len);
            out->payload.assign(json + payload_pos,
                                (end > payload_pos ? end : len) - payload_pos);
        } else if (c == '"') {
            // 订阅方按 JSON 文本消费：字符串值重新加引号保持 JSON 形状。
            std::string unescaped;
            ReadStringValue(json, payload_pos, len, &unescaped);
            out->payload = "\"";
            AppendEscaped(&out->payload, unescaped);
            out->payload += "\"";
        } else {
            ReadScalarValue(json, payload_pos, len, &out->payload);
        }
    } else {
        // 旧平铺格式：整条消息即 payload（字段不丢，应用层按 key 提取照常工作）。
        out->payload.assign(json, len);
    }

    // type 与 payload 键均缺失 ⇒ 不可用（AC-9 ⑤：安全忽略，不崩溃）。
    if (out->type.empty() && payload_pos >= len) return false;
    return true;
}

}  // namespace message
}  // namespace framework
