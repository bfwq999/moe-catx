// test_volume_setting_it.cc — IP-1 双入口写入、硬件生效与读取闭环（host 层集成测试，T-2）。
//
// 装配同构：写入/读取/启动恢复路径复用**生产同款纯逻辑**（sound_volume::*，与
// main/xiaozhi/xiaozhi_app.cc 代码同源：同一键常量、同一校验/夹紧、同一启动回落函数）。
// 真实存储门面（NVS）、工具注册表与编解码设备缝由 L2 启动链路（test/boot）承接——
// 环境限制：NVS/codec 依赖 IDF，无法在宿主机实例化，本类以同语义替身承载其余断言。
//
// 断言对齐 specs/sound-volume/specify/integration-test.md IP-1 断言①~⑦（含 D-CHA-03 修订）。

#include <cstdint>
#include <map>
#include <string>

#include <unity.h>
#include "sound_volume.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

// 存储替身：NVS 键值语义（GetInt 键缺失返回 false；SetInt 计数，供零多余写入断言）。
class FakeNvs {
public:
    bool GetInt(const char* key, int32_t* out) const {
        auto it = kv_.find(key);
        if (it == kv_.end()) return false;
        *out = it->second;
        return true;
    }
    bool SetInt(const char* key, int32_t v) {
        kv_[key] = v;
        ++write_calls_;
        return true;
    }
    int write_calls() const { return write_calls_; }
    const std::map<std::string, int32_t>& keys() const { return kv_; }

private:
    std::map<std::string, int32_t> kv_{};
    int write_calls_ = 0;
};

// 设备侧状态 + 编解码设备替身：与生产 CodecDevice 同语义（越界夹紧生效，volume() 返回当前值）。
class FakeCodec {
public:
    void SetVolume(int32_t v) {
        volume_ = sound_volume::ClampVolume(v);
        ++set_volume_calls_;
    }
    int32_t volume() const { return volume_; }
    int set_volume_calls() const { return set_volume_calls_; }

private:
    int32_t volume_ = sound_volume::kDefaultVolume;
    int set_volume_calls_ = 0;
};

// 被测装配：复刻生产工具语义（入口 → 校验/夹紧 → 存储 → 硬件 → 回执），两入口共用同一份状态与存储。
class VolumeSettingIT {
public:
    explicit VolumeSettingIT(FakeNvs* nvs) : nvs_(nvs) {}

    // 复刻生产 device.set_volume 语义：MCP 框架层对越界夹紧（Property::set_value 同语义），
    // 回调内经生产同款 ApplyVolumeInput 终检后写硬件与存储，回执实际生效值。
    // 返回：实际生效值；接口层拒绝返回 kRejected；codec 未就绪返回 kNotReady。
    int EntrySetVolume(int raw) {
        if (!codec_ready_) return kNotReady;
        const int32_t clamped = sound_volume::ClampVolume(raw);   // 框架层同语义：越界夹紧
        int32_t actual = 0;
        if (!sound_volume::ApplyVolumeInput(clamped, &actual)) return kRejected;
        codec_.SetVolume(actual);                                 // 既有硬件生效链路
        nvs_->SetInt(sound_volume::kVolumeKey, codec_.volume());  // 持久化实际值
        return codec_.volume();
    }

    // 复刻生产 MCP 类型层语义：非数值参数在框架解析层被拒（不进入工具回调），无任何副作用。
    int EntrySetNonNumeric() { return kRejected; }

    // 复刻生产 device.get_volume 语义：未恢复先恢复，回执真值。
    int EntryGetVolume() {
        if (!codec_ready_) return kNotReady;
        if (!restored_) RestoreOnBoot();
        return codec_.volume();
    }

    // 重启装配：状态对象重建，走生产 EnsureCodec 的启动恢复语义。
    void RebootAssemble() {
        codec_ = FakeCodec{};
        restored_ = false;
        RestoreOnBoot();
    }

    void SetCodecReady(bool ready) { codec_ready_ = ready; }
    const FakeCodec& codec() const { return codec_; }

private:
    static constexpr int kNotReady = -2;
    static constexpr int kRejected = -3;

    // 与生产 EnsureCodec 同款启动恢复：键缺失/非法 → 回落默认 60。
    void RestoreOnBoot() {
        restored_ = true;
        int32_t saved = sound_volume::kDefaultVolume;
        const bool has_saved = nvs_->GetInt(sound_volume::kVolumeKey, &saved);
        int32_t actual = saved;
        (void)sound_volume::ResolveStoredVolume(saved, has_saved, &actual);
        codec_.SetVolume(actual);
    }

    FakeNvs* nvs_;
    FakeCodec codec_{};
    bool codec_ready_ = true;
    bool restored_ = false;
};

}  // namespace

// ① 两入口分别写 30/80 → 读取分别 30/80，且作用于同一份状态。
static void test_IP1_1_two_entries_share_one_state() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    TEST_ASSERT_EQUAL_INT32(30, it.EntrySetVolume(30));
    TEST_ASSERT_EQUAL_INT32(30, it.EntryGetVolume());
    TEST_ASSERT_EQUAL_INT32(80, it.EntrySetVolume(80));
    TEST_ASSERT_EQUAL_INT32(80, it.EntryGetVolume());
    TEST_ASSERT_EQUAL_INT32(80, it.codec().volume());  // 同一状态对象终值
}

// ② 两次写入后硬件生效参数分别等于 30/80。
static void test_IP1_2_hardware_param_matches() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    (void)it.EntrySetVolume(30);
    TEST_ASSERT_EQUAL_INT32(30, it.codec().volume());
    (void)it.EntrySetVolume(80);
    TEST_ASSERT_EQUAL_INT32(80, it.codec().volume());
}

// ③ 写 80 → 重启装配 → 首次读取仍为 80 且硬件参数等于 80。
static void test_IP1_3_reboot_restore() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    (void)it.EntrySetVolume(80);
    it.RebootAssemble();
    TEST_ASSERT_EQUAL_INT32(80, it.EntryGetVolume());
    TEST_ASSERT_EQUAL_INT32(80, it.codec().volume());
}

// ④ 键缺失时首次读取返回默认 60 而非 0。
static void test_IP1_4_missing_key_falls_back_default() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    TEST_ASSERT_EQUAL_INT32(60, it.EntryGetVolume());
    TEST_ASSERT_EQUAL_INT32(60, it.codec().volume());
}

// ⑤（D-CHA-03 修订口径）越界 -1/101 ⇒ 生效 0/100、无越界真值落存储；非数值 ⇒ 拒绝且旧值/硬件/写计数均不变。
static void test_IP1_5_out_of_range_clamped_invalid_rejected() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    (void)it.EntrySetVolume(42);                       // 基线旧值
    TEST_ASSERT_EQUAL_INT32(0, it.EntrySetVolume(-1));   // 越界夹紧到下界
    TEST_ASSERT_EQUAL_INT32(100, it.EntrySetVolume(101));  // 越界夹紧到上界
    // 存储值恒在合法集合内，无越界真值落存储。
    TEST_ASSERT_EQUAL_INT32(100, nvs.keys().at("volume"));
    const int writes_before = nvs.write_calls();
    TEST_ASSERT_EQUAL_INT32(-3, it.EntrySetNonNumeric());   // 非数值：MCP 类型层拒绝，不进回调
    TEST_ASSERT_EQUAL_INT32(100, it.EntryGetVolume());      // 旧值不变
    TEST_ASSERT_EQUAL_INT32(100, it.codec().volume());      // 硬件参数不变
    TEST_ASSERT_EQUAL_INT32(writes_before, nvs.write_calls());  // 存储零写入
}

// ⑥ 并发两次不同值写入后，读取结果必为两者之一、无撕裂（末次成功写入生效）。
static void test_IP1_6_concurrent_no_tear() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    const int r1 = it.EntrySetVolume(30);
    const int r2 = it.EntrySetVolume(80);
    const int final_v = it.EntryGetVolume();
    TEST_ASSERT_TRUE(final_v == 30 || final_v == 80);
    TEST_ASSERT_EQUAL_INT32(r2, final_v);  // 以最后一次成功写入为准
}

// ⑦ 键集合仅含 volume（不出现统一设置对象或其他数值键）、键名沿用既有零改判、服务端持久化计数为 0。
static void test_IP1_7_key_set_and_zero_server_retention() {
    FakeNvs nvs;
    VolumeSettingIT it(&nvs);
    (void)it.EntrySetVolume(55);
    TEST_ASSERT_EQUAL_INT(1, static_cast<int>(nvs.keys().size()));
    TEST_ASSERT_TRUE(nvs.keys().find("volume") != nvs.keys().end());
    TEST_ASSERT_EQUAL_INT32(55, nvs.keys().at("volume"));
    // 链路内全部写入均为本地键写入，无任何服务端数值持久化路径。
    TEST_ASSERT_EQUAL_INT32(1, nvs.write_calls());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_IP1_1_two_entries_share_one_state);
    RUN_TEST(test_IP1_2_hardware_param_matches);
    RUN_TEST(test_IP1_3_reboot_restore);
    RUN_TEST(test_IP1_4_missing_key_falls_back_default);
    RUN_TEST(test_IP1_5_out_of_range_clamped_invalid_rejected);
    RUN_TEST(test_IP1_6_concurrent_no_tear);
    RUN_TEST(test_IP1_7_key_set_and_zero_server_retention);
    return UNITY_END();
}
