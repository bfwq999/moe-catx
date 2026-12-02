#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* 下行 `xiaozhi` 消息字段提取纯函数（V16，specs/digital-human REQ-16.1/16.4，design §16.2）。
 *
 * 消息契约（服务端 textUtils.send_xiaozhi 下发，同 emote 范式）：
 *   {"type":"xiaozhi","url":"http://<host>:<port>/x.dhpack","action":"update"}
 * 服务端 `json.dumps` 默认输出**带空格**（`"type": "xiaozhi"`），故键值匹配须容忍
 * 空格变体（与 json_type_match.h / emotion_field.h 同口径，2026-10-14 联调事故教训）。
 *
 * 本头零依赖（仅 libc），host 单元测试直接覆盖（test/xiaozhi/test_xiaozhi_theme_field.cc）。
 * 与 json_type_match.h 的关系：本头专注「取值 + action 判定」，类型判定由调用方用
 * json_has_type(json, "xiaozhi") 完成（与 emote 分支一致）。 */

/* 动作判定：缺省（空串）/"update" → true；其余（未知 action）→ false（忽略，REQ-16.1）。 */
static inline bool xiaozhi_action_is_update(const char* action) {
    if (action == nullptr || action[0] == '\0') return true;  // 缺省按 update
    // 大小写不敏感比较 "update"（容忍服务端大小写变体）。
    const char* p = action;
    const char* q = "update";
    while (*p != '\0' && *q != '\0') {
        char a = *p, b = *q;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != b) return false;
        ++p;
        ++q;
    }
    return *p == '\0' && *q == '\0';
}

/* 从消息 JSON 提取 `url` 字符串值（容忍 `"url":"x"` 与 `"url": "x"` 空格变体）。
 * 口径同 emotion_field.h：字段缺失 / 冒号缺失 / 非字符串值 / 空值 / 超容量一律返回
 * false（调用方安全跳过）；键前缀误命中（如 `"xurl":`）不误判。
 * 返回 true = url_out 持有以 NUL 结尾的 URL。 */
static inline bool xiaozhi_theme_field_extract(const char* json, char* url_out, size_t url_sz) {
    if (json == nullptr || url_out == nullptr || url_sz == 0) return false;
    const char* p = json;
    while ((p = strstr(p, "\"url\"")) != nullptr) {
        const char* q = p + 5;  // 跳过 "url"
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != ':') {
            p += 5;  // 非 "url" 键（如 "xurl" 前缀命中），继续找下一个
            continue;
        }
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != '"') return false;  // 非字符串值 → 安全跳过
        ++q;
        size_t n = 0;
        while (*q != '\0' && *q != '"' && n + 1 < url_sz) {
            url_out[n++] = *q++;
        }
        url_out[n] = '\0';
        if (*q != '"') return false;  // 未闭合或超容量截断 → 判无效
        return n > 0;                 // 空串判无效
    }
    return false;  // 未找到 "url" 键
}

/* 提取 `action` 字符串值（口径同 url：容忍空格变体/非字符串/缺失均安全跳过）。
 * 返回 true = action_out 持有值（空串也返回 true，由调用方交 xiaozhi_action_is_update
 * 判定缺省语义）；字段缺失返回 false（调用方按缺省 update 处理）。 */
static inline bool xiaozhi_action_field(const char* json, char* action_out, size_t action_sz) {
    if (json == nullptr || action_out == nullptr || action_sz == 0) return false;
    const char* p = json;
    while ((p = strstr(p, "\"action\"")) != nullptr) {
        const char* q = p + 8;  // 跳过 "action"
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != ':') {
            p += 8;  // 非 "action" 键（如 "xaction" 前缀命中）
            continue;
        }
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        if (*q != '"') return false;  // 非字符串值
        ++q;
        size_t n = 0;
        while (*q != '\0' && *q != '"' && n + 1 < action_sz) {
            action_out[n++] = *q++;
        }
        action_out[n] = '\0';
        return (*q == '"');  // 未闭合/超容量 → false
    }
    return false;
}
