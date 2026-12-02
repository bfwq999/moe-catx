#ifndef APP_XIAOZHI_BARGUE_IN_GATE_H_
#define APP_XIAOZHI_BARGUE_IN_GATE_H_

// 播放期 barge-in 打断判定（F-18 / 20261114_full-duplex-voice · T-20）。
//
// header-only 纯逻辑、零 ESP / FreeRTOS 依赖 → 可由 host 单测直接编译，
// 且**生产代码与测试共用同一份判定**（避免测试与真实路径漂移）。
//
// 五道门缺一不可（20261123_bargein-echo-gate 由三条件扩为五道门）：
//   1. wake_detected：AFE 内置 wakenet 检出用户唤醒词命中（**消回声后**的信号，噪声/回声误触
//      已被 AEC 滤除）（20261125_afe-wake-bargein 起取代 VAD 起音作打断触发源）；
//      ——应用层联动（AC-144）：播放开始瞬间清未消费唤醒标志，唤醒命中须发生在播放期间；
//   2. playing：当前确在播音频（思考期静音期无回声可打，也不该打断）；
//   3. !already_triggered：本轮播报尚未触发过打断（每轮至多一次，防 abort 风暴）；
//   4. !in_aec_distrust_window（AC-145）：播放开始后 AEC 收敛静默窗内不打断——
//      起播初期参考校准未收敛 / I2S 通路启停瞬态，AEC 对齐不可信，残留易误触发
//      （真机实证：首断距 sentence_start 仅 58ms）；宁漏勿误，窗内靠唤醒词路径；
//   5. !afe_feed_overflow_recent（AC-146）：监测窗内 AFE feed 超限丢旧 → mic 与参考
//      时序错位、AEC 输出不可信 → 丢弃当次起音（真机实证：播报期丢旧累计 64 次）。

namespace app {

// AC-145：AEC 收敛静默窗时长（ms，U-1 初值 1500，真机联调可调）——覆盖参考校准
// 冷却（board-moe AC-25 起播 2s 只观测）与 AEC 自适应滤波适应期。
inline constexpr int kAecConvergenceSilenceMs = 1500;

// ── 回声相关守卫（20261124_self-echo-loop · 第六道闸）──
//
// 背景（真机复盘 2026-11-24 20:49）：播报期 AEC 残留峰值 25984 < 饱和拦截线
// kSaturationPeakFloor(30000) 放行 → abort 自己的播报；同轮另两次被拦（27164/32768）
// ——回声峰值就在饱和临界线上下波动，幅值单判据不稳定。判据原理：回声残留与播放
// 参考高度相关（板级校准实测 0.31~0.76），真人语音与参考不相关——比幅值判据稳定，
// 且对整个播报期有效（AC-145 静默窗只覆盖起播 1.5s）。
//
// 信号源（board-moe AC-26 对端）：板级暴露「最近批次 mic×参考归一化互相关峰值」
// 查询（复用 CalibrateRefDelay 既有互相关计算）；无板级信号（非 AEC 板 / 无参考）
// 时调用方传 0 → 语义＝放行，既有五道门零变更。
inline constexpr float kEchoCorrBlockThreshold = 0.5f;  // 相关峰值拦截阈值（DEC-3 已裁定，
                                                        // 与 board-moe kRefCalAcceptCorr=0.50 同源口径）

inline bool ShouldTriggerBargeIn(bool wake_detected, bool playing, bool already_triggered,
                                 bool in_aec_distrust_window, bool afe_feed_overflow_recent,
                                 float echo_corr_peak = 0.0f) {
    if (!playing || already_triggered) {
        return false;
    }
    if (in_aec_distrust_window) {       // AC-145：静默窗内不打断
        return false;
    }
    if (afe_feed_overflow_recent) {     // AC-146：feed 丢旧期间 AEC 不可信
        return false;
    }
    if (echo_corr_peak >= kEchoCorrBlockThreshold) {  // AC-165：回声残留（与参考高度相关）
        return false;
    }
    return wake_detected;
}

// ── 麦克风饱和守卫（20261122_echo-clipping · 回声误打断第二道防线）──
//
// 背景（真机复盘 2026-11-22 20:56）：播报期扬声器声音串进 MIC，ES7210 模拟增益（37.5dB
// 顶格）把回声打到**模拟饱和**（增益前峰值=32768）——AEC 是线性自适应滤波，对削波产生的
// 非线性失真残留消不干净，vadnet 在残留上持续报起音（192ms 内建去抖也拦不住持续性残留）
// → 误打断。去抖只防瞬态尖峰，防不了持续回声残留；「模拟级饱和」本身即 VAD 输入不可信的
// 直接判据。
//
// 判据（AC-147 · 20261123_bargein-echo-gate 收紧为**单条件**）：
//   近批原始 mic 峰值 ≥ kSaturationPeakFloor 即拦截。真机实证（2026-11-23 20:37）：
//   播报期模拟增益已降档 24dB，回声仍近饱和（增益前峰值 28672、×4 数字增益后 32768）
//   而削波占比 <3‰——旧「峰值且占比」双条件被近饱和残留溜过，播报被误打断；近饱和
//   本身即 VAD 输入不可信判据，不再要求削波占比同时满足。真人近讲峰值口径 ≈28000
//   留约 7% 余量（宁漏勿误沿 20261122 口径；误拦极大声真人可后续另立复合判据）。
//   kSaturationClippedPermille / kClipSampleLevel 保留作调用方诊断日志口径。
//
// 拦截语义：丢弃本次起音（不清 barge_in_triggered_），饱和缓解后 vadnet 若持续检出真人
// 语音会重新置起音——宁漏勿误（误打断会整句丢弃播报，漏打断仅少一次快捷打断）。
inline constexpr int kSaturationPeakFloor = 30000;       // 峰值饱和临界（数字增益后口径）
inline constexpr int kSaturationClippedPermille = 30;    // 诊断口径：削波样本占比下限（‰）
inline constexpr int kClipSampleLevel = 32700;           // 诊断口径：单样本削波判定电平

inline bool BargeInBlockedByMicSaturation(int batch_peak) {
    return batch_peak >= kSaturationPeakFloor;
}

// ── VAD 起音去抖（20261122_vadnet-bargein · 方案 A）──
//
// 背景：WebRTC VAD（及 vadnet 的原始帧级输出）对削波残留/突发噪声会报单帧 VAD_SPEECH，
// 旧实现单帧边沿即置 barge_in_pending_ → 噪声误打断播报（真机复盘：播报期 MIC 削波 32768，
// AEC 非线性残留单帧起音即 abort）。真人插话持续时长必然远超 180ms，噪声瞬态过不了去抖窗。
//
// 语义：
//   · Feed(vad_speech_now) 每帧调用；连续累计 >= min_speech_frames 帧 VAD_SPEECH 才发
//     kStart 边沿（去抖窗内任意一帧 SILENCE 即清零重计）；
//   · kStop 边沿**立即**发（不去抖）：本类为引擎内部通用去抖逻辑，边沿消费方由调用方决定
//     （20261125_vad-bargein-cleanup 起应用层已不订阅 VAD 回调，止音不再参与打断——AC-168）；
//   · header-only 纯逻辑、零 ESP / FreeRTOS 依赖 → host 单测直编（与本判定同文件纪律）。
class VadEdgeDebouncer {
public:
    enum class Edge { kNone, kStart, kStop };

    explicit VadEdgeDebouncer(int min_speech_frames)
        : min_speech_frames_(min_speech_frames < 1 ? 1 : min_speech_frames) {}

    Edge Feed(bool vad_speech_now) {
        if (vad_speech_now) {
            if (speaking_) {
                return Edge::kNone;  // 已在说话持续态：无新边沿
            }
            if (++consecutive_ >= min_speech_frames_) {
                speaking_ = true;
                return Edge::kStart;  // 去抖窗走满：确认起音
            }
            return Edge::kNone;  // 去抖窗内：继续观望
        }
        consecutive_ = 0;  // 静音帧打断累计
        if (speaking_) {
            speaking_ = false;
            return Edge::kStop;
        }
        return Edge::kNone;
    }

    // 会话边界复位（如采集排空 / AFE Reset 后调用，丢弃窗内半程累计）。
    void Reset() {
        consecutive_ = 0;
        speaking_ = false;
    }

    // 按运行时 VAD 源调整去抖窗（20261122_vadnet-bargein）：vadnet 神经 VAD 自带
    // min_speech_ms（192ms）内建去抖，引擎层窗收窄到 1 帧避免双重延迟；WebRTC VAD
    // 无内建去抖，维持 3 帧。
    void SetMinSpeechFrames(int frames) {
        min_speech_frames_ = frames < 1 ? 1 : frames;
    }
    int min_speech_frames() const { return min_speech_frames_; }

    // 当前是否处于（去抖确认后的）说话持续态。
    bool speaking() const { return speaking_; }
    // 去抖窗内已连续累计的起音帧数（未确认时用于诊断日志）。
    int consecutive() const { return consecutive_; }

private:
    int min_speech_frames_;        // 确认起音所需的连续 VAD_SPEECH 帧数（≥1，可运行期调整）
    int consecutive_ = 0;          // 连续 VAD_SPEECH 累计（未确认阶段）
    bool speaking_ = false;        // 已确认的说话持续态
};

}  // namespace app

#endif  // APP_XIAOZHI_BARGUE_IN_GATE_H_
