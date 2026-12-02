#pragma once

// 唤醒词模型名门控与 manifest 解析（20261118_wakenet-switch，AC-32 判定层）。
//
// header-only 零依赖纯函数：生产（WakeModelUpdate worker / WS 帧受理）与 host 单测
// （test/wake_model_gate/）共用同一份判定；服务端固化清单口径为小写字母/数字/下划线
// （esp-sr 模型目录名），本门控据此拒绝路径穿越与非法字符。

#include <cstddef>
#include <cstdint>

namespace app {

inline constexpr size_t kWakeModelNameMaxLen = 64;      // 模型名上限（VARCHAR(64) 同口径）
inline constexpr size_t kWakeModelFileCountMax = 8;     // 单模型文件数上限（wn9 三件 + 余量）
inline constexpr size_t kWakeModelSha256HexLen = 64;    // sha256 十六进制长度

// 模型文件条目（定长缓冲：设备侧解析后按名拼路径，防堆碎片）。
struct WakeModelFile {
    char name[64];       // 文件名（如 wn9_data / wn9_index / _MODEL_INFO_）
    uint32_t size;       // 字节数
    char sha256[65];     // 十六进制摘要（'\0' 结尾）
};

// manifest 解析产物：{"model":"<名>","files":[{name,size,sha256},...]}
struct WakeModelManifest {
    char model[65];
    WakeModelFile files[kWakeModelFileCountMax];
    size_t file_count;
};

// 模型名门控：非空、长度 ≤64、仅 [a-z0-9_]。非法（含 '/'/'.'/大写/空串）一律拒绝，
// 调用方不得据此拼任何路径（防穿越的单点把关口）。
inline bool WakeModelNameValid(const char* name) {
    if (name == nullptr) {
        return false;
    }
    size_t len = 0;
    for (const char* p = name; *p != '\0'; ++p) {
        const char c = *p;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) {
            return false;
        }
        if (++len > kWakeModelNameMaxLen) {
            return false;
        }
    }
    return len > 0;
}

namespace detail {

inline bool SkipWs(const char** p, const char* end) {
    while (*p < end && (**p == ' ' || **p == '\t' || **p == '\r' || **p == '\n')) {
        ++(*p);
    }
    return *p < end;
}

inline bool MatchChar(const char** p, const char* end, char c) {
    if (*p < end && **p == c) {
        ++(*p);
        return true;
    }
    return false;
}

// 解析 JSON 字符串字面量到固定缓冲（不处理转义——manifest 字段均为简单文件名/摘要，
// 出现 '\\' 即判非法，防注入）。
inline bool ReadString(const char** p, const char* end, char* out, size_t cap) {
    if (!MatchChar(p, end, '"')) {
        return false;
    }
    size_t n = 0;
    while (*p < end && **p != '"') {
        const char c = **p;
        if (c == '\\' || static_cast<unsigned char>(c) < 0x20) {
            return false;  // 转义/控制字符 ⇒ 非法（严格口径）
        }
        if (n + 1 >= cap) {
            return false;
        }
        out[n++] = c;
        ++(*p);
    }
    if (!MatchChar(p, end, '"')) {
        return false;
    }
    out[n] = '\0';
    return true;
}

inline bool ReadUint(const char** p, const char* end, uint32_t* out) {
    if (*p >= end || **p < '0' || **p > '9') {
        return false;
    }
    uint64_t v = 0;
    while (*p < end && **p >= '0' && **p <= '9') {
        v = v * 10 + static_cast<uint64_t>(**p - '0');
        if (v > 0xFFFFFFFFull) {
            return false;
        }
        ++(*p);
    }
    *out = static_cast<uint32_t>(v);
    return true;
}

inline bool ReadKey(const char** p, const char* end, const char* key) {
    char buf[32];
    if (!ReadString(p, end, buf, sizeof(buf))) {
        return false;
    }
    const char* k = key;
    const char* b = buf;
    while (*k != '\0') {
        if (*k != *b) {
            return false;
        }
        ++k;
        ++b;
    }
    return *b == '\0';
}

}  // namespace detail

// manifest 严格解析（AC-32）：固定 schema，缺字段/类型错/超限/坏摘要 ⇒ false（out 不变）。
// 多余字段忽略（前向兼容）；files 允许为空数组（本地在位判定仍以 _MODEL_INFO_ 为准）。
inline bool ParseWakeModelManifest(const char* json, size_t len, WakeModelManifest* out) {
    if (json == nullptr || out == nullptr || len == 0 || len > (4u << 10)) {
        return false;
    }
    const char* p = json;
    const char* end = json + len;
    using namespace detail;
    if (!SkipWs(&p, end) || !MatchChar(&p, end, '{')) {
        return false;
    }
    WakeModelManifest m;
    m.file_count = 0;
    bool has_model = false;
    bool has_files = false;
    if (!SkipWs(&p, end) || MatchChar(&p, end, '}')) {
        return false;  // 空对象 ⇒ 缺必备字段
    }
    for (;;) {
        if (!SkipWs(&p, end) || !MatchChar(&p, end, '"')) {
            return false;
        }
        --p;  // ReadKey 期望从 '"' 开始
        char key[32];
        if (!ReadString(&p, end, key, sizeof(key))) {
            return false;
        }
        if (!SkipWs(&p, end) || !MatchChar(&p, end, ':')) {
            return false;
        }
        if (!SkipWs(&p, end)) {
            return false;
        }
        if (__builtin_strcmp(key, "model") == 0) {
            if (!ReadString(&p, end, m.model, sizeof(m.model))) {
                return false;
            }
            has_model = true;
        } else if (__builtin_strcmp(key, "files") == 0) {
            if (!MatchChar(&p, end, '[')) {
                return false;
            }
            has_files = true;
            if (!SkipWs(&p, end)) {
                return false;
            }
            if (MatchChar(&p, end, ']')) {
                // 空数组合法
            } else {
                for (;;) {
                    if (m.file_count >= kWakeModelFileCountMax) {
                        return false;
                    }
                    if (!SkipWs(&p, end) || !MatchChar(&p, end, '{')) {
                        return false;
                    }
                    WakeModelFile f;
                    f.name[0] = '\0';
                    f.size = 0;
                    f.sha256[0] = '\0';
                    bool got_name = false, got_size = false, got_sha = false;
                    if (!SkipWs(&p, end) || MatchChar(&p, end, '}')) {
                        return false;
                    }
                    for (;;) {
                        if (!SkipWs(&p, end) || !MatchChar(&p, end, '"')) {
                            return false;
                        }
                        --p;
                        char fkey[16];
                        if (!ReadString(&p, end, fkey, sizeof(fkey))) {
                            return false;
                        }
                        if (!SkipWs(&p, end) || !MatchChar(&p, end, ':')) {
                            return false;
                        }
                        if (!SkipWs(&p, end)) {
                            return false;
                        }
                        if (__builtin_strcmp(fkey, "name") == 0) {
                            if (!ReadString(&p, end, f.name, sizeof(f.name))) return false;
                            got_name = true;
                        } else if (__builtin_strcmp(fkey, "size") == 0) {
                            if (!ReadUint(&p, end, &f.size)) return false;
                            got_size = true;
                        } else if (__builtin_strcmp(fkey, "sha256") == 0) {
                            if (!ReadString(&p, end, f.sha256, sizeof(f.sha256))) return false;
                            got_sha = true;
                        } else {
                            return false;  // 未知字段 ⇒ 严格拒绝（schema 冻结）
                        }
                        if (!SkipWs(&p, end)) {
                            return false;
                        }
                        if (MatchChar(&p, end, ',')) {
                            continue;
                        }
                        // 条目收尾：消费 '}' 再退出 key 循环（否则下一步 ']' 对账误判）。
                        if (!MatchChar(&p, end, '}')) {
                            return false;
                        }
                        break;
                    }
                    if (!got_name || !got_size || !got_sha) {
                        return false;
                    }
                    if (f.name[0] == '\0' || f.size == 0 ||
                        __builtin_strlen(f.sha256) != kWakeModelSha256HexLen) {
                        return false;
                    }
                    m.files[m.file_count++] = f;
                    if (!SkipWs(&p, end)) {
                        return false;
                    }
                    if (MatchChar(&p, end, ',')) {
                        continue;
                    }
                    if (!MatchChar(&p, end, ']')) {
                        return false;
                    }
                    break;
                }
            }
        } else {
            return false;  // 未知顶层字段 ⇒ 严格拒绝
        }
        if (!SkipWs(&p, end)) {
            return false;
        }
        if (MatchChar(&p, end, ',')) {
            continue;
        }
        if (!MatchChar(&p, end, '}')) {
            return false;
        }
        break;
    }
    // 尾检：允许尾随空白、拒绝尾随垃圾（SkipWs 在 p==end 时返回 false，不能直接当失败判据）。
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
        ++p;
    }
    if (p != end) {
        return false;  // 尾随垃圾 ⇒ 非法
    }
    if (!has_model || !has_files || m.model[0] == '\0') {
        return false;
    }
    *out = m;
    return true;
}

}  // namespace app
