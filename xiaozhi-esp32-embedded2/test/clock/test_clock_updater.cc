// 时钟主题获取流程 host 集成测试（T-24）
//   ClockUpdaterTest：UT-29 / UT-30 / UT-31 / UT-43 / UT-44（AC-11 / AC-12 / AC-13 / AC-16 / AC-17）
//
// 与 test_clock_app.cc 同理：`clock_updater.cc` 依赖 IDF（任务 + HTTP + 文件门面），host 侧
// 无法直接编译；而「判进去」「日更是否触发」「今日地址如何解析」全部落在零依赖头文件
// `clock_lifecycle.h` 里，设备侧与本测试共用同一份判据。Harness 只把下载/校验/覆盖折成
// 结果标志，裁决一律交内核。真实网络与真实文件系统部分按 `integration-test.md` §5 转人工验收。

#include <string.h>
#include <string>

#include "clock_lifecycle.h"
#include "unity.h"

using app::clock::DeriveTodayEndpoint;
using app::clock::ParseTodayUrl;
using app::clock::ShouldAcceptFetch;
using app::clock::ShouldFetchDaily;

namespace {

// 按 embedded2-api.md §1.11 / §1.11b 的控制流编排判据内核的获取流程替身
struct Harness {
    bool busy = false;
    bool daily = false;
    std::string url;
    std::string today_endpoint;
    int failures = 0;      // 失败记录次数（AC-12 / AC-17：只记一次）
    bool theme_changed = false;   // 呈现内容是否被替换
    bool tmp_removed = false;     // 临时文件是否已删除（失败不留半装载）

    bool Update(const char* u) {
        if (!ShouldAcceptFetch(busy, (u == nullptr) || (u[0] == '\0'))) {
            return false;
        }
        url.assign(u == nullptr ? "" : u);
        daily = false;
        busy = true;
        return true;
    }

    bool FetchDailyToday() {
        if (!ShouldAcceptFetch(busy, today_endpoint.empty())) {
            return false;
        }
        daily = true;
        busy = true;
        return true;
    }

    // 模拟一次后台流程；返回是否成功覆盖并重装
    bool Run(bool net_ok, bool oversize, bool crc_ok, const char* today_json) {
        bool ok = false;
        do {
            if (!net_ok) {
                break;   // 地址不可达 / 离线
            }
            if (daily) {
                char resolved[256] = {0};
                if (!ParseTodayUrl(today_json == nullptr ? "" : today_json, resolved,
                                   sizeof(resolved))) {
                    break;   // 服务端未给出今日主题（未绑定包 / 包内无可用主题）
                }
                url.assign(resolved);
            }
            if (oversize) {
                tmp_removed = true;   // 超限即删临时文件并结束
                break;
            }
            if (!crc_ok) {
                tmp_removed = true;   // 校验不符即删临时文件并结束
                break;
            }
            ok = true;   // 释放旧资源 → 改名覆盖 → 重新装载 → 即时生效
        } while (false);

        busy = false;
        daily = false;
        if (!ok) {
            ++failures;   // 仅一次失败记录
        }
        theme_changed = ok;   // 失败 ⇒ 呈现内容保持不变
        return ok;
    }
};

}  // namespace

// UT-29（AC-12）：下载地址不可达 ⇒ 受理后失败，已装载主题内容不变
void ut29DownloadFail(void) {
    Harness h;
    TEST_ASSERT_TRUE(h.Update("http://host/xiaozhi/clock/download/t1"));
    TEST_ASSERT_FALSE(h.Run(/*net_ok=*/false, false, true, nullptr));
    TEST_ASSERT_FALSE(h.theme_changed);   // 保持当前主题
    TEST_ASSERT_EQUAL_INT(1, h.failures); // 仅一条失败记录
    TEST_ASSERT_FALSE(h.busy);            // 锁已释放，可再次受理
}

// UT-30（AC-12）：包体超过 1MiB ⇒ 判失败并删除临时文件
void ut30Oversize(void) {
    Harness h;
    TEST_ASSERT_TRUE(h.Update("http://host/xiaozhi/clock/download/t1"));
    TEST_ASSERT_FALSE(h.Run(true, /*oversize=*/true, true, nullptr));
    TEST_ASSERT_TRUE(h.tmp_removed);
    TEST_ASSERT_FALSE(h.theme_changed);
    TEST_ASSERT_EQUAL_INT(1, h.failures);
}

// UT-31（AC-13）：已有更新在跑 ⇒ 第二次被拒绝，不叠加第二个下载流程
void ut31Reentry(void) {
    Harness h;
    TEST_ASSERT_TRUE(h.Update("http://host/a.bin"));
    TEST_ASSERT_FALSE(h.Update("http://host/b.bin"));   // 判进去失败
    TEST_ASSERT_FALSE(h.Update(""));                    // 空地址同样不受理
    TEST_ASSERT_EQUAL_STRING("http://host/a.bin", h.url.c_str());   // 呈现不受影响
}

// UT-43（AC-16 / AC-18）：跨零点且已校时 ⇒ 拉取服务端今日主题并覆盖呈现（无需重启）
void ut43DailyFetchOverride(void) {
    Harness h;
    h.today_endpoint = "http://host:8003/xiaozhi/clock/today";
    TEST_ASSERT_TRUE(ShouldFetchDaily(true, true, false, 100, 101));   // 跨天触发
    TEST_ASSERT_TRUE(h.FetchDailyToday());
    TEST_ASSERT_TRUE(h.Run(true, false, true,
                           "{\"success\":true,\"clock_id\":\"t9\",\"url\":"
                           "\"http:\\/\\/host:8003\\/xiaozhi\\/clock\\/download\\/t9\"}"));
    TEST_ASSERT_EQUAL_STRING("http://host:8003/xiaozhi/clock/download/t9", h.url.c_str());
    TEST_ASSERT_TRUE(h.theme_changed);   // 覆盖此前显示的内置默认主题 / 昨日主题
}

// UT-44（AC-17）：日更拉取失败 ⇒ 保持当前主题不变，仅记录一次失败
void ut44DailyFetchFailKeeps(void) {
    Harness h;
    h.today_endpoint = "http://host:8003/xiaozhi/clock/today";

    // ① 离线 / 网络错
    TEST_ASSERT_TRUE(h.FetchDailyToday());
    TEST_ASSERT_FALSE(h.Run(/*net_ok=*/false, false, true, nullptr));
    TEST_ASSERT_FALSE(h.theme_changed);
    TEST_ASSERT_EQUAL_INT(1, h.failures);

    // ② 服务端错（未绑定包 / 包内无可用主题 ⇒ 无 url 字段）
    TEST_ASSERT_TRUE(h.FetchDailyToday());
    TEST_ASSERT_FALSE(h.Run(true, false, true, "{\"success\":false,\"code\":\"NO_PACKAGE\"}"));
    TEST_ASSERT_FALSE(h.theme_changed);
    TEST_ASSERT_EQUAL_INT(2, h.failures);
    TEST_ASSERT_FALSE(h.busy);
}

// UT-44b（AC-16 / AC-17）：日更触发判据——未校时不触发、同一天幂等、与更新共用判进去锁
void ut44bDailyTriggerGuards(void) {
    TEST_ASSERT_FALSE(ShouldFetchDaily(false, true, false, 100, 101));   // 未校时
    TEST_ASSERT_FALSE(ShouldFetchDaily(true, true, false, 101, 101));    // 同一天幂等
    TEST_ASSERT_FALSE(ShouldFetchDaily(true, true, true, 100, 101));     // 已有获取在跑

    Harness h;
    h.today_endpoint = "http://host/xiaozhi/clock/today";
    TEST_ASSERT_TRUE(h.FetchDailyToday());
    TEST_ASSERT_FALSE(h.Update("http://host/a.bin"));   // 共用同一把锁
}

// UT-44c：今日主题入口由项目级 OTA 基址推导（避免再引入一份服务端地址配置）
void ut44cDeriveTodayEndpoint(void) {
    char out[128] = {0};
    TEST_ASSERT_TRUE(DeriveTodayEndpoint("http://192.168.1.9:8003/xiaozhi/ota/", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.9:8003/xiaozhi/clock/today", out);

    TEST_ASSERT_TRUE(DeriveTodayEndpoint("https://host.example.com/", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("https://host.example.com/xiaozhi/clock/today", out);

    TEST_ASSERT_FALSE(DeriveTodayEndpoint("not-a-url", out, sizeof(out)));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut29DownloadFail);
    RUN_TEST(ut30Oversize);
    RUN_TEST(ut31Reentry);
    RUN_TEST(ut43DailyFetchOverride);
    RUN_TEST(ut44DailyFetchFailKeeps);
    RUN_TEST(ut44bDailyTriggerGuards);
    RUN_TEST(ut44cDeriveTodayEndpoint);
    return UNITY_END();
}
