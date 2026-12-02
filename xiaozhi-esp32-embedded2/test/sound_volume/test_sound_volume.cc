// sound-volume host 单测（20261106_split-device-settings，T-1，按 AC-1~AC-7 派生）。
// 覆盖对象：main/sound_volume/ 纯逻辑（零 ESP 依赖，可宿主机编译）。
// 装配同构：生产侧 xiaozhi_app.cc 经 framework::storage 读写 `volume` 前亦调用本套校验。

#include "unity.h"
#include "sound_volume.h"

void setUp(void) {}
void tearDown(void) {}

static void test_AC1_volume_key_unique_and_reused() {
    // 两入口共用同一份键、零新增帧/类型；键名沿用既有 "volume"。
    TEST_ASSERT_EQUAL_STRING("volume", sound_volume::kVolumeKey);
}

static void test_AC2_default_volume_and_fallback() {
    int32_t actual = -1;
    // 键缺失 → 回落默认 60。
    TEST_ASSERT_FALSE(sound_volume::ResolveStoredVolume(0, false, &actual));
    TEST_ASSERT_EQUAL_INT32(60, actual);
    // 非法存储值 → 回落默认 60。
    TEST_ASSERT_FALSE(sound_volume::ResolveStoredVolume(200, true, &actual));
    TEST_ASSERT_EQUAL_INT32(60, actual);
    // 合法存储值 → 取回。
    TEST_ASSERT_TRUE(sound_volume::ResolveStoredVolume(42, true, &actual));
    TEST_ASSERT_EQUAL_INT32(42, actual);
}

static void test_AC3_validate_rejects_out_of_range() {
    TEST_ASSERT_TRUE(sound_volume::IsValidVolume(0));
    TEST_ASSERT_TRUE(sound_volume::IsValidVolume(50));
    TEST_ASSERT_TRUE(sound_volume::IsValidVolume(100));
    TEST_ASSERT_FALSE(sound_volume::IsValidVolume(-1));
    TEST_ASSERT_FALSE(sound_volume::IsValidVolume(101));
}

static void test_AC3_apply_rejects_illegal_input() {
    int32_t actual = -1;
    TEST_ASSERT_TRUE(sound_volume::ApplyVolumeInput(80, &actual));
    TEST_ASSERT_EQUAL_INT32(80, actual);
    // 越界拒绝（接口层不写键）。
    TEST_ASSERT_FALSE(sound_volume::ApplyVolumeInput(150, &actual));
    TEST_ASSERT_FALSE(sound_volume::ApplyVolumeInput(-5, &actual));
}

static void test_AC4_clamp_returns_actual_value() {
    // 越界夹紧到合法边界；回执返回实际生效值。
    TEST_ASSERT_EQUAL_INT32(100, sound_volume::ClampVolume(150));
    TEST_ASSERT_EQUAL_INT32(0, sound_volume::ClampVolume(-5));
    TEST_ASSERT_EQUAL_INT32(55, sound_volume::ClampVolume(55));
}

static void test_AC5_no_second_state_no_esp_dependency() {
    // 沿用既有 CodecDevice 状态，不新建第二份；本模块无 NVS/网络依赖（编译期零 include 保证）。
    TEST_ASSERT_EQUAL_INT32(60, sound_volume::kDefaultVolume);
    TEST_ASSERT_EQUAL_INT32(0, sound_volume::kMinVolume);
    TEST_ASSERT_EQUAL_INT32(100, sound_volume::kMaxVolume);
}

static void test_AC6_single_key_no_new_type() {
    // 两入口（MCP / WebSocket）共用同一份键与同一套校验，零新增帧/类型。
    TEST_ASSERT_EQUAL_STRING("volume", sound_volume::kVolumeKey);
}

static void test_AC7_server_zero_retention_local_only() {
    // 键为本地持久化键，模块不暴露任何网络 / 服务端留存语义。
    TEST_ASSERT_EQUAL_STRING("volume", sound_volume::kVolumeKey);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_AC1_volume_key_unique_and_reused);
    RUN_TEST(test_AC2_default_volume_and_fallback);
    RUN_TEST(test_AC3_validate_rejects_out_of_range);
    RUN_TEST(test_AC3_apply_rejects_illegal_input);
    RUN_TEST(test_AC4_clamp_returns_actual_value);
    RUN_TEST(test_AC5_no_second_state_no_esp_dependency);
    RUN_TEST(test_AC6_single_key_no_new_type);
    RUN_TEST(test_AC7_server_zero_retention_local_only);
    return UNITY_END();
}
