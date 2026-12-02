// test_ambient_light_light_it.cc — IP-2 用户写入 / 表情色 / 状态切换 / 启动恢复 → 亮灯触发仲裁 →
// WS2812 颜色下发（host 层集成测试，20261106_split-device-settings 批 B3，T13；
// 20261122_user-brightness-two-dimensions 改写：亮灭与亮度两维度——氛围灯写入只更新亮度幅值、
// 不参与亮灭；会话中表情活跃时按新亮度重发缩放表情色，灯未点亮时零下发（not-lit））。
//
// 装配同构（integration-test.md IP-2 声明）：至少一条缝真实执行**仲裁单点与驱动封装接口**——
// 本装配复用生产同款 AmbientLightController（仲裁）+ FakeNvs（存储整组写）+ 下发桩记录完整
// 调用序列；状态切换事件经装配入口注入（复刻 XiaozhiApp::OnMainStateChanged 的接线语义）。
// `led_strip` 硬件本体仅真机存在——真机灯效目视为条件项，不参与机器断言（本期不做表）。
// 断言对齐 IP-2 断言①~⑥；不以日志出现当通过证据。

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <unity.h>
#include "ambient_light.h"
#include "ambient_light_light.h"
#include "app_states.h"   // app::kAiChatting / kClock / kIdle
#include "main_state.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

using ambient_light::AmbientLightController;
using ambient_light::LightOutcome;
using ambient_light::Rgb;

// 存储替身（与 IP-1 同型，esp_err 语义；0 成功 / 非 0 键缺失）。
class FakeNvs {
public:
    template <typename T>
    int GetInt(const char* key, T* out) {
        auto it = kv_.find(key);
        if (it == kv_.end()) return -1;
        *out = it->second;
        return 0;
    }
    template <typename T>
    int SetInt(const char* key, T v) {
        kv_[key] = v;
        ++writes_;
        return 0;
    }
    int write_calls() const { return writes_; }

private:
    std::map<std::string, int32_t> kv_{};
    int writes_ = 0;
};

// 下发桩：记录完整调用序列 + 可注入失败（断言④）与无灯板（断言③，构造时传 nullptr 等价）。
class RecordingSink : public ambient_light::AmbientLightSink {
public:
    LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) override {
        calls.emplace_back(r, g, b);
        return succeed_ ? LightOutcome::kApplied : LightOutcome::kFailed;
    }
    struct Call {
        int32_t r, g, b;
        Call(int32_t rr, int32_t gg, int32_t bb) : r(rr), g(gg), b(bb) {}   // C++17 兼容
        bool operator==(const Call& o) const { return r == o.r && g == o.g && b == o.b; }
    };
    std::vector<Call> calls;
    bool succeed_ = true;
};

// 被测装配：复刻生产 XiaozhiApp 接线语义（批 B3 + 20261122 两维度改写）——
//   写入工具：校验 → WriteRgbGroup 整组写 → Apply → 仲裁处理（亮度维度）→ 回执（值 + light 标注）；
//   表情呈现：OnEmotionPresented → 仲裁 PushEmotion（复刻 XiaozhiApp 接线语义）；
//   状态切换：OnMainStateChanged → 仲裁 OnStateChanged；
//   启动恢复：整组读键 → OnRestored(恢复值)。
class AmbientLightLightIT {
public:
    explicit AmbientLightLightIT(FakeNvs* nvs, ambient_light::AmbientLightSink* sink)
        : nvs_(nvs), ctrl_(sink) {}

    // 复刻生产 device.set_ambient_light（批 B3 全量语义）。
    std::string EntrySetAmbientLight(int r, int g, int b) {
        if (!ambient_light::IsValidComponent(r) || !ambient_light::IsValidComponent(g) ||
            !ambient_light::IsValidComponent(b)) {
            return "rejected";
        }
        if (!ambient_light::WriteRgbGroup(*nvs_, Rgb{r, g, b})) {
            return "write_failed";
        }
        (void)setting_.Apply(r, g, b);
        const Rgb v = setting_.value();
        const LightOutcome light = ctrl_.OnAmbientWritten(v);
        return std::to_string(v.r) + "," + std::to_string(v.g) + "," + std::to_string(v.b) +
               " (light=" + ambient_light::ToString(light) + ")";
    }

    // 复刻 XiaozhiApp 表情呈现接线（F-17 / emoji-ambient-link）。
    void EntryPushEmotion(const Rgb& v) { ctrl_.PushEmotion(v); }

    // 复刻 XiaozhiApp::OnMainStateChanged（亮灭维度输入）。
    void EntryOnStateChanged(framework::MainState to) { ctrl_.OnStateChanged(to); }

    // 复刻启动恢复链（C-2）：整组读键 → 恢复数值与亮度幅值（不亮灯）。
    void EntryBootRestore() {
        int32_t stored[3] = {0, 0, 0};
        bool has[3] = {false, false, false};
        const char* keys[3] = {ambient_light::kAmbientLightRKey, ambient_light::kAmbientLightGKey,
                               ambient_light::kAmbientLightBKey};
        for (int i = 0; i < 3; ++i) has[i] = nvs_->GetInt(keys[i], &stored[i]) == 0;
        setting_.Restore(stored, has);
        ctrl_.OnRestored(setting_.value());
    }

    Rgb value() const { return setting_.value(); }
    int key_writes() const { return nvs_->write_calls(); }

private:
    FakeNvs* nvs_;
    ambient_light::AmbientLightSetting setting_{};
    AmbientLightController ctrl_;
};

}  // namespace

// ① 亮度维度（灯未点亮）：非会话态写入 (10,20,30) ⇒ 数值落盘（三键）、零下发调用、
// 回执标注 not-lit（亮灭由 chat 决定，氛围灯写入不触发点灯）。
static void test_IT2_1_idle_write_updates_brightness_only() {
    FakeNvs nvs;
    RecordingSink sink;
    AmbientLightLightIT it(&nvs, &sink);
    it.EntryOnStateChanged(app::kIdle);
    const int writes_before = nvs.write_calls();
    TEST_ASSERT_EQUAL_STRING("10,20,30 (light=not-lit)", it.EntrySetAmbientLight(10, 20, 30).c_str());
    TEST_ASSERT_EQUAL_INT(writes_before + 3, nvs.write_calls());   // 数值落盘成功（三键）
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());              // 灯未点亮：零下发
    TEST_ASSERT_TRUE((it.value() == Rgb{10, 20, 30}));
}

// ② 亮度维度（会话中改亮度）：会话态表情亮灯后写入亮度 ⇒ 数值落盘成功、按新亮度**重发当前
// 表情色**（只改亮度不改颜色）、回执 applied；状态切回空闲 ⇒ **灭 (0,0,0) 恰一次**（口径不变）。
static void test_IT2_2_session_write_rescales_current_emotion() {
    FakeNvs nvs;
    RecordingSink sink;
    AmbientLightLightIT it(&nvs, &sink);
    it.EntryOnStateChanged(app::kAiChatting);   // 会话态
    it.EntryPushEmotion(Rgb{255, 205, 70});     // 表情亮灯（用户未设亮度：满幅原色）
    TEST_ASSERT_EQUAL_INT(1, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[0] == RecordingSink::Call{255, 205, 70}));
    const int writes_before = nvs.write_calls();
    TEST_ASSERT_EQUAL_STRING("40,50,60 (light=applied)",
                             it.EntrySetAmbientLight(40, 50, 60).c_str());
    TEST_ASSERT_EQUAL_INT(writes_before + 3, nvs.write_calls());  // 数值落盘成功（三键）
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());
    // (255,205,70) 峰值 255 → 60：(60, 48, 16)——颜色比例不变，仅亮度变化
    TEST_ASSERT_TRUE((sink.calls[1] == RecordingSink::Call{60, 48, 16}));
    TEST_ASSERT_TRUE((it.value() == Rgb{40, 50, 60}));
    it.EntryOnStateChanged(app::kClock);                          // 切出 ⇒ 灭 (0,0,0) 恰一次
    TEST_ASSERT_EQUAL_INT(3, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[2] == RecordingSink::Call{0, 0, 0}));
}

// ③ 无灯板（QEMU 桩：sink 恒 no-lamp）写入 ⇒ 数值照常读写、不阻断、标注未生效；
// 启动恢复链**零下发调用**（恢复不亮灯），切出灭灯路径同样降级。
static void test_IT2_3_no_lamp_degrades_without_blocking() {
    FakeNvs nvs;
    // 生产 QEMU 装配等价：LampSink 取不到 lamp ⇒ kNoLamp（≠驱动失败，DEC-6 标注区分）。
    class NoLampSink : public ambient_light::AmbientLightSink {
    public:
        LightOutcome SetRgb(int32_t, int32_t, int32_t) override {
            ++calls;
            return LightOutcome::kNoLamp;
        }
        int calls = 0;
    } sink;
    AmbientLightLightIT it(&nvs, &sink);
    it.EntryOnStateChanged(app::kIdle);
    TEST_ASSERT_EQUAL_STRING("1,2,3 (light=not-lit)", it.EntrySetAmbientLight(1, 2, 3).c_str());
    TEST_ASSERT_TRUE((it.value() == Rgb{1, 2, 3}));   // 数值照常读写
    TEST_ASSERT_EQUAL_INT(0, sink.calls);             // 灯未点亮：零下发
    it.EntryBootRestore();                            // 启动恢复链：零新增下发（不亮灯）
    TEST_ASSERT_EQUAL_INT(0, sink.calls);
    it.EntryOnStateChanged(app::kAiChatting);         // 进入会话态：表情未活跃，零下发
    TEST_ASSERT_EQUAL_INT(0, sink.calls);
    it.EntryOnStateChanged(app::kClock);              // 切出会话态：灭灯路径同样降级（不阻断）
    TEST_ASSERT_EQUAL_INT(1, sink.calls);
}

// ④ 驱动封装返回失败 ⇒ 数值不受影响、可观察一次失败；不重试（切出灭灯后无第二次同因调用）。
static void test_IT2_4_driver_failure_observable_once() {
    FakeNvs nvs;
    RecordingSink sink;
    sink.succeed_ = false;
    AmbientLightLightIT it(&nvs, &sink);
    it.EntryOnStateChanged(app::kAiChatting);
    it.EntryPushEmotion(Rgb{255, 205, 70});   // 表情亮灯一次（失败可观察）
    TEST_ASSERT_EQUAL_STRING("7,8,9 (light=failed)", it.EntrySetAmbientLight(7, 8, 9).c_str());
    TEST_ASSERT_TRUE((it.value() == Rgb{7, 8, 9}));   // 数值不受影响
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size()); // 表情一次 + 亮度重发一次（各观察一次失败）
    it.EntryOnStateChanged(app::kClock);              // 切出灭灯（灭灯指令本身下发）
    TEST_ASSERT_EQUAL_INT(3, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[2] == RecordingSink::Call{0, 0, 0}));
}

// ⑤ 写入与状态切换交错 ⇒ 灯的每次颜色变化必为仲裁单点的单次决策结果，无交错写帧
// （下发桩序列恰为「表情亮灯 + 亮度重发缩放色 + 切出灭灯 (0,0,0)」，逐项对应、无重复）。
static void test_IT2_5_interleaved_write_and_state_single_decision() {
    FakeNvs nvs;
    RecordingSink sink;
    AmbientLightLightIT it(&nvs, &sink);
    it.EntryOnStateChanged(app::kIdle);
    (void)it.EntrySetAmbientLight(1, 1, 1);   // 亮度写入（灯灭）：零下发
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    it.EntryOnStateChanged(app::kAiChatting); // 进入会话态（表情未活跃：零下发）
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    (void)it.EntrySetAmbientLight(2, 2, 2);   // 亮度写入（会话中无表情）：零下发
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    it.EntryPushEmotion(Rgb{255, 205, 70});   // 表情亮灯 ⇒ 按用户亮度 2 缩放：(2, 2, 1)
    TEST_ASSERT_EQUAL_INT(1, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[0] == RecordingSink::Call{2, 2, 1}));
    (void)it.EntrySetAmbientLight(100, 100, 100);  // 调亮度 ⇒ 重发当前表情色：(100, 80, 27)
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[1] == RecordingSink::Call{100, 80, 27}));
    it.EntryOnStateChanged(app::kIdle);       // 切出灭灯 (0,0,0) 恰一次
    TEST_ASSERT_EQUAL_INT(3, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[2] == RecordingSink::Call{0, 0, 0}));
}

// ⑥ 启动恢复不亮灯：真实装配链（整组读键 → Restore → OnRestored）后无任何 SetRgb 调用；
// 数值已恢复可供后续读取，亮度幅值同步恢复。
static void test_IT2_6_boot_restore_no_push() {
    FakeNvs nvs;
    RecordingSink sink;
    AmbientLightLightIT it(&nvs, &sink);
    (void)it.EntrySetAmbientLight(11, 22, 33);  // 预置持久化值（非会话态：零下发）
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    it.EntryBootRestore();                      // 启动恢复链：只恢复数值与亮度幅值，零下发
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    TEST_ASSERT_TRUE((it.value() == Rgb{11, 22, 33}));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_IT2_1_idle_write_updates_brightness_only);
    RUN_TEST(test_IT2_2_session_write_rescales_current_emotion);
    RUN_TEST(test_IT2_3_no_lamp_degrades_without_blocking);
    RUN_TEST(test_IT2_4_driver_failure_observable_once);
    RUN_TEST(test_IT2_5_interleaved_write_and_state_single_decision);
    RUN_TEST(test_IT2_6_boot_restore_no_push);
    return UNITY_END();
}
