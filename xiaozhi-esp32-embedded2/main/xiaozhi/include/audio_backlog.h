#pragma once
/* audio_backlog.h — 下行音频待解码队列的积压护栏（零依赖纯函数，可 host 单测）。
 *
 * 背景：decode_queue_ 原始实现只 push_back、不设上限，WS 下行突发或解码任务被抢占时
 * 会持续增长；每个 AudioStreamPacket 自带一份 OPUS payload 堆缓冲，积压即等于堆占用
 * 无界增长，是"总量够但最大连续块不够"类 OOM 的来源之一。
 *
 * 口径：按包数封顶（不按字节），60ms/帧时 100 包 ≈ 6s 音频，已远大于正常播放缓冲
 * 需求；超限丢弃队首最旧包（旧音频播放价值最低），与播放队列"超限丢最旧"一致。
 */

#include <cstddef>

/* 待解码队列积压上限（包）。取 0 表示不启用护栏（仅用于测试口径，生产固定非 0）。 */
constexpr size_t kDecodeQueueMaxPackets = 100;

/* 入队前是否需先丢弃队首最旧包：已达/超过上限即丢。max_packets==0 视为不限制。 */
static inline bool decode_queue_should_evict_oldest(size_t queued_packets, size_t max_packets) {
    return max_packets > 0 && queued_packets >= max_packets;
}