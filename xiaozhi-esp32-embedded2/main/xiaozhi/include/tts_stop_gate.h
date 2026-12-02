#ifndef APP_XIAOZHI_TTS_STOP_GATE_H_
#define APP_XIAOZHI_TTS_STOP_GATE_H_

// tts stop 幂等去重（20261124_self-echo-loop · AC-166 / DEC-4）。
//
// 背景（真机复盘 2026-11-24 20:49 / 21:10）：服务端一轮可能双发 `tts stop`
//（abort 往返与句尾各一），旧实现对每次 stop 都执行 StopOutput + kRelisten 发
// listen start——真机日志一轮出现两次 "Open codec device OK"，codec 快速启停瞬态
// 扰动 I2S RX 与参考校准（打断后上行静音缺陷②的从证之一）。
//
// header-only 纯逻辑、零 ESP / FreeRTOS 依赖 → 可由 host 单测直接编译，
// 生产代码与测试共用同一份判定（与 barge_in_gate.h 同纪律）。
//
// 语义：
//   · OnPlayStart()：tts start / sentence_start 到达时重置（新一轮播放开始，
//     下一个 stop 重新生效）；
//   · ShouldProcessStop()：本轮首个 stop 返回 true（完整执行 StopOutput /
//     kRelisten / 恢复上行），已处理过的重复 stop 返回 false（幂等跳过）；
//   · MarkStopHandled()：stop 分支完整执行后标记；
//   · barge-in abort 路径**不**调用本状态（abort 后 output_started_ 已 false，
//     随后服务端 tts stop 到达仍须完整执行恢复动作——AC-166 场景不吞恢复）。

namespace app {

class TtsStopDedup {
public:
    // 新一轮播放开始（tts start / sentence_start）：重置去重状态。
    void OnPlayStart() { stop_handled_ = false; }

    // 本轮 stop 是否应完整处理（false＝重复 stop，幂等跳过）。
    bool ShouldProcessStop() const { return !stop_handled_; }

    // stop 分支完整执行后标记（本轮后续重复 stop 不再处理）。
    void MarkStopHandled() { stop_handled_ = true; }

private:
    bool stop_handled_ = false;  // 本轮 tts stop 是否已完整处理
};

}  // namespace app

#endif  // APP_XIAOZHI_TTS_STOP_GATE_H_
