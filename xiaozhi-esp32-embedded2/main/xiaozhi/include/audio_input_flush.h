// 采集残留排空预算（零依赖纯函数，供 AudioInputTask 与 host 单测共用）。
//
// 缺陷背景（2026-11-10 首响复盘）：旧实现以「丢满 16000×4 样本」为退出条件，
// 而 moe 真机 codec 的 Read 是阻塞满读、必定凑满请求样本数才返回，于是循环会
// 持续约 4 秒实时时间，把 tts stop 之后用户刚开口的语音一并丢掉
// （日志「采集启动：丢弃宿主积压 64512 样本」），形成「说完 4 秒不能接话」的盲区。
// 修复口径：排空改为样本预算封顶，只清播报期间残留在 REC ring 里的少量回声，
// 不再以实时时间作为退出条件。
#pragma once

namespace app {

// 单次读取块：320 样本 = 20ms @16kHz，与 AudioInputTask 的采集块同粒度。
constexpr int kFlushChunkSamples = 320;
// 最多 6 块 = 1920 样本 ≈ 120ms：足够排空 codec REC ring 的残留，
// 且即便用户此刻开口，损失也仅约 0.12 秒首音，不会整句被吞。
constexpr int kFlushMaxChunks = 6;
// 一次排空的总预算（样本数）。
constexpr int kFlushBudgetSamples = kFlushChunkSamples * kFlushMaxChunks;

// 返回本次应继续读取/丢弃的样本数；返回 0 表示排空结束。
// dropped：已丢弃样本数；available：codec 本轮可读样本数
//（短读 codec 返回 0 表示 REC FIFO 已空；阻塞满读 codec 恒返回请求数）。
inline int NextFlushReadSamples(int dropped, int available) {
    if (available <= 0 || dropped < 0) {
        return 0;
    }
    if (dropped >= kFlushBudgetSamples) {
        return 0;
    }
    const int remaining = kFlushBudgetSamples - dropped;
    const int want = available < kFlushChunkSamples ? available : kFlushChunkSamples;
    return want < remaining ? want : remaining;
}

}  // namespace app
