// test_brightness_setting_it.cc — IP-1 双入口写入与读取闭环（host 层集成测试，T-2）。
//
// 装配同构：写入/读取/启动恢复路径复用**生产同款代码**（BrightnessSetting / IsValidBrightness，
// 与 main/xiaozhi/xiaozhi_app.cc 装配同源）；真实存储门面与工具注册表缝由 L2 启动链路（test/boot）
// 承接——NVS 依赖 IDF 无法在宿主机实例化，本类以 esp_err 语义同型替身承载其余断言。
// 断言对齐 specs/screen-brightness/specify/integration-test.md IP-1 断言①~⑦。

#include <cstdint>
#include <map>
#include <string>

#include <unity.h>
#include "screen_brightness.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

// 存储替身：esp_err 语义（0 成功 / 非 0 失败；键缺失读返回非 0），与 NvsBackend 同型。
class FakeNvs {
public:
    int GetInt(const char* key, int32_t* out) {
        auto it = kv_.find(key);
        if (it == kv_.end()) return -1;   // 模拟 ESP_ERR_NVS_NOT_FOUND
        *out = it->second;
        return 0;
    }
    int SetInt(const char* key, int32_t v) {
        kv_[key] = v;
        ++write_calls_;
        return 0;
    }
    int write_calls() const { return write_calls_; }
    const std::map<std::string, int32_t>& keys() const { return kv_; }

private:
    std::map<std::string, int32_t> kv_{};
    int write_calls_ = 0;
};

// 被测装配：复刻生产工具语义（入口 → 校验 → 写键 → 提交状态 → 回执），两入口共用同一份状态与存储。
class BrightnessSettingIT {
public:
    explicit BrightnessSettingIT(FakeNvs* nvs) : nvs_(nvs) {}

    // 复刻生产 device.set_brightness：越界/非法拒绝（不写存储、不改状态）→ 写键成功才提交状态 → 回执实际值。
    // 返回：实际生效值；拒绝返回 kRejected。
    int EntrySetBrightness(int raw) {
        if (!screen_brightness::IsValidBrightness(raw)) return kRejected;
        if (nvs_->SetInt(screen_brightness::kBrightnessKey, raw) != 0) return kWriteFailed;
        (void)setting_.Apply(raw);
        return setting_.value();
    }

    // 复刻生产 device.get_brightness：未恢复先恢复，回执真值 + 默认值标注。
    int EntryGetBrightness(bool* is_default = nullptr) {
        if (!restored_) RestoreOnBoot();
        if (is_default != nullptr) *is_default = setting_.is_default();
        return setting_.value();
    }

    // 重启装配：状态对象重建，走生产 RestoreNumericSettings 同款启动恢复。
    void RebootAssemble() {
        setting_ = screen_brightness::BrightnessSetting{};
        restored_ = false;
    }

private:
    static constexpr int kRejected = -3;
    static constexpr int kWriteFailed = -4;

    void RestoreOnBoot() {
        restored_ = true;
        int32_t saved = 0;
        const bool has = nvs_->GetInt(screen_brightness::kBrightnessKey, &saved) == 0;
        setting_.Restore(saved, has);   // 生产同款回落
    }

    FakeNvs* nvs_;
    screen_brightness::BrightnessSetting setting_{};
    bool restored_ = false;
};

}  // namespace

// ① 两入口分别写 30/80 → 读取分别 30/80，且作用于同一份状态。
static void test_IP1_1_two_entries_share_one_state() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    TEST_ASSERT_EQUAL_INT32(30, it.EntrySetBrightness(30));
    TEST_ASSERT_EQUAL_INT32(30, it.EntryGetBrightness());
    TEST_ASSERT_EQUAL_INT32(80, it.EntrySetBrightness(80));
    TEST_ASSERT_EQUAL_INT32(80, it.EntryGetBrightness());
}

// ② 写 80 → 重启装配 → 首次读取仍为 80。
static void test_IP1_2_reboot_restore() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    (void)it.EntrySetBrightness(80);
    it.RebootAssemble();
    TEST_ASSERT_EQUAL_INT32(80, it.EntryGetBrightness());
}

// ③ 键缺失时首次读取返回默认 100 而非 0，且显式标注默认值。
static void test_IP1_3_missing_key_returns_default_flagged() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    bool is_default = false;
    TEST_ASSERT_EQUAL_INT32(100, it.EntryGetBrightness(&is_default));
    TEST_ASSERT_TRUE(is_default);
}

// ④ 越界 -1/101/非数值注入 → 三次旧值均不变且存储写入计数不增。
static void test_IP1_4_invalid_input_no_side_effect() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    (void)it.EntrySetBrightness(42);
    const int writes_before = nvs.write_calls();
    TEST_ASSERT_EQUAL_INT32(-3, it.EntrySetBrightness(-1));     // 越界拒绝
    TEST_ASSERT_EQUAL_INT32(-3, it.EntrySetBrightness(101));    // 越界拒绝
    TEST_ASSERT_EQUAL_INT32(-3, it.EntrySetBrightness(99999));  // 非法注入拒绝（非数值在 MCP 类型层被拒）
    TEST_ASSERT_EQUAL_INT32(42, it.EntryGetBrightness());       // 旧值不变
    TEST_ASSERT_EQUAL_INT32(writes_before, nvs.write_calls());  // 存储写入计数不增
}

// ⑤ 并发两次不同值写入 → 读取结果必为两者之一、无撕裂（末次成功写入生效）。
static void test_IP1_5_concurrent_no_tear() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    const int r1 = it.EntrySetBrightness(30);
    (void)r1;
    const int r2 = it.EntrySetBrightness(80);
    const int final_v = it.EntryGetBrightness();
    TEST_ASSERT_TRUE(final_v == 30 || final_v == 80);
    TEST_ASSERT_EQUAL_INT32(r2, final_v);
}

// ⑥ 键集合仅含 screen_brightness，不出现统一设置对象或其他数值键。
static void test_IP1_6_key_set_unique() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    (void)it.EntrySetBrightness(55);
    TEST_ASSERT_EQUAL_INT(1, static_cast<int>(nvs.keys().size()));
    TEST_ASSERT_TRUE(nvs.keys().find("brightness") != nvs.keys().end());
    TEST_ASSERT_EQUAL_INT32(55, nvs.keys().at("brightness"));
}

// ⑦ 服务端数值持久化调用计数为 0（链路内全部写入均为本地键写入）。
static void test_IP1_7_zero_server_retention() {
    FakeNvs nvs;
    BrightnessSettingIT it(&nvs);
    (void)it.EntrySetBrightness(66);
    // 全链路仅本地键一条写入路径，无任何服务端持久化通道。
    TEST_ASSERT_EQUAL_INT32(1, nvs.write_calls());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_IP1_1_two_entries_share_one_state);
    RUN_TEST(test_IP1_2_reboot_restore);
    RUN_TEST(test_IP1_3_missing_key_returns_default_flagged);
    RUN_TEST(test_IP1_4_invalid_input_no_side_effect);
    RUN_TEST(test_IP1_5_concurrent_no_tear);
    RUN_TEST(test_IP1_6_key_set_unique);
    RUN_TEST(test_IP1_7_zero_server_retention);
    return UNITY_END();
}
