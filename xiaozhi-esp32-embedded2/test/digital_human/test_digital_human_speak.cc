// test_digital_human_speak.cc — human speak 自播放说话口型端到端（纯逻辑，host 可跑）。
//
// 背景（20261030 真机/REPL 现象「human speak 嘴型没动」）：human speak 走 rig 命令
// talk:start 激活 voice（audio 型）行为，但命令路径不接真实音频流、从不喂 RMS，
// 于是 MouthShape 恒为中性（闭嘴）。修复：渲染 Loop 每帧经 TickSpeakAnimation 注入一段
// 合成 RMS 包络（dh_speak_synth_rms）驱动 voice 行为，使嘴随合成节奏开合（非音量同步）。
//
// 本测试直接 link 真实驱动逻辑（dh_speak_synth_rms + rig 的 voice 行为求值），closure 该盲区：
//   ① dh_speak_synth_rms 包络正确（范围 / 峰谷 / 周期性）；
//   ② talk:start + 合成 RMS 注入 → MouthShape 随包络明显开合；talk:stop → 回归中性。
// 覆盖 AC-80（spec.md「REPL human speak 命令驱动说话口型（非音量同步）」）。

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rig/rig_pack.h"
#include "rig/rig_rule.h"
#include "dh_mouth_driver.h"   // dh_speak_synth_rms（与 digital_human.cc TickSpeakAnimation 同源）

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

namespace {

RigTheme* load(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        free(buf); fclose(f); return nullptr;
    }
    fclose(f);
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, static_cast<size_t>(n), &t, err, sizeof(err)) != RIG_OK) {
        printf("  主题加载失败：%s\n", err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

const double kPeriodMs = 350.0;
const double kRmsMin = 0.04;
const double kRmsMax = 0.40;

// [AC-80] ① 单元：合成包络正确性（范围 + 峰谷 + 周期性）。
void speak_synth_envelope_is_sinusoid(void) {
    for (int i = 0; i < 1000; ++i) {
        const double r = dh_speak_synth_rms(i * 7.3);
        TEST_ASSERT_TRUE(r >= kRmsMin - 1e-9);
        TEST_ASSERT_TRUE(r <= kRmsMax + 1e-9);
    }
    // s = 0.5 + 0.5*sin(2πt/P)：峰值在 t=P/4（sin=1，张嘴），谷值在 t=3P/4（sin=-1，闭嘴）。
    TEST_ASSERT_FLOAT_WITHIN(1e-6, kRmsMax, dh_speak_synth_rms(kPeriodMs / 4.0));
    TEST_ASSERT_FLOAT_WITHIN(1e-6, kRmsMin, dh_speak_synth_rms(kPeriodMs * 3.0 / 4.0));
    // 周期性：相隔一个整周期取值相同。
    TEST_ASSERT_FLOAT_WITHIN(1e-6, dh_speak_synth_rms(0.0), dh_speak_synth_rms(kPeriodMs));
    TEST_ASSERT_FLOAT_WITHIN(1e-6, dh_speak_synth_rms(123.0), dh_speak_synth_rms(123.0 + kPeriodMs));
}

// [AC-80] ② 集成：human speak（talk:start）+ 合成 RMS 注入 → 嘴型起伏；talk:stop → 回归中性。
void speak_command_drives_mouth_open_close(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);

    // human speak 等价于 rig 命令 talk:start（与 digital_human.cc PlayByName 同源）。
    // 注：talk 是命令名，真正被激活的驱动器行为 id 是 voice（talk:start → voice start）。
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:start"));
    TEST_ASSERT_TRUE(rig_rule_is_active(r, "voice"));

    const double dt = 40.0;   // 渲染帧步进（ms）
    const int N = 200;        // ≈8s，覆盖多个说话周期
    double mouth_min = 1e9, mouth_max = -1e9;
    double t_ms = 0.0;
    for (int i = 0; i < N; ++i) {
        rig_rule_feed_audio(r, dh_speak_synth_rms(t_ms), dt);
        rig_rule_update(r, dt);
        const double mouth = rig_rule_get(r, "MouthShape");
        if (mouth < mouth_min) mouth_min = mouth;
        if (mouth > mouth_max) mouth_max = mouth;
        t_ms += dt;
    }
    // 修复前（不喂 RMS）MouthShape 恒为中性 → max-min≈0 断言失败；修复后随包络明显开合。
    TEST_ASSERT_TRUE(mouth_max - mouth_min > 0.05);

    // 停止说话 → voice 行为停用 + 音频包络释放 → 回归中性（闭嘴）。
    rig_rule_command(r, "talk:stop");
    TEST_ASSERT_FALSE(rig_rule_is_active(r, "voice"));
    for (int i = 0; i < 80; ++i) {
        rig_rule_feed_audio(r, 0.0, dt);
        rig_rule_update(r, dt);
    }
    const double mouth_after = rig_rule_get(r, "MouthShape");
    TEST_ASSERT_TRUE(mouth_after < (mouth_min + mouth_max) / 2.0);

    rig_rule_free(r);
    rig_theme_free(t);
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(speak_synth_envelope_is_sinusoid);
    RUN_TEST(speak_command_drives_mouth_open_close);
    return UNITY_END();
}
