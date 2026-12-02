// 字体资源与光栅化引擎（font-render）：tiny_ttf 矢量字体运行时加载与任意缩放。
//
// 多字体回落方案：主字体（拉丁子集，font_latin.ttf）经 lv_tiny_ttf_create_data 创建 lv_font_t*，
// 中文回落字体（常用字子集，font_cjk_common.ttf）创建后挂到主字体的 next 链；绘制时沿链查找字形，
// 拉丁优先、中文回落。两套 TTF 数据须持续有效（tiny_ttf 内部以指针引用，不拷贝），故分别读入
// g_font_buf / g_font_buf_cjk 持久持有。运行时经 lv_tiny_ttf_set_size 即可切到任意字号。
#include "display_font.h"
#include "extra/libs/tiny_ttf/lv_tiny_ttf.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "display_font_heap.h"
// littlefs 全局文件互斥（2026-10-25）：本文件经**裸 stdio**（fopen/fseek/fread/fclose）读
// /assets/font/*.ttf（落在 littlefs 的 /assets 挂载点内），必须自行持锁串行化 ——
// 纪律与背景见 storage_file_lock.h 头注释：littlefs 单实例无内置线程安全，任两条路径并发
// 即撕裂 lfs 内部 mlist 链表 ⇒ 后续任意文件访问崩在 lfs_mlist_remove。
#include "file_backend.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

lv_font_t* g_display_font = nullptr;          // 主字体（拉丁，优先匹配）
lv_font_t* g_display_font_cjk = nullptr;      // 回落字体（中文常用字子集）
static int g_line_height = kFontLineHeight;   // 与 header 兜底一致，加载后更新
static int g_ascent = kFontAscent;
static std::vector<uint8_t> g_font_buf;       // 持久持有主字体 TTF 数据（生命周期同进程）
static std::vector<uint8_t> g_font_buf_cjk;   // 持久持有中文回落字体 TTF 数据

static void UpdateMetrics() {
    if (g_display_font != nullptr) {
        g_line_height = g_display_font->line_height;
        g_ascent = g_display_font->line_height - g_display_font->base_line;
    }
}

// 多字体回落由 display_font.h 的 resolve_font() 遍历 g_display_font / g_display_font_cjk
// 全局数组实现（本工程 LVGL 的 lv_font_t 无 next 成员），此处无需操作。
static void ChainFonts() {}

void DisplayFontInit(const uint8_t* data, size_t len, int base_size) {
    if (data == nullptr || len == 0) {
        ESP_LOGE("display_font", "invalid ttf data");
        return;
    }
    g_display_font = lv_tiny_ttf_create_data(data, len, base_size);
    if (g_display_font == nullptr) {
        ESP_LOGE("display_font", "lv_tiny_ttf_create_data failed");
        return;
    }
    UpdateMetrics();
    ESP_LOGI("display_font", "tiny_ttf font ready, size=%d line_height=%d ascent=%d", base_size,
             g_line_height, g_ascent);
}

bool DisplayFontLoadFromFile(const char* path, int base_size) {
    // 全程持 littlefs 文件互斥（RAII，覆盖下方所有提前 return 分支）。
    // 本函数不经 FileHandle，是与 SleepDial::ReadAsset / theme_loader 等路径并发撕裂 lfs 的
    // **已知漏点**（2026-10-25 端到端复现：FileBackend::Open 内
    // lfs_mlist_remove LoadStorePIFAddrError，EXCVADDR 为 ASCII "1105"）。
    framework::storage::ScopedFileLock file_lock;
    FILE* fp = fopen(path, "rb");
    if (fp == nullptr) {
        ESP_LOGE("display_font", "open font failed: %s", path);
        return false;
    }
    fseek(fp, 0, SEEK_END);
    const long sz = ftell(fp);
    if (sz <= 0) {
        fclose(fp);
        return false;
    }
    /* 分配失败预检（2026-10-13 修复重启循环）：无 PSRAM 降级启动时字体缓冲可能超堆余量，
     * std::vector::resize → operator new 失败会抛异常，而固件 -fno-exceptions 的
     * __wrap___cxa_allocate_exception 直接 abort（曾致启动重启循环、一级状态永远
     * 到不了 running）。预检不足即降级返回 false，与调用处「加载失败仅告警不阻断
     * 启动」（application.cc 注释）的契约一致。判定逻辑见 display_font_heap.h（host 单测覆盖）。 */
    if (!display_font_fits_heap(sz, heap_caps_get_free_size(MALLOC_CAP_DEFAULT))) {
        ESP_LOGE("display_font", "heap insufficient for font %s: need %ld, free %u, skip",
                 path, sz, static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DEFAULT)));
        fclose(fp);
        return false;
    }
    g_font_buf.resize(static_cast<size_t>(sz));
    fseek(fp, 0, SEEK_SET);
    const size_t rd = fread(g_font_buf.data(), 1, g_font_buf.size(), fp);
    fclose(fp);
    if (rd != g_font_buf.size()) {
        ESP_LOGE("display_font", "read font incomplete %u/%u", static_cast<unsigned>(rd),
                 static_cast<unsigned>(g_font_buf.size()));
        return false;
    }
    DisplayFontInit(g_font_buf.data(), g_font_buf.size(), base_size);
    ChainFonts();
    return g_display_font != nullptr;
}

bool DisplayFontLoadCJKFromFile(const char* path, int base_size) {
    // 同 DisplayFontLoadFromFile：裸 stdio 路径，全程持 littlefs 文件互斥（RAII）。
    framework::storage::ScopedFileLock file_lock;
    FILE* fp = fopen(path, "rb");
    if (fp == nullptr) {
        ESP_LOGE("display_font", "open cjk font failed: %s", path);
        return false;
    }
    fseek(fp, 0, SEEK_END);
    const long sz = ftell(fp);
    if (sz <= 0) {
        fclose(fp);
        return false;
    }
    /* 分配失败预检（同 DisplayFontLoadFromFile，2026-10-13）：防 operator new 失败
     * 经 -fno-exceptions stub abort 形成重启循环。判定见 display_font_heap.h（host 单测）。 */
    if (!display_font_fits_heap(sz, heap_caps_get_free_size(MALLOC_CAP_DEFAULT))) {
        ESP_LOGE("display_font", "heap insufficient for cjk font %s: need %ld, free %u, skip",
                 path, sz, static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DEFAULT)));
        fclose(fp);
        return false;
    }
    g_font_buf_cjk.resize(static_cast<size_t>(sz));
    fseek(fp, 0, SEEK_SET);
    const size_t rd = fread(g_font_buf_cjk.data(), 1, g_font_buf_cjk.size(), fp);
    fclose(fp);
    if (rd != g_font_buf_cjk.size()) {
        ESP_LOGE("display_font", "read cjk font incomplete %u/%u", static_cast<unsigned>(rd),
                 static_cast<unsigned>(g_font_buf_cjk.size()));
        return false;
    }
    g_display_font_cjk =
        lv_tiny_ttf_create_data(g_font_buf_cjk.data(), g_font_buf_cjk.size(), base_size);
    if (g_display_font_cjk == nullptr) {
        ESP_LOGE("display_font", "lv_tiny_ttf_create_data failed for cjk");
        return false;
    }
    ChainFonts();
    ESP_LOGI("display_font", "cjk tiny_ttf font ready, size=%d", base_size);
    return true;
}

void SetFontSize(int px) {
    if (g_display_font != nullptr) {
        lv_tiny_ttf_set_size(g_display_font, px);
        UpdateMetrics();
    }
    if (g_display_font_cjk != nullptr) {
        lv_tiny_ttf_set_size(g_display_font_cjk, px);
        UpdateMetrics();
    }
}

int FontLineHeight() { return g_line_height; }
int FontAscent() { return g_ascent; }
