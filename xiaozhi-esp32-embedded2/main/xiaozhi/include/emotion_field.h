#pragma once
/* emotion_field.h — 下行 JSON 的 emotion 字段提取（REQ-10.3/10.4 / AC-16，design §13.1）。
 *
 * 设备侧不引 JSON 库，协议层透传的 llm / emote 消息在应用层以子串方式取字段
 * （与 XiaozhiApp::OnIncomingJsonImpl 既有风格一致）。本头把 emotion 字段提取抽为
 * 零依赖纯函数，供 llm（emotion 字段）与 emote（独立消息）两个通道共用，host 单测
 * 覆盖（test/xiaozhi/test_emotion_field.cc）。
 *
 * 口径：容忍 `"emotion":"x"` 与 `"emotion": "x"` 空格变体；字段缺失 / 冒号缺失 /
 * 非字符串值 / 空值 / 超容量一律返回 false（调用方安全跳过）。
 */

#include <cstddef>
#include <cstring>

/* 从 json 文本提取 "emotion" 字符串字段到 out（含 '\0' 至多 out_cap 字节）。
 * 成功且值非空返回 true；任何缺失/异常返回 false（out 内容未定义）。 */
static inline bool emotion_field_extract(const char* json, char* out, size_t out_cap) {
    if (json == nullptr || out == nullptr || out_cap < 1) return false;
    const char* p = json;
    /* 定位 "emotion" 键（含两侧引号，避免命中 emotionXxx 之类前缀）。 */
    const char key[] = "\"emotion\"";
    const char* k = nullptr;
    while ((k = strstr(p, key)) != nullptr) {
        /* 键后须紧跟冒号（容忍空格），否则继续找下一处（防值内文本误命中）。 */
        const char* q = k + sizeof(key) - 1;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q == ':') { p = q; break; }
        p = k + 1;
    }
    if (p == nullptr || *p != ':') return false;
    ++p;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p != '"') return false;   /* 只取字符串值 */
    ++p;
    size_t n = 0;
    while (*p != '"' && *p != '\0') {
        if (n + 1 >= out_cap) return false;   /* 超容量：拒绝 */
        out[n++] = *p++;
    }
    if (*p != '"') return false;    /* 引号未闭合 */
    out[n] = '\0';
    return n > 0;                   /* 空值视为无字段 */
}
