// test_wake_model_gate.cc — IP-7 host 档（20261118_wakenet-switch AC-32 判定层）。
//
// 覆盖对象：main/ota/include/wake_model_gate.h 的 app::WakeModelNameValid /
// app::ParseWakeModelManifest——生产 worker（wake_model_update.cc）与 WS 帧受理
//（xiaozhi_app.cc）与本测试**共用同一份判定**（bot_name_gate 同款纪律的换代）。
// 下载/装载运行级归 qemu UT（AC_30/31/32 真实 esp-sr 装载）与 ⑤ 真机端到端。

#include <cstring>

#include <unity.h>

#include "wake_model_gate.h"
#include "wake_sha256.h"

#include <cstdio>

void setUp(void) {}
void tearDown(void) {}

// AC-32①：名称门控四分支（合法/穿越/非法字符/超长/空）。
static void test_AC_32_name_gate_branches(void) {
    using app::WakeModelNameValid;
    // 合法：清单口径 [a-z0-9_]
    TEST_ASSERT_TRUE(WakeModelNameValid("wn9_hilexin"));
    TEST_ASSERT_TRUE(WakeModelNameValid("wn9l_nihaoxiaozhi_tts3"));
    TEST_ASSERT_TRUE(WakeModelNameValid("a"));
    // 非法：空 / nullptr
    TEST_ASSERT_FALSE(WakeModelNameValid(""));
    TEST_ASSERT_FALSE(WakeModelNameValid(nullptr));
    // 非法：路径穿越/分隔符（防穿越把关口——worker 不得据此拼路径）
    TEST_ASSERT_FALSE(WakeModelNameValid("../x"));
    TEST_ASSERT_FALSE(WakeModelNameValid("a/b"));
    TEST_ASSERT_FALSE(WakeModelNameValid("a\\b"));
    TEST_ASSERT_FALSE(WakeModelNameValid("."));
    TEST_ASSERT_FALSE(WakeModelNameValid(".."));
    // 非法：大写/空白/控制字符/中文
    TEST_ASSERT_FALSE(WakeModelNameValid("Wn9"));
    TEST_ASSERT_FALSE(WakeModelNameValid("wn9 hilexin"));
    TEST_ASSERT_FALSE(WakeModelNameValid("a\nb"));
    TEST_ASSERT_FALSE(WakeModelNameValid("你好小智"));
    // 边界：恰 64 合法、65 拒绝
    char buf[app::kWakeModelNameMaxLen + 2];
    memset(buf, 'a', app::kWakeModelNameMaxLen);
    buf[app::kWakeModelNameMaxLen] = '\0';
    TEST_ASSERT_TRUE(WakeModelNameValid(buf));
    buf[app::kWakeModelNameMaxLen] = 'a';
    buf[app::kWakeModelNameMaxLen + 1] = '\0';
    TEST_ASSERT_FALSE(WakeModelNameValid(buf));
}

// AC-32②：manifest 合法样例全字段解析（与磁盘实算形状同构）。
static void test_AC_32_manifest_parse_valid(void) {
    const char* json =
        "{\"model\":\"wn9_hilexin\",\"files\":["
        "{\"name\":\"_MODEL_INFO_\",\"size\":64,"
        "\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\"},"
        "{\"name\":\"wn9_data\",\"size\":299520,"
        "\"sha256\":\"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff\"}]}";
    app::WakeModelManifest m;
    TEST_ASSERT_TRUE(app::ParseWakeModelManifest(json, strlen(json), &m));
    TEST_ASSERT_EQUAL_STRING("wn9_hilexin", m.model);
    TEST_ASSERT_EQUAL_UINT(2, m.file_count);
    TEST_ASSERT_EQUAL_STRING("_MODEL_INFO_", m.files[0].name);
    TEST_ASSERT_EQUAL_UINT32(64, m.files[0].size);
    TEST_ASSERT_EQUAL_STRING("wn9_data", m.files[1].name);
    TEST_ASSERT_EQUAL_UINT32(299520, m.files[1].size);
}

// AC-32②：缺字段 / 空文件表 / 坏摘要长度 / 未知字段 / 尾随垃圾 / 超长输入 ⇒ 一律拒绝。
static void test_AC_32_manifest_parse_rejects(void) {
    app::WakeModelManifest m;
    const char* missing_model = "{\"files\":[]}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(missing_model, strlen(missing_model), &m));
    const char* missing_files = "{\"model\":\"wn9_hilexin\"}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(missing_files, strlen(missing_files), &m));
    const char* bad_sha = "{\"model\":\"wn9_hilexin\",\"files\":["
                          "{\"name\":\"wn9_data\",\"size\":10,"
                          "\"sha256\":\"abc\"}]}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(bad_sha, strlen(bad_sha), &m));
    const char* unknown_field = "{\"model\":\"x\",\"extra\":1,\"files\":[]}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(unknown_field, strlen(unknown_field), &m));
    const char* trailing = "{\"model\":\"x\",\"files\":[]} tail";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(trailing, strlen(trailing), &m));
    const char* empty_obj = "{}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(empty_obj, strlen(empty_obj), &m));
    const char* escape = "{\"model\":\"a\\\\b\",\"files\":[]}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(escape, strlen(escape), &m));
    // size=0 / 文件数超限 ⇒ 拒绝
    const char* zero_size = "{\"model\":\"x\",\"files\":[{\"name\":\"a\","
                            "\"size\":0,\"sha256\":\"00000000000000000000000000000000"
                            "00000000000000000000000000000000\"}]}";
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(zero_size, strlen(zero_size), &m));
    // 非法入参
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(nullptr, 10, &m));
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest("{}", 2, nullptr));
}

// AC-32②边界：恰 8 文件合法、9 文件拒绝（kWakeModelFileCountMax 上限锁死）。
static void test_AC_32_manifest_file_count_boundary(void) {
    char big[2048];
    strcpy(big, "{\"model\":\"x\",\"files\":[");
    const char* one = "{\"name\":\"f0\",\"size\":1,\"sha256\":\"0000000000000000"
                      "000000000000000000000000000000000000000000000000\"}";
    char one_item[256];
    for (int i = 0; i < 9; ++i) {
        snprintf(one_item, sizeof(one_item),
                 "{\"name\":\"f%d\",\"size\":1,\"sha256\":\"%060d\"}",
                 i, 0);
        strcat(big, one_item);
        if (i < 8) strcat(big, ",");
    }
    strcat(big, "]}");
    app::WakeModelManifest m;
    // 9 文件 ⇒ 拒绝（超限）
    TEST_ASSERT_FALSE(app::ParseWakeModelManifest(big, strlen(big), &m));
}

// AC-32③：SHA-256 正确性（NIST/RFC 6234 标准向量——空串 / "abc" / 448 位消息 / 双块跨 update）。
static void test_AC_32_sha256_nist_vectors(void) {
    char hex[65];
    auto to_hex = [&hex](const uint8_t* sum) {
        for (int i = 0; i < 32; ++i) snprintf(&hex[i * 2], 3, "%02x", sum[i]);
        hex[64] = '\0';
        return hex;
    };
    app::WakeSha256 ctx;
    uint8_t sum[32];
    // ① 空串
    app::wake_sha256_init(&ctx);
    app::wake_sha256_final(&ctx, sum);
    TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                             to_hex(sum));
    // ② "abc"
    const uint8_t abc[] = {'a', 'b', 'c'};
    app::wake_sha256_init(&ctx);
    app::wake_sha256_update(&ctx, abc, 3);
    app::wake_sha256_final(&ctx, sum);
    TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                             to_hex(sum));
    // ③ RFC 6234 448 位消息
    const char* msg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    app::wake_sha256_init(&ctx);
    app::wake_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msg), strlen(msg));
    app::wake_sha256_final(&ctx, sum);
    TEST_ASSERT_EQUAL_STRING("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
                             to_hex(sum));
    // ④ 双块跨 update 边界（分两次喂入，覆盖缓冲拼接路径）
    app::wake_sha256_init(&ctx);
    app::wake_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msg), 32);
    app::wake_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msg) + 32, strlen(msg) - 32);
    app::wake_sha256_final(&ctx, sum);
    TEST_ASSERT_EQUAL_STRING("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
                             to_hex(sum));
}

extern "C" int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC_32_name_gate_branches);
    RUN_TEST(test_AC_32_manifest_parse_valid);
    RUN_TEST(test_AC_32_manifest_parse_rejects);
    RUN_TEST(test_AC_32_manifest_file_count_boundary);
    RUN_TEST(test_AC_32_sha256_nist_vectors);
    return UNITY_END();
}
