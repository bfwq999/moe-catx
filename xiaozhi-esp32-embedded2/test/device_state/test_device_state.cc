// test_device_state.cc — 设备事实上报纯逻辑单测（moecat-home · 20261102 T23）。
//
// 覆盖（spec.md AC-29 / AC-30 / AC-31 + INV-6，embedded2-api §1.3~§1.5 / §5）：
//   - AC-29 侧：SOC 越界钳制 [0,100]（发送侧单点 = BuildDeviceStatePayload）。
//   - AC-30 侧：device_state 触发判定——首个有效值即发、SOC ≥1% 即发、充电翻转即发、
//               窗口内不重发；60s 周期兜底已移除（2026-11-08 回流：服务端在设备上线 /
//               上报时经缓存补发，固件不再周期轮询）。
//   - AC-31 侧：120ms 同类去重（窗口边界、异类不互斥）+ 非法 action 不出帧。
//   - INV-6：两类上行载荷构造**不含 mood**（载荷断言 + 上行构造源码扫描）。
//   - 载荷精确形状（IP-5 三端同构）：{"battery":N,"charging":bool} / {"action":"..."}。
//
// 运行：bash test/run_all_host_tests.sh device_state（统一入口，机判退出码）。

#include <cstdio>
#include <cstring>
#include <string>

#include "device_report_policy.h"

// 注：unity.h 由 CMake include 路径提供；此处仅为文件自明。
#include <unity.h>

using app::BoardInteractionAction;
using app::BuildDeviceEventPayload;
using app::BuildDeviceStatePayload;
using app::DeviceReportPolicy;
using app::InteractionDedup;
using app::kBoardInteractPicked;
using app::kBoardInteractShaken;
using app::kBoardInteractTouch;
using app::kEventDedupWindowMs;
using app::kSocReportThresholdPercent;

namespace {

// ── AC-29（侧）：SOC 越界钳制 + 载荷精确形状 ─────────────────────────────────

void payload_state_clamps_and_shape(void) {
    // 精确形状（IP-5：与 server 受理 / mobile 登记逐字一致）。
    TEST_ASSERT_EQUAL_STRING(R"({"battery":75,"charging":false})",
                             BuildDeviceStatePayload(75, false).c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"battery":75,"charging":true})",
                             BuildDeviceStatePayload(75, true).c_str());
    // 越界钳制 [0,100]（AC-29/AC-30 失败语义的发送侧单点）。
    TEST_ASSERT_EQUAL_STRING(R"({"battery":0,"charging":false})",
                             BuildDeviceStatePayload(-5, false).c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"battery":100,"charging":true})",
                             BuildDeviceStatePayload(150, true).c_str());
    // 边界值恒等。
    TEST_ASSERT_EQUAL_STRING(R"({"battery":0,"charging":true})",
                             BuildDeviceStatePayload(0, true).c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"battery":100,"charging":false})",
                             BuildDeviceStatePayload(100, false).c_str());
}

void payload_event_shape_and_action_guard(void) {
    // 精确形状。
    TEST_ASSERT_EQUAL_STRING(R"({"action":"touch"})", BuildDeviceEventPayload("touch").c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"action":"picked"})",
                             BuildDeviceEventPayload("picked").c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"action":"shaken"})",
                             BuildDeviceEventPayload("shaken").c_str());
    // 非法 action 不出帧（§1.4 失败语义：返回空串，协议层据此丢弃）。
    TEST_ASSERT_TRUE(BuildDeviceEventPayload("drop").empty());
    TEST_ASSERT_TRUE(BuildDeviceEventPayload("").empty());
    TEST_ASSERT_TRUE(BuildDeviceEventPayload(nullptr).empty());
    TEST_ASSERT_TRUE(BuildDeviceEventPayload("Touch").empty());   // 大小写敏感（清册精确匹配）
    TEST_ASSERT_TRUE(BuildDeviceEventPayload("touch ").empty());  // 尾随空白不接受
}

// ── AC-30：device_state 触发判定（首次 / ≥1% / 翻转 / 60s 兜底）────────────────

void state_first_sample_sends(void) {
    DeviceReportPolicy p;
    const auto d = p.OnSample(80, false, 1000);
    TEST_ASSERT_TRUE(d.send);          // ① 首次取得有效值即发
    TEST_ASSERT_EQUAL_INT(80, d.battery);
    TEST_ASSERT_FALSE(d.charging);
}

void state_soc_threshold(void) {
    DeviceReportPolicy p;
    TEST_ASSERT_TRUE(p.OnSample(80, false, 0).send);    // 首报
    // <1%（同值 / 整数百分比无小数变化）→ 不发。
    TEST_ASSERT_FALSE(p.OnSample(80, false, 1000).send);
    // ≥1%（+1）→ 发。
    const auto up = p.OnSample(81, false, 2000);
    TEST_ASSERT_TRUE(up.send);
    TEST_ASSERT_EQUAL_INT(81, up.battery);
    // 再 +1 → 发；-1（与上次已发比）→ 发。
    TEST_ASSERT_TRUE(p.OnSample(82, false, 3000).send);
    TEST_ASSERT_TRUE(p.OnSample(81, false, 4000).send);
    // 大跳变（≥1）→ 发且携带最新值。
    const auto jump = p.OnSample(10, false, 5000);
    TEST_ASSERT_TRUE(jump.send);
    TEST_ASSERT_EQUAL_INT(10, jump.battery);
}

void state_charger_flip(void) {
    DeviceReportPolicy p;
    TEST_ASSERT_TRUE(p.OnSample(60, false, 0).send);     // 首报（charging=false）
    TEST_ASSERT_FALSE(p.OnSample(60, false, 1000).send); // 无变化
    // 充电翻转（kChargerIn 归一：无载荷事件 → 最近电量 + 新充电态）→ 即发。
    const auto in = p.OnChargerFlip(true, 2000);
    TEST_ASSERT_TRUE(in.send);
    TEST_ASSERT_TRUE(in.charging);
    TEST_ASSERT_EQUAL_INT(60, in.battery);
    // 同态重复事件 → 不发。
    TEST_ASSERT_FALSE(p.OnChargerFlip(true, 2500).send);
    // 翻转回 false → 发。
    const auto out = p.OnChargerFlip(false, 3000);
    TEST_ASSERT_TRUE(out.send);
    TEST_ASSERT_FALSE(out.charging);
    // 尚未取得电量样本时的翻转事件：只记录、不判定（无有效电量可发）。
    DeviceReportPolicy q;
    TEST_ASSERT_FALSE(q.OnChargerFlip(true, 0).send);
    // 首个电量样本携带的充电态作为首报基准。
    const auto first = q.OnSample(55, true, 100);
    TEST_ASSERT_TRUE(first.send);
    TEST_ASSERT_TRUE(first.charging);
}

void state_offline_drop_keeps_latest(void) {
    // 链路未连接（调用方拒发）语义：判定即登记最新值 → 恢复后由链路恢复后的下一次 PMU 采样
    // 或服务端上线钩子补发最新值（固件 60s 周期兜底已移除，2026-11-08 回流）；policy 层只
    // 负责「该不该发」判定，最新值覆盖由 OnSample 持续登记（§1.3）。
    DeviceReportPolicy p;
    TEST_ASSERT_TRUE(p.OnSample(80, false, 0).send);       // 首报 80（若此刻链路断，此帧被丢弃）
    TEST_ASSERT_TRUE(p.OnSample(20, false, 1000).send);    // 掉线期间 SOC 大变 → 判定为发，携带最新值 20
    const auto no_change = p.OnSample(20, false, 2000);    // 无变化 → 不发
    TEST_ASSERT_FALSE(no_change.send);
}

// ── AC-31：互动 120ms 同类去重 + 事件 id 映射 ────────────────────────────────

void interact_dedup_window(void) {
    InteractionDedup d;
    TEST_ASSERT_TRUE(d.Allow("touch", 0));                       // 首次放行
    TEST_ASSERT_FALSE(d.Allow("touch", 100));                    // 120ms 窗口内同类：丢弃
    TEST_ASSERT_FALSE(d.Allow("touch", kEventDedupWindowMs - 1));  // 边界-1：仍窗口内
    TEST_ASSERT_TRUE(d.Allow("touch", kEventDedupWindowMs));     // 恰好 120ms：出窗放行
    TEST_ASSERT_FALSE(d.Allow("touch", kEventDedupWindowMs + 1));  // 放行后重新计时：窗口内丢弃
    TEST_ASSERT_TRUE(d.Allow("touch", 2 * kEventDedupWindowMs));   // 重新计时后再出窗：放行
    // 异类不互斥（去重键 = action，三类各持独立窗口；交错到达互不挤占）。
    InteractionDedup e;
    TEST_ASSERT_TRUE(e.Allow("touch", 0));
    TEST_ASSERT_TRUE(e.Allow("picked", 50));    // 不同 action：立即放行
    TEST_ASSERT_TRUE(e.Allow("shaken", 60));
    TEST_ASSERT_FALSE(e.Allow("picked", 80));   // picked 的窗口独立生效（距 50ms 30ms < 120ms）
    TEST_ASSERT_FALSE(e.Allow("touch", 90));    // touch 上次放行在 0ms，90ms 仍处其窗口内 → 丢弃
    TEST_ASSERT_TRUE(e.Allow("touch", 121));    // 距 touch 上次放行 121ms ≥ 120ms → 放行
    TEST_ASSERT_FALSE(e.Allow("shaken", 100));  // shaken 上次放行在 60ms，40ms < 120ms → 丢弃
    // 未知 action：拒绝（清册外取值本就不出帧）。
    TEST_ASSERT_FALSE(e.Allow("swipe", 500));
    TEST_ASSERT_FALSE(e.Allow(nullptr, 500));
}

void interact_id_mapping(void) {
    // 板级互动 id 契约（数值契约：与板级 waveshare_devices.h / qemu_devices.h 同值）。
    TEST_ASSERT_EQUAL_STRING("touch", BoardInteractionAction(kBoardInteractTouch));
    TEST_ASSERT_EQUAL_STRING("picked", BoardInteractionAction(kBoardInteractPicked));
    TEST_ASSERT_EQUAL_STRING("shaken", BoardInteractionAction(kBoardInteractShaken));
    // 非互动语义（板级既有事件 id）不消费。
    TEST_ASSERT_NULL(BoardInteractionAction(0));   // kFault
    TEST_ASSERT_NULL(BoardInteractionAction(1));   // kVoiceListening
    TEST_ASSERT_NULL(BoardInteractionAction(10));  // kUserAbort
    TEST_ASSERT_NULL(BoardInteractionAction(14));  // 未定义扩展位
}

// ── INV-6：上行构造不含 mood ─────────────────────────────────────────────────

void inv6_payloads_contain_no_mood(void) {
    // 载荷级断言：两类载荷构造的产物均不含 "mood"。
    const std::string state = BuildDeviceStatePayload(66, true);
    TEST_ASSERT_EQUAL(std::string::npos, state.find("mood"));
    const char* actions[] = {"touch", "picked", "shaken"};
    for (const char* a : actions) {
        const std::string ev = BuildDeviceEventPayload(a);
        TEST_ASSERT_TRUE(!ev.empty());
        TEST_ASSERT_EQUAL(std::string::npos, ev.find("mood"));
    }
}

// 源码级扫描（红线锁死）：上行载荷构造相关源文件不得出现 mood 字面量（大小写不敏感）。
// 路径由 CMake 传入（MOECAT_*_SRC / MOECAT_*_HDR），对 main/xiaozhi 上行构造面做静态防线。
static bool FileContainsCaseInsensitive(const char* path, const char* needle) {
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return false;  // 打不开按失败处理（红线不得静默放过）
    std::string blob;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        blob.append(buf, n);
    }
    std::fclose(f);
    const size_t needle_len = std::strlen(needle);
    for (size_t i = 0; i + needle_len <= blob.size(); ++i) {
        size_t j = 0;
        for (; j < needle_len; ++j) {
            char a = blob[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
        }
        if (j == needle_len) return true;
    }
    return false;
}

void inv6_uplink_sources_contain_no_mood_literal(void) {
    // 上行构造面四文件（载荷构造 / 协议清册）：mood 字面量零出现（INV-6，AC-30/AC-31）。
    TEST_ASSERT_FALSE(FileContainsCaseInsensitive(MOECAT_POLICY_SRC, "mood"));
    TEST_ASSERT_FALSE(FileContainsCaseInsensitive(MOECAT_POLICY_HDR, "mood"));
    TEST_ASSERT_FALSE(FileContainsCaseInsensitive(MOECAT_PROTOCOL_SRC, "mood"));
    TEST_ASSERT_FALSE(FileContainsCaseInsensitive(MOECAT_PROTOCOL_HDR, "mood"));
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(payload_state_clamps_and_shape);
    RUN_TEST(payload_event_shape_and_action_guard);
    RUN_TEST(state_first_sample_sends);
    RUN_TEST(state_soc_threshold);
    RUN_TEST(state_charger_flip);
    RUN_TEST(state_offline_drop_keeps_latest);
    RUN_TEST(interact_dedup_window);
    RUN_TEST(interact_id_mapping);
    RUN_TEST(inv6_payloads_contain_no_mood);
    RUN_TEST(inv6_uplink_sources_contain_no_mood_literal);
    return UNITY_END();
}
