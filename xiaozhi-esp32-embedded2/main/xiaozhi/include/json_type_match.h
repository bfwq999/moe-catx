#pragma once
/* json_type_match.h — 下行 JSON 的 type 字段宽容匹配（2026-10-14 端到端联调修复）。
 *
 * 事故：服务端 `json.dumps` 默认输出**带空格**（`{"type": "emote", ...}`），而设备侧
 * OnIncomingJsonImpl 原用无空格子串 `find("\"type\":\"emote\"")` 匹配——host 单测全绿
 * （测的是无空格形状）、真实链路全漏（llm/tts/mcp/stt/emote 五个分支同病）。本头把
 * type 匹配抽为零依赖纯函数：容忍键后空格、冒号前后空格、值前后空格。
 *
 * 与 emotion_field.h（取 emotion 值）配套：一个判类型、一个取值。
 */

#include <cstddef>
#include <cstring>

/* json 是否含 `"type": "<want>"`（容忍 `"type":"x"` / `"type": "x"` / 值前后空格）。
 * json/want 为 nullptr 或空串返回 false。 */
static inline bool json_has_type(const char* json, const char* want) {
    if (json == nullptr || want == nullptr || want[0] == '\0') return false;
    const char* p = json;
    while ((p = strstr(p, "\"type\"")) != nullptr) {
        const char* q = p + 6;              // 跳过 "type"
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != ':') { p += 6; continue; }
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != '"') { p += 6; continue; }
        ++q;
        // 与 want 逐字符比对（值内到闭引号为止）
        const char* w = want;
        while (*w != '\0' && *q == *w) { ++q; ++w; }
        if (*w == '\0' && *q == '"') return true;   // 值完整匹配且闭引
        p += 6;
    }
    return false;
}

/* 通用键值匹配：json 是否含 `"<key>": "<value>"`（空格容忍同上）。
 * json_has_type(j, t) 等价于 json_has_kv(j, "type", t)。 */
static inline bool json_has_kv(const char* json, const char* key, const char* value) {
    if (json == nullptr || key == nullptr || value == nullptr) return false;
    const size_t klen = strlen(key);
    const char* p = json;
    while ((p = strstr(p, key)) != nullptr) {
        // 键须被引号包裹（防值内文本误命中）
        if (p == json || *(p - 1) != '"') { p += klen; continue; }
        const char* q = p + klen;
        if (*q != '"') { p += klen; continue; }
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != ':') { p += klen; continue; }
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != '"') { p += klen; continue; }
        ++q;
        const char* v = value;
        while (*v != '\0' && *q == *v) { ++q; ++v; }
        if (*v == '\0' && *q == '"') return true;
        p += klen;
    }
    return false;
}
