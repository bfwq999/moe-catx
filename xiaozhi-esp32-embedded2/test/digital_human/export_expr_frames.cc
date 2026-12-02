// export_expr_frames.cc — C 引擎侧：把每个表情稳定帧导出为 BMP，供 diff_frames.py 与预览侧像素对比。
//
// 这是「端到端像素级对比」的左侧真值：加载真实 emote.bin（与预览源 SYNC），对每个主题声明的
// 表情走真实引擎路径 rig_rule_play 播放、推进到稳定、rig_render 合成整帧，导出 24bpp BMP。
// 用法：./export_expr_frames <输出目录>（默认 /tmp/dh_c_frames）。

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <sys/stat.h>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

static uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        free(buf); fclose(f); return nullptr;
    }
    fclose(f);
    *out_size = static_cast<size_t>(n);
    return buf;
}

static RigTheme* load(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) {
        fprintf(stderr, "加载 %s 失败：%s\n", path, err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

// RGB565 整帧 -> 24bpp BMP（自下而上存储，无压缩）。
static void write_bmp24(const char* path, const uint16_t* fb, int w, int h) {
    const int row_bytes = w * 3;
    const int pad = (4 - (row_bytes & 3)) & 3;
    const int stride = row_bytes + pad;
    const int data_size = stride * h;
    FILE* f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "写 %s 失败\n", path); return; }
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    uint32_t file_size = 54 + static_cast<uint32_t>(data_size);
    memcpy(hdr + 2, &file_size, 4);
    uint32_t off = 54; memcpy(hdr + 10, &off, 4);
    uint32_t ihdr = 40; memcpy(hdr + 14, &ihdr, 4);
    memcpy(hdr + 18, &w, 4); memcpy(hdr + 22, &h, 4);
    uint16_t planes = 1; memcpy(hdr + 26, &planes, 2);
    uint16_t bpp = 24; memcpy(hdr + 28, &bpp, 2);
    fwrite(hdr, 1, 54, f);
    for (int y = h - 1; y >= 0; --y) {            // BMP 自下而上
        for (int x = 0; x < w; ++x) {
            const uint16_t px = fb[y * w + x];
            const uint8_t r = static_cast<uint8_t>(((px >> 11) & 0x1F) << 3);
            const uint8_t g = static_cast<uint8_t>(((px >> 5) & 0x3F) << 2);
            const uint8_t b = static_cast<uint8_t>((px & 0x1F) << 3);
            fputc(b, f); fputc(g, f); fputc(r, f);
        }
        for (int p = 0; p < pad; ++p) fputc(0, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    const char* outdir = (argc > 1) ? argv[1] : "/tmp/dh_c_frames";
    mkdir(outdir, 0755);

    RigTheme* t = load(kThemeBin);
    if (!t) { fprintf(stderr, "主题加载失败\n"); return 1; }
    RigRule* r = rig_rule_new(t);
    rig_rule_set_enabled(r, "blink", false);  // 像素对比：禁用眨眼脉冲，隔离纯表情/嘴部结构差异
    RigScratch* sc = rig_scratch_new(t);
    if (!r || !sc) { fprintf(stderr, "引擎初始化失败\n"); rig_theme_free(t); return 1; }

    const int W = 360, H = 360;
    static uint16_t fb[360 * 360];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};

    // 中性帧
    const double* v0 = rig_rule_update(r, 16);
    rig_render(t, sc, v0, &surf, true);
    char path[512];
    snprintf(path, sizeof(path), "%s/NEUTRAL.bmp", outdir);
    write_bmp24(path, fb, W, H);

    int n = 0;
    for (int i = 0; i < t->expr_count; ++i) {
        const char* name = t->exprs[i].name;
        if (!rig_rule_play(r, name, nullptr)) {
            fprintf(stderr, "  [WARN] %s 播放被拒\n", name);
            continue;
        }
        rig_rule_set_enabled(r, "blink", false);  // play 可能重启用脉冲，再次关闭
        const double in_ms = t->exprs[i].has_in ? t->exprs[i].in_ms : 0;
        const double hold_ms = t->exprs[i].has_hold ? t->exprs[i].hold_ms : 0;
        const int in_steps = static_cast<int>(in_ms / 16) + 1;
        const int hold_steps = t->exprs[i].has_hold ? static_cast<int>(hold_ms / 16 / 2) : 2;
        const double* v = nullptr;
        for (int s = 0; s < in_steps + hold_steps; ++s) v = rig_rule_update(r, 16);
        rig_render(t, sc, v, &surf, true);
        snprintf(path, sizeof(path), "%s/%s.bmp", outdir, name);
        write_bmp24(path, fb, W, H);
        printf("  导出 %-14s -> %s.bmp（in=%g hold=%g，稳定帧采样 %d 步）\n",
               name, name, in_ms, hold_ms, in_steps + hold_steps);
        ++n;
        rig_rule_reset(r, 0);
        for (int s = 0; s < 4; ++s) rig_rule_update(r, 16);
    }
    printf("C 引擎导出完成：%d 表情 + 中性 = %d 帧 → %s\n", n, n + 1, outdir);

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
    return 0;
}
