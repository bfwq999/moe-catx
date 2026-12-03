#ifndef APP_AUDIO_AFE_ASSEMBLY_CONFIG_H_
#define APP_AUDIO_AFE_ASSEMBLY_CONFIG_H_

// AFE 装配开关常量（header-only 纯逻辑、零 ESP 依赖 → host 单测直编，
// 与 barge_in_gate.h / tts_stop_gate.h 同纪律）。
//
// 20261203_disable-aec / F-30 · AC-203 用户裁定：会话上行彻底关闭 AEC 与 NS——
// 上行语音为「麦克风直通 + VAD 旁挂」，弱音节原样进入 opus 上行。依据：
//   1. moe 板软件参考时延校准在 64/80ms 间来回跳（相关仅 0.5~0.7）对齐不稳，
//      AEC 非线性残留压制把近端弱音节当残留回声削掉——真机实证「请关机」识别成
//      「关」，落盘 wav 中「请/机」被削到贴底噪（历史同源：mic 峰值 19456 →
//      AFE 输出只剩 1200~3000）；
//   2. 老固件（xiaozhi-esp32-embedded esp-moecat）探索实证：运行期会话上行期
//      disable_aec + ns_init=false 直通，弱音节原样进 opus，不丢字；
//   3. 20261128 半双工回退后播报期上行已暂停，会话聆听期扬声器安静无回声可消
//      ——AEC 在当前架构下只剩削声副作用。
//
// 已知影响（裁定接受，登记待后续独立需求处置）：music 播放态 AFE barge-in
// （enable_wakenet=true）失去消回声——wakenet 直接吃裸麦信号，大音量音乐下
// 致聋/误触发风险回归（20261122_music-afe-bargein 方案的增益失效）。
//
// 回退方式：常量翻回 true 即恢复既有行为（aec_mode/aec_nlp_level 配置结构保留）。

namespace app {

// AEC 回声消除：恒关闭（不随 has_reference 变化）。
inline constexpr bool kAfeAecEnabled = false;

// NS 噪声抑制：恒关闭（与老固件 ns_init=false 同参；此前实现即未启用，
// 本常量将其显式化承载，AC-203 断言口径）。
inline constexpr bool kAfeNsEnabled = false;

}  // namespace app

#endif  // APP_AUDIO_AFE_ASSEMBLY_CONFIG_H_
