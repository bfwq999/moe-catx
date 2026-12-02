// AuthHttp 装饰器 host 单测（20261109_device-http-auth，T-5：AC-92 判定句派生）
//
// 被测：framework/auth（auth_http.h/.cc + device_token.h）——零 IDF 依赖路径。
// stub Http 捕获 SetHeader 调用，断言 Open 前的注入四态：
//   自动注入 / 显式让位 / 按请求关闭 / 空令牌不伪造头。

#include <map>
#include <memory>
#include <string>

#include "auth_http.h"
#include "device_token.h"
#include "unity.h"

namespace {

constexpr const char* kDeviceId = "aabbccddeeff";

// 捕获头的 stub Http：只记录 SetHeader 与 Open 顺序，其余最小实现。
class StubHttp : public Http {
public:
    std::map<std::string, std::string> headers;

    void SetTimeout(int) override {}
    void SetHeader(const std::string& key, const std::string& value) override {
        headers[key] = value;
    }
    void SetContent(std::string&&) override {}
    void SetKeepAlive(bool) override {}
    NetworkResult<> Open(const std::string&, const std::string&) override { return {}; }
    void Close() override {}
    NetworkResult<int> Read(char*, size_t) override { return 0; }
    NetworkResult<int> Write(const char*, size_t) override { return 0; }
    NetworkResult<int> GetStatusCode() override { return 200; }
    std::string GetResponseHeader(const std::string&) const override { return ""; }
    size_t GetBodyLength() override { return 0; }
    std::string ReadAll() override { return ""; }
};

}  // namespace

// AC-92①：令牌可得 ⇒ 自动注入 Authorization: Bearer + Device-Id + Client-Id
void ac92_auto_inject(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetToken("tok-123");
    auto stub = std::make_unique<StubHttp>();
    StubHttp* raw_stub = stub.get();
    framework::auth::AuthHttp auth(std::move(stub),
                                   [] { return framework::auth::DeviceToken::GetToken(); },
                                   kDeviceId);
    auth.Open("GET", "http://stub/today");
    TEST_ASSERT_EQUAL_STRING("Bearer tok-123", raw_stub->headers["Authorization"].c_str());
    TEST_ASSERT_EQUAL_STRING(kDeviceId, raw_stub->headers["Device-Id"].c_str());
    TEST_ASSERT_EQUAL_STRING(kDeviceId, raw_stub->headers["Client-Id"].c_str());
}

// AC-92②：显式 SetHeader("Authorization") ⇒ 让位，自动注入不覆盖不拼接
void ac92_explicit_wins(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetToken("device-tok");
    auto stub = std::make_unique<StubHttp>();
    StubHttp* raw_stub = stub.get();
    framework::auth::AuthHttp auth(std::move(stub),
                                   [] { return framework::auth::DeviceToken::GetToken(); },
                                   kDeviceId);
    auth.SetHeader("Authorization", "Bearer user-jwt");
    auth.Open("GET", "http://stub/list");
    TEST_ASSERT_EQUAL_STRING("Bearer user-jwt", raw_stub->headers["Authorization"].c_str());
    // 让位时设备标识头也不注入（注入动作整体跳过）
    TEST_ASSERT_EQUAL_INT(0, raw_stub->headers.count("Device-Id"));
}

// AC-92③：SetAuthEnabled(false) ⇒ 本连接不注入
void ac92_disable_switch(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetToken("tok");
    auto stub = std::make_unique<StubHttp>();
    StubHttp* raw_stub = stub.get();
    framework::auth::AuthHttp auth(std::move(stub),
                                   [] { return framework::auth::DeviceToken::GetToken(); },
                                   kDeviceId);
    auth.SetAuthEnabled(false);
    auth.Open("GET", "http://stub/x");
    TEST_ASSERT_EQUAL_INT(0, raw_stub->headers.count("Authorization"));
    TEST_ASSERT_EQUAL_INT(0, raw_stub->headers.count("Device-Id"));
}

// AC-92④：令牌为空 ⇒ 不携带任何 Authorization 头（不伪造空 Bearer）
void ac92_empty_token_no_header(void) {
    framework::auth::DeviceToken::Clear();
    auto stub = std::make_unique<StubHttp>();
    StubHttp* raw_stub = stub.get();
    framework::auth::AuthHttp auth(std::move(stub),
                                   [] { return framework::auth::DeviceToken::GetToken(); },
                                   kDeviceId);
    auth.Open("GET", "http://stub/x");
    TEST_ASSERT_EQUAL_INT(0, raw_stub->headers.count("Authorization"));
}

// 补充：裸 token 补 Bearer 前缀（与 WS 握手同款宽容）；重复 Open 只注入一次
void ac92_bare_token_and_once(void) {
    framework::auth::DeviceToken::Clear();
    framework::auth::DeviceToken::SetToken("bare");
    auto stub = std::make_unique<StubHttp>();
    StubHttp* raw_stub = stub.get();
    framework::auth::AuthHttp auth(std::move(stub),
                                   [] { return framework::auth::DeviceToken::GetToken(); },
                                   kDeviceId);
    auth.Open("GET", "http://stub/a");
    TEST_ASSERT_EQUAL_STRING("Bearer bare", raw_stub->headers["Authorization"].c_str());
    auth.Open("GET", "http://stub/b");
    TEST_ASSERT_EQUAL_STRING("Bearer bare", raw_stub->headers["Authorization"].c_str());
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ac92_auto_inject);
    RUN_TEST(ac92_explicit_wins);
    RUN_TEST(ac92_disable_switch);
    RUN_TEST(ac92_empty_token_no_header);
    RUN_TEST(ac92_bare_token_and_once);
    return UNITY_END();
}
