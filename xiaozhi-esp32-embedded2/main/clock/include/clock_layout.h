// 布局解析（clock-theme 20261027_rebuild-clock-theme，T-2）。
//
// 布局 JSON 由本组件的打包工具生成、格式受控，故这里用一个**受限的按路径取值器**
// 完成解析（不引入 JSON 组件）：既能在设备侧零额外依赖地工作，也能在 host 侧直接编译
// 供单测断言（unittest.md U-3）。
//
// 口径见 plan/data-model.md §2：布局为顶层单对象（time / date / weekday / tint），
// 主题与天数/时刻无关；缺必需键判失败，缺取样表退兜底纯色（不失败）。

#ifndef APP_CLOCK_CLOCK_LAYOUT_H_
#define APP_CLOCK_CLOCK_LAYOUT_H_

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "clock_text.h"

namespace app {
namespace clock {

// ── 受限 JSON 取值器（只支持对象键与数组下标导航，路径以 '.' 分隔）─────────
inline const char* JsonSkipWs(const char* p) {
    if (p == nullptr) {
        return nullptr;
    }
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
        ++p;
    }
    return p;
}

inline const char* JsonSkipValue(const char* p) {
    p = JsonSkipWs(p);
    if (p == nullptr || *p == '\0') {
        return p;
    }
    if (*p == '"') {
        ++p;
        while (*p != '\0' && *p != '"') {
            if (*p == '\\') {
                ++p;
            }
            ++p;
        }
        return (*p == '"') ? (p + 1) : p;
    }
    if (*p == '{' || *p == '[') {
        const char open = *p;
        const char close = (open == '{') ? '}' : ']';
        int depth = 0;
        while (*p != '\0') {
            if (*p == '"') {
                ++p;
                while (*p != '\0' && *p != '"') {
                    if (*p == '\\') {
                        ++p;
                    }
                    ++p;
                }
            } else if (*p == open) {
                ++depth;
            } else if (*p == close) {
                --depth;
                if (depth == 0) {
                    return p + 1;
                }
            }
            ++p;
        }
        return p;
    }
    while (*p != '\0' && *p != ',' && *p != '}' && *p != ']') {
        ++p;
    }
    return p;
}

// 在对象中按键名取值起点（obj 指向 '{'）；找不到返回 nullptr
inline const char* JsonFindKey(const char* obj, const char* key) {
    if (obj == nullptr || key == nullptr || *obj != '{') {
        return nullptr;
    }
    const size_t klen = strlen(key);
    const char* p = obj + 1;
    while (*p != '\0') {
        p = JsonSkipWs(p);
        if (*p == '}' || *p == '\0') {
            return nullptr;
        }
        if (*p == ',') {
            ++p;
            continue;
        }
        if (*p != '"') {
            return nullptr;
        }
        const char* ks = ++p;
        while (*p != '\0' && *p != '"') {
            ++p;
        }
        const size_t cur = static_cast<size_t>(p - ks);
        if (*p == '"') {
            ++p;
        }
        p = JsonSkipWs(p);
        if (*p != ':') {
            return nullptr;
        }
        ++p;
        p = JsonSkipWs(p);
        if (cur == klen && strncmp(ks, key, cur) == 0) {
            return p;
        }
        p = JsonSkipValue(p);
    }
    return nullptr;
}

// 在数组中取第 idx 个元素的起点（arr 指向 '['）
inline const char* JsonIndex(const char* arr, int idx) {
    if (arr == nullptr || *arr != '[') {
        return nullptr;
    }
    const char* p = arr + 1;
    for (int i = 0; i < idx; ++i) {
        p = JsonSkipValue(p);
        p = JsonSkipWs(p);
        if (p == nullptr || *p != ',') {
            return nullptr;
        }
        ++p;
    }
    return JsonSkipWs(p);
}

// 按路径取整数（路径段为对象键或数组下标）。成功返回 true。
inline bool JsonPathInt(const char* json, const char* path, int* out) {
    if (json == nullptr || path == nullptr || out == nullptr) {
        return false;
    }
    const char* cur = JsonSkipWs(json);
    const char* seg = path;
    while (*seg != '\0') {
        const char* dot = strchr(seg, '.');
        size_t seg_len = (dot != nullptr) ? static_cast<size_t>(dot - seg) : strlen(seg);
        if (seg_len == 0) {
            return false;
        }
        bool numeric = true;
        for (size_t i = 0; i < seg_len; ++i) {
            if (seg[i] < '0' || seg[i] > '9') {
                numeric = false;
                break;
            }
        }
        if (numeric) {
            int idx = 0;
            for (size_t i = 0; i < seg_len; ++i) {
                idx = idx * 10 + (seg[i] - '0');
            }
            cur = JsonIndex(cur, idx);
        } else {
            char key[32];
            if (seg_len >= sizeof(key)) {
                return false;
            }
            memcpy(key, seg, seg_len);
            key[seg_len] = '\0';
            cur = JsonFindKey(cur, key);
        }
        if (cur == nullptr) {
            return false;
        }
        if (dot == nullptr) {
            break;
        }
        seg = dot + 1;
    }
    cur = JsonSkipWs(cur);
    if (cur == nullptr || (*cur != '-' && (*cur < '0' || *cur > '9'))) {
        return false;
    }
    char* end = nullptr;
    const long v = strtol(cur, &end, 10);
    if (end == cur) {
        return false;
    }
    *out = static_cast<int>(v);
    return true;
}

inline bool JsonPathHas(const char* json, const char* path) {
    int dummy = 0;
    return JsonPathInt(json, path, &dummy);
}

// ── 布局解析 ─────────────────────────────────────────────────────────────
//
// 主题与天数/时刻无关（DEC-8 / DEC-9）：布局不再有 days[7] 数组，time / date /
// weekday 三区与渐变取样区 tint 一律上提为**顶层键**。
//
// 口径：
//   · 缺必需键 `time` 或 `date` ⇒ 整体失败（容器不可用，AC-4/UT-9）；
//   · 缺 `weekday` ⇒ 不失败，走「日期行下方同尺寸」的兜底盒（DEC-11）；
//   · 缺取样表 ⇒ 不失败，置 has_grid=false，绘制退兜底纯色（AC-6/UT-10）。
inline bool ParseLayout(const char* json, DayLayout* out) {
    if (json == nullptr || out == nullptr) {
        return false;
    }
    DayLayout lay;
    char path[64];

    // 时间行（必需）
    snprintf(path, sizeof(path), "time.x");
    if (!JsonPathInt(json, path, &lay.time.x)) return false;
    snprintf(path, sizeof(path), "time.y");
    if (!JsonPathInt(json, path, &lay.time.y)) return false;
    snprintf(path, sizeof(path), "time.w");
    if (!JsonPathInt(json, path, &lay.time.w)) return false;
    snprintf(path, sizeof(path), "time.h");
    if (!JsonPathInt(json, path, &lay.time.h)) return false;
    snprintf(path, sizeof(path), "time.size");
    if (!JsonPathInt(json, path, &lay.time.size)) return false;
    snprintf(path, sizeof(path), "time.adv");
    if (!JsonPathInt(json, path, &lay.time.adv)) return false;
    snprintf(path, sizeof(path), "time.adv_colon");
    if (!JsonPathInt(json, path, &lay.time.adv_colon)) return false;
    for (int c = 0; c < 3; ++c) {
        snprintf(path, sizeof(path), "time.color.%d", c);
        int v = 255;
        if (JsonPathInt(json, path, &v)) {
            lay.time.color[c] = static_cast<uint8_t>(v & 0xFF);
        }
    }

    // 日期行（必需；斜杠复用冒号窄步进，键名为 adv_colon）
    snprintf(path, sizeof(path), "date.x");
    if (!JsonPathInt(json, path, &lay.date.x)) return false;
    snprintf(path, sizeof(path), "date.y");
    if (!JsonPathInt(json, path, &lay.date.y)) return false;
    snprintf(path, sizeof(path), "date.w");
    if (!JsonPathInt(json, path, &lay.date.w)) return false;
    snprintf(path, sizeof(path), "date.h");
    if (!JsonPathInt(json, path, &lay.date.h)) return false;
    snprintf(path, sizeof(path), "date.size");
    if (!JsonPathInt(json, path, &lay.date.size)) return false;
    snprintf(path, sizeof(path), "date.adv");
    if (!JsonPathInt(json, path, &lay.date.adv)) return false;
    snprintf(path, sizeof(path), "date.adv_colon");
    if (!JsonPathInt(json, path, &lay.date.adv_colon)) return false;
    for (int c = 0; c < 3; ++c) {
        snprintf(path, sizeof(path), "date.color.%d", c);
        int v = 255;
        if (JsonPathInt(json, path, &v)) {
            lay.date.color[c] = static_cast<uint8_t>(v & 0xFF);
        }
    }

    // 星期行（可选）：缺失时按「日期行正下方、与日期行同参数」兜底
    snprintf(path, sizeof(path), "weekday.x");
    const bool has_weekday = JsonPathInt(json, path, &lay.weekday.x);
    if (has_weekday) {
        snprintf(path, sizeof(path), "weekday.y");
        JsonPathInt(json, path, &lay.weekday.y);
        snprintf(path, sizeof(path), "weekday.w");
        JsonPathInt(json, path, &lay.weekday.w);
        snprintf(path, sizeof(path), "weekday.h");
        JsonPathInt(json, path, &lay.weekday.h);
        snprintf(path, sizeof(path), "weekday.size");
        JsonPathInt(json, path, &lay.weekday.size);
        snprintf(path, sizeof(path), "weekday.adv");
        JsonPathInt(json, path, &lay.weekday.adv);
        snprintf(path, sizeof(path), "weekday.adv_colon");
        JsonPathInt(json, path, &lay.weekday.adv_colon);
        for (int c = 0; c < 3; ++c) {
            snprintf(path, sizeof(path), "weekday.color.%d", c);
            int v = 255;
            if (JsonPathInt(json, path, &v)) {
                lay.weekday.color[c] = static_cast<uint8_t>(v & 0xFF);
            }
        }
    } else {
        lay.weekday = lay.date;
        lay.weekday.y = lay.date.y + lay.date.h;
    }

    // 渐变取样区（顶层、三区共用；可选）
    bool tint_ok = true;
    snprintf(path, sizeof(path), "tint.x0");
    tint_ok &= JsonPathInt(json, path, &lay.time.tint.x0);
    snprintf(path, sizeof(path), "tint.y0");
    tint_ok &= JsonPathInt(json, path, &lay.time.tint.y0);
    snprintf(path, sizeof(path), "tint.x1");
    tint_ok &= JsonPathInt(json, path, &lay.time.tint.x1);
    snprintf(path, sizeof(path), "tint.y1");
    tint_ok &= JsonPathInt(json, path, &lay.time.tint.y1);
    if (tint_ok) {
        bool grid_ok = true;
        for (int r = 0; r < kTintRows && grid_ok; ++r) {
            for (int c2 = 0; c2 < kTintCols && grid_ok; ++c2) {
                for (int ch = 0; ch < 3; ++ch) {
                    snprintf(path, sizeof(path), "tint.grid.%d.%d.%d", r, c2, ch);
                    int v = 0;
                    if (!JsonPathInt(json, path, &v)) {
                        grid_ok = false;
                        break;
                    }
                    lay.time.tint.grid[r][c2][ch] = static_cast<uint8_t>(v & 0xFF);
                }
            }
        }
        lay.time.tint.has_grid = grid_ok;
    } else {
        lay.time.tint.has_grid = false;
    }
    lay.date.tint = lay.time.tint;
    lay.weekday.tint = lay.time.tint;

    *out = lay;
    return true;
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_LAYOUT_H_
