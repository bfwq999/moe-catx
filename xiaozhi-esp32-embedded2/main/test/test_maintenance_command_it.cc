// 20261202_device-info-align 第二轮：维护命令帧契约 QEMU 集成测试（ota IT-20 / device-reset IT-1）。
// 装配同构：真实 MessageChannel 订阅分发 + 真实载荷纯函数；设备执行副作用（刷写/清分区/重启）
// 在真机联调轮验证，QEMU 下只判可判定的帧契约与帧序（如实标注执行策略）。
#include <unity.h>

#include <string>

#include "message_channel.h"
#include "ota_report_policy.h"
#include "reset_report_policy.h"

namespace {
int g_ota_count = 0;
int g_reset_count = 0;
std::string g_last_type;
std::string g_last_payload;
}

// setUp/tearDown 由本测试组件统一入口文件提供（避免多重定义）。
extern "C" void test_ota_trigger_subscribe_and_result_contract(void) {
    framework::message::MessageChannel& ch = framework::message::MessageChannel::Instance();
    TEST_ASSERT_EQUAL(ESP_OK, ch.Subscribe("ota_trigger", [](const framework::message::IncomingMessage&) {
        g_ota_count++;
        g_last_payload = app::BuildOtaTriggerResult(true);
    }));
    ch.Send("ota_trigger", "{}");
    TEST_ASSERT_EQUAL(1, g_ota_count);
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"accepted\"}", g_last_payload.c_str());
    TEST_ASSERT_EQUAL_STRING("{\"stage\":\"downloading\",\"progress\":40}",
                             app::BuildOtaProgress("downloading", 40).c_str());
}

extern "C" void test_factory_reset_subscribe_and_result_contract(void) {
    framework::message::MessageChannel& ch = framework::message::MessageChannel::Instance();
    TEST_ASSERT_EQUAL(ESP_OK, ch.Subscribe("factory_reset", [](const framework::message::IncomingMessage&) {
        g_reset_count++;
        g_last_payload = app::BuildFactoryResetResult(true);
    }));
    ch.Send("factory_reset", "{}");
    TEST_ASSERT_EQUAL(1, g_reset_count);
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"accepted\"}", g_last_payload.c_str());
}

// 由 test_dh_render_preview_qemu.cc 的统一 app_main 调用（本测试组件仅一个 app_main）。
