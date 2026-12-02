// 时钟主题装载与惰性读取（clock-theme 20261027_rebuild-clock-theme，T-7 / T-17 / T-19）。
//
// 纪律（plan/embedded2-api.md §1.6~§1.8 / data-model.md §1.2、§4.1）：
//   · 装载期只解析头 + 条目表 + layout，**不扫描整包 CRC**（整包校验在更新侧做）；
//   · 底图与动态资源按条目名惰性读取，不同时在内存；大块资源取自外部扩展内存；
//   · 任一步失败不改变已装载内容；
//   · 主题与天数/时刻无关：条目一律无星期下标（`bg` / `anim` / `mask/<i>` / `patch/eyes`），
//     布局为顶层单对象（time / date / weekday）；
//   · 内置默认主题与外部容器走**同一套解析路径**，只是字节来源为固件 rodata。

#ifndef APP_CLOCK_CLOCK_THEME_H_
#define APP_CLOCK_CLOCK_THEME_H_

#include <stddef.h>
#include <stdint.h>
#include <vector>

#include "clock_container.h"
#include "clock_face.h"
#include "clock_text.h"

namespace app {
namespace clock {

class ClockTheme {
public:
    ClockTheme() = default;
    ~ClockTheme();

    // 装载外部容器（资源分区路径）。失败返回 false，已装载内容保持不变
    bool Load(const char* path);
    // 装载内置默认主题（固件 rodata，AC-4 / AC-18 的兜底来源）
    bool LoadDefault();
    void Unload();

    bool valid() const { return valid_; }
    // 当前装载的是否为内置默认主题（供「服务端主题已覆盖内置主题」的日志与判定使用）
    bool using_default() const { return valid_ && using_default_; }

    uint16_t design() const { return header_.design_size; }
    const DayLayout& layout() const { return layout_; }

    // 按条目名读取原始字节（用于容错与调试；调用方负责容量）
    bool ReadEntryBytes(const char* name, std::vector<uint8_t>* out);

    // 解码固定底图到 RGB565 缓冲（尺寸须等于 design²；内部校验解码输出尺寸）
    bool DecodeBackground(uint16_t* out, int out_pixels);

    // 装载动态层（遮罩与补丁分配到外部扩展内存）；配 FreeDayAnim 释放
    bool LoadDayAnim(DayAnim* anim);
    void FreeDayAnim(DayAnim* anim);

private:
    // 从指定来源读区间：path 非空走既有文件门面，mem 非空走 rodata 内存拷贝
    static bool ReadFrom(const char* path, const uint8_t* mem, size_t mem_size, size_t offset,
                         size_t len, std::vector<uint8_t>* out);
    // 用当前已装载来源读区间
    bool ReadRange(size_t offset, size_t len, std::vector<uint8_t>* out);
    // 头 + 条目表 + layout 解析成功后才提交；失败不改变已装载内容
    bool Commit(const Header& h, std::vector<Entry>* table, const DayLayout& lay, const char* path,
                const uint8_t* mem, size_t mem_size);
    // 提交后解析 layout（提交是为了让 ReadPayload 能用上已装载来源）；失败由调用方 Unload 回滚
    bool LoadLayoutLocked();
    bool ReadPayload(const char* name, std::vector<uint8_t>* out);
    bool ParseAnim(const std::vector<uint8_t>& blob, DayAnim* anim);
    void* AllocBlock(size_t bytes);
    void FreeBlocks();

    Header header_{};
    std::vector<Entry> entries_;
    DayLayout layout_{};
    bool valid_ = false;
    bool using_default_ = false;
    bool mem_backed_ = false;   // true = 字节来自固件 rodata（内置默认主题）
    char theme_path_[64] = {0};
    const uint8_t* mem_ = nullptr;
    size_t mem_size_ = 0;
    // 动态层的所有分配块（遮罩、补丁、发光数组），由 FreeDayAnim 统一释放
    void* blocks_[12]{};
    int block_count_ = 0;
};

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_THEME_H_
