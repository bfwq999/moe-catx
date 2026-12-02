// DeviceToken 凭证单点 host 单测（20261109_device-http-auth，T-5：AC-91/93 判定句派生）
//
// 被测：framework/auth（device_token.h/.cc，注入内存桩后端）：
//   AC-91：写入持久化 / 空令牌不覆盖 / 直载上次持久化值 / 后端不可用仅内存；
//   AC-93：ResolveTokenWithFallback——单点优先 / 空回落配置值 / 双空返回空。

#include <string>

#include "device_token.h"
#include "unity.h"

namespace {

// 内存桩后端：模拟 NVS（写入成功、读出上次写入值）；可置为不可用。
class MemBackend : public framework::auth::DeviceToken::Backend {
public:
    bool available = true;
    std::string persisted;

    bool Write(const std::string& token) override {
        if (!available) return false;
        persisted = token;
        return true;
    }
    bool Read(std::string* out) override {
        if (!available || persisted.empty()) return false;
        *out = persisted;
        return true;
    }
};

}  // namespace

// AC-91①：SetToken 非空 ⇒ 内存可得 + 后端写穿透
void ac91_set_persists(void) {
    framework::auth::DeviceToken::Clear();
    MemBackend be;
    framework::auth::DeviceToken::SetBackend(&be);
    framework::auth::DeviceToken::SetToken("tok-1");
    TEST_ASSERT_EQUAL_STRING("tok-1", framework::auth::DeviceToken::GetToken().c_str());
    TEST_ASSERT_EQUAL_STRING("tok-1", be.persisted.c_str());
}

// AC-91②：SetToken 空串 ⇒ 不覆盖既有值（内存与后端均保留）
void ac91_empty_not_overwrite(void) {
    framework::auth::DeviceToken::Clear();
    MemBackend be;
    framework::auth::DeviceToken::SetBackend(&be);
    framework::auth::DeviceToken::SetToken("keep-me");
    framework::auth::DeviceToken::SetToken("");
    TEST_ASSERT_EQUAL_STRING("keep-me", framework::auth::DeviceToken::GetToken().c_str());
    TEST_ASSERT_EQUAL_STRING("keep-me", be.persisted.c_str());
}

// AC-91③：重启直载——后端持有旧值、进程内缓存为空时，GetToken 命中持久化值
void ac91_reload_from_backend(void) {
    MemBackend be;
    be.persisted = "old-token";  // 模拟上次运行写入的 NVS 值
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(&be);  // SetBackend 复位直载标记
    TEST_ASSERT_EQUAL_STRING("old-token", framework::auth::DeviceToken::GetToken().c_str());
}

// AC-91④：OTA 空令牌/失败 ⇒ 直载到的旧值原样保留（读路径不受空写影响）
void ac91_stale_value_survives_failed_ota(void) {
    MemBackend be;
    be.persisted = "stale-but-valid";
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(&be);
    framework::auth::DeviceToken::SetToken("");  // OTA 响应空 token
    TEST_ASSERT_EQUAL_STRING("stale-but-valid", framework::auth::DeviceToken::GetToken().c_str());
}

// 补充：后端不可用（未装配 / 写失败）⇒ 仅内存语义，不视为失败
void ac91_backend_optional(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(nullptr);
    framework::auth::DeviceToken::SetToken("mem-only");
    TEST_ASSERT_EQUAL_STRING("mem-only", framework::auth::DeviceToken::GetToken().c_str());
}

// AC-93①：单点有值 ⇒ 优先于配置传入值（同源，不存在第二份 token 状态）
void ac93_single_source_priority(void) {
    framework::auth::DeviceToken::Clear();
    MemBackend be;
    framework::auth::DeviceToken::SetBackend(&be);
    framework::auth::DeviceToken::SetToken("fresh-from-ota");
    TEST_ASSERT_EQUAL_STRING(
        "fresh-from-ota",
        framework::auth::ResolveTokenWithFallback("cfg-token").c_str());
}

// AC-93②：单点为空 ⇒ 回落配置传入值
void ac93_fallback_to_config(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(nullptr);
    TEST_ASSERT_EQUAL_STRING(
        "cfg-token",
        framework::auth::ResolveTokenWithFallback("cfg-token").c_str());
}

// AC-93③：两者皆空 ⇒ 空串（调用方按无凭证处理，不伪造头）
void ac93_both_empty(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(nullptr);
    TEST_ASSERT_EQUAL_STRING("", framework::auth::ResolveTokenWithFallback("").c_str());
}

// 补充：Clear 语义 = 显式置空，随后 Get 不再从后端直载（诊断确定性）
void clear_is_explicit(void) {
    MemBackend be;
    be.persisted = "stale";
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetBackend(&be);
    framework::auth::DeviceToken::Clear();
    TEST_ASSERT_EQUAL_STRING("", framework::auth::DeviceToken::GetToken().c_str());
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ac91_set_persists);
    RUN_TEST(ac91_empty_not_overwrite);
    RUN_TEST(ac91_reload_from_backend);
    RUN_TEST(ac91_stale_value_survives_failed_ota);
    RUN_TEST(ac91_backend_optional);
    RUN_TEST(ac93_single_source_priority);
    RUN_TEST(ac93_fallback_to_config);
    RUN_TEST(ac93_both_empty);
    RUN_TEST(clear_is_explicit);
    return UNITY_END();
}
