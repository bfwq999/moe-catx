// test_ambient_light.cc — ambient-light host 单测（20261106_split-device-settings，T-1）。
// 覆盖对象：main/ambient_light/ 纯逻辑（零 ESP 依赖）。
// 装配同构：生产装配点与 IP-1 集成测试复用同一份 AmbientLightSetting / IsValidComponent。

#include <map>
#include <string>

#include <unity.h>
#include "ambient_light.h"

void setUp(void) {}
void tearDown(void) {}

// 文件级替身（局部类不允许成员模板）：esp_err 语义，与 NvsBackend 同型。
struct OkNvs {
    template <typename T>
    int GetInt(const char*, T* out) { *out = 0; return 0; }
    template <typename T>
    int SetInt(const char*, T) { return 0; }
};

struct FailNvs {
    std::map<std::string, int32_t> kv;
    int sets = 0;
    template <typename T>
    int GetInt(const char*, T* out) { *out = 0; return 0; }
    template <typename T>
    int SetInt(const char* key, T v) {
        ++sets;
        if (std::string(key) == "ambient_light_b") return -2;   // 第三键注入失败
        kv[key] = v;
        return 0;
    }
};

static void test_AC1_apply_group_legal_and_reject_any_component() {
    ambient_light::AmbientLightSetting s;
    TEST_ASSERT_TRUE(s.is_default());
    TEST_ASSERT_TRUE(s.Apply(10, 20, 30));
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{10, 20, 30}));
    TEST_ASSERT_FALSE(s.is_default());
    // 任一分量越界 ⇒ 整组拒绝且旧三元组整体不变。
    TEST_ASSERT_FALSE(s.Apply(-1, 20, 30));
    TEST_ASSERT_FALSE(s.Apply(10, 256, 30));
    TEST_ASSERT_FALSE(s.Apply(10, 20, 999));
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{10, 20, 30}));
}

static void test_AC2_default_and_group_fallback_on_missing_keys() {
    ambient_light::AmbientLightSetting s;
    // 未写过任何值 → 默认 (0,0,0) 且显式默认态。
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{0, 0, 0}));
    TEST_ASSERT_TRUE(s.is_default());
    // 三键均缺失 → 整组回落默认。
    const int32_t stored[3] = {0, 0, 0};
    const bool has[3] = {false, false, false};
    s.Restore(stored, has);
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{0, 0, 0}));
    TEST_ASSERT_TRUE(s.is_default());
    // 三键齐全且合法 → 整组恢复。
    const int32_t stored2[3] = {12, 34, 56};
    const bool has2[3] = {true, true, true};
    s.Restore(stored2, has2);
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{12, 34, 56}));
    TEST_ASSERT_FALSE(s.is_default());
}

static void test_AC3_partial_keys_group_fallback_no_partial_restore() {
    ambient_light::AmbientLightSetting s;
    // 仅两键存在（第三键缺失）⇒ 整组回落默认，不做部分恢复（防跨次拼接）。
    const int32_t stored[3] = {12, 34, 0};
    const bool has[3] = {true, true, false};
    s.Restore(stored, has);
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{0, 0, 0}));
    TEST_ASSERT_TRUE(s.is_default());
    // 存储值非法 ⇒ 同样整组回落，不产生越界真值。
    const int32_t stored2[3] = {12, 300, 56};
    const bool has2[3] = {true, true, true};
    s.Restore(stored2, has2);
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{0, 0, 0}));
}

static void test_AC3_key_set_unique() {
    // 三个专属键互不与其他数值共用、无统一设置对象。
    TEST_ASSERT_EQUAL_STRING("ambient_light_r", ambient_light::kAmbientLightRKey);
    TEST_ASSERT_EQUAL_STRING("ambient_light_g", ambient_light::kAmbientLightGKey);
    TEST_ASSERT_EQUAL_STRING("ambient_light_b", ambient_light::kAmbientLightBKey);
}

static void test_AC4_last_write_group_wins_no_tear() {
    ambient_light::AmbientLightSetting s;
    TEST_ASSERT_TRUE(s.Apply(1, 2, 3));
    TEST_ASSERT_TRUE(s.Apply(4, 5, 6));
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{4, 5, 6}));   // 完整三元组，无拼接
    // 失败写入后紧接成功写入 ⇒ 只保留成功组。
    TEST_ASSERT_FALSE(s.Apply(9, 9, 999));
    TEST_ASSERT_TRUE(s.Apply(7, 8, 9));
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{7, 8, 9}));
}

static void test_AC5_value_chain_independent_of_hardware() {
    // 板级 RGB 颜色下发本期不做（AC-5 部分不做）：数值链路不依赖任何硬件对象即可完整读写。
    ambient_light::AmbientLightSetting s;
    TEST_ASSERT_TRUE(s.Apply(250, 251, 252));
    TEST_ASSERT_TRUE((s.value() == ambient_light::Rgb{250, 251, 252}));
}

static void test_AC6_component_validation_boundaries() {
    TEST_ASSERT_TRUE(ambient_light::IsValidComponent(0));
    TEST_ASSERT_TRUE(ambient_light::IsValidComponent(255));
    TEST_ASSERT_FALSE(ambient_light::IsValidComponent(-1));
    TEST_ASSERT_FALSE(ambient_light::IsValidComponent(256));
}

static void test_AC7_group_write_with_compensating_rollback() {
    // WriteRgbGroup 模板（生产/测试同一份代码）：全部成功；注入失败 ⇒ 整组不落盘、旧值补偿回滚。
    OkNvs ok;
    TEST_ASSERT_TRUE(ambient_light::WriteRgbGroup(ok, ambient_light::Rgb{1, 2, 3}));

    // 第三键写失败 ⇒ 返回 false；已写的前两键被补偿回滚为旧值 0（整组不生效）。
    FailNvs fail;
    TEST_ASSERT_FALSE(ambient_light::WriteRgbGroup(fail, ambient_light::Rgb{1, 2, 3}));
    // 补偿回滚后三键均为旧值 0。
    TEST_ASSERT_EQUAL_INT32(0, fail.kv["ambient_light_r"]);
    TEST_ASSERT_EQUAL_INT32(0, fail.kv["ambient_light_g"]);
    TEST_ASSERT_TRUE(fail.kv.find("ambient_light_b") == fail.kv.end());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_AC1_apply_group_legal_and_reject_any_component);
    RUN_TEST(test_AC2_default_and_group_fallback_on_missing_keys);
    RUN_TEST(test_AC3_partial_keys_group_fallback_no_partial_restore);
    RUN_TEST(test_AC3_key_set_unique);
    RUN_TEST(test_AC4_last_write_group_wins_no_tear);
    RUN_TEST(test_AC5_value_chain_independent_of_hardware);
    RUN_TEST(test_AC6_component_validation_boundaries);
    RUN_TEST(test_AC7_group_write_with_compensating_rollback);
    return UNITY_END();
}
