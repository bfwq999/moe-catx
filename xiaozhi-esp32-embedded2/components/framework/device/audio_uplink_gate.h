#pragma once
/* audio_uplink_gate.h — 上行抑制门控（20261128 回退口径：播报期半双工 + 思考期上行）。
 *
 * 纯决策逻辑、零硬件依赖：决定某音频帧是否因「真在播音频 / 上行暂停」而丢弃采集（半双工），
 * 抽离为纯函数以便 host ctest 验证，生产侧 xiaozhi_app.cc 与测试共用同一事实源。
 *
 * 关键语义（20261128_speaking-half-duplex-wake / AC-170、AC-171）：
 *  · 播报期（playing=true，扬声器实际出声）无条件抑制上行，不论板型/AEC 能力——F-18 的
 *    「AEC 板持续上行 + barge-in」已撤销，根因是软件参考回环对不齐、AEC 消掉近端唤醒词。
 *  · 思考期（playing=false，服务端未返回音频）放行上行，支持用户插话打断在途 LLM。
 *  · aec_capable 参数保留仅为签名兼容（历史调用点），决策不再使用；新调用点恒传 false。
 */
namespace framework {

// 返回 true 表示该帧应被抑制上行（丢弃采集）；false 表示持续上行。
//  · playing：扬声器是否**实际在播音频**（不含仅置位 speaking 的思考期静音）。
//  · uplink_paused：显式上行暂停（如手动模式）。
//  · aec_capable：历史参数、决策忽略（保留签名为兼容，新调用点恒传 false）。
inline bool ShouldSuppressUplink(bool playing, bool uplink_paused, bool /*aec_capable*/) {
    if (uplink_paused) return true;   // 显式上行暂停始终抑制
    if (playing) return true;         // 播报期无条件抑制（20261128 回退，不论 AEC 能力）
    return false;                     // 思考期/空闲 → 持续上行
}

}  // namespace framework
