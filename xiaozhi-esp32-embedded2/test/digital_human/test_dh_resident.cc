// test_dh_resident.cc — 数字人主题资源开机长驻的清缓存 API（20261110_dh-resident-load / AC-99）。
//
// 断言指向行为结果（像素逐字节等价 / 记账归 0 / 压缩流保留），不依赖日志：
//   ① rig_theme_evict_pixel_cache 清空全部已展开缓存（pix_bufs 置 NULL、images[].rgba 置 NULL、
//      pix_cached_bytes 归 0），压缩流与结构保留；
//   ② 清空后经 rig_image_pixels 重取像素与清空前**逐字节等价**（复用同一 inflate 路径），
//      且记账精确重填；
//   ③ 边界：未展开即清空安全 / 重复清空安全 / 空指针安全；
//   ④ 真实出厂包（106 素材）多素材清空-重取等价（长驻形态下交还只清易变部分的正确性）。

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

#include "rig/rig_pack.h"
#include "rig/rig_types.h"
#include "unity.h"

#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif

static const uint32_t HDR = 64, ENTRY = 32, FLAG_CRC = 1u, VER3 = 3;

static void wr_u32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFF);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFF);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFF);
}

// 构造 v3 合成包：单张 RGBA8888 图（w×h）量化 + 逐素材 zlib 压缩（与 test_rig_pack_v3 同布局）。
static std::vector<uint8_t> make_v3(const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<uint8_t> compact((size_t)w * h * 3);
    for (int p = 0; p < w * h; ++p) {
        uint8_t r = rgba[p * 4], g = rgba[p * 4 + 1], b2 = rgba[p * 4 + 2], a = rgba[p * 4 + 3];
        uint8_t r5 = r >> 3, g6 = g >> 2, b5 = b2 >> 3;
        uint16_t c = (uint16_t)((b5 << 11) | (g6 << 5) | r5);
        compact[p * 3 + 0] = (uint8_t)(c & 0xFF);
        compact[p * 3 + 1] = (uint8_t)((c >> 8) & 0xFF);
        compact[p * 3 + 2] = a;
    }
    uLongf csz = compressBound(compact.size());
    std::vector<uint8_t> z(csz);
    if (compress(z.data(), &csz, compact.data(), compact.size()) != Z_OK) abort();
    z.resize(csz);
    const uint32_t dsize = (uint32_t)csz;

    const std::string json = R"({"meta":{"engine":"rig/v3","version":3,"theme_id":"v3host","name":"h","logic_size":[4,4]},"parameters":[{"name":"P","min":0,"max":1,"neutral":0.5,"group":"g1","discrete":false}],"parts":[{"id":"root","type":"group","place":[0,0,4,4]},{"id":"pic","type":"image","image":"a.png","place":[0,0,4,4],"parent":"root","z":1,"alpha":1}],"bindings":[{"param":"P","prop":"tx","parts":["pic"],"scale":10}],"expressions":{"GO":{"levels":{"BIG":{"params":{"P":1.0}}},"timing":{"in_ms":100}}}})";
    const size_t json_off = HDR;
    const size_t entry_off = json_off + ((json.size() + 3) / 4) * 4;
    const std::string pool = "a.png\0";
    const size_t pool_off = entry_off + ENTRY;
    const size_t blob_off = pool_off + ((pool.size() + 3) / 4) * 4;

    std::vector<uint8_t> blob = z;
    while (blob.size() % 4) blob.push_back(0);
    std::vector<uint8_t> b(blob_off + blob.size(), 0);
    memcpy(&b[0], "XZRG", 4);
    wr_u32(b, 4, VER3);
    wr_u32(b, 8, FLAG_CRC);
    wr_u32(b, 12, 0);
    wr_u32(b, 16, (uint32_t)json_off);
    wr_u32(b, 20, (uint32_t)json.size());
    wr_u32(b, 24, (uint32_t)entry_off);
    wr_u32(b, 28, 1);
    wr_u32(b, 32, (uint32_t)pool_off);
    wr_u32(b, 36, (uint32_t)pool.size());
    wr_u32(b, 40, (uint32_t)blob_off);
    wr_u32(b, 44, (uint32_t)blob.size());
    memcpy(&b[json_off], json.data(), json.size());
    memcpy(&b[pool_off], pool.data(), pool.size());
    memcpy(&b[blob_off], blob.data(), blob.size());
    uint8_t* e = &b[entry_off];
    wr_u32(b, entry_off + 0, 0);
    wr_u32(b, entry_off + 4, (uint32_t)pool.size());
    wr_u32(b, entry_off + 8, 0);
    wr_u32(b, entry_off + 12, dsize);
    e[16] = (uint8_t)w; e[17] = 0;
    e[18] = (uint8_t)h; e[19] = 0;
    e[20] = 1;  // fmt: RGB565+A8
    uint32_t c = 0xFFFFFFFFu;
    const size_t segs[4][2] = {{json_off, json.size()}, {entry_off, ENTRY},
                               {pool_off, pool.size()}, {blob_off, blob.size()}};
    for (int s = 0; s < 4; ++s)
        for (size_t i = 0; i < segs[s][1]; ++i) {
            c ^= b[segs[s][0] + i];
            for (int k = 0; k < 8; ++k)
                c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1)));
        }
    wr_u32(b, 12, ~c);
    return b;
}

static RigTheme* load_theme(const std::vector<uint8_t>& pack) {
    RigTheme* t = nullptr;
    char err[160] = {0};
    const RigErr e = rig_pack_load(pack.data(), pack.size(), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT(RIG_OK, (int)e);
    TEST_ASSERT_NOT_NULL(t);
    return t;
}

void setUp(void) {}
void tearDown(void) {}

// ①② 合成包：展开 → 快照 → 清空（记账归 0 / 指针置 NULL / 压缩流保留）→ 重取逐字节等价。
static void test_evict_reexpand_byte_equal(void) {
    std::vector<uint8_t> rgba(16 * 4);
    for (int i = 0; i < 16 * 4; ++i) rgba[i] = (uint8_t)(i * 7 + 3);
    auto pack = make_v3(rgba, 4, 4);
    RigTheme* t = load_theme(pack);
    TEST_ASSERT_NOT_NULL(t->pix_bufs);
    TEST_ASSERT_NULL(t->pix_bufs[0]);            // 装载后懒展开：未取用前缓存为空

    const uint8_t* px = rig_image_pixels(t, 0);
    TEST_ASSERT_NOT_NULL(px);
    const size_t need = (size_t)t->images[0].w * t->images[0].h * 4;
    TEST_ASSERT_EQUAL_UINT32((uint32_t)(4 * 4 * 4), (uint32_t)need);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)need, (uint32_t)t->pix_cached_bytes);
    std::vector<uint8_t> snap(px, px + need);

    // 压缩流在清空前有效（长驻保留的主体）。
    TEST_ASSERT_NOT_NULL(t->comp_bufs);
    TEST_ASSERT_NOT_NULL(t->comp_bufs[0]);

    rig_theme_evict_pixel_cache(t);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)t->pix_cached_bytes);
    TEST_ASSERT_NULL(t->pix_bufs[0]);
    TEST_ASSERT_NULL(t->images[0].rgba);         // 与 LRU 淘汰同模式：防悬垂
    TEST_ASSERT_NOT_NULL(t->comp_bufs[0]);       // 压缩流保留（长驻）

    const uint8_t* px2 = rig_image_pixels(t, 0); // 重取：从保留的压缩流重展开
    TEST_ASSERT_NOT_NULL(px2);
    TEST_ASSERT_EQUAL_MEMORY(snap.data(), px2, need);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)need, (uint32_t)t->pix_cached_bytes);  // 记账精确重填
    rig_theme_free(t);
}

// ③ 边界：未展开即清空 / 重复清空 / 空指针，均安全且无副作用。
static void test_evict_edge_safety(void) {
    std::vector<uint8_t> rgba(16 * 4, 99);
    auto pack = make_v3(rgba, 4, 4);
    RigTheme* t = load_theme(pack);

    rig_theme_evict_pixel_cache(t);              // 未展开即清空：安全
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)t->pix_cached_bytes);
    TEST_ASSERT_NOT_NULL(rig_image_pixels(t, 0));
    rig_theme_evict_pixel_cache(t);              // 重复清空：安全
    rig_theme_evict_pixel_cache(t);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)t->pix_cached_bytes);
    TEST_ASSERT_NOT_NULL(rig_image_pixels(t, 0));  // 清空后仍可正常取用
    rig_theme_evict_pixel_cache(nullptr);        // 空指针：安全
    rig_theme_free(t);
}

// ④ 真实出厂包（106 素材）：多素材展开 → 清空 → 逐素材重取逐字节等价。
static void test_real_pack_evict_reexpand_equal(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    if (f == nullptr) {
        TEST_IGNORE_MESSAGE("出厂主题包不存在（未打包出厂资源），跳过真实包用例");
        return;
    }
    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> pack((size_t)sz);
    const size_t rd = fread(pack.data(), 1, pack.size(), f);
    fclose(f);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)sz, (uint32_t)rd);

    RigTheme* t = load_theme(pack);
    TEST_ASSERT_TRUE(t->image_count >= 3);       // 出厂包 106 素材

    const int kProbe = 3;                        // 前 3 素材（≤3×518400B < 默认预算 2MB）
    std::vector<std::vector<uint8_t>> snap(kProbe);
    size_t total = 0;
    for (int i = 0; i < kProbe; ++i) {
        const uint8_t* px = rig_image_pixels(t, i);
        TEST_ASSERT_NOT_NULL(px);
        const size_t need = (size_t)t->images[i].w * t->images[i].h * 4;
        snap[i].assign(px, px + need);
        total += need;
    }
    TEST_ASSERT_EQUAL_UINT32((uint32_t)total, (uint32_t)t->pix_cached_bytes);

    rig_theme_evict_pixel_cache(t);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)t->pix_cached_bytes);
    for (int i = 0; i < t->image_count; ++i) {
        TEST_ASSERT_NULL(t->pix_bufs[i]);
        TEST_ASSERT_NULL(t->images[i].rgba);
        TEST_ASSERT_NOT_NULL(t->comp_bufs[i]);   // 全部压缩流保留（长驻）
    }

    for (int i = 0; i < kProbe; ++i) {           // 重取逐字节等价 + 记账重填
        const uint8_t* px = rig_image_pixels(t, i);
        TEST_ASSERT_NOT_NULL(px);
        TEST_ASSERT_EQUAL_MEMORY(snap[i].data(), px, snap[i].size());
    }
    TEST_ASSERT_EQUAL_UINT32((uint32_t)total, (uint32_t)t->pix_cached_bytes);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_evict_reexpand_byte_equal);
    RUN_TEST(test_evict_edge_safety);
    RUN_TEST(test_real_pack_evict_reexpand_equal);
    return UNITY_END();
}
