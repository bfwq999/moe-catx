// test_dh_render_preview_qemu.cc — 数字人「渲染结果 vs 预览参考帧」+「送显链路」QEMU 目标端 UT。
//
// 为什么要搬到 QEMU 目标端（design §19.5 / T-IR6）：
//   同样的对比原先只在 host（PC gcc + CTest）上跑，而 host 上**没有** littlefs 取包、PSRAM
//   主题解析、面板 BlitStrip/FlushFrameRect 送显 —— 这些恰是「显示相关」的真实路径，host
//   测不出来（例如面板帧缓冲的位置映射、565→888 通道扩展、子矩形送显端点）。按「跟显示
//   相关的验证一律走 QEMU UT」的约定，本测试在 QEMU 上真实跑完整链路：
//       littlefs /assets/xiaozhi/0/emote.bin → rig 解析（PSRAM）
//     → rig_render / rig_render_clip 渲染到 PSRAM 舞台
//     → QemuDisplayDevice::BlitStrip + FlushFrameRect 送显 → 回读面板帧缓冲比对
//
// 参考帧（golden）来源：human_preview（TS 引擎 rig.ts + render.ts）导出的稳定帧，经
//   make_preview_golden_pack.py 量化为 RGB565 + zlib 打包后由 EMBED_FILES 嵌入本固件
//   （16 帧 6.0MB BMP → 1.05MB，app 分区放得下；判据口径见该脚本头注释：565 码值域与
//   888 域的 8/255 容差等价，实测差异占比更严格，阈值沿用 host 口径）。
//
// 判据（与 host test_digital_human_render_consistency / test_rig_render_incremental_preview
// 同口径、同阈值）：分块差异占比（整屏 / 眼区 / 左右眼 / 眉 / 嘴区）+ 身份检查
//（与自身参考的差异须小于与其他表情最小差异的 1.5 倍）。
//
// 跑法（官方栈，无需真机）：test/boot/run_dh_render_ut.sh
#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dh_stage_layout.h"   // dh_stage_rect：舞台在面板中的居中布局（与 digital_human.cc 同源）
#include "qemu_devices.h"
#include "esp_cpu.h"      // board_qemu::QemuDisplayDevice（真实显示设备）
#include "storage.h"           // framework::storage::Storage（littlefs 挂载 /assets）
#include "theme_loader.h"      // theme_load_file / theme_current
#include "interaction_memory.h"  // 交互记忆（20261110_record-interaction-memory，目标端读回）

#include "esp_heap_caps.h"

// ROM miniz（解压嵌入的 golden 包）：ROM 符号为 C 链接，C++ 侧须显式包裹。
extern "C" {
#include "miniz.h"
}

extern "C" {
#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"
}

// EMBED_FILES 生成的 golden 包符号（data/preview_golden.bin）。
extern "C" {
extern const uint8_t _binary_preview_golden_bin_start[];
extern const uint8_t _binary_preview_golden_bin_end[];
}

#ifndef CLOCK_UT_ONLY  // 数字人/睡眠重型 UT：CLOCK_UT_ONLY 专用构建下整体排除（避免引用已排除的数字人/睡眠符号）

namespace {

constexpr int kStageW = 360;
constexpr int kStageH = 360;

// ── golden 包（格式见 make_preview_golden_pack.py）────────────────────────────
constexpr uint32_t kGoldenMagic = 0x50474844;   // "DHGP"（小端）
constexpr int kGoldenNameLen = 16;
constexpr int kGoldenMaxFrames = 32;

struct GoldenFrame {
    char name[kGoldenNameLen];
    uint32_t off;
    uint32_t zlen;
    uint32_t raw_len;
    const uint16_t* px;   // 解压后的 RGB565（PSRAM）
};

struct Golden {
    int count = 0;
    int w = 0;
    int h = 0;
    GoldenFrame frames[kGoldenMaxFrames];
};

Golden g_golden;

// ── 环境（主题 / 显示 / 舞台缓冲）：每个用例惰性初始化 ───────────────────────
// IDF Unity 每个用例后可能复位整机，故不依赖跨用例的全局状态：用惰性 ensure_* 重建。
const RigTheme* g_theme = nullptr;
RigRule* g_rule = nullptr;
RigScratch* g_scratch = nullptr;
uint16_t* g_stage = nullptr;
board_qemu::QemuDisplayDevice* g_disp = nullptr;

uint32_t read_u32(const uint8_t* p) {
    uint32_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

// 解压一帧 golden 到 PSRAM（RGB565，行优先自上而下）。
bool golden_decode(const uint8_t* base, const GoldenFrame* f, const uint16_t** out) {
    if (f->raw_len != static_cast<uint32_t>(kStageW) * kStageH * 2) return false;
    uint16_t* dst = static_cast<uint16_t*>(
        heap_caps_malloc(f->raw_len, MALLOC_CAP_SPIRAM));
    if (dst == nullptr) return false;
    // ROM miniz 关闭了 zlib 兼容层（MINIZ_NO_ZLIB_APIS）与 malloc 系列，可用的是 tinfl 内核；
    // golden 由 python zlib.compress 生成（带 zlib 头），故带 TINFL_FLAG_PARSE_ZLIB_HEADER。
    const size_t got = tinfl_decompress_mem_to_mem(dst, f->raw_len, base + f->off, f->zlen,
                                                   TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (got != f->raw_len) {
        heap_caps_free(dst);
        return false;
    }
    *out = dst;
    return true;
}

bool golden_load(void) {
    if (g_golden.count > 0) return true;
    const uint8_t* base = _binary_preview_golden_bin_start;
    const size_t size = static_cast<size_t>(_binary_preview_golden_bin_end - base);
    if (size < 20) return false;
    if (read_u32(base) != kGoldenMagic) return false;
    g_golden.w = static_cast<int>(read_u32(base + 8));
    g_golden.h = static_cast<int>(read_u32(base + 12));
    g_golden.count = static_cast<int>(read_u32(base + 16));
    if (g_golden.w != kStageW || g_golden.h != kStageH) return false;
    if (g_golden.count <= 0 || g_golden.count > kGoldenMaxFrames) return false;
    const uint8_t* ent = base + 20;
    for (int i = 0; i < g_golden.count; ++i) {
        GoldenFrame& f = g_golden.frames[i];
        memcpy(f.name, ent, kGoldenNameLen);
        f.off = read_u32(ent + kGoldenNameLen);
        f.zlen = read_u32(ent + kGoldenNameLen + 4);
        f.raw_len = read_u32(ent + kGoldenNameLen + 8);
        f.px = nullptr;
        ent += kGoldenNameLen + 12;
    }
    // 只解析索引，不立即解压：16 帧全量常驻约 4.1MB PSRAM，会让后续用例
    // （数字人接管水位预检、整帧对比缓冲分配）拿不到连续块而误判失败。
    // 仅在需要逐像素比对的用例里按需展开、用完立即释放（见下方两个函数）。
    for (int i = 0; i < g_golden.count; ++i) g_golden.frames[i].px = nullptr;
    return true;
}

// 交还 golden 帧占用的 PSRAM（约 4.1MB），供后续重型用例使用。
void golden_release_pixels(void) {
    for (int i = 0; i < g_golden.count; ++i) {
        if (g_golden.frames[i].px != nullptr) {
            heap_caps_free(const_cast<uint16_t*>(g_golden.frames[i].px));
            g_golden.frames[i].px = nullptr;
        }
    }
}

// 按需展开全部 golden 帧（仅 render_matches_preview_golden 使用，一次解压后续零 IO）。
bool golden_ensure_pixels(void) {
    if (g_golden.count <= 0) return false;
    if (g_golden.frames[0].px != nullptr) return true;
    const uint8_t* base = _binary_preview_golden_bin_start;
    for (int i = 0; i < g_golden.count; ++i) {
        const uint16_t* px = nullptr;
        if (!golden_decode(base, &g_golden.frames[i], &px)) {
            golden_release_pixels();
            return false;
        }
        g_golden.frames[i].px = px;
    }
    return true;
}

const GoldenFrame* golden_find(const char* name) {
    for (int i = 0; i < g_golden.count; ++i) {
        if (strncmp(g_golden.frames[i].name, name, kGoldenNameLen) == 0) {
            return &g_golden.frames[i];
        }
    }
    return nullptr;
}

bool ensure_env(void) {
    if (g_theme != nullptr && g_stage != nullptr && g_disp != nullptr) return true;
    // ① littlefs 挂载（与生产同门面）
    if (framework::storage::Storage::Init() != ESP_OK) return false;
    // ② 主题：littlefs → PSRAM → rig 解析（真实加载路径，非 host 的裸 fopen）
    if (theme_load_file("/assets/xiaozhi/0/emote.bin") != ESP_OK) return false;
    g_theme = theme_current();
    if (g_theme == nullptr) return false;
    // ③ 舞台缓冲（PSRAM，与 digital_human.cc 的 stage_ 同策略）
    if (g_stage == nullptr) {
        g_stage = static_cast<uint16_t*>(
            heap_caps_malloc(kStageW * kStageH * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    }
    if (g_stage == nullptr) return false;
    if (g_disp == nullptr) {
        g_disp = new board_qemu::QemuDisplayDevice();
        if (g_disp->Init() != ESP_OK) return false;
    }
    return golden_load();
}

// ── 像素比对 ────────────────────────────────────────────────────────────────
// 两帧同为 RGB565：容差取「R/B 码值 ≤1、G 码值 ≤2」，即 888 域 8/255 容差在 565
// 码值域的等价表达（5-6-5 各通道 1 码 = 8/255 / 4/255）。
double diff565(const uint16_t* a, const uint16_t* b, int x0, int y0, int x1, int y1) {
    int cnt = 0;
    int den = 0;
    for (int y = y0; y < y1 && y < kStageH; ++y) {
        for (int x = x0; x < x1 && x < kStageW; ++x) {
            const int i = y * kStageW + x;
            const int ra = (a[i] >> 11) & 0x1F, ga = (a[i] >> 5) & 0x3F, ba = a[i] & 0x1F;
            const int rb = (b[i] >> 11) & 0x1F, gb = (b[i] >> 5) & 0x3F, bb = b[i] & 0x1F;
            if (abs(ra - rb) > 1 || abs(ga - gb) > 2 || abs(ba - bb) > 1) ++cnt;
            ++den;
        }
    }
    return den ? cnt * 100.0 / den : 0.0;
}

// 面板帧缓冲（32bpp XRGB8888）回读 vs RGB565 参考：面板是 888 中转（BlitStrip 用
// v*255/31 扩展），回读按四舍五入还原 565，容差放宽到 R/B ≤2 码（面板中转的取整误差），
// 位置/通道错位会表现为 100% 级差异，故仍能锁死「送显搬到了正确位置」。
double diff_panel(const uint32_t* fb, int panel_w, int ox, int oy, const uint16_t* ref,
                  int x0, int y0, int x1, int y1) {
    int cnt = 0;
    int den = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const uint32_t p = fb[(y + oy) * panel_w + (x + ox)];
            const uint32_t r8 = (p >> 16) & 0xFF, g8 = (p >> 8) & 0xFF, b8 = p & 0xFF;
            const int r = static_cast<int>((r8 * 31u + 127u) / 255u);
            const int g = static_cast<int>((g8 * 63u + 127u) / 255u);
            const int b = static_cast<int>((b8 * 31u + 127u) / 255u);
            const uint16_t c = ref[y * kStageW + x];
            const int rr = (c >> 11) & 0x1F, gg = (c >> 5) & 0x3F, bb = c & 0x1F;
            if (abs(r - rr) > 2 || abs(g - gg) > 2 || abs(b - bb) > 2) ++cnt;
            ++den;
        }
    }
    return den ? cnt * 100.0 / den : 0.0;
}

// 送显内容分块比对（"切小块比"，用户要求）：把「输入到设备」的源矩形（cap，32bpp XRGB8888
// 紧凑 cw×ch）与 RGB565 参考帧（ref，kStageW×kStageH）切成 N×N 块，每块逐像素还原 565（同
// diff_panel 口径：r=(r8*31+127)/255，容差 R/B≤2 G≤2），输出每块差异占比与最大块/超阈块数。
// 逐块判据能抓局部花屏 / 错位（整屏平均会掩盖单块异常）。
void diff_cap_tiles(const uint32_t* cap, int cw, int ch, const uint16_t* ref,
                    int N, double* tile, double* worst, int* over, double thr) {
    const int cell = kStageW / N;
    *worst = 0; *over = 0;
    for (int ty = 0; ty < N; ++ty) {
        for (int tx = 0; tx < N; ++tx) {
            int cnt = 0, den = 0;
            for (int y = 0; y < cell; ++y) {
                for (int x = 0; x < cell; ++x) {
                    const int cx = tx * cell + x, cy = ty * cell + y;
                    const uint32_t p = cap[cy * cw + cx];
                    const int r8 = (p >> 16) & 0xFF, g8 = (p >> 8) & 0xFF, b8 = p & 0xFF;
                    const int r = (r8 * 31 + 127) / 255, g = (g8 * 63 + 127) / 255, b = (b8 * 31 + 127) / 255;
                    const uint16_t c = ref[cy * kStageW + cx];
                    const int rr = (c >> 11) & 0x1F, gg = (c >> 5) & 0x3F, bb = c & 0x1F;
                    if (abs(r - rr) > 2 || abs(g - gg) > 2 || abs(b - bb) > 2) ++cnt;
                    ++den;
                }
            }
            const double dd = den ? cnt * 100.0 / den : 0.0;
            tile[ty * N + tx] = dd;
            if (dd > *worst) *worst = dd;
            if (dd > thr) ++*over;
        }
    }
}

// 阈值与 ROI：与 host 侧 render_consistency 一致（结构正确性回归锁）。
constexpr double kTolWhole = 20.0;
constexpr double kTolEye = 12.0;
constexpr double kTolEyeSub = 18.0;
constexpr double kTolBrow = 8.0;
constexpr double kTolMouth = 20.0;
constexpr int kEye[4] = {60, 300, 60, 180};
constexpr int kEyeL[4] = {110, 185, 115, 170};
constexpr int kEyeR[4] = {215, 290, 115, 170};
constexpr int kBrow[4] = {60, 300, 60, 110};
constexpr int kMouth[4] = {60, 300, 190, 305};

// 渲染「某表情的稳定帧」到 g_stage：整帧（clear=true），一步推进到稳定时刻
// （rig 补间为时间参数化，单步大 dt 与 host 的多步采样同终点；眨眼脉冲已禁用）。
void render_expression(const char* name) {
    rig_rule_reset(g_rule, 0);
    const double* v = rig_rule_update(g_rule, 16);
    const RigSurface surf = {g_stage, kStageW, kStageH, kStageW * 2, RIG_FMT_RGB565_LE};
    rig_render_clip(g_theme, g_scratch, v, &surf, nullptr, true, nullptr);
    if (name == nullptr) return;
    const int ei = rig_theme_find_expression(g_theme, name);
    if (ei < 0) return;
    rig_rule_play(g_rule, name, nullptr);
    const double in_ms = g_theme->exprs[ei].has_in ? g_theme->exprs[ei].in_ms : 0;
    const double hold_ms = g_theme->exprs[ei].has_hold ? g_theme->exprs[ei].hold_ms : 0;
    v = rig_rule_update(g_rule, in_ms + hold_ms / 2 + 8);
    rig_render_clip(g_theme, g_scratch, v, &surf, nullptr, true, nullptr);
}

}  // namespace

// 共享显示设备取用点：供 test_sleep_transition_qemu.cc 的 T3/T3b 复用本文件的 g_disp
// （同一 boot 全程只建一台 QemuDisplayDevice）——其刷新任务占片内 RAM，多建一台会把
// 后续用例的片内任务创建挤到 -1（内存不足，2026-10-25 T3/T3b 落地实测）。
extern "C" board_qemu::QemuDisplayDevice* dh_ut_shared_display(void) {
    if (g_disp != nullptr) return g_disp;
    ensure_env();                       // 首选：走完整真实链路（littlefs + 主题 + golden）
    if (g_disp != nullptr) return g_disp;
    // 兜底：资产/主题不可用时（如 flash 里还是旧 v2 资源包、新固件加载期明确拒绝）仍要给出
    // 一台**真实面板设备**——面板无关 UT（送显饿死回归 T-SF、睡眠 T3/T3b 的 seam 等）只依赖
    // 真实面板 + 真实 FreeRTOS 调度，不依赖 rig 主题/golden。原实现在此返回 nullptr，会把
    // 一串真正能跑的 UT 连带判死（2026-10-28 实测：8 项 FAIL 全因此环境前置失败）。
    auto* d = new board_qemu::QemuDisplayDevice();
    if (d->Init() != ESP_OK) {
        delete d;
        return nullptr;
    }
    g_disp = d;                         // 仍只建一台，避免多占片内 RAM（见上方注释）
    return g_disp;
}

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

// ① 目标端环境就绪：littlefs 主题可加载、面板可用、golden 包可解析（前置契约）。
extern "C" void env_ready_on_target(void) {
    TEST_ASSERT_TRUE_MESSAGE(ensure_env(), "目标端环境初始化失败（littlefs/主题/PSRAM/面板）");
    TEST_ASSERT_TRUE(g_theme->expr_count > 0);
    TEST_ASSERT_EQUAL_INT(466, g_disp->Width());
    TEST_ASSERT_EQUAL_INT(466, g_disp->Height());
    TEST_ASSERT_TRUE(g_disp->usable());
    TEST_ASSERT_EQUAL_INT(g_theme->expr_count + 1, g_golden.count);   // 表情 + NEUTRAL
    printf("  目标端：主题 %d 表情 / golden %d 帧 / PSRAM 余量 %u B\n",
           g_theme->expr_count, g_golden.count,
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

// ② **渲染结果 vs 预览参考帧**：真实目标端渲染（PSRAM 主题 + PSRAM 舞台）逐表情比对。
extern "C" void render_matches_preview_golden(void) {
    TEST_ASSERT_TRUE_MESSAGE(ensure_env(), "目标端环境初始化失败");
    if (g_rule == nullptr) g_rule = rig_rule_new(g_theme);
    if (g_scratch == nullptr) g_scratch = rig_scratch_new(g_theme);
    TEST_ASSERT_NOT_NULL(g_rule);
    TEST_ASSERT_NOT_NULL(g_scratch);
    rig_rule_set_enabled(g_rule, "blink", false);   // 与预览导出同口径：隔离眨眼脉冲

    TEST_ASSERT_TRUE_MESSAGE(golden_ensure_pixels(), "golden 参考帧展开失败");

    int ok = 0;
    for (int i = 0; i < g_theme->expr_count; ++i) {
        const char* name = g_theme->exprs[i].name;
        const GoldenFrame* gf = golden_find(name);
        TEST_ASSERT_NOT_NULL_MESSAGE(gf, "golden 缺该表情参考帧");
        if (gf == nullptr) continue;
        render_expression(name);

        const double dw = diff565(g_stage, gf->px, 0, 0, kStageW, kStageH);
        const double de = diff565(g_stage, gf->px, kEye[0], kEye[2], kEye[1], kEye[3]);
        const double de_l = diff565(g_stage, gf->px, kEyeL[0], kEyeL[2], kEyeL[1], kEyeL[3]);
        const double de_r = diff565(g_stage, gf->px, kEyeR[0], kEyeR[2], kEyeR[1], kEyeR[3]);
        const double dbrow = diff565(g_stage, gf->px, kBrow[0], kBrow[2], kBrow[1], kBrow[3]);
        const double dm = diff565(g_stage, gf->px, kMouth[0], kMouth[2], kMouth[1], kMouth[3]);

        double other_min = 100.0;
        for (int j = 0; j < g_golden.count; ++j) {
            if (strncmp(g_golden.frames[j].name, name, kGoldenNameLen) == 0) continue;
            const double d = diff565(g_stage, g_golden.frames[j].px, 0, 0, kStageW, kStageH);
            if (d < other_min) other_min = d;
        }
        printf("  %-12s 整屏=%5.2f%% 眼区=%5.2f%%(L=%5.2f%% R=%5.2f%%) 眉=%5.2f%% 嘴区=%5.2f%% (自身vs其他最小=%5.2f%%)\n",
               name, dw, de, de_l, de_r, dbrow, dm, other_min);
        TEST_ASSERT_TRUE_MESSAGE(dw < kTolWhole, "整屏与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(dw < other_min * 1.5, "渲染结果更接近其他表情（身份错乱）");
        TEST_ASSERT_TRUE_MESSAGE(de < kTolEye, "整眼区与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(de_l < kTolEyeSub, "左眼与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(de_r < kTolEyeSub, "右眼与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(dbrow < kTolBrow, "眉区与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(dm < kTolMouth, "嘴区与预览参考不一致");
        ++ok;
    }
    TEST_ASSERT_EQUAL_INT(g_theme->expr_count, ok);
    // 交还约 4.1MB golden 常驻缓冲：后续用例（数字人接管水位预检 / 整帧对比缓冲）
    // 需要连续 PSRAM 块，不能让本用例的参考帧一直占着。
    golden_release_pixels();
}

// ③ **送显内容分块比对（"切小块比"，用户要求）**：验证「输入到设备的送显内容」== 渲染结果。
//    在 draw_bitmap 把像素交给面板**之前**同步捕获送显源矩形（= 输入到设备的内容），与**渲染
//    结果 g_stage**（而非预览 golden）切成 8×8 小块逐块比对。
//    ⚠ 参照为何用渲染结果而非 golden：golden 是 TS 引擎预览，与 rig C 引擎渲染本就有局部差异
//    （实测 NEUTRAL 嘴部第 4 行块达 76.3%%，其余块 0-5%% —— 那是「渲染 vs 预览」差异，并非送显
//    错误；错位会让每一行都规律性高差异，而非只集中在嘴部）。用 golden 参照会把渲染差异误判成
//    送显问题；参照渲染结果则纯粹验证**送显链路**：内容是否被搬到正确位置、有无错位/花屏
//    （错位块差异会冲到 80%%+，正确时≈0%%）。
//    等价于在 display.h 送显出口拦截输送内容，不依赖 QEMU 内部。
extern "C" void present_source_matches_render_tiled(void) {
    TEST_ASSERT_TRUE_MESSAGE(ensure_env(), "目标端环境初始化失败");
    if (g_rule == nullptr) g_rule = rig_rule_new(g_theme);
    if (g_scratch == nullptr) g_scratch = rig_scratch_new(g_theme);
    rig_rule_set_enabled(g_rule, "blink", false);
    render_expression("HAPPY");

    int rx = 0, ry = 0;
    dh_stage_rect(g_disp->Width(), g_disp->Height(), kStageW, kStageH, &rx, &ry);

    // 捕获缓冲：整舞台（360×360）32bpp XRGB8888。
    uint32_t* cap = static_cast<uint32_t*>(
        heap_caps_malloc(static_cast<size_t>(kStageW) * kStageH * sizeof(uint32_t), MALLOC_CAP_SPIRAM));
    TEST_ASSERT_NOT_NULL(cap);
    if (cap == nullptr) return;
    g_disp->SetCaptureSink(cap, static_cast<size_t>(kStageW) * kStageH);

    g_disp->BlitStrip(rx, ry, rx + kStageW, ry + kStageH, g_stage);
    g_disp->FlushFrameRect(rx, ry, rx + kStageW, ry + kStageH);

    // ① 送显契约：子矩形端点 == 舞台区域（开区间）
    TEST_ASSERT_EQUAL_INT(rx, g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(ry, g_disp->last_flush_y1());
    TEST_ASSERT_EQUAL_INT(rx + kStageW, g_disp->last_flush_x2());
    TEST_ASSERT_EQUAL_INT(ry + kStageH, g_disp->last_flush_y2());
    // ② 捕获就绪：矩形尺寸 == 舞台
    TEST_ASSERT_EQUAL_INT(kStageW, g_disp->capture_w());
    TEST_ASSERT_EQUAL_INT(kStageH, g_disp->capture_h());

    // ③ 分块比对：送显源 == 渲染结果（阈值 10%%：正确送显时差异≈0%%（仅 565↔888 中转取整，
    //    已被容差 R/B≤2 G≤2 覆盖）；错位/花屏会让块差异冲到 80%%+）
    constexpr int N = 8;
    double tile[64]; double worst = 0; int over = 0;
    diff_cap_tiles(cap, kStageW, kStageH, g_stage, N, tile, &worst, &over, 10.0);
    char diag[700];
    int dp = snprintf(diag, sizeof(diag), "send-vs-render max=%.1f%% over10=%d tiles(8x8):", worst, over);
    for (int i = 0; i < N * N; ++i) {
        dp += snprintf(diag + dp, sizeof(diag) - dp, "%s%.1f", (i % N == 0 ? " |" : " "), tile[i]);
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, over, diag);
    // 先摘除捕获 sink 再释放缓冲：cap_buf_ 若悬垂，后续任何 ≤cap_px_ 的送显（如 T3 渲染任务
    // 的整舞台 FlushFrameRect(129600px)）会把帧缓冲内容 memcpy 进这块已释放并被复用的内存，
    // 撕毁堆 canary → CORRUPT HEAP → 后续分配 -1 / 堆巡检崩溃（2026-10-25 gdb 观察点实锤）。
    g_disp->SetCaptureSink(nullptr, 0);
    heap_caps_free(cap);
}

// ④ **增量脏区**（§19.5）：目标端增量渲染累积 == 整帧，且送显只推脏区子矩形、面板内容一致。
extern "C" void incremental_dirty_matches_full_on_panel(void) {
    TEST_ASSERT_TRUE_MESSAGE(ensure_env(), "目标端环境初始化失败");
    if (g_rule == nullptr) g_rule = rig_rule_new(g_theme);
    if (g_scratch == nullptr) g_scratch = rig_scratch_new(g_theme);
    rig_rule_set_enabled(g_rule, "blink", false);

    const RigSurface surf = {g_stage, kStageW, kStageH, kStageW * 2, RIG_FMT_RGB565_LE};
    // 首帧整帧（NEUTRAL），之后逐帧增量（clip=NULL，由内部脏区驱动）。
    rig_rule_reset(g_rule, 0);
    const double* v = rig_rule_update(g_rule, 16);
    rig_render_clip(g_theme, g_scratch, v, &surf, nullptr, true, nullptr);
    rig_rule_play(g_rule, "HAPPY", nullptr);

    RigClipRect dirty{};
    int dirty_frames = 0;
    for (int s = 0; s < 40; ++s) {
        v = rig_rule_update(g_rule, 16);
        RigClipRect d{};
        rig_render_clip(g_theme, g_scratch, v, &surf, nullptr, false, &d);
        if (d.w > 0 && d.h > 0) { dirty = d; ++dirty_frames; }
    }
    TEST_ASSERT_TRUE_MESSAGE(dirty_frames > 0, "切表情期间始终无脏区（脏区检测失效）");
    TEST_ASSERT_TRUE_MESSAGE(dirty.w < kStageW || dirty.h < kStageH,
                             "脏区退化为整舞台（增量未生效）");

    // 增量累积结果 vs 同参数整帧重绘：目标端逐像素一致（T-IR2 在 QEMU 上的等价断言）。
    uint16_t* full = static_cast<uint16_t*>(
        heap_caps_malloc(kStageW * kStageH * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    TEST_ASSERT_NOT_NULL(full);
    if (full == nullptr) return;
    const RigSurface fsurf = {full, kStageW, kStageH, kStageW * 2, RIG_FMT_RGB565_LE};
    rig_render_clip(g_theme, g_scratch, v, &fsurf, nullptr, true, nullptr);
    const double d_full = diff565(g_stage, full, 0, 0, kStageW, kStageH);
    printf("  增量 vs 整帧：%5.2f%%（脏区 %dx%d，变化帧 %d）\n", d_full, dirty.w, dirty.h, dirty_frames);
    TEST_ASSERT_TRUE_MESSAGE(d_full < 0.5, "增量累积与整帧重绘不一致");

    // 送显只推脏区：面板脏区内容与整帧一致、脏区外保持上一帧（首帧整舞台后未变）。
    int rx = 0, ry = 0;
    dh_stage_rect(g_disp->Width(), g_disp->Height(), kStageW, kStageH, &rx, &ry);
    uint16_t* clip = static_cast<uint16_t*>(
        heap_caps_malloc(static_cast<size_t>(dirty.w) * dirty.h * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    TEST_ASSERT_NOT_NULL(clip);
    if (clip == nullptr) { heap_caps_free(full); return; }
    for (int y = 0; y < dirty.h; ++y) {
        memcpy(clip + static_cast<size_t>(y) * dirty.w,
               g_stage + static_cast<size_t>(dirty.y0 + y) * kStageW + dirty.x0,
               sizeof(uint16_t) * static_cast<size_t>(dirty.w));
    }
    g_disp->BlitStrip(rx + dirty.x0, ry + dirty.y0, rx + dirty.x0 + dirty.w, ry + dirty.y0 + dirty.h, clip);
    g_disp->FlushFrameRect(rx + dirty.x0, ry + dirty.y0, rx + dirty.x0 + dirty.w, ry + dirty.y0 + dirty.h);
    TEST_ASSERT_EQUAL_INT(rx + dirty.x0, g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(dirty.w, g_disp->last_flush_x2() - g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(dirty.h, g_disp->last_flush_y2() - g_disp->last_flush_y1());

    const uint32_t* fb = static_cast<const uint32_t*>(g_disp->GetFramebuffer());
    TEST_ASSERT_NOT_NULL(fb);
    if (fb != nullptr) {
        // 面板原点仍是舞台原点 (rx,ry)：脏区**舞台内坐标**由 x0/y0 给出（勿把 dirty.x0 叠加两次）。
        const double d = diff_panel(fb, g_disp->Width(), rx, ry,
                                    full, dirty.x0, dirty.y0, dirty.x0 + dirty.w, dirty.y0 + dirty.h);
        printf("  面板脏区回读 vs 整帧：%5.2f%%（脏区 %d×%d = %.1f%% 舞台）\n", d, dirty.w, dirty.h,
               dirty.w * dirty.h * 100.0 / (kStageW * kStageH));
        TEST_ASSERT_TRUE_MESSAGE(d < kTolWhole, "面板脏区内容与整帧不一致（脏区送显有误）");
    }
    heap_caps_free(clip);
    heap_caps_free(full);
}

// PERF：渲染+送显**性能与内存回归**（QEMU 目标端，真实跑 ESP-IDF/FreeRTOS/PSRAM/数字人代码）。
// 说明：QEMU 用 TCG 虚拟时钟，**绝对时序非真实芯片性能**，此用例价值是「结构性回归基准」——
// 抓某次改动让渲染 O(n²) 退化、或内存泄漏。**为何不调 FlushFrameRect 测送显 DMA 时间**：headless
// QEMU 下 esp_lcd_panel_draw_bitmap 的 gfx 握手 busy-wait 会卡死 core1（无图形消费者触发
// gfx_update），故面板 DMA 时间在此不可测，须 175c/moe 真机测。本用例测「渲染+合成到 fb_」这段
// CPU 关键路径（含 C 引擎渲染、565 合成）以及 PSRAM 内存泄漏——这两段在 QEMU 上能真实执行与计时。
extern "C" void render_present_perf(void) {
    TEST_ASSERT_TRUE_MESSAGE(ensure_env(), "目标端环境初始化失败");
    printf("PERF enter\n"); fflush(stdout);
    if (g_rule == nullptr) g_rule = rig_rule_new(g_theme);
    if (g_scratch == nullptr) g_scratch = rig_scratch_new(g_theme);
    rig_rule_set_enabled(g_rule, "blink", false);

    static const char* kExpr[] = {"NEUTRAL","HAPPY","SAD","ANGRY","SURPRISED","WINK","DIZZY","SLEEP"};
    constexpr int N = 8;
    int64_t t_render[N], t_play[N];
    int rx = 0, ry = 0;
    dh_stage_rect(g_disp->Width(), g_disp->Height(), kStageW, kStageH, &rx, &ry);
    const RigSurface surf = {g_stage, kStageW, kStageH, kStageW * 2, RIG_FMT_RGB565_LE};
    printf("PERF init rx=%d ry=%d\n", rx, ry); fflush(stdout);

    // A. 单帧渲染合成（render_expression 设表情并渲染到 g_stage + BlitStrip 到 fb_）
    for (int i = 0; i < N; ++i) {
        const uint32_t c0 = esp_cpu_get_cycle_count();
        render_expression(kExpr[i & 7]);
        g_disp->BlitStrip(rx, ry, rx + kStageW, ry + kStageH, g_stage);
        const uint32_t c1 = esp_cpu_get_cycle_count();
        t_render[i] = (int64_t)(c1 - c0);
    }
    printf("PERF post-A\n"); fflush(stdout);

    // B. 播放推进帧（rig_rule_play + 逐帧 update + rig_render_clip + BlitStrip）—— 反映实时性能
    rig_rule_reset(g_rule, 0);
    rig_rule_play(g_rule, "HAPPY", nullptr);
    for (int i = 0; i < N; ++i) {
        const double* vv = rig_rule_update(g_rule, 16);  // 16ms 时间步 ~ 62.5fps
        const uint32_t c0 = esp_cpu_get_cycle_count();
        rig_render_clip(g_theme, g_scratch, vv, &surf, nullptr, false, nullptr);
        g_disp->BlitStrip(rx, ry, rx + kStageW, ry + kStageH, g_stage);
        const uint32_t c1 = esp_cpu_get_cycle_count();
        t_play[i] = (int64_t)(c1 - c0);
    }
    printf("PERF post-B\n"); fflush(stdout);

    int64_t rmin = t_render[0], rmax = t_render[0], rsum = 0;
    int64_t pmin = t_play[0],  pmax = t_play[0],  psum = 0;
    for (int i = 0; i < N; ++i) {
        if (t_render[i] < rmin) rmin = t_render[i];
        if (t_render[i] > rmax) rmax = t_render[i];
        rsum += t_render[i];
        if (t_play[i] < pmin) pmin = t_play[i];
        if (t_play[i] > pmax) pmax = t_play[i];
        psum += t_play[i];
    }
    const double ravg = rsum / (double)N, pavg = psum / (double)N;
    const double MHz = (double)CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    printf("PERF stats rmin=%lld rmax=%lld ravg=%.0f pmin=%lld pmax=%lld pavg=%.0f (cycles @%.0fMHz)\n",
           (long long)rmin, (long long)rmax, ravg, (long long)pmin, (long long)pmax, pavg, MHz);
    fflush(stdout);

    // 内存泄漏：再循环渲染 N 次前后 PSRAM free 差值（rig 应复用 g_scratch，无新分配）。
    const size_t before = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    for (int i = 0; i < N; ++i) {
        render_expression(kExpr[i & 7]);
        g_disp->BlitStrip(rx, ry, rx + kStageW, ry + kStageH, g_stage);
    }
    const size_t after = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const int64_t leak = (int64_t)before - (int64_t)after;
    printf("PERF leak=%lld\n", (long long)leak); fflush(stdout);
    // 阈值按 QEMU 实测基线放宽到退化警戒线（400M cycles @160MHz ≈ 2.5s）：当前 avg≈125M，
    // 留 3× 余量以抓「O(n²)/明显退化」，而非卡当前慢速本身（QEMU TCG 比真机慢 10–50×，绝对
    // 数字仅作回归基准，真机绝对性能须在 175c/moe 用同一测例量）。
    TEST_ASSERT_MESSAGE(ravg < 400000000, "单帧渲染合成耗时异常退化（>2.5s@160MHz，疑似 O(n²)/回归）");
    TEST_ASSERT_MESSAGE(pavg < 400000000, "播放帧推进耗时异常退化（>2.5s@160MHz，疑似回归）");
    TEST_ASSERT_MESSAGE(leak < 16384, "渲染循环存在 PSRAM 内存泄漏（>16KB）");
    printf("PERF done\n"); fflush(stdout);
}

// SleepMode 迁移回归用例（2026-10-24 崩溃复盘）：实现在同 test 组件的
// test_sleep_transition_qemu.cc，两者均为 extern "C" 故此处前向声明即可 RUN_TEST。
extern "C" void sleep_mode_releases_takeover_regardless_of_owner(void);
extern "C" void sleep_dial_show_concurrent_corrupts_lfs(void);
// T3/T3b（StartForTest seam 起真实渲染任务）：修复路径交还即停渲染/堆完整 + 未交还前驱。
extern "C" void sleep_mode_render_task_stops_and_heap_intact_on_release(void);
extern "C" void sleep_mode_render_task_keeps_rendering_when_not_released(void);

// 睡眠表盘资源加载/降级/并发回归（2026-10-25 崩溃复盘）：实现在 test_sleep_dial_qemu.cc。
extern "C" void sleep_dial_show_missing_scene_degrades_and_lfs_stays_usable(void);
extern "C" void sleep_dial_scene_asset_present_renders_background_ac9(void);
extern "C" void sleep_app_lifecycle_via_app_manager_degrades_safely(void);
extern "C" void file_backend_second_open_steals_first_handle(void);
extern "C" void littlefs_concurrent_access_keeps_data_and_heap_intact(void);
extern "C" void storage_init_repeat_is_idempotent(void);
// T6（2026-10-30 睡眠纯时钟兜底，F-1 AC-11）：无主题包时以占位底图 + 时间文字呈现。
extern "C" void sleep_dial_missing_theme_falls_back_to_clock_only_ac11(void);
extern "C" void sleep_dial_theme_hot_swap_covers_whole_stage(void);
// T7（2026-10-30 睡眠音乐独立管线，T-13/T-19）：route-2 帧解析→解码→写 codec。
extern "C" void sleep_audio_route2_frames_decoded_and_written(void);

// ── 送显任务不被同核渲染任务饿死（回归哨兵，2026-10-28「卡在 Booting」复盘）──────────
// 背景：送显任务 qemu_disp 曾与数字人(prio 3)/钟面(prio 2)渲染任务同绑 core1 且优先级
//   更低(1)：信号量一直在给、dirty 一直置位，但送显任务抢不到 CPU —— boot 首帧能否画出
//   全凭时序运气，之后帧永远推不出去（屏永久冻在 Booting）。既有 UT 走 TriggerFlush 内的
//   同步捕获通道，不经过 FreeRTOS 调度，结构上测不到该类缺陷，故补本用例。
// 复刻形态：core1 上一条 prio 3 的**纯忙等渲染负载**（数字人超帧预算退化为 vTaskDelay(1)
//   的最坏形态），持续 FlushFrameRect；断言 push_count（送显任务实际进入 draw_bitmap 的
//   次数）在数秒内持续增长。
static void flush_load_task(void* arg) {
    auto* disp = static_cast<board_qemu::QemuDisplayDevice*>(arg);
    while (true) {
        disp->FlushFrameRect(0, 0, 8, 8);   // 小矩形：负载本身不做重活，只提供高频送显请求
    }
}

extern "C" void flush_not_starved_under_render_load(void) {
    // 只依赖**真实面板 + 真实 FreeRTOS 调度**，不依赖 rig 主题/资产/golden：这样即使 UT
    // 镜像里的资源包版本不被当前固件接受，本哨兵也仍能盯住「送显任务被饿死」这一缺陷。
    board_qemu::QemuDisplayDevice* disp = dh_ut_shared_display();
    TEST_ASSERT_NOT_NULL_MESSAGE(disp, "取不到真实 QEMU 面板设备（目标端面板不可用）");
    TEST_ASSERT_TRUE(disp->usable());

    const uint32_t before = disp->push_count();
    TaskHandle_t load = nullptr;
    TEST_ASSERT_EQUAL(pdPASS, xTaskCreatePinnedToCore(flush_load_task, "flush_load", 3072,
                                                      disp, 3, &load, 1));
    // 无图形后端下每帧推显走驱动 20ms 超时兜底：2.5s 至少可推数十帧；若送显任务被饿死，
    // 计数停在个位。阈值取 30（修复后实测数百，饿死时 ≈0~1，留 4 倍裕量）。
    vTaskDelay(pdMS_TO_TICKS(2500));
    vTaskDelete(load);
    const uint32_t pushed = disp->push_count() - before;
    printf("  忙等渲染负载下 2.5s 实际推帧 = %u（阈值 ≥30）\n", (unsigned)pushed);
    TEST_ASSERT_TRUE_MESSAGE(pushed >= 30,
        "送显任务 2.5s 内推帧 <30：被同核渲染任务饿死"
        "（kRefreshTaskPriority 必须高于所有渲染任务，见 qemu_display.cc）");
}
#endif  // CLOCK_UT_ONLY（数字人/睡眠重型 UT 包到此为止；以下时钟专用 UT 全量/CLOCK_UT_ONLY 均保留）

// 交互记忆目标端读回（20261110_record-interaction-memory / AC-58）：真实 NVS 写入
// last_act / last_mood → 读回值与写入值完全相等（写入/读回值相等即通过）。
// host 侧只锁纯逻辑口径（test/interaction_memory/）；NVS 写穿透属目标端职责。
extern "C" void interaction_memory_nvs_roundtrip_on_qemu(void) {
    TEST_ASSERT_EQUAL_MESSAGE(ESP_OK, framework::storage::Storage::Init(),
                              "统一存储门面初始化失败（NVS 硬依赖）");
    const int64_t kStamp = 1700000000LL;
    app::xiaozhi::interaction_memory::RecordSuccess(kStamp);
    const auto snap = app::xiaozhi::interaction_memory::Load();
    TEST_ASSERT_TRUE_MESSAGE(snap.has_act, "last_act 写入后读回无值");
    char want[32] = {0}, got[32] = {0};
    (void)snprintf(want, sizeof(want), "%lld", (long long)kStamp);
    (void)snprintf(got, sizeof(got), "%lld", (long long)snap.last_act);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, got, "last_act 写入/读回值不等（AC-58）");
    app::xiaozhi::interaction_memory::RecordMood("smile");
    const auto snap2 = app::xiaozhi::interaction_memory::Load();
    TEST_ASSERT_EQUAL_STRING_MESSAGE("smile", snap2.last_mood.c_str(),
                                     "last_mood 写入/读回值不等（AC-59 目标端）");
    printf("  交互记忆 NVS 往返：last_act=%s last_mood=%s 读回一致\n", got,
           snap2.last_mood.c_str());
}

// 钟表（clock-theme）真实 QEMU 集成测试（实现在 test_clock_qemu.cc，全量/CLOCK_UT_ONLY 均可见）。
extern "C" void clock_default_theme_loads_and_decodes_on_qemu(void);
extern "C" void clock_interface_presented_on_qemu(void);
extern "C" void clock_round_viewport_on_qemu(void);
extern "C" void interaction_memory_nvs_roundtrip_on_qemu(void);

// IT-9 AlarmFirmwareIT（moecat-remind F-7 / T21，实现在 test/alarm/test_alarm_firmware_it.c，
// 生产 C++ 对象经 test_alarm_it_shim.cc 桥接入；跑法 test/boot/run_alarm_it9.sh）：
// 服务端下发 → 固件工具 → littlefs 副本 → 排程 → kAlarmRinging 响铃 → 关闭/贪睡 → 离线。
extern "C" void alarm_it_tools_registered_add_reply_slot(void);
extern "C" void alarm_it_update_delete_and_invalid_params(void);
extern "C" void alarm_it_sync_overwrites_and_wall_clock(void);
extern "C" void alarm_it_ring_on_fire_tone_and_state(void);
extern "C" void alarm_it_touch_close_restores(void);
extern "C" void alarm_it_snooze_once_then_round_ends(void);
extern "C" void alarm_it_offline_fire_without_server(void);
extern "C" void alarm_it_nvs_meta_updated(void);

// IT-10/IT-11（moecat-remind 第 5 轮，实现在 test/alarm/test_{reminder,pomodoro}_firmware_it.c，
// 桥同上扩展；跑法 test/boot/run_reminder_it10.sh / run_pomodoro_it11.sh）：
// IT-10 服务端下发 → self.reminder.* 四工具 → littlefs 副本 → 间隔网格触发 → 在线/离线双路径。
// IT-11 服务端下发 → self.pomodoro.* 三工具 → 阶段状态机 → kPomodoro 屏显 → 结束提醒 → 上行帧。
extern "C" void reminder_it_tools_registered_add_reply_slot(void);
extern "C" void reminder_it_update_delete_invalid_params(void);
extern "C" void reminder_it_sync_overwrites_and_wall_clock(void);
extern "C" void reminder_it_eleventh_add_rejected(void);
extern "C" void reminder_it_grid_trigger_next_match(void);
extern "C" void reminder_it_online_offline_paths(void);
extern "C" void reminder_it_offline_fire_without_server(void);
extern "C" void reminder_it_nvs_meta_updated(void);
extern "C" void reminder_it_real_timer_callback(void);
extern "C" void pomodoro_it_tools_registered_config_ok(void);
extern "C" void pomodoro_it_config_written_to_store(void);
extern "C" void pomodoro_it_start_enters_pomodoro_and_screen(void);
extern "C" void pomodoro_it_phase_switch_alert_and_uplink(void);
extern "C" void pomodoro_it_stop_exits_and_restores(void);
extern "C" void pomodoro_it_uplink_capture_and_drop_path(void);
extern "C" void pomodoro_it_real_timer_alert(void);
extern "C" void pomodoro_it_screen_pixels(void);
// IT-16 ③段（20261114_device-timezone 设备时区，T58；合入改号：master 侧 20261113_watch-prototype-align 已占 IT-15）：真实 NVS/setenv/渲染循环
extern "C" void timezone_it_ac30_apply_positive480(void);
extern "C" void timezone_it_ac30_apply_negative300(void);
extern "C" void timezone_it_ac33_out_of_range_ignored(void);
extern "C" void timezone_it_ac31_load_from_nvs_restart(void);
extern "C" void timezone_it_ac30_clock_face_rerender_diff(void);

extern "C" void app_main(void) {
    UNITY_BEGIN();
    // 20261202_device-info-align 第二轮：维护命令帧契约（ota IT-20 / device-reset IT-1）
    extern void test_ota_trigger_subscribe_and_result_contract(void);
    extern void test_factory_reset_subscribe_and_result_contract(void);
    RUN_TEST(test_ota_trigger_subscribe_and_result_contract);
    RUN_TEST(test_factory_reset_subscribe_and_result_contract);
    // —— 数字人渲染 + 睡眠链路 UT（CLOCK_UT_ONLY 专用构建下整体排除，见上方 #ifndef 包裹）——
    RUN_TEST(env_ready_on_target);
    // 钟表格外用例（组件级，前置到重型 dh/sleep 用例之前避免被其崩溃冲掉）：
    //   · clock_default_theme_loads_and_decodes_on_qemu —— 主题装载 + 真实 JPEG 解码 + 动态层 + 堆完整；
    //   · clock_interface_presented_on_qemu            —— 组件级真实把钟面渲染送显到面板并做像素级断言。
    // 「启动默认进钟表并上屏」的完整启动链（状态机→AppManager→ClockApp 自动前台）不在 BUILD_TESTS
    // 的 UT 下跑（UT 构建特有崩溃 #3），已移交正式固件 e2e 脚本 run_clock_wake_e2e.sh 覆盖。
    RUN_TEST(clock_default_theme_loads_and_decodes_on_qemu);
    RUN_TEST(clock_interface_presented_on_qemu);
    RUN_TEST(clock_round_viewport_on_qemu);
    RUN_TEST(interaction_memory_nvs_roundtrip_on_qemu);
    // IT-9（moecat-remind F-7 / T21）8 断言：与钟表用例同为前置轻量组（互不依赖重型
    // dh/sleep 环境；用例间按①→⑧顺序共享 AlarmApp 现场与 littlefs 副本）。
    RUN_TEST(alarm_it_tools_registered_add_reply_slot);
    RUN_TEST(alarm_it_update_delete_and_invalid_params);
    RUN_TEST(alarm_it_sync_overwrites_and_wall_clock);
    RUN_TEST(alarm_it_ring_on_fire_tone_and_state);
    RUN_TEST(alarm_it_touch_close_restores);
    RUN_TEST(alarm_it_snooze_once_then_round_ends);
    RUN_TEST(alarm_it_offline_fire_without_server);
    RUN_TEST(alarm_it_nvs_meta_updated);
    // IT-10/IT-11（moecat-remind 第 5 轮）：同为前置轻量组（依赖 IT-9 已就绪的环境与状态机；
    // 用例间按①→⑧/①→⑥顺序共享副本/配置与 littlefs 现场；排 IT-9 之后、重型 dh/sleep 之前）。
    RUN_TEST(reminder_it_tools_registered_add_reply_slot);
    RUN_TEST(reminder_it_update_delete_invalid_params);
    RUN_TEST(reminder_it_sync_overwrites_and_wall_clock);
    RUN_TEST(reminder_it_eleventh_add_rejected);
    RUN_TEST(reminder_it_grid_trigger_next_match);
    RUN_TEST(reminder_it_online_offline_paths);
    RUN_TEST(reminder_it_offline_fire_without_server);
    RUN_TEST(reminder_it_nvs_meta_updated);
    RUN_TEST(reminder_it_real_timer_callback);
    RUN_TEST(pomodoro_it_tools_registered_config_ok);
    RUN_TEST(pomodoro_it_config_written_to_store);
    RUN_TEST(pomodoro_it_start_enters_pomodoro_and_screen);
    RUN_TEST(pomodoro_it_phase_switch_alert_and_uplink);
    RUN_TEST(pomodoro_it_stop_exits_and_restores);
    RUN_TEST(pomodoro_it_uplink_capture_and_drop_path);
    RUN_TEST(pomodoro_it_real_timer_alert);
    RUN_TEST(pomodoro_it_screen_pixels);
    // IT-16 ③段（20261114_device-timezone T58）5 断言：与钟表/闹钟同为前置轻量组
    //（真实 NVS/littlefs/渲染循环；顺序依赖：①建立基线 → ②换值 → ③越界维持 → ④重启恢复 → ⑤像素证据）。
    RUN_TEST(timezone_it_ac30_apply_positive480);
    RUN_TEST(timezone_it_ac30_apply_negative300);
    RUN_TEST(timezone_it_ac33_out_of_range_ignored);
    RUN_TEST(timezone_it_ac31_load_from_nvs_restart);
    RUN_TEST(timezone_it_ac30_clock_face_rerender_diff);
    RUN_TEST(render_matches_preview_golden);
    RUN_TEST(present_source_matches_render_tiled);
    RUN_TEST(incremental_dirty_matches_full_on_panel);
    RUN_TEST(render_present_perf);
    // 送显饿死回归哨兵（2026-10-28）：必须排在 render_present_perf 之后（perf 末位常驻设备）。
    RUN_TEST(flush_not_starved_under_render_load);
    // SleepMode 迁移回归（2026-10-24 崩溃复盘，见 test_sleep_transition_qemu.cc 头注释）：
    // 熄屏态强制交还 + 迁移并发下渲染停止 / 堆完整性 —— 像素比对 UT 结构性测不到的那一段。
    RUN_TEST(sleep_mode_releases_takeover_regardless_of_owner);
    // T3/T3b（StartForTest seam，2026-10-25）：起生产同款 dhuman_render_task 复现「接管未交还」
    // 渲染路径——修复路径（交还→SetPresenting(false)）下堆完整/渲染停止；未交还前驱（持续渲染）。
    // 排在 T1 之后、T2 之前：T2 末位会常驻 QemuDisplayDevice 占用 PSRAM，避免影响本组用例。
    RUN_TEST(sleep_mode_render_task_stops_and_heap_intact_on_release);
    RUN_TEST(sleep_mode_render_task_keeps_rendering_when_not_released);
    // 睡眠表盘链路回归（2026-10-25 崩溃复盘，见 test_sleep_dial_qemu.cc 头注释）：
    // 资源缺失降级（AC-5）+ SleepApp 全链路 + FileBackend 句柄隔离 + 并发 littlefs +
    // Init 幂等 —— SleepApp::Start → SleepDial::Show → ReadAsset → littlefs 真实路径。
    RUN_TEST(sleep_dial_show_missing_scene_degrades_and_lfs_stays_usable);
    RUN_TEST(sleep_dial_scene_asset_present_renders_background_ac9);
    RUN_TEST(sleep_app_lifecycle_via_app_manager_degrades_safely);
    RUN_TEST(file_backend_second_open_steals_first_handle);
    RUN_TEST(littlefs_concurrent_access_keeps_data_and_heap_intact);
    RUN_TEST(storage_init_repeat_is_idempotent);
    // T6（F-1 AC-11）：无主题包 → 纯时钟兜底呈现（占位底图 + 时间文字）并对真实送显像素
    // 断言。排在此处而非末尾：它同样 new 一个常驻 QemuDisplayDevice 占 PSRAM，需先于末尾
    // 的负向对照用例拿到内存。
    RUN_TEST(sleep_dial_missing_theme_falls_back_to_clock_only_ac11);
    // T9（2026-11-11 渲染回归）：纯时钟兜底→主题热替换，断言主题首帧整屏推送
    // （哨兵色判据；锁定 full_redraw 全屏矩形被 sfx_render「输出参数」清零语义吞掉的根因）。
    RUN_TEST(sleep_dial_theme_hot_swap_covers_whole_stage);
    // T7（T-13/T-19）：route-2 睡眠音乐链路真实解码并写 codec（对小智 route-0 无干扰）。
    RUN_TEST(sleep_audio_route2_frames_decoded_and_written);
    // SleepMode 崩溃负向对照 UT（test_sleep_transition_qemu.cc）放最后：其会创建 QemuDisplayDevice
    // 常驻送显任务并占用 PSRAM，排在末尾可避免影响前述用例（尤其 T4 的并发任务创建）。
    RUN_TEST(sleep_dial_show_concurrent_corrupts_lfs);
    // 钟表（clock-theme）真实 QEMU 集成测试：内置默认主题装载 + 真实 JPEG 解码 + 动态层（DEV-10）。
    //（已前置到重型用例之前执行，见上方 RUN_TEST 调用。）
    UNITY_END();
}
