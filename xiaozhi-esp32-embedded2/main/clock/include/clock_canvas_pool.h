#pragma once
//
// clock_canvas_pool.h — 时钟画布预留池（2026-11-27 真机复盘）。
//
// 问题：`fb_` / `base_` 两块画布（design²×2B，360 屏 = 2×259200B）此前在每次回钟表时
// 现场 `heap_caps_aligned_alloc`。数字人长驻（压缩流 + 结构 + 画布 + 像素展开缓存）把
// PSRAM 切碎后，最大连续块只剩 ~150KB，两块都拿不到 ⇒ 钟表停在静止画面，只能靠
// Start() 的 10×200ms 重试等数字人交还，期间反复刷错误日志。
//
// 方案：boot 期（PSRAM 尚完整、数字人预装载之前）一次性预留一块连续的
// `2 × align16(design²×2B)` 缓冲，之后每次回钟表只做「借出 / 归还」标记，
// 底层内存常驻不再参与运行期分配，彻底绕开碎片化。
//
// 纯逻辑（零 IDF / RTOS 依赖）：只负责容量切分与归属判定，底层内存由宿主分配
// 并通过 Adopt 登记，故 host Unity 可直接覆盖边界（对齐、不足、重复借出、归还复用）。

#include <cstddef>

namespace app {
namespace clock {

// 画布对齐要求：JPEG 背景解码器硬性要求输出缓冲 16 字节对齐
// （"Output buffer address is not 16-byte aligned"），与运行期堆分配口径一致。
constexpr size_t kClockCanvasAlign = 16;

inline size_t ClockCanvasAlignUp(size_t bytes) {
    return (bytes + kClockCanvasAlign - 1) / kClockCanvasAlign * kClockCanvasAlign;
}

class ClockCanvasPool {
public:
    // 登记宿主已分配的连续块（boot 期预留）。宿主须保证旧块已释放再重新登记。
    void Adopt(unsigned char* base, size_t bytes) {
        base_ = base;
        cap_ = (base != nullptr) ? bytes : 0;
        used_ = 0;
    }

    // 一次性借出两块（各 block_bytes，各自 16 字节对齐）。
    // 返回 false 的三种情形：未登记 / 已有在借（只支持整轮借还）/ 容量不足。
    bool TakePair(size_t block_bytes, unsigned char** first, unsigned char** second) {
        if (base_ == nullptr || first == nullptr || second == nullptr) {
            return false;
        }
        if (used_ != 0) {
            return false;   // 整轮借还：避免部分归还把池切成碎片
        }
        if (block_bytes == 0) {
            return false;
        }
        const size_t step = ClockCanvasAlignUp(block_bytes);
        if (step * 2 > cap_) {
            return false;
        }
        *first = base_;
        *second = base_ + step;
        used_ = step * 2;
        return true;
    }

    // 归还本轮借出的两块（不释放底层内存）。
    void ReleasePair() { used_ = 0; }

    // 指针是否落在池内（决定能否走 heap_caps_free）。
    bool Owns(const void* p) const {
        if (base_ == nullptr || p == nullptr) {
            return false;
        }
        const auto* q = static_cast<const unsigned char*>(p);
        return q >= base_ && q < base_ + cap_;
    }

    bool in_use() const { return used_ != 0; }
    size_t capacity() const { return cap_; }
    size_t available() const { return cap_ - used_; }
    unsigned char* base() const { return base_; }

private:
    unsigned char* base_ = nullptr;
    size_t cap_ = 0;
    size_t used_ = 0;
};

// 预留池总字节数（两块，各自按 16 字节对齐补齐）。
inline size_t ClockCanvasPoolBytes(int design) {
    if (design <= 0) {
        return 0;
    }
    const size_t block = static_cast<size_t>(design) * static_cast<size_t>(design) * sizeof(unsigned short);
    return ClockCanvasAlignUp(block) * 2;
}

}  // namespace clock
}  // namespace app
