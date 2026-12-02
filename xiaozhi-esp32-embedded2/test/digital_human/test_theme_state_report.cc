// test_theme_state_report.cc — 设备当前主题 WS 上行上报单测（20261116_standard-emotion-set · T38-12）。
//
// 契约（server-api §1.12 / DEC-5，AC-107/110 服务端判定输入）：装载成功（含开机预装载）、
// 热替换翻槽提交成功、WS 会话建立（hello 完成）三时机经既有上行通道发送
// `{"type":"xiaozhi_theme_state","theme_id":"<meta.theme_id>"}`；未装载不上报；
// 上报失败仅告警不断链（轻量消息，不影响既有会话链路）。
//
// 覆盖：
//   test_AC107_13_report_payload_shape      载荷恰为 {"type":"xiaozhi_theme_state","theme_id":"<id>"}
//                                           （逐键断言；捕获出口取观测点，与 server 拍平视图逐字同构）；
//   test_AC107_14_report_on_load_and_hotswap 装载成功、热替换提交成功各触发一次上报（计数断言 +
//                                           生产接线静态守护：digital_human.cc 两成功点 /
//                                           xiaozhi_app.cc hello 注册点——host 无法端到端驱动
//                                           EnsureLoaded/ReloadTheme/hello，沿
//                                           test_server_emotion_retired.cc 源码扫描先例锁接线）；
//   test_AC107_15_no_theme_no_report        主题未装载（theme_loaded_id()==NULL/空）→ 无上报；
//   test_AC107_16_report_failure_nonblocking 发送出口失败 → 返回 false、仅告警语义、可继续发送
//                                           （非阻塞；调用方装载流程不依赖其返回值）。
//
// 运行：bash test/run_all_host_tests.sh digital_human

#include "dh_theme_state_report.h"

#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>

#ifndef DH_MAIN_DIR
#define DH_MAIN_DIR "main"
#endif

namespace {

// ── 发送捕获出口（AC107_13/14 的可观测点）────────────────────────────────────

int g_capture_count = 0;
std::string g_last_json;
bool g_sink_result = true;   // 可编排出口成功/失败（AC107_16）

bool capture_sink(const char* payload_json, void* user_data) {
    (void)user_data;
    ++g_capture_count;
    g_last_json = (payload_json != nullptr) ? payload_json : "";
    return g_sink_result;
}

void reset_capture(bool sink_result = true) {
    g_capture_count = 0;
    g_last_json.clear();
    g_sink_result = sink_result;
}

// Unity vanilla API 钩子（extern "C"：UnityDefaultTestRun 需外部符号，同 test_theme_progress 口径）
extern "C" void setUp(void) {
    reset_capture();
    dh_theme_state_set_sink(capture_sink, nullptr);
}

extern "C" void tearDown(void) {
    dh_theme_state_set_sink(nullptr, nullptr);   // 用例间隔离（默认零上报）
}

// ── AC107_13：上行载荷精确形状（与 server 拍平受理逐字同构）──────────────────

void test_AC107_13_report_payload_shape(void) {
    // 出口捕获点断言：整帧 JSON 恰为契约报文（type/theme_id 两键、值正确、无多余键）。
    TEST_ASSERT_TRUE(dh_send_theme_state("paopao"));
    TEST_ASSERT_EQUAL_INT(1, g_capture_count);
    TEST_ASSERT_EQUAL_STRING(R"({"type":"xiaozhi_theme_state","theme_id":"paopao"})",
                             g_last_json.c_str());
    // 逐键断言（防"恰含但顺序/转义差异"掩盖键值错误）：
    TEST_ASSERT_NOT_NULL(std::strstr(g_last_json.c_str(), R"("type":"xiaozhi_theme_state")"));
    TEST_ASSERT_NOT_NULL(std::strstr(g_last_json.c_str(), R"("theme_id":"paopao")"));

    // 换主题值：robot（theme.json meta.theme_id 自描述）。
    reset_capture();
    TEST_ASSERT_TRUE(dh_send_theme_state("robot"));
    TEST_ASSERT_EQUAL_STRING(R"({"type":"xiaozhi_theme_state","theme_id":"robot"})",
                             g_last_json.c_str());

    // 载荷构造单点直接断言（与发送路径同一构造函数）。
    char buf[DH_THEME_STATE_JSON_CAP];
    const size_t n = dh_theme_state_build_payload("paopao", buf, sizeof(buf));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_STRING(R"({"type":"xiaozhi_theme_state","theme_id":"paopao"})", buf);
    TEST_ASSERT_EQUAL_UINT(strlen(buf), n);
}

void test_AC107_13_report_rejects_invalid_id(void) {
    // 非法 theme_id（NULL/空串/超容）→ 载荷不出、零上报（不产出截断假 id 供服务端误采纳）。
    char buf[DH_THEME_STATE_JSON_CAP];
    TEST_ASSERT_EQUAL_UINT(0, dh_theme_state_build_payload(nullptr, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_UINT(0, dh_theme_state_build_payload("", buf, sizeof(buf)));
    std::string overlong(DH_THEME_STATE_ID_MAX + 1, 'x');
    TEST_ASSERT_EQUAL_UINT(0, dh_theme_state_build_payload(overlong.c_str(), buf, sizeof(buf)));
    // 缓冲不足 → 拒发（宁可不发不发截断帧）。
    char small[16];
    TEST_ASSERT_EQUAL_UINT(0, dh_theme_state_build_payload("paopao", small, sizeof(small)));

    reset_capture();
    TEST_ASSERT_FALSE(dh_send_theme_state(nullptr));
    TEST_ASSERT_FALSE(dh_send_theme_state(""));
    TEST_ASSERT_EQUAL_INT(0, g_capture_count);
}

// ── AC107_14：装载成功 / 热替换提交成功各触发一次上报 ─────────────────────────

void assert_source_contains(const char* rel_path, const char* needle, int min_count) {
    const std::string path = std::string(DH_MAIN_DIR) + rel_path;
    FILE* f = std::fopen(path.c_str(), "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path.c_str());
    std::string text;
    char chunk[4096];
    size_t got;
    while ((got = std::fread(chunk, 1, sizeof(chunk), f)) > 0) text.append(chunk, got);
    std::fclose(f);
    int count = 0;
    for (size_t pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1)) {
        ++count;
    }
    TEST_ASSERT_TRUE_MESSAGE(count >= min_count,
                             (path + " 缺少接线：" + needle).c_str());
}

void test_AC107_14_report_on_load_and_hotswap(void) {
    // 半动态：两事件各自经同一发送函数触发恰好一次上报（捕获计数）。
    // （事件①装载成功 / 事件②热替换提交成功在生产中分别由 EnsureLoaded / ReloadTheme
    //   成功点以同一实参 theme_loaded_id() 调用，见下方静态接线守护。）
    TEST_ASSERT_TRUE(dh_send_theme_state("paopao"));   // 事件①：装载成功
    TEST_ASSERT_TRUE(dh_send_theme_state("paopao"));   // 事件②：热替换提交成功
    TEST_ASSERT_EQUAL_INT(2, g_capture_count);
    TEST_ASSERT_EQUAL_STRING(R"({"type":"xiaozhi_theme_state","theme_id":"paopao"})",
                             g_last_json.c_str());

    // 静态接线守护（host 无法端到端驱动装载/热替换/hello）：
    //   ① EnsureLoaded 成功点与 ReloadTheme 成功点各调用一次上报（实参 theme_loaded_id()）；
    //   ② hello 完成（OnSessionOpened）接线经 DigitalHuman::loaded_theme_id() 调用上报。
    assert_source_contains("/digital_human/digital_human.cc",
                           "dh_send_theme_state(theme_loaded_id())", 2);
    assert_source_contains("/xiaozhi/xiaozhi_app.cc", "OnSessionOpened", 1);
    assert_source_contains("/xiaozhi/xiaozhi_app.cc",
                           "dh_send_theme_state(main_app_->digital_human()->loaded_theme_id())", 1);
}

// ── AC107_15：主题未装载 → 无上报 ─────────────────────────────────────────────

void test_AC107_15_no_theme_no_report(void) {
    // 未装载 = theme_loaded_id() 返回 NULL：发送函数对 NULL/空 id 不出帧（调用方传入即
    // "未装载不上报"的唯一形态；hello 时机同一实参，未装载时自然零上报）。
    TEST_ASSERT_FALSE(dh_send_theme_state(nullptr));
    TEST_ASSERT_FALSE(dh_send_theme_state(""));
    TEST_ASSERT_EQUAL_INT(0, g_capture_count);
}

// ── AC107_16：发送出口失败 → 仅告警、非阻塞 ──────────────────────────────────

void test_AC107_16_report_failure_nonblocking(void) {
    // 出口失败（通道未装配 / 传输失败）：返回 false、载荷已构造交付（出口自行告警），
    // 不崩溃不重试不缓存；装载流程不受影响（调用方忽略返回值）。
    reset_capture(/*sink_result=*/false);
    TEST_ASSERT_FALSE(dh_send_theme_state("paopao"));
    TEST_ASSERT_EQUAL_INT(1, g_capture_count);   // 失败也如实交付出口一次（不静默吞掉）
    TEST_ASSERT_EQUAL_STRING(R"({"type":"xiaozhi_theme_state","theme_id":"paopao"})",
                             g_last_json.c_str());

    // 失败后链路仍可用：出口恢复即正常上报（不断链）。
    reset_capture(/*sink_result=*/true);
    TEST_ASSERT_TRUE(dh_send_theme_state("robot"));
    TEST_ASSERT_EQUAL_INT(1, g_capture_count);

    // 出口未装配（生产装配点未注册前 / host 隔离态）：安全早退零上报。
    dh_theme_state_set_sink(nullptr, nullptr);
    reset_capture();
    TEST_ASSERT_FALSE(dh_send_theme_state("paopao"));
    TEST_ASSERT_EQUAL_INT(0, g_capture_count);
}

void run_tests(void) {
    RUN_TEST(test_AC107_13_report_payload_shape);
    RUN_TEST(test_AC107_13_report_rejects_invalid_id);
    RUN_TEST(test_AC107_14_report_on_load_and_hotswap);
    RUN_TEST(test_AC107_15_no_theme_no_report);
    RUN_TEST(test_AC107_16_report_failure_nonblocking);
}

}  // namespace

int main(void) {
    UNITY_BEGIN();
    run_tests();
    return UNITY_END();
}
