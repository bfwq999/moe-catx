#ifndef DH_RELEASE_GATE_H_
#define DH_RELEASE_GATE_H_

#include <atomic>
#include <cstdint>

namespace app {
namespace dh_release_gate {

// 交还超时兜底阈值（2026-12-01 真机复盘）：正常交还百毫秒级完成；渲染任务
// 卡在板级送显时永远回不到空闲分支，故 1s 后由片内栈事件侧强制收尾。
constexpr int64_t kDefaultTimeoutUs = 1000LL * 1000LL;

// 是否触发强制收尾：仅在「交还标记仍在、渲染任务尚未自报空闲、且等待已超时」时为真。
// 渲染已空闲（render_idle=true）时留给正常路径清缓存并投递完成事件，避免抢跑。
inline bool ShouldForceRelease(bool unloading, bool render_idle, int64_t waited_us,
                               int64_t timeout_us = kDefaultTimeoutUs) {
    return unloading && !render_idle && waited_us >= timeout_us;
}

// 交还完成事件只投递一次：正常渲染空闲路径与超时兜底路径共用，避免重复 Resume 前台。
inline bool ClaimOnce(std::atomic<bool>& claimed) {
    return !claimed.exchange(true, std::memory_order_acq_rel);
}

inline bool ClaimOnce(bool& claimed) {
    if (claimed) return false;
    claimed = true;
    return true;
}

}  // namespace dh_release_gate
}  // namespace app

#endif  // DH_RELEASE_GATE_H_
