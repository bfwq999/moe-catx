#pragma once
/* emotion_rgb_map.h — 12 预设主题表情名 → RGB 灯色映射（F-17 / DEC-2 定稿）。
 *
 * 设备侧单一事实源：服务端不持有灯色映射（跨仓零漂移）。本表是「脸与声同源」
 * （F-14）的自然延伸——脸显情绪、灯显同色情绪。纯逻辑零 ESP/FreeRTOS 依赖，
 * host 单元测试直接 include 覆盖（test/ambient_light/test_emoji_ambient_link.cc）。
 *
 * 键为 12 预设主题表情名（主题 manifest parameters.emotion_names 口径）：下行链
 * PushServerEmotion 直传当前主题形象名（AC-110，无跨语义映射），命中才亮灯。
 */
#include <cctype>
#include <cstddef>

#include "ambient_light.h"  // ambient_light::Rgb

namespace ambient_light {

struct EmotionRgbEntry {
    const char* name;
    Rgb rgb;
};

// DEC-2 定稿表（RGB 0–255；取值已冻结，仅设备侧维护）。
static const EmotionRgbEntry kEmotionRgbMap[] = {
    {"HAPPY",       {255, 205, 70}},    // 暖黄
    {"WINK",        {255, 150, 60}},    // 橙
    {"HEART_EYES",  {255, 90, 130}},    // 粉红
    {"STAR_EYES",   {120, 150, 255}},   // 蓝紫
    {"SHY",         {255, 140, 170}},   // 桃粉
    {"WRONGED",     {70, 120, 255}},    // 蓝
    {"CUTE_ANGRY",  {255, 60, 50}},     // 红
    {"DAZE",        {160, 150, 210}},   // 紫灰
    {"DROWSY",      {190, 165, 100}},   // 暗黄
    {"SLEEP",       {50, 80, 170}},      // 暗蓝
    {"LISTENING",   {50, 200, 180}},    // 青绿（会话态基调）
    {"LOW_BATTERY", {255, 90, 40}},      // 橙红
};
static const size_t kEmotionRgbMapLen =
    sizeof(kEmotionRgbMap) / sizeof(kEmotionRgbMap[0]);

// ASCII 大小写不敏感比较（主题名均为 ASCII；避免 strcasecmp 平台差异）。
static inline bool emotion_rgb_name_eq(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) return false;
    while (*a != '\0' && *b != '\0') {
        const unsigned char ca = static_cast<unsigned char>(*a++);
        const unsigned char cb = static_cast<unsigned char>(*b++);
        if (static_cast<char>(tolower(ca)) != static_cast<char>(tolower(cb))) return false;
    }
    return *a == '\0' && *b == '\0';
}

// 12 预设表情名 → RGB；未知名/空串返回 false（不兜底，调用方忽略）。
static inline bool EmotionRgbByName(const char* name, Rgb* out) {
    if (name == nullptr || name[0] == '\0' || out == nullptr) return false;
    for (size_t i = 0; i < kEmotionRgbMapLen; ++i) {
        if (emotion_rgb_name_eq(name, kEmotionRgbMap[i].name)) {
            *out = kEmotionRgbMap[i].rgb;
            return true;
        }
    }
    return false;
}

}  // namespace ambient_light
