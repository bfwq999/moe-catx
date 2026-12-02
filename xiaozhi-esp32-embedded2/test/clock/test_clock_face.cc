// 整帧合成与动态层单元测试（20261027_rebuild-clock-theme，T-5：UT-19~UT-25）
//
// 夹具：32×32 小画布 + 纯色底图 + 单个 8×8 发光遮罩 + 单个补丁；文本经确定性桩注入。

#include <string.h>
#include <vector>

#include "clock_face.h"
#include "unity.h"

using app::clock::ComposeFrame;
using app::clock::CopyBackground;
using app::clock::DayAnim;
using app::clock::DrawGlow;
using app::clock::DrawSteam;
using app::clock::EyeAlpha;
using app::clock::Glow;
using app::clock::kRoundBackdrop565;
using app::clock::Patch;
using app::clock::Rect;
using app::clock::Rgb565;

namespace {

constexpr int kW = 32;
constexpr int kH = 32;

struct Ctx {
    uint16_t* fb = nullptr;
};

// 文本桩：在固定位置画一个已知色块（确定性）。写入点取**圆内**像素 (16,8)——AC-19 圆形
// 有效区在合成末尾会把圆外像素统一写底色，圆外写入点不再可作断言依据。
void DrawTextStub(void* ctx, uint16_t* fb, int w, int h) {
    (void)ctx;
    (void)h;
    fb[8 * w + 16] = Rgb565(255, 0, 0);
}

Glow MakeGlow(const uint8_t* eh, float lo = 0.2f, float hi = 0.9f) {
    Glow g;
    g.x = 4;
    g.y = 4;
    g.w = 8;
    g.h = 8;
    g.r = 255;
    g.g = 255;
    g.b = 255;
    g.period = 2.0f;
    g.phase = 0.0f;
    g.lo = lo;
    g.hi = hi;
    g.eh = eh;
    return g;
}

Patch MakePatch(const uint16_t* rgb, const uint8_t* a, int x, int y, int w, int h) {
    Patch p;
    p.x = x;
    p.y = y;
    p.w = w;
    p.h = h;
    p.rgb = rgb;
    p.alpha = a;
    return p;
}

}  // namespace

// UT-19：背景被完整拷入（圆内）；圆外被圆形有效区遮罩为底色；发光区（圆内部分）亮于底图
// （合成顺序：背景 → 动态 → 文本 → 圆外遮罩，AC-19 / embedded2-api.md §0.2）
void ut19_frame_order(void) {
    std::vector<uint16_t> bg(kW * kH, 0x0000);
    std::vector<uint16_t> fb(kW * kH, 0xFFFF);
    std::vector<uint8_t> eh(64, 0xFF);
    Glow g = MakeGlow(eh.data());
    DayAnim anim;
    anim.glows = &g;
    anim.glow_count = 1;

    const Rect dirty = ComposeFrame(fb.data(), bg.data(), kW, kH, anim, 0.0f, Rect(), nullptr,
                                    nullptr);
    TEST_ASSERT_EQUAL_INT(0x0000, fb[16 + 16 * kW]);     // 圆内：背景已被拷入（中心无动态层）
    TEST_ASSERT_EQUAL_INT(kRoundBackdrop565, fb[kW * kH - 1]);  // 圆外：遮罩为底色（AC-19）
    TEST_ASSERT_TRUE(fb[11 + 11 * kW] > 0x0000);         // 发光区（圆内部分）被提亮
    TEST_ASSERT_FALSE(dirty.empty());
}

// UT-20：无动态层 ⇒ 连续两帧完全一致（不臆造动态）
void ut20_static(void) {
    std::vector<uint16_t> bg(kW * kH, 0x1234);
    std::vector<uint16_t> f1(kW * kH, 0);
    std::vector<uint16_t> f2(kW * kH, 0);
    DayAnim anim;   // 全空
    ComposeFrame(f1.data(), bg.data(), kW, kH, anim, 0.0f, Rect(), nullptr, nullptr);
    ComposeFrame(f2.data(), bg.data(), kW, kH, anim, 1.5f, Rect(), nullptr, nullptr);
    TEST_ASSERT_EQUAL_MEMORY(f1.data(), f2.data(), sizeof(uint16_t) * kW * kH);
}

// UT-21：发光相位推进 ⇒ 两帧强度不同（不冻结、不复位）
void ut21_phase_advance(void) {
    std::vector<uint16_t> bg(kW * kH, 0x0000);
    std::vector<uint16_t> f1(kW * kH, 0);
    std::vector<uint16_t> f2(kW * kH, 0);
    std::vector<uint8_t> eh(64, 0xFF);
    Glow g = MakeGlow(eh.data());
    DayAnim anim;
    anim.glows = &g;
    anim.glow_count = 1;
    // 取四分之一周期（相位差 90°）：呼吸强度必然不同（采样点取发光区圆内像素 (11,11)）
    ComposeFrame(f1.data(), bg.data(), kW, kH, anim, 0.0f, Rect(), nullptr, nullptr);
    ComposeFrame(f2.data(), bg.data(), kW, kH, anim, 0.5f, Rect(), nullptr, nullptr);
    TEST_ASSERT_TRUE(f1[11 + 11 * kW] != f2[11 + 11 * kW]);
}

// UT-22：文本刷新前后，动态区仍在推进；脏区覆盖动态区
void ut22_dirty_rect(void) {
    std::vector<uint16_t> bg(kW * kH, 0x0000);
    std::vector<uint16_t> fb(kW * kH, 0);
    std::vector<uint8_t> eh(64, 0xFF);
    Glow g = MakeGlow(eh.data());
    DayAnim anim;
    anim.glows = &g;
    anim.glow_count = 1;

    Rect text_rect;
    text_rect.x = 0;
    text_rect.y = 0;
    text_rect.w = 4;
    text_rect.h = 4;
    const Rect dirty = ComposeFrame(fb.data(), bg.data(), kW, kH, anim, 0.0f, text_rect, nullptr,
                                    DrawTextStub);
    TEST_ASSERT_TRUE(dirty.x <= 4 && dirty.y <= 4);
    TEST_ASSERT_TRUE(dirty.x + dirty.w >= 12);   // 覆盖到发光区右边界
    TEST_ASSERT_EQUAL_INT(Rgb565(255, 0, 0), fb[8 * kW + 16]);   // 文本在最上层（圆内采样点）
}

// UT-23：关掉发光层结果不同 ⇒ 证明亮度确实由该层产生（非底图烘焙）
void ut23_glow_contributes(void) {
    std::vector<uint16_t> bg(kW * kH, 0x0000);
    std::vector<uint16_t> f_on(kW * kH, 0);
    std::vector<uint16_t> f_off(kW * kH, 0);
    std::vector<uint8_t> eh(64, 0xFF);
    Glow g = MakeGlow(eh.data(), 0.9f, 0.9f);
    DayAnim on;
    on.glows = &g;
    on.glow_count = 1;
    DayAnim off;
    ComposeFrame(f_on.data(), bg.data(), kW, kH, on, 0.0f, Rect(), nullptr, nullptr);
    ComposeFrame(f_off.data(), bg.data(), kW, kH, off, 0.0f, Rect(), nullptr, nullptr);
    TEST_ASSERT_TRUE(f_on[11 + 11 * kW] != f_off[11 + 11 * kW]);
    TEST_ASSERT_EQUAL_INT(0x0000, f_off[11 + 11 * kW]);
}

// UT-24：眨眼强度曲线：窗口内先升，窗口外归零
void ut24_blink_curve(void) {
    DayAnim anim;
    anim.has_eyes = true;
    anim.eye_open = false;      // 常态闭合、周期窗口内睁开
    anim.eye_period = 3.9f;
    const uint8_t a1 = EyeAlpha(anim, 0.819f);   // ph≈0.02
    const uint8_t a2 = EyeAlpha(anim, 0.975f);   // ph≈0.06
    const uint8_t a3 = EyeAlpha(anim, 1.112f);   // ph≈0.095（窗口外）
    TEST_ASSERT_TRUE(a2 > a1);
    TEST_ASSERT_EQUAL_INT(0, a3);
}

// UT-25：热气纹理随时间移动（两个时刻不同）
void ut25_steam_move(void) {
    std::vector<uint16_t> bg(kW * kH, 0x0000);
    std::vector<uint16_t> f1(kW * kH, 0);
    std::vector<uint16_t> f2(kW * kH, 0);
    std::vector<uint16_t> rgb(16, Rgb565(200, 200, 200));
    std::vector<uint8_t> al(16, 255);
    Patch p = MakePatch(rgb.data(), al.data(), 8, 20, 4, 4);
    DrawSteam(f1.data(), kW, kH, p, 0.0f);
    DrawSteam(f2.data(), kW, kH, p, 0.9f);
    int diff = 0;
    for (int i = 0; i < kW * kH; ++i) {
        if (f1[i] != f2[i]) {
            ++diff;
        }
    }
    TEST_ASSERT_TRUE(diff > 0);
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut19_frame_order);
    RUN_TEST(ut20_static);
    RUN_TEST(ut21_phase_advance);
    RUN_TEST(ut22_dirty_rect);
    RUN_TEST(ut23_glow_contributes);
    RUN_TEST(ut24_blink_curve);
    RUN_TEST(ut25_steam_move);
    return UNITY_END();
}
