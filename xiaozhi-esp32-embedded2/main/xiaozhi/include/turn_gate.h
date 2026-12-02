#pragma once
// 20261108_multi-turn-chat：会话内连续多轮聆听的轮次决策（零依赖纯逻辑，host 可测）。
// 契约：specify/xiaozhi-esp32-embedded2-api.md §1.22、design.md §3.1。
// DEC-1：auto 模式「一句话说完」由服务端判定，设备本地语音活动判定只用于呈现；
// DEC-2：每轮续听在既有 tts stop 消费分支内就地触发，不引入新设备态状态机；
// DEC-3：服务端请求结束会话（告别语播完）走既有收尾路径。
namespace app {

// 每轮播报结束（下行 tts state=stop）后的轮次动作。
enum class TurnAction {
    kRelisten,   // 重开一轮聆听（AC-53/AC-55）：重发 listen start(auto) + 复位语音活动判定
    kEndSession, // 服务端已请求结束会话（告别语播完）：按既有收尾结束（AC-55/DEC-3）
    kIgnore,     // 会话未在运行态：不动作（AC-56，无播报轮次亦保持上行可送达）
};

inline TurnAction DecideAfterTtsStop(bool session_running, bool server_end_pending) {
    if (!session_running) return TurnAction::kIgnore;
    return server_end_pending ? TurnAction::kEndSession : TurnAction::kRelisten;
}

}  // namespace app
