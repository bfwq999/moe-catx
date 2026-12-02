// test_rig_pack_v3.cc — XZRG v3（20261028）：逐素材 zlib 流 + RGB565+A8 展开。
//
// 断言指向展开像素 / 错误码（TP-S9），不依赖日志。
//   ① 旧 XZRG v2（version=2）加载必须明确拒绝（AC-73 / TP-B12）；
//   ② 压缩数据损坏（zlib 流被篡改）→ 解压失败 → RIG_ERR_IMAGE（TP-B12）；
//   ③ 压缩包解压展开回 RGBA8888，与「源 888 经相同 565 量化再扩位」参考逐字节相同（AC-47 / TP-F33）；
//   ④ 真实出厂 v3 包可加载、106 素材、每个素材展开像素非空（AC-47 / AC-73）。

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
static uint32_t rd_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// 构造 v3 合成包：单张 RGBA8888 图（w×h）量化 + 逐素材 zlib 压缩。
static std::vector<uint8_t> make_v3(const std::vector<uint8_t>& rgba, int w, int h,
                                    uint32_t version = VER3, uint8_t fmt = 1) {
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
    wr_u32(b, 4, version);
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
    e[20] = fmt;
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

void setUp(void) {}
void tearDown(void) {}

// AC-73 / TP-B12：旧 XZRG v2（version=2）加载必须明确拒绝。
static void test_old_v2_rejected(void) {
    std::vector<uint8_t> rgba(16 * 4, 128);
    auto b = make_v3(rgba, 4, 4, /*version=*/2);
    RigTheme* t = nullptr; char err[192] = {0};
    const RigErr e = rig_pack_load(b.data(), b.size(), &t, err, sizeof(err));
    printf("  v2 → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT(RIG_ERR_VERSION, e);
    TEST_ASSERT_NULL(t);
}

// TP-B12：压缩数据损坏（zlib 流被篡改）→ 解压失败。
// 懒展开（20261102_dh-lazy-pixel / AC-83）后装载期不再 inflate，损坏在首次
// 取像（rig_image_pixels）时才暴露：装载成功、取像返回 NULL。
static void test_compressed_corrupt_rejected(void) {
    std::vector<uint8_t> rgba(16 * 4, 128);
    auto b = make_v3(rgba, 4, 4);
    const uint32_t blob_off = rd_u32(b.data() + 40);
    b[blob_off] ^= 0xFF;   // 破坏首字节 zlib 流
    wr_u32(b, 8, 0);       // 关 CRC，让损坏直达解压层（否则先被 CRC 拦截）
    RigTheme* t = nullptr; char err[192] = {0};
    const RigErr e = rig_pack_load(b.data(), b.size(), &t, err, sizeof(err));
    printf("  corrupt load → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);   // 懒展开：装载不 inflate，损坏不在此暴露
    TEST_ASSERT_NOT_NULL(t);
    // 首次取像才 inflate → 失败（NULL）；整量展开亦判失败。
    TEST_ASSERT_NULL_MESSAGE(rig_image_pixels(t, 0), "损坏压缩流取像应失败");
    TEST_ASSERT_FALSE_MESSAGE(rig_theme_materialize_all(t), "损坏压缩流全量展开应失败");
    rig_theme_free(t);
}

// AC-47 / TP-F33：v3 压缩包解压展开回 RGBA8888，与「源 888 经相同 565 量化再扩位」参考逐字节相同。
static void test_expand_roundtrip_matches_reference(void) {
    std::vector<uint8_t> rgba(16 * 4);
    for (int p = 0; p < 16; ++p) {
        rgba[p * 4 + 0] = (uint8_t)(p * 16);
        rgba[p * 4 + 1] = (uint8_t)(255 - p * 16);
        rgba[p * 4 + 2] = 64;
        rgba[p * 4 + 3] = (uint8_t)((p % 3 == 0) ? 255 : 128);
    }
    auto b = make_v3(rgba, 4, 4);
    RigTheme* t = nullptr; char err[192] = {0};
    const RigErr e = rig_pack_load(b.data(), b.size(), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_EQUAL_INT(1, t->image_count);
    // 懒展开：装载后 images[0].rgba 为 NULL，须先取像才 inflate 回填。
    const uint8_t* px = rig_image_pixels(t, 0);
    TEST_ASSERT_NOT_NULL_MESSAGE(px, "取像失败（懒展开 inflate）");
    const RigImageDef* im = &t->images[0];
    TEST_ASSERT_EQUAL_INT(4, im->w);
    TEST_ASSERT_EQUAL_INT(4, im->h);
    TEST_ASSERT_EQUAL_PTR((const void*)im->rgba, (const void*)px);   // im->rgba 已由取像回填
    for (int p = 0; p < 16; ++p) {
        uint8_t r = rgba[p * 4], g = rgba[p * 4 + 1], bl = rgba[p * 4 + 2], a = rgba[p * 4 + 3];
        uint8_t r5 = r >> 3, g6 = g >> 2, b5 = bl >> 3;
        uint8_t rr = (uint8_t)((r5 << 3) | (r5 >> 2));
        uint8_t gg = (uint8_t)((g6 << 2) | (g6 >> 4));
        uint8_t bb = (uint8_t)((b5 << 3) | (b5 >> 2));
        TEST_ASSERT_EQUAL_UINT8(rr, im->rgba[p * 4 + 0]);
        TEST_ASSERT_EQUAL_UINT8(gg, im->rgba[p * 4 + 1]);
        TEST_ASSERT_EQUAL_UINT8(bb, im->rgba[p * 4 + 2]);
        TEST_ASSERT_EQUAL_UINT8(a,  im->rgba[p * 4 + 3]);
    }
    rig_theme_free(t);
}

// AC-47 / AC-73：真实出厂 v3 包可加载、106 素材、各素材展开像素非空。
static void test_real_v3_theme_loads(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, DH_THEME_BIN);
    if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf((size_t)n);
    TEST_ASSERT_EQUAL_INT((int)n, (int)fread(buf.data(), 1, (size_t)n, f));
    fclose(f);
    RigTheme* t = nullptr; char err[192] = {0};
    const RigErr e = rig_pack_load(buf.data(), buf.size(), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_EQUAL_INT(106, t->image_count);
    // 懒展开：先全量展开，再逐素材断言展开像素非空（AC-84）。
    TEST_ASSERT_TRUE_MESSAGE(rig_theme_materialize_all(t), "真实包全量展开失败");
    for (int i = 0; i < t->image_count; ++i)
        TEST_ASSERT_NOT_NULL_MESSAGE(t->images[i].rgba, t->images[i].name);
    rig_theme_free(t);
}

// AC-85（20261104_dh-json-release）：结构解析完成后 cJSON 树必须已归还，且结构仍完整可查。
static void test_AC85_json_tree_released_after_parse(void) {
    FILE* f = fopen(DH_THEME_BIN, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, DH_THEME_BIN);
    if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf((size_t)n);
    TEST_ASSERT_EQUAL_INT((int)n, (int)fread(buf.data(), 1, (size_t)n, f));
    fclose(f);
    RigTheme* t = nullptr; char err[192] = {0};
    const RigErr e = rig_pack_load(buf.data(), buf.size(), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    TEST_ASSERT_NOT_NULL(t);
    TEST_ASSERT_NULL_MESSAGE(t->json, "cJSON 树不得随主题常驻（AC-85）");
    // 释放不影响结构：字符串已 dup_str 复制，按名查询仍正确。
    TEST_ASSERT_TRUE(t->image_count > 0);
    TEST_ASSERT_NOT_NULL(t->images[0].name);
    TEST_ASSERT_EQUAL_INT(0, rig_theme_find_image(t, t->images[0].name));
    rig_theme_free(t);
}

int main(void) {
    setvbuf(stdout, nullptr, _IONBF, 0);   // 无缓冲：崩溃时也能看到已完成的用例
    UNITY_BEGIN();
    RUN_TEST(test_old_v2_rejected);
    RUN_TEST(test_compressed_corrupt_rejected);
    RUN_TEST(test_expand_roundtrip_matches_reference);
    RUN_TEST(test_real_v3_theme_loads);
    RUN_TEST(test_AC85_json_tree_released_after_parse);
    return UNITY_END();
}
