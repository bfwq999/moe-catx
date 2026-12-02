// 时钟主题装载与当日资源读取实现（20261027_rebuild-clock-theme，T-7）
//
// 动态层描述为**二进制条目**（打包工具生成）：相比 JSON 更适合在设备侧零依赖解析，
// 且能直接用 memcpy 逐字段读取，不受结构体对齐差异影响。格式见 plan/data-model.md §3。

#include "clock_theme.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_jpeg_dec.h"
#include "esp_log.h"
#include "storage.h"

#include "clock_default_theme.h"
#include "clock_layout.h"
#include "clock_viewport.h"

namespace app {
namespace clock {

namespace {

constexpr const char* kTag = "clock_theme";

// ── 二进制读取器（逐字段 memcpy，避免 packed struct 的对齐陷阱）────────────
class Reader {
public:
    Reader(const uint8_t* data, size_t len) : d_(data), n_(len) {}

    bool u8(uint8_t* v) { return Take(v, 1); }
    bool u16(uint16_t* v) {
        uint8_t b[2];
        if (!Take(b, 2)) {
            return false;
        }
        *v = static_cast<uint16_t>(b[0]) | static_cast<uint16_t>(static_cast<uint16_t>(b[1]) << 8);
        return true;
    }
    bool f32(float* v) {
        uint8_t b[4];
        if (!Take(b, 4)) {
            return false;
        }
        uint32_t raw = static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) |
                       (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
        memcpy(v, &raw, 4);
        return true;
    }
    bool name(char* out16) {
        uint8_t b[16];
        if (!Take(b, 16)) {
            return false;
        }
        memcpy(out16, b, 16);
        out16[15] = '\0';
        return true;
    }

private:
    bool Take(void* dst, size_t k) {
        if (pos_ + k > n_) {
            return false;
        }
        memcpy(dst, d_ + pos_, k);
        pos_ += k;
        return true;
    }
    const uint8_t* d_;
    size_t n_;
    size_t pos_ = 0;
};

}  // namespace

ClockTheme::~ClockTheme() {
    Unload();
}

bool ClockTheme::ReadFrom(const char* path, const uint8_t* mem, size_t mem_size, size_t offset,
                          size_t len, std::vector<uint8_t>* out) {
    if (out == nullptr) {
        return false;
    }
    if (mem != nullptr) {
        if (offset > mem_size || mem_size - offset < len) {
            return false;
        }
        out->assign(mem + offset, mem + offset + len);
        return true;
    }
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    auto fh = framework::storage::Storage::file().Open(path, "rb");
    if (!fh.valid()) {
        return false;
    }
    if (fh.Seek(static_cast<long>(offset), SEEK_SET) != ESP_OK) {
        return false;
    }
    out->resize(len);
    if (len == 0) {
        return true;
    }
    size_t got = 0;
    if (fh.Read(out->data(), len, &got) != ESP_OK || got != len) {
        out->clear();
        return false;
    }
    return true;
}

bool ClockTheme::ReadRange(size_t offset, size_t len, std::vector<uint8_t>* out) {
    return ReadFrom(mem_backed_ ? nullptr : theme_path_, mem_backed_ ? mem_ : nullptr,
                    mem_backed_ ? mem_size_ : 0, offset, len, out);
}

bool ClockTheme::Commit(const Header& h, std::vector<Entry>* table, const DayLayout& lay,
                        const char* path, const uint8_t* mem, size_t mem_size) {
    header_ = h;
    entries_ = std::move(*table);
    layout_ = lay;
    if (mem != nullptr) {
        mem_backed_ = true;
        mem_ = mem;
        mem_size_ = mem_size;
        theme_path_[0] = '\0';
        using_default_ = true;
    } else {
        mem_backed_ = false;
        mem_ = nullptr;
        mem_size_ = 0;
        snprintf(theme_path_, sizeof(theme_path_), "%s", path == nullptr ? "" : path);
        using_default_ = false;
    }
    valid_ = true;
    return true;
}

bool ClockTheme::Load(const char* path) {
    if (path == nullptr) {
        return false;
    }
    // 头 + 条目表（一次性读入，体积很小）
    std::vector<uint8_t> head;
    if (!ReadFrom(path, nullptr, 0, 0, kHeaderSize, &head)) {
        ESP_LOGW(kTag, "主题容器不可用：%s", path);
        return false;
    }
    Header h;
    if (!ParseHeader(head.data(), head.size(), &h)) {
        ESP_LOGW(kTag, "容器头校验失败");
        return false;
    }
    const size_t table_bytes = static_cast<size_t>(h.entry_count) * kEntrySize;
    std::vector<uint8_t> raw(kHeaderSize + table_bytes);
    memcpy(raw.data(), head.data(), kHeaderSize);
    std::vector<uint8_t> tbl;
    if (!ReadFrom(path, nullptr, 0, kHeaderSize, table_bytes, &tbl)) {
        return false;
    }
    memcpy(raw.data() + kHeaderSize, tbl.data(), table_bytes);
    std::vector<Entry> table(h.entry_count);
    if (!ParseEntryTable(raw.data(), raw.size(), h, table.data(), h.entry_count)) {
        ESP_LOGW(kTag, "条目表越界");
        return false;
    }
    if (!Commit(h, &table, DayLayout{}, path, nullptr, 0)) {
        return false;
    }
    if (!LoadLayoutLocked()) {
        Unload();   // 回滚：装载失败不得留下半装载状态
        return false;
    }
    ESP_LOGI(kTag, "主题已装载：design=%u entries=%u", header_.design_size, header_.entry_count);
    return true;
}

bool ClockTheme::LoadDefault() {
    std::vector<uint8_t> head;
    if (!ReadFrom(nullptr, kDefaultThemeBytes, kDefaultThemeSize, 0, kHeaderSize, &head)) {
        ESP_LOGW(kTag, "内置默认主题不可用（体积异常）");
        return false;
    }
    Header h;
    if (!ParseHeader(head.data(), head.size(), &h)) {
        ESP_LOGW(kTag, "内置默认主题头校验失败");
        return false;
    }
    const size_t table_bytes = static_cast<size_t>(h.entry_count) * kEntrySize;
    std::vector<uint8_t> raw(kHeaderSize + table_bytes);
    memcpy(raw.data(), head.data(), kHeaderSize);
    std::vector<uint8_t> tbl;
    if (!ReadFrom(nullptr, kDefaultThemeBytes, kDefaultThemeSize, kHeaderSize, table_bytes, &tbl)) {
        return false;
    }
    memcpy(raw.data() + kHeaderSize, tbl.data(), table_bytes);
    std::vector<Entry> table(h.entry_count);
    if (!ParseEntryTable(raw.data(), raw.size(), h, table.data(), h.entry_count)) {
        ESP_LOGW(kTag, "内置默认主题条目表越界");
        return false;
    }
    if (!Commit(h, &table, DayLayout{}, nullptr, kDefaultThemeBytes, kDefaultThemeSize)) {
        return false;
    }
    if (!LoadLayoutLocked()) {
        Unload();
        return false;
    }
    ESP_LOGI(kTag, "已装载内置默认主题：design=%u entries=%u", header_.design_size,
             header_.entry_count);
    return true;
}

bool ClockTheme::LoadLayoutLocked() {
    std::vector<uint8_t> layout_bytes;
    if (!ReadPayload("layout", &layout_bytes) || layout_bytes.empty()) {
        ESP_LOGW(kTag, "缺少 layout 条目");
        return false;
    }
    layout_bytes.push_back('\0');
    DayLayout lay;
    if (!ParseLayout(reinterpret_cast<const char*>(layout_bytes.data()), &lay)) {
        ESP_LOGW(kTag, "layout 解析失败");
        return false;
    }
    layout_ = lay;
    return true;
}

void* ClockTheme::AllocBlock(size_t bytes) {
    if (bytes == 0 || block_count_ >= static_cast<int>(sizeof(blocks_) / sizeof(blocks_[0]))) {
        return nullptr;
    }
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p != nullptr) {
        blocks_[block_count_++] = p;
    }
    return p;
}

void ClockTheme::FreeBlocks() {
    for (int i = 0; i < block_count_; ++i) {
        heap_caps_free(blocks_[i]);
        blocks_[i] = nullptr;
    }
    block_count_ = 0;
}

void ClockTheme::Unload() {
    FreeBlocks();
    entries_.clear();
    layout_ = DayLayout{};
    valid_ = false;
    using_default_ = false;
    mem_backed_ = false;
    mem_ = nullptr;
    mem_size_ = 0;
    theme_path_[0] = '\0';
}

bool ClockTheme::ReadPayload(const char* name, std::vector<uint8_t>* out) {
    if (!valid_ || name == nullptr || out == nullptr) {
        return false;
    }
    const Entry* e = FindEntry(entries_.data(), static_cast<uint16_t>(entries_.size()), name);
    if (e == nullptr) {
        return false;
    }
    if (!ReadRange(e->offset, e->size, out)) {
        out->clear();
        return false;
    }
    if (Crc32(out->data(), out->size()) != e->crc32) {
        ESP_LOGW(kTag, "条目 %s CRC 不符", name);
        out->clear();
        return false;
    }
    return true;
}

bool ClockTheme::ReadEntryBytes(const char* name, std::vector<uint8_t>* out) {
    return ReadPayload(name, out);
}

bool ClockTheme::DecodeBackground(uint16_t* out, int out_pixels) {
    if (!valid_ || out == nullptr) {
        return false;
    }
    std::vector<uint8_t> jpg;
    if (!ReadPayload("bg", &jpg) || jpg.empty()) {
        ESP_LOGW(kTag, "底图读取失败：bg");
        return false;
    }
    jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
    cfg.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    cfg.rotate = JPEG_ROTATE_0D;
    jpeg_dec_handle_t dec = nullptr;
    if (jpeg_dec_open(&cfg, &dec) != JPEG_ERR_OK || dec == nullptr) {
        return false;
    }
    jpeg_dec_io_t io = {};
    io.inbuf = jpg.data();
    io.inbuf_len = jpg.size();
    jpeg_dec_header_info_t info = {};
    if (jpeg_dec_parse_header(dec, &io, &info) != JPEG_ERR_OK) {
        jpeg_dec_close(dec);
        return false;
    }
    const int want = header_.design_size;
    if (info.width != want || info.height != want) {
        ESP_LOGW(kTag, "底图尺寸不符：%dx%d != %d", info.width, info.height, want);
        jpeg_dec_close(dec);
        return false;
    }
    int out_len = 0;
    if (jpeg_dec_get_outbuf_len(dec, &out_len) != JPEG_ERR_OK ||
        static_cast<size_t>(out_len) != static_cast<size_t>(out_pixels) * 2u) {
        jpeg_dec_close(dec);
        return false;
    }
    io.outbuf = reinterpret_cast<uint8_t*>(out);
    const bool ok = jpeg_dec_process(dec, &io) == JPEG_ERR_OK;
    jpeg_dec_close(dec);
    return ok;
}

bool ClockTheme::ParseAnim(const std::vector<uint8_t>& blob, DayAnim* anim) {
    Reader r(blob.data(), blob.size());
    uint16_t glow_count = 0;
    if (!r.u16(&glow_count)) {
        return false;
    }
    if (glow_count > 16) {
        return false;   // 合理上限，防坏包把内存吃干
    }
    *anim = DayAnim{};
    if (glow_count == 0) {
        // 仍可能带眨眼 / 热气，继续解析
    } else {
        const size_t bytes = static_cast<size_t>(glow_count) * sizeof(Glow);
        void* block = AllocBlock(bytes);
        if (block == nullptr) {
            return false;
        }
        Glow* glows = static_cast<Glow*>(block);
        for (uint16_t i = 0; i < glow_count; ++i) {
            Glow g;
            uint16_t x = 0, y = 0, w = 0, h = 0;
            uint8_t rgb[3] = {255, 255, 255};
            char nm[16] = {0};
            if (!r.u16(&x) || !r.u16(&y) || !r.u16(&w) || !r.u16(&h)) {
                return false;
            }
            if (!r.u8(&rgb[0]) || !r.u8(&rgb[1]) || !r.u8(&rgb[2])) {
                return false;
            }
            uint8_t pad = 0;
            if (!r.u8(&pad)) {
                return false;
            }
            float period = 3.0f, phase = 0.0f, lo = 0.35f, hi = 0.95f;
            if (!r.f32(&period) || !r.f32(&phase) || !r.f32(&lo) || !r.f32(&hi)) {
                return false;
            }
            if (!r.name(nm)) {
                return false;
            }
            std::vector<uint8_t> mask;
            if (!ReadPayload(nm, &mask) || mask.size() < 4) {
                return false;
            }
            uint16_t mw = 0, mh = 0;
            memcpy(&mw, mask.data(), 2);
            memcpy(&mh, mask.data() + 2, 2);
            if (mw != w || mh != h || mask.size() < 4u + static_cast<size_t>(w) * h) {
                ESP_LOGW(kTag, "遮罩尺寸不符：%s", nm);
                return false;
            }
            uint8_t* eh = static_cast<uint8_t*>(AllocBlock(static_cast<size_t>(w) * h));
            if (eh == nullptr) {
                return false;
            }
            memcpy(eh, mask.data() + 4, static_cast<size_t>(w) * h);

            g.x = x;
            g.y = y;
            g.w = w;
            g.h = h;
            g.r = rgb[0];
            g.g = rgb[1];
            g.b = rgb[2];
            g.period = period;
            g.phase = phase;
            g.lo = lo;
            g.hi = hi;
            g.eh = eh;
            glows[i] = g;
        }
        anim->glows = glows;
        anim->glow_count = glow_count;
    }

    uint8_t has_eyes = 0;
    if (!r.u8(&has_eyes)) {
        return false;
    }
    if (has_eyes != 0) {
        uint16_t x = 0, y = 0, w = 0, h = 0;
        uint8_t kind = 0;
        uint8_t pad[3] = {0, 0, 0};
        float period = 3.9f;
        char nm[16] = {0};
        if (!r.u16(&x) || !r.u16(&y) || !r.u16(&w) || !r.u16(&h)) {
            return false;
        }
        if (!r.u8(&kind)) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            if (!r.u8(&pad[i])) {
                return false;
            }
        }
        if (!r.f32(&period)) {
            return false;
        }
        if (!r.name(nm)) {
            return false;
        }
        std::vector<uint8_t> store;
        if (!ReadPayload(nm, &store) || store.size() < 4) {
            return false;
        }
        uint16_t pw = 0, ph = 0;
        memcpy(&pw, store.data(), 2);
        memcpy(&ph, store.data() + 2, 2);
        const size_t px = static_cast<size_t>(pw) * ph;
        if (store.size() < 4u + px * 3u) {
            return false;
        }
        uint8_t* blk = static_cast<uint8_t*>(AllocBlock(px * 3u));
        if (blk == nullptr) {
            return false;
        }
        memcpy(blk, store.data() + 4, px * 3u);
        anim->eyes.x = x;
        anim->eyes.y = y;
        anim->eyes.w = pw;
        anim->eyes.h = ph;
        anim->eyes.rgb = reinterpret_cast<const uint16_t*>(blk);
        anim->eyes.alpha = blk + px * 2;
        anim->has_eyes = true;
        anim->eye_open = (kind != 0);
        anim->eye_period = period;
    }

    uint8_t has_steam = 0;
    if (!r.u8(&has_steam)) {
        return false;
    }
    if (has_steam != 0) {
        uint16_t x = 0, y = 0, w = 0, h = 0;
        char nm[16] = {0};
        if (!r.u16(&x) || !r.u16(&y) || !r.u16(&w) || !r.u16(&h)) {
            return false;
        }
        if (!r.name(nm)) {
            return false;
        }
        std::vector<uint8_t> store;
        if (!ReadPayload(nm, &store) || store.size() < 4) {
            return false;
        }
        uint16_t pw = 0, ph = 0;
        memcpy(&pw, store.data(), 2);
        memcpy(&ph, store.data() + 2, 2);
        const size_t pxc = static_cast<size_t>(pw) * ph;
        if (store.size() < 4u + pxc * 3u) {
            return false;
        }
        uint8_t* blk = static_cast<uint8_t*>(AllocBlock(pxc * 3u));
        if (blk == nullptr) {
            return false;
        }
        memcpy(blk, store.data() + 4, pxc * 3u);
        anim->steam.x = x;
        anim->steam.y = y;
        anim->steam.w = pw;
        anim->steam.h = ph;
        anim->steam.rgb = reinterpret_cast<const uint16_t*>(blk);
        anim->steam.alpha = blk + pxc * 2;
        anim->has_steam = true;
    }
    return true;
}

bool ClockTheme::LoadDayAnim(DayAnim* anim) {
    if (!valid_ || anim == nullptr) {
        return false;
    }
    FreeDayAnim(anim);
    std::vector<uint8_t> blob;
    if (!ReadPayload("anim", &blob) || blob.empty()) {
        // 主题没有动态描述：按静态处理（不是缺陷，AC-10）
        *anim = DayAnim{};
        return true;
    }
    if (!ParseAnim(blob, anim)) {
        ESP_LOGW(kTag, "动态描述解析失败（按静态呈现，不整屏降级）");
        FreeDayAnim(anim);
        *anim = DayAnim{};
        return true;
    }
    return true;
}

void ClockTheme::FreeDayAnim(DayAnim* anim) {
    if (anim == nullptr) {
        return;
    }
    FreeBlocks();   // 发光数组、遮罩、补丁全部由块表统一释放
    *anim = DayAnim{};
}

}  // namespace clock
}  // namespace app
