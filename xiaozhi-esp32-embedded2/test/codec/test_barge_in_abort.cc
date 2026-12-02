/* test_barge_in_abort.cc — F-18（full-duplex-voice）设备侧播放期 barge-in 打断判定
 * host 单测（T-20 / AC-101；20261122_vadnet-bargein 增补 VadEdgeDebouncer 去抖用例；
 * 20261123_bargein-echo-gate 增补 AEC 不可信静默窗 / feed 丢旧禁打断 / 饱和单条件用例；
 * 20261125_afe-wake-bargein / T63 将 ShouldTriggerBargeIn 首参由 VAD 起音改写为唤醒词
 * 命中（AC-168 门控语义登记），门控断言与三道 VAD 防线用例原样保留）。
 *
 * 覆盖对象：main/xiaozhi/include/barge_in_gate.h 的
 *   · app::ShouldTriggerBargeIn ——打断判定（唤醒词命中 + 播放中 + 本轮未触发，叠加
 *     AEC 不可信静默窗 / feed 丢旧禁打断）；
 *   · app::BargeInBlockedByMicSaturation ——麦克风饱和守卫（峰值单条件，AC-147）；
 *   · app::VadEdgeDebouncer     ——VAD 起音去抖（连续 N 帧才确认起音；20261125_vad-bargein-cleanup
 *     起 VAD 完全退出打断链路——应用层无 VAD 回调，本类仅服务引擎内部处理与既有单测，AC-168）。
 * ——生产代码与本测试**共用同一份判定**（避免测试与真实路径漂移）。
 *
 * 判定语义（五道门，缺一不可）：
 *   wake_detected           ：AFE 内置 wakenet 在消回声后信号检出唤醒词命中
 *                             （20261125_afe-wake-bargein 起取代 VAD 起音作打断触发源）；
 *   playing                 ：当前确在播音频（思考期静音期不该打断）；
 *   !already_triggered      ：本轮播报至多打断一次（防 abort 风暴）；
 *   !in_aec_distrust_window ：播放开始后 AEC 收敛静默窗（AC-145）内不打断；
 *   !afe_feed_overflow_recent：监测窗内 feed 超限丢旧（mic/参考对齐不可信）不打断（AC-146）。
 *
 * AC-168：三道 VAD 误打断防线（AC-145/146/147）对唤醒词路径的适用性由设计决策条目登记；
 * 本 host 门控用例保持既有断言不弱化，T64 首参已正式改名 wake_detected。
 *
 * AC-149 不回归：VAD 误打断三道门纯函数（AC-145/146/147）与既有 host 用例全部保留，
 * 不因触发源改写而删改；本用例集即该不回归的守护（T67 补锚点）。
 *
 * host 纯逻辑测试（PC gcc/cmake + Unity + CTest），不依赖 ESP-IDF / 硬件。
 */
#include <cassert>

#include "barge_in_gate.h"

namespace {

static void test_barge_in_trigger_by_wake() {
    using app::ShouldTriggerBargeIn;
    // AC-101 主路径：播放期 + 唤醒词命中 + 本轮未触发 + 非 AEC 不可信窗 + 无 feed 丢旧 ⇒ 打断。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == true);
    // 未在播音频（思考期 / 空闲）：不打断（无回声可打，也不该打断 LLM 输出）。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/false,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
    // 唤醒词未命中（仅噪声 / 回声残留，VAD 起音不再作触发源）：不打断。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/false, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
    // 本轮已打断过：不再重复触发（防 abort 风暴）。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/true,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
    // 三条件同时不满足的组合。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/false, /*playing=*/false,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
    assert(ShouldTriggerBargeIn(/*wake_detected=*/false, /*playing=*/true,
                                /*already_triggered=*/true,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/false,
                                /*already_triggered=*/true,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == false);
}

// AC-145（20261123_bargein-echo-gate）：AEC 收敛静默窗——播放开始后窗内不打断。
static void test_barge_in_aec_distrust_window() {
    using app::ShouldTriggerBargeIn;
    // AC-145 窗内唤醒：即便唤醒词命中、在播、未触发过，也不打断（宁漏勿误）。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/true,
                                /*afe_feed_overflow_recent=*/false) == false);
    // AC-144 应用层联动语义：播放开始清未消费唤醒标志（wake_detected=false）⇒ 不打断。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/false, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/true,
                                /*afe_feed_overflow_recent=*/false) == false);
    // 窗满恢复：其余条件齐备即照常打断。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == true);
}

// AC-146（20261123_bargein-echo-gate）：feed 超限丢旧禁打断——丢帧 ⇒ mic/参考对齐不可信。
static void test_barge_in_feed_overflow_block() {
    using app::ShouldTriggerBargeIn;
    // 监测窗内 feed 超限丢旧计数增长：丢弃当次唤醒命中（AEC 输出不可信）。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/true) == false);
    // 静默窗与丢旧两道门同时命中：仍不打断。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/true,
                                /*afe_feed_overflow_recent=*/true) == false);
    // 计数稳定（无新丢旧）：恢复判定。
    assert(ShouldTriggerBargeIn(/*wake_detected=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false) == true);
}

static void test_vad_edge_debouncer() {
    using app::VadEdgeDebouncer;
    using Edge = VadEdgeDebouncer::Edge;
    // 去抖窗（3 帧）内单帧/不连续起音不确认：噪声瞬态、削波残留单帧尖峰过不了窗。
    VadEdgeDebouncer d(3);
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(false) == Edge::kNone);  // 静音打断累计
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(true) == Edge::kNone);   // 累计 2 帧 < 3：未确认
    assert(d.consecutive() == 2);
    assert(d.Feed(false) == Edge::kNone);
    assert(d.consecutive() == 0);          // 静音清零重计
    // 连续 3 帧 VAD_SPEECH：第 3 帧确认 kStart。
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(true) == Edge::kStart);  // 真人插话（≥180ms）确认起音
    assert(d.speaking() == true);
    // 持续说话态不再重复发 kStart（barge-in 靠 already_triggered 防重复，此处只保证边沿语义）。
    assert(d.Feed(true) == Edge::kNone);
    // 确认后静音：立即 kStop（止音不去抖，及时撤销未消费的起音标志）。
    assert(d.Feed(false) == Edge::kStop);
    assert(d.speaking() == false);
    // 止音后再次去抖：从零累计。
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(true) == Edge::kNone);
    assert(d.Feed(true) == Edge::kStart);
    // Reset 清半程累计与持续态。
    d.Reset();
    assert(d.speaking() == false && d.consecutive() == 0);
    assert(d.Feed(true) == Edge::kNone);  // Reset 后需重新走满去抖窗
    // min_speech_frames 钳制（0/负值 → 至少 1 帧）：单帧即确认。
    VadEdgeDebouncer d1(0);
    assert(d1.Feed(true) == Edge::kStart);
    VadEdgeDebouncer d2(-5);
    assert(d2.Feed(true) == Edge::kStart);
}

static void test_barge_in_saturation_guard() {
    using app::BargeInBlockedByMicSaturation;
    // AC-147（20261123_bargein-echo-gate）判据收紧为单条件：近批 mic 峰值 ≥
    // kSaturationPeakFloor 即拦截——真机实证（2026-11-23 20:37）24dB 模拟降档后
    // 回声仍近饱和（峰值 32768）而削波占比 <3‰ 溜过旧双条件，导致播报被误打断。
    // 回声饱和场景：峰值顶满 ⇒ 拦截（削波占比不再参与判定，仅作诊断口径）。
    assert(BargeInBlockedByMicSaturation(/*batch_peak=*/32767) == true);
    assert(BargeInBlockedByMicSaturation(/*batch_peak=*/32767) == true);  // 旧"占比 0 放行"场景改拦截
    // 阈值边界（≥ 语义）。
    assert(BargeInBlockedByMicSaturation(30000) == true);
    // 峰值未到饱和临界（真人近讲 ×4 数字增益后 ≈ 28000）：不拦截。
    assert(BargeInBlockedByMicSaturation(28000) == false);
    // 双低（正常语音 / 静音）：不拦截。
    assert(BargeInBlockedByMicSaturation(10000) == false);
    assert(BargeInBlockedByMicSaturation(0) == false);
}

// AC-165（20261124_self-echo-loop）：回声相关守卫第六道闸——起音批次 mic×参考
// 归一化互相关峰值 ≥ kEchoCorrBlockThreshold 即判回声残留、拦截不打断；
// 无板级信号（峰值=0，如非 AEC 板 / 无参考）语义＝放行、既有五道门零变更。
static void test_barge_in_echo_corr_guard() {
    using app::ShouldTriggerBargeIn;
    // 回声残留场景：相关峰值 0.6（真机校准实测回声区间 0.31~0.76）⇒ 拦截。
    assert(ShouldTriggerBargeIn(/*vad_speaking=*/true, /*playing=*/true,
                                /*already_triggered=*/false,
                                /*in_aec_distrust_window=*/false,
                                /*afe_feed_overflow_recent=*/false,
                                /*echo_corr_peak=*/0.6f) == false);
    // 阈值边界（≥ 语义）：0.5 ⇒ 拦截。
    assert(ShouldTriggerBargeIn(true, true, false, false, false, 0.5f) == false);
    // 真人语音与播放参考不相关（相关峰值 0.3，低于阈值）：照常打断。
    assert(ShouldTriggerBargeIn(true, true, false, false, false, 0.3f) == true);
    // 无板级信号（峰值 0）：等同既有五道门语义，放行路径不受影响。
    assert(ShouldTriggerBargeIn(true, true, false, false, false, 0.0f) == true);
    // 第六道闸与静默窗同时命中：仍不打断（门序无关，缺一不可）。
    assert(ShouldTriggerBargeIn(true, true, false, true, false, 0.3f) == false);
}

}  // namespace

// Unity 框架桩（本测试用纯 assert + main，不依赖 Unity 运行时；unity.c 以 C 链接引用，
// 故必须以 extern "C" 提供，否则 C++ 名字改编后与 unity.c 的引用符号不匹配 → 链接失败）。
extern "C" {
void setUp(void) {}
void tearDown(void) {}
}

int main() {
    test_barge_in_trigger_by_wake();
    test_barge_in_aec_distrust_window();   // AC-145 / AC-144（20261123_bargein-echo-gate）
    test_barge_in_feed_overflow_block();   // AC-146（20261123_bargein-echo-gate）
    test_vad_edge_debouncer();
    test_barge_in_saturation_guard();      // AC-147（20261123_bargein-echo-gate）
    test_barge_in_echo_corr_guard();       // AC-165（20261124_self-echo-loop）
    return 0;
}
