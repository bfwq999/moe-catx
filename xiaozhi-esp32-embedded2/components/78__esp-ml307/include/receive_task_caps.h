#ifndef _RECEIVE_TASK_CAPS_H_
#define _RECEIVE_TASK_CAPS_H_

#include <cstdint>

// 网络接收任务的栈落域决策（零依赖纯函数，host 可直接单元测试）。
//
// 红线（embedded2 AGENTS.md「内存与任务栈纪律」例外条）：任务内若**同步**执行会读
// NVS/Flash 的业务回调（spi_flash 操作会临时关闭 cache），其栈**不得**放 PSRAM——
// 关 cache 期间 PSRAM 不可访问，会命中 esp_task_stack_is_sane_cache_disabled() 断言
// 并整机复位。2026-11-01 曾为省片内 DRAM 把 tcp_receive 栈搬到 SPIRAM，而下行业务
// （emote/llm）回调在该任务上同步加载 littlefs 主题包 / 读 NVS，即踩此红线
// （2026-11-02 崩溃复盘）。
enum class ReceiveTaskStackDomain {
    kInternal,  // 片内 DRAM：任务会同步读 flash（littlefs/NVS）时的唯一合法选择
    kSpiram,    // 外部 PSRAM：仅当任务确定不触碰 flash、需为大栈省片内时用
};

// handler_may_touch_flash：接收任务是否在其同步回调里可能读 NVS/Flash。
// tcp_receive 跑 WS 帧解析并**同步**派发下行业务 handler（含 littlefs 主题加载 / NVS
// 读），恒为 true → 栈必须落片内。
constexpr ReceiveTaskStackDomain decide_receive_task_stack_domain(bool handler_may_touch_flash) {
    return handler_may_touch_flash ? ReceiveTaskStackDomain::kInternal
                                   : ReceiveTaskStackDomain::kSpiram;
}

// 接收任务的删除 API 决策（零依赖纯函数，host 可单测）。
// IDF 硬性约束：xTaskCreate*WithCaps 创建的任务「必须只用 vTaskDeleteWithCaps() 删除」——
// 它以静态创建方式从 heap 借栈/TCB，裸 vTaskDelete(NULL) 自删时 idle 不会回收这两块内存，
// 每次建连泄漏 16KB 片内栈 + TCB（2026-11-07 moe 真机复盘的第二个缺陷）。
enum class ReceiveTaskDeleteApi {
    kVTaskDelete,          // 普通动态创建的任务：idle 正常回收
    kVTaskDeleteWithCaps,  // WithCaps 创建的任务：必须走 caps 版回收
};

constexpr ReceiveTaskDeleteApi decide_receive_task_delete_api(bool created_with_caps) {
    return created_with_caps ? ReceiveTaskDeleteApi::kVTaskDeleteWithCaps
                             : ReceiveTaskDeleteApi::kVTaskDelete;
}

// ── 接收任务栈深决策（2026-11-22 降栈复盘；原 2026-11-07 高频压测口径）────────
// 历史：常态 16KB（8192 曾在**旧版**整棵下行 handler 树下 stack overflow）、降级 12KB。
// 降栈依据（2026-11-22 真机 HWM 实测）：下行 handler 重构（主题分段加载 / 回调轻量化）后，
// 多个真实场景样本峰值仅 2332~3660B（WS 握手 / OTA / keepalive / MCP / dhpack 下载），
// 16KB 栈 87% 浪费。片内连续块紧张导致 WS 重连失败（largest 仅 7668B，两栈并存需 32KB），
// 降栈直接减半连续块需求。常态 8KB（峰值 3660 + 1024 余量，2.2x）、降级 6KB（余量 1.5KB，
// 刚过 receive_stack_hwm_safe 判据）。二者仍须落片内（见 decide_receive_task_stack_domain）。
constexpr uint32_t kReceiveTaskStackNormal = 8192;
constexpr uint32_t kReceiveTaskStackFallback = 6144;
// 降级栈安全下限与安全余量：真机 HWM 实测峰值用量 + 余量不得越过下限。
constexpr uint32_t kReceiveStackFloor = 6144;
constexpr uint32_t kReceiveStackMargin = 1024;

// degraded=false → 常态栈；degraded=true → 降级栈（零依赖纯函数，host 可单测）。
constexpr uint32_t decide_receive_task_stack_depth(bool degraded) {
    return degraded ? kReceiveTaskStackFallback : kReceiveTaskStackNormal;
}

// HWM 安全判据：峰值用量 + 余量 ≤ 栈深。
constexpr bool receive_stack_hwm_safe(uint32_t depth, uint32_t peak_used, uint32_t margin) {
    return peak_used <= depth && (depth - peak_used) >= margin;
}

// 真机实测峰值用量（esp_tcp.cc / esp_ssl.cc 退出前 HWM 日志）：
// 2026-11-07 高频压测 9 样本（2072 / 2132 / 2152 / 2156×5 / 2332）+ 2026-11-22
// WS 重连样本（3660，栈深 16384 / HWM 12724），取最大值 3660。覆盖 OTA 取址、WS
// 握手 / 重连、keepalive、MCP 下行与 dhpack 主题包下载。8192 的旧版 overflow 发生在
// handler 重构前；当前 handler 已轻量化，3660 + 1024 余量 < 8192（常态）/ 6144（降级）
// 均有充足安全空间，故据此降栈。真机压测须持续观察 HWM，若峰值逼近阈值须立即回调。
constexpr uint32_t kMeasuredPeakUsage = 3660;

// 接收任务创建失败的有限延迟重试：片内碎片多为瞬时——上一个连接的 WithCaps 栈由 IDF
// cleanup task 异步回收。2026-11-07 真机 90 次并发下发实测最大连续块一度只剩 1524B，
// 20ms×2 的窗口不足以等到 cleanup 完成，故放宽为 50ms×6（常态/降级各最多 300ms）。
// 这是有界等待，不是无限自旋；超时后仍按「连接失败」上报，失败不得静默。
constexpr int kReceiveTaskCreateRetryCount = 6;
constexpr uint32_t kReceiveTaskCreateRetryDelayMs = 50;

static_assert(kReceiveTaskStackNormal > kReceiveTaskStackFallback,
              "常态接收栈必须大于降级栈（降级仅在常态创建失败时启用）");
static_assert(kReceiveTaskStackFallback >= kReceiveStackFloor,
              "降级栈不得低于安全下限");
static_assert(receive_stack_hwm_safe(kReceiveTaskStackFallback, kMeasuredPeakUsage,
                                     kReceiveStackMargin),
              "降级栈不足以容纳实测峰值用量 + 余量，必须上调栈深");

#endif  // _RECEIVE_TASK_CAPS_H_
