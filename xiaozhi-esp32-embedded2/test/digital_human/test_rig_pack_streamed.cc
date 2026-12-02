// test_rig_pack_streamed.cc — 分段流式装载（20261026 / REQ-28 / AC-70 / AC-71）。
//
// 背景：moe（8MiB PSRAM）上 5.06MiB 主题包加载失败，实测「PSRAM 空闲 5,860,828（> 申请
// 5,307,464）而最大连续块只有 4,980,736」——总量够、连续性差 319KiB。根因是装载要求
// 「整包落在单一连续块」。本组用例证明：分段流式装载与整包装载**等价**，且不再依赖
// 任何 ≥ 包体积的连续块。
//
// 四条断言（全部可自动判定）：
//  ① 等价性（AC-71）：合成夹具 + 真实出厂包各跑一遍，两条路径产出的 RigTheme 逐项一致，
//     含每个素材 RGBA 像素**逐字节**相同；
//  ② 无大块依赖（AC-70）：任何单次分配都不超过「最大单个素材」的字节数；
//  ③ 对照组：在「≥ 包体积的申请必然失败」的 mock 分配器下，整包路径必然失败（复现现场），
//     而流式路径仍成功——两者形成因果闭环，防止断言松动；
//  ④ 健壮性：流式读取被截断时必须明确报 RIG_ERR_TRUNCATED，不得产出半吊子主题。

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_types.h"
#include "unity.h"

#include <zlib.h>

#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif

static const uint32_t HDR_SIZE = 64, ENTRY_SIZE = 32, FLAG_CRC = 1u;

static void wr_u32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFF);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFF);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFF);
}

// ── 现场构造合法最小包（与 pack_rig.py 同一份格式契约，XZRG v3）────────────
static std::vector<uint8_t> make_pack(const std::vector<std::pair<std::string, int>>& imgs,
                                      const std::string& json) {
    const size_t json_off = HDR_SIZE;
    const size_t entry_off = json_off + ((json.size() + 3) / 4) * 4;
    // 1) 构造每张图 RGBA8888 像素（红→绿渐变）
    struct Raw { std::vector<uint8_t> rgba; int w = 0, h = 0; };
    std::vector<Raw> raw;
    for (const auto& im : imgs) {
        const int px = im.second;
        Raw r; r.w = (px == 16 ? 4 : 8); r.h = (px == 16 ? 4 : 2); r.rgba.resize(px * 4);
        for (int p = 0; p < px; ++p) {
            r.rgba[p * 4 + 0] = (uint8_t)(p * 8);
            r.rgba[p * 4 + 1] = (uint8_t)(255 - p * 8);
            r.rgba[p * 4 + 2] = 64;
            r.rgba[p * 4 + 3] = (uint8_t)((p % 3 == 0) ? 255 : 128);
        }
        raw.push_back(std::move(r));
    }
    // 2) 量化 RGB565(小端 2B)+A8(1B) 紧凑 3B/px + 逐素材 zlib 压缩（XZRG v3）
    std::string pool;
    std::vector<std::array<uint32_t, 4>> ents;
    std::vector<uint8_t> blob;
    size_t name_off = 0;
    for (size_t i = 0; i < imgs.size(); ++i) {
        const auto& r = raw[i];
        std::vector<uint8_t> compact((size_t)r.w * r.h * 3);
        for (int p = 0; p < r.w * r.h; ++p) {
            uint8_t cr = r.rgba[p * 4], cg = r.rgba[p * 4 + 1], cb = r.rgba[p * 4 + 2],
                    ca = r.rgba[p * 4 + 3];
            uint8_t r5 = cr >> 3, g6 = cg >> 2, b5 = cb >> 3;
            uint16_t c565 = (uint16_t)((b5 << 11) | (g6 << 5) | r5);
            compact[p * 3 + 0] = (uint8_t)(c565 & 0xFF);
            compact[p * 3 + 1] = (uint8_t)((c565 >> 8) & 0xFF);
            compact[p * 3 + 2] = ca;
        }
        uLongf csz = compressBound(compact.size());
        std::vector<uint8_t> comp(csz);
        if (compress(comp.data(), &csz, compact.data(), compact.size()) != Z_OK) abort();
        comp.resize(csz);
        const uint32_t dsize = (uint32_t)csz;
        const uint32_t data_off = (uint32_t)blob.size();
        blob.insert(blob.end(), comp.begin(), comp.end());
        while (blob.size() % 4) blob.push_back(0);
        ents.push_back({(uint32_t)name_off, (uint32_t)(imgs[i].first.size() + 1), data_off, dsize});
        pool.append(imgs[i].first); pool.push_back('\0');
        name_off += imgs[i].first.size() + 1;
    }
    const size_t pool_off = entry_off + ENTRY_SIZE * imgs.size();
    const size_t blob_off = pool_off + ((pool.size() + 3) / 4) * 4;

    std::vector<uint8_t> b(blob_off + blob.size(), 0);
    memcpy(&b[0], "XZRG", 4);
    wr_u32(b, 4, 3);            // version（XZRG v3）
    wr_u32(b, 8, FLAG_CRC);     // flags
    wr_u32(b, 12, 0);           // crc（稍后回填）
    wr_u32(b, 16, (uint32_t)json_off);
    wr_u32(b, 20, (uint32_t)json.size());
    wr_u32(b, 24, (uint32_t)entry_off);
    wr_u32(b, 28, (uint32_t)imgs.size());
    wr_u32(b, 32, (uint32_t)pool_off);
    wr_u32(b, 36, (uint32_t)pool.size());
    wr_u32(b, 40, (uint32_t)blob_off);
    wr_u32(b, 44, (uint32_t)blob.size());
    memcpy(&b[json_off], json.data(), json.size());
    memcpy(&b[pool_off], pool.data(), pool.size());
    memcpy(&b[blob_off], blob.data(), blob.size());
    for (size_t i = 0; i < imgs.size(); ++i) {
        const size_t eo = entry_off + i * ENTRY_SIZE;
        wr_u32(b, eo + 0, ents[i][0]);
        wr_u32(b, eo + 4, ents[i][1]);
        wr_u32(b, eo + 8, ents[i][2]);
        wr_u32(b, eo + 12, ents[i][3]);
        const int px = imgs[i].second;
        b[eo + 16] = (uint8_t)(px == 16 ? 4 : 8);
        b[eo + 18] = (uint8_t)(px == 16 ? 4 : 2);
        b[eo + 20] = 1;  // RGB565A8
    }
    uint32_t c = 0xFFFFFFFFu;
    const size_t segs[4][2] = {{json_off, json.size()},
                               {entry_off, ENTRY_SIZE * imgs.size()},
                               {pool_off, pool.size()},
                               {blob_off, blob.size()}};
    for (int s = 0; s < 4; ++s)
        for (size_t i = 0; i < segs[s][1]; ++i) {
            c ^= b[segs[s][0] + i];
            for (int k = 0; k < 8; ++k)
                c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1)));
        }
    wr_u32(b, 12, ~c);
    return b;
}

static std::string good_json() {
    return R"({
  "meta": {"engine":"rig/v3","version":3,"theme_id":"stream-host","name":"host","logic_size":[100,100]},
  "parameters": [{"name":"Gauge","min":0,"max":1,"neutral":0.5,"group":"g1","discrete":false}],
  "parts": [{"id":"root","type":"group","place":[0,0,100,100]},
            {"id":"pic","type":"image","image":"a.png","place":[0,0,50,50],"parent":"root","z":1,"alpha":1},
            {"id":"pic2","type":"image","image":"b.png","place":[50,0,50,50],"parent":"root","z":2,"alpha":1}],
  "bindings": [{"param":"Gauge","prop":"tx","parts":["pic"],"scale":10}],
  "expressions": {"GO":{"levels":{"BIG":{"params":{"Gauge":1.0}}},"timing":{"in_ms":100}}}
})";
}

// ── 段读取替身：统计「单次请求的最大长度」（用于证明没有整包级请求）──────
struct Src {
    const uint8_t* p;
    size_t n;
    size_t max_req;
};

static size_t read_at(void* ctx, size_t off, uint8_t* dst, size_t len) {
    Src* s = (Src*)ctx;
    if (len > s->max_req) s->max_req = len;
    if (off >= s->n) return 0;
    if (off + len > s->n) len = s->n - off;   // 越界 ⇒ 短读（装载应判截断）
    memcpy(dst, s->p + off, len);
    return len;
}

// ── 可替换分配器：①统计最大单次申请 ②可拒绝「≥ 某阈值」的申请 ───────────
static size_t s_max_alloc = 0;
static size_t s_deny_from = (size_t)-1;   // >= 该值的申请一律失败（模拟拿不到连续大块）

static void* tracked_alloc(size_t n) {
    if (n >= s_deny_from) return NULL;
    if (n > s_max_alloc) s_max_alloc = n;
    return malloc(n);
}
static void tracked_free(void* p) { free(p); }

// AC-71：两条路径产出的主题必须逐项一致（素材像素逐字节）。
// 懒展开（20261102_dh-lazy-pixel / AC-83）后装载期 images[i].rgba 恒为 NULL，
// 比对前先经 rig_theme_materialize_all 走同一 inflate 全量展开，再逐字节对比
// 两条路径（整包/流式）解压结果——正是要证明「复用同一解压 → 逐字节等价」。
static void assert_themes_equal(RigTheme* a, RigTheme* b) {
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE_MESSAGE(rig_theme_materialize_all(a), "整包路径展开失败");
    TEST_ASSERT_TRUE_MESSAGE(rig_theme_materialize_all(b), "流式路径展开失败");
    TEST_ASSERT_EQUAL_STRING(a->theme_id, b->theme_id);
    TEST_ASSERT_EQUAL_INT(a->image_count, b->image_count);
    TEST_ASSERT_EQUAL_INT(a->param_count, b->param_count);
    TEST_ASSERT_EQUAL_INT(a->derived_count, b->derived_count);
    TEST_ASSERT_EQUAL_INT(a->part_count, b->part_count);
    TEST_ASSERT_EQUAL_INT(a->binding_count, b->binding_count);
    TEST_ASSERT_EQUAL_INT(a->expr_count, b->expr_count);
    TEST_ASSERT_EQUAL_INT(a->motion_count, b->motion_count);
    TEST_ASSERT_EQUAL_INT(a->behavior_count, b->behavior_count);
    TEST_ASSERT_EQUAL_INT(a->command_count, b->command_count);
    for (int i = 0; i < a->image_count; ++i) {
        const uint32_t px = (uint32_t)a->images[i].w * a->images[i].h;
        TEST_ASSERT_EQUAL_STRING(a->images[i].name, b->images[i].name);
        TEST_ASSERT_EQUAL_INT(a->images[i].w, b->images[i].w);
        TEST_ASSERT_EQUAL_INT(a->images[i].h, b->images[i].h);
        // size 为压缩后字节数，整包==流式应一致；像素展开为 4B/px，按 w*h*4 比较（v3）。
        TEST_ASSERT_EQUAL_UINT((unsigned)a->images[i].size, (unsigned)b->images[i].size);
        TEST_ASSERT_NOT_NULL_MESSAGE(a->images[i].rgba, "整包路径像素为空");
        TEST_ASSERT_NOT_NULL_MESSAGE(b->images[i].rgba, "流式路径像素为空");
        TEST_ASSERT_EQUAL_MEMORY(a->images[i].rgba, b->images[i].rgba, px * 4);
    }
}

void setUp(void) {
    s_max_alloc = 0;
    s_deny_from = (size_t)-1;
    rig_mem_set(tracked_alloc, tracked_free);
}
void tearDown(void) { rig_mem_set(malloc, free); }

// ① 合成夹具：分段 == 整包，逐字节等价。
static void test_streamed_equals_whole_synthetic(void) {
    const auto b = make_pack({{"a.png", 16}, {"b.png", 16}}, good_json());
    char err[192] = {0};
    RigTheme* whole = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK, rig_pack_load(b.data(), b.size(), &whole, err, sizeof(err)));
    Src s = {b.data(), b.size(), 0};
    RigTheme* stream = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK,
                          rig_pack_load_streamed(read_at, &s, b.size(), &stream, err, sizeof(err)));
    assert_themes_equal(whole, stream);
    // 流式路径：像素必须是按素材分散持有的（否则说明又走回了整包老路）。
    TEST_ASSERT_EQUAL_INT(2, stream->pix_buf_count);
    TEST_ASSERT_NULL(stream->pack_buf);
    rig_theme_free(whole);
    rig_theme_free(stream);
}

// ① 真实出厂包（5.06MiB）：同一份证据在真实规模上再验一遍。
static void test_streamed_equals_whole_real_theme(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, DH_THEME_BIN);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b((size_t)n);
    TEST_ASSERT_EQUAL_UINT((unsigned)n, (unsigned)fread(b.data(), 1, (size_t)n, f));
    fclose(f);

    char err[192] = {0};
    RigTheme* whole = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK, rig_pack_load(b.data(), b.size(), &whole, err, sizeof(err)));
    Src s = {b.data(), b.size(), 0};
    RigTheme* stream = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK,
                          rig_pack_load_streamed(read_at, &s, b.size(), &stream, err, sizeof(err)));
    assert_themes_equal(whole, stream);
    printf("  真实包 %u.%02u MB / 素材 %d 个，最大单次请求 %u 字节\n",
           (unsigned)(b.size() / 1048576u), (unsigned)((b.size() % 1048576u) * 100u / 1048576u),
           stream->image_count, (unsigned)s.max_req);
    rig_theme_free(whole);
    rig_theme_free(stream);
}

// ② AC-70 核心：装载过程中**任何单次分配都不超过最大单个素材**的字节数，
//    自然也就不可能有「整包体积」级的连续内存请求。
static void test_no_allocation_reaches_pack_size(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, DH_THEME_BIN);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b((size_t)n);
    TEST_ASSERT_EQUAL_UINT((unsigned)n, (unsigned)fread(b.data(), 1, (size_t)n, f));
    fclose(f);

    RigTheme* t = nullptr;
    char err[192] = {0};
    Src s = {b.data(), b.size(), 0};
    TEST_ASSERT_EQUAL_INT(RIG_OK, rig_pack_load_streamed(read_at, &s, b.size(), &t, err, sizeof(err)));
    size_t biggest = 0;   // 单素材展开尺寸（w*h*4）最大者；单次分配峰值须 ≤ 此（AC-70）
    for (int i = 0; i < t->image_count; ++i) {
        const uint32_t px = (uint32_t)t->images[i].w * t->images[i].h;
        if (px * 4 > biggest) biggest = px * 4;
    }
    printf("  最大单次分配 %u / 最大单素材 %u / 包体积 %u\n",
           (unsigned)s_max_alloc, (unsigned)biggest, (unsigned)b.size());
    TEST_ASSERT_TRUE_MESSAGE(s_max_alloc <= biggest,
                             "出现了超过单个素材体积的分配 ⇒ 仍是整包级连续块依赖");
    rig_theme_free(t);
}

// ③ 对照组：同一分配器下拒绝「≥ 包体积」的申请——**整包路径必须失败**（正是真机现场），
//    而流式路径必须成功。两条同时成立才说明修复真正对症。
static void test_whole_load_fails_without_continuous_block(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, DH_THEME_BIN);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b((size_t)n);
    TEST_ASSERT_EQUAL_UINT((unsigned)n, (unsigned)fread(b.data(), 1, (size_t)n, f));
    fclose(f);

    char err[192] = {0};
    // 整包路径：内部会申请「与包同体积」的一块用于拷贝 ⇒ 必然失败（RIG_ERR_NOMEM）。
    s_deny_from = b.size();
    RigTheme* whole = nullptr;
    const RigErr we = rig_pack_load(b.data(), b.size(), &whole, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_ERR_NOMEM, we,
                                  "对照组失效：整包路径居然不需要连续大块，本断言失去意义");
    TEST_ASSERT_NULL(whole);

    // 流式路径：同样约束下必须成功。
    Src s = {b.data(), b.size(), 0};
    RigTheme* stream = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK,
                          rig_pack_load_streamed(read_at, &s, b.size(), &stream, err, sizeof(err)));
    TEST_ASSERT_NOT_NULL(stream);
    rig_theme_free(stream);
}

// ④ 流式读取被截断：必须明确报 TRUNCATED，不得产出半吊子主题。
static void test_truncated_stream_rejected(void) {
    const auto b = make_pack({{"a.png", 16}, {"b.png", 16}}, good_json());
    Src s = {b.data(), b.size() - 200, 0};   // 尾部少给 200 字节
    RigTheme* t = nullptr;
    char err[192] = {0};
    const RigErr e = rig_pack_load_streamed(read_at, &s, b.size(), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT(RIG_ERR_TRUNCATED, e);
    TEST_ASSERT_NULL(t);
    printf("  截断 rejected: %s\n", err);
}

// 参数边界：reader / out 为空时必须是 ARG，不得崩溃。
static void test_streamed_arg_guards(void) {
    const auto b = make_pack({{"a.png", 16}, {"b.png", 16}}, good_json());
    Src s = {b.data(), b.size(), 0};
    char err[192] = {0};
    RigTheme* t = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_ERR_ARG, rig_pack_load_streamed(nullptr, &s, b.size(), &t, err, sizeof(err)));
    TEST_ASSERT_EQUAL_INT(RIG_ERR_ARG, rig_pack_load_streamed(read_at, &s, b.size(), nullptr, err, sizeof(err)));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_streamed_equals_whole_synthetic);
    RUN_TEST(test_streamed_equals_whole_real_theme);
    RUN_TEST(test_no_allocation_reaches_pack_size);
    RUN_TEST(test_whole_load_fails_without_continuous_block);
    RUN_TEST(test_truncated_stream_rejected);
    RUN_TEST(test_streamed_arg_guards);
    return UNITY_END();
}
