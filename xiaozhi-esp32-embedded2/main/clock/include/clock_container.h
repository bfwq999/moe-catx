// 时钟主题容器解析（clock-theme 20261027_rebuild-clock-theme，T-1）。
//
// 设计口径见 specs/specs/clock-theme/plan/data-model.md §1：单文件容器，头 32B +
// 条目表 n×32B + 载荷；全小端；头校验 + 条目级 CRC + 整包 CRC。
//
// 本头文件**零平台依赖**（只用 stdint/string.h），host 与目标环境可直接编译，
// 供单元测试逐字段断言（unittest.md U-1/U-2）。

#ifndef APP_CLOCK_CLOCK_CONTAINER_H_
#define APP_CLOCK_CLOCK_CONTAINER_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace app {
namespace clock {

constexpr size_t kHeaderSize = 32;
constexpr size_t kEntrySize = 32;
constexpr uint16_t kVersion = 1;
constexpr uint16_t kMaxEntries = 128;  // 上限须 ≥ 单主题最大条目数（7 天带辉光主题约 68 条；旧值 64 会把出厂主题拒收）
constexpr uint8_t kDays = 7;
constexpr size_t kNameLen = 16;

// 容器头（32 字节）
struct Header {
    uint16_t version = 0;
    uint16_t flags = 0;
    uint16_t entry_count = 0;
    uint16_t design_size = 0;
    uint8_t days = 0;
    uint32_t total_size = 0;
    uint32_t total_crc32 = 0;
    uint32_t header_crc32 = 0;
};

// 条目表项（32 字节）
struct Entry {
    char name[kNameLen] = {0};
    uint32_t offset = 0;
    uint32_t size = 0;
    uint32_t crc32 = 0;
};

// CRC32（IEEE 802.3，多项式 0xEDB88320，反射输入/输出）。自实现以避免依赖
// 平台校验库：设备侧与 host 侧必须算出同一值，否则出厂包在两端判定不一致。
inline uint32_t Crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc) & 1));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

// 小端读取（不假设宿主对齐能力）
inline uint16_t Rd16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(static_cast<uint16_t>(p[1]) << 8);
}
inline uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// 解析容器头：校验 magic / 版本 / 头校验值 / 条目表范围。
// 失败一律返回 false，不写 *out 的部分结果（调用方据此判容器不可用）。
inline bool ParseHeader(const uint8_t* buf, size_t len, Header* out) {
    if (buf == nullptr || out == nullptr || len < kHeaderSize) {
        return false;
    }
    // magic 逐字节比对（避免字节序差异）
    if (!(buf[0] == 'C' && buf[1] == 'L' && buf[2] == 'K' && buf[3] == 'P')) {
        return false;
    }
    const uint32_t head_crc_stored = Rd32(buf + 24);
    if (Crc32(buf, 24) != head_crc_stored) {
        return false;   // 头校验不符（截断/损坏）
    }
    Header h;
    h.version = Rd16(buf + 4);
    h.flags = Rd16(buf + 6);
    h.entry_count = Rd16(buf + 8);
    h.design_size = Rd16(buf + 10);
    h.days = buf[12];
    h.total_size = Rd32(buf + 16);
    h.total_crc32 = Rd32(buf + 20);
    h.header_crc32 = head_crc_stored;

    if (h.version != kVersion) {
        return false;   // 主版本不兼容
    }
    if (h.entry_count == 0 || h.entry_count > kMaxEntries) {
        return false;
    }
    const size_t need = kHeaderSize + static_cast<size_t>(h.entry_count) * kEntrySize;
    if (h.total_size < need) {
        return false;   // 声明的文件长度装不下条目表
    }
    *out = h;
    return true;
}

// 解析条目表：逐项核对偏移与长度不越界；任一项越界即整表判失败（AC-4）。
inline bool ParseEntryTable(const uint8_t* buf, size_t len, const Header& h, Entry* out,
                            uint16_t capacity) {
    if (buf == nullptr || out == nullptr || h.entry_count > capacity) {
        return false;
    }
    const size_t table_end = kHeaderSize + static_cast<size_t>(h.entry_count) * kEntrySize;
    if (len < table_end) {
        return false;
    }
    for (uint16_t i = 0; i < h.entry_count; ++i) {
        const uint8_t* p = buf + kHeaderSize + static_cast<size_t>(i) * kEntrySize;
        Entry e;
        memcpy(e.name, p, kNameLen);
        e.name[kNameLen - 1] = '\0';   // 名字可能未以 0 结尾，强制收尾
        e.offset = Rd32(p + 16);
        e.size = Rd32(p + 20);
        e.crc32 = Rd32(p + 24);
        // 越界判据：以声明的 total_size 为准（文件可能被截断）
        const uint64_t end = static_cast<uint64_t>(e.offset) + static_cast<uint64_t>(e.size);
        if (end > static_cast<uint64_t>(h.total_size)) {
            return false;
        }
        if ((e.offset & 3u) != 0u) {
            return false;   // 载荷须 4 字节对齐
        }
        out[i] = e;
    }
    return true;
}

// 按名查条目（区分大小写；返回 nullptr 表示不存在）
inline const Entry* FindEntry(const Entry* table, uint16_t count, const char* name) {
    if (table == nullptr || name == nullptr) {
        return nullptr;
    }
    for (uint16_t i = 0; i < count; ++i) {
        if (strncmp(table[i].name, name, kNameLen) == 0) {
            return &table[i];
        }
    }
    return nullptr;
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_CONTAINER_H_
