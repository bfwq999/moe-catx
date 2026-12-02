// test_rig_pack.cc — 通用部件树引擎的资源包解析与坏包拒绝（AC-46 / 47 / 48）。
//
// 纯 host 测试：
//   ① 直接加载**真实资源包**（工程内 assets 活动槽副本，随仓库提交）；
//   ② 加载夹具合法包（min.bin / alt.bin，由 make_rig_fixtures.py 生成）；
//   ③ 全部坏包在**内存里现场构造**（改字节即可，无需外部文件），每类有独立的拒绝原因。
// 自包含的好处：夹具缺失不会让测试静默跳过，而是明确失败。

#define UNITY_INCLUDE_DOUBLE  // 参数边界断言需要双精度

#include "unity.h"

#include <zlib.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_types.h"

// 真实主题包 / 夹具目录：编译期绝对路径（ctest 的工作目录是 build 目录，相对路径会解析不到）。
#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif
#ifndef DH_FIXTURES_DIR
#define DH_FIXTURES_DIR "../../../specs/digital-human/artifacts/fixtures"
#endif
#ifndef DH_THEME_SRC
#define DH_THEME_SRC "../../../xiaozhi-esp32-scripts/make_human_assets/themes/paopao/theme.json"
#endif

static const uint32_t HDR = 64, ENTRY = 32, FLAG_CRC = 1u;

static uint32_t rd_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr_u32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xFF);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFF);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFF);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFF);
}

static uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = (uint8_t*)malloc((size_t)n);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    *out_size = (size_t)n;
    return buf;
}

/** 现场构造一个合法最小 v3 包：2 张图（4×4 / 8×2）+ 合法主题描述。 */
static std::vector<uint8_t> make_pack(const std::vector<std::pair<std::string, int>>& imgs,
                                      const std::string& json,
                                      uint32_t flags = FLAG_CRC, uint32_t version = 3) {
    const size_t json_off = HDR;
    const size_t entry_off = json_off + ((json.size() + 3) / 4) * 4;
    // 1) 先构造每张图的 RGBA8888 像素（红→绿渐变，保证有非零像素）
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
    // 2) 量化 RGBA8888 → RGB565(小端 2B)+A8(1B) 紧凑 3B/px，再逐素材 zlib 压缩（XZRG v3）
    std::string pool;
    std::vector<std::array<uint32_t, 4>> ents;   // name_off, name_len, data_off, size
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
        while (blob.size() % 4) blob.push_back(0);   // 维持 4B 对齐（与 pack_rig 同契约）
        ents.push_back({(uint32_t)name_off, (uint32_t)(imgs[i].first.size() + 1), data_off, dsize});
        pool.append(imgs[i].first); pool.push_back('\0');
        name_off += imgs[i].first.size() + 1;
    }
    const size_t pool_off = entry_off + ENTRY * imgs.size();
    const size_t blob_off = pool_off + ((pool.size() + 3) / 4) * 4;

    std::vector<uint8_t> b(blob_off + blob.size(), 0);
    memcpy(&b[0], "XZRG", 4);
    wr_u32(b, 4, version);
    wr_u32(b, 8, flags);
    wr_u32(b, 12, 0);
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
        uint8_t* e = &b[entry_off + i * ENTRY];
        wr_u32(b, entry_off + i * ENTRY + 0, ents[i][0]);
        wr_u32(b, entry_off + i * ENTRY + 4, ents[i][1]);
        wr_u32(b, entry_off + i * ENTRY + 8, ents[i][2]);
        wr_u32(b, entry_off + i * ENTRY + 12, ents[i][3]);
        // w/h/fmt：4×4 → w=4,h=4；8×2 → w=8,h=2
        const int px = imgs[i].second;
        e[16] = (uint8_t)(px == 16 ? 4 : 8);
        e[17] = 0;
        e[18] = (uint8_t)(px == 16 ? 4 : 2);
        e[19] = 0;
        e[20] = 1;  // RGB565A8
        (void)e;
    }
    // CRC：对 json + entries + pool + blob 四段
    uint32_t c = 0xFFFFFFFFu;
    const size_t segs[4][2] = {{json_off, json.size()}, {entry_off, ENTRY * imgs.size()},
                               {pool_off, pool.size()}, {blob_off, blob.size()}};
    for (int s = 0; s < 4; ++s)
        for (size_t i = 0; i < segs[s][1]; ++i) {
            c ^= b[segs[s][0] + i];
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1)));
        }
    wr_u32(b, 12, ~c);
    return b;
}

/** 合法主题描述：一个 group + 两个 image 部件 + 一条 tx 绑定 + 一个表情一档。 */
static std::string good_json() {
    return R"({
  "meta": {"engine":"rig/v3","version":3,"theme_id":"rigtest-host","name":"host","logic_size":[100,100]},
  "parameters": [{"name":"Gauge","min":0,"max":1,"neutral":0.5,"group":"g1","discrete":false}],
  "parts": [{"id":"root","type":"group","place":[0,0,100,100]},
            {"id":"pic","type":"image","image":"a.png","place":[0,0,50,50],"parent":"root","z":1,"alpha":1},
            {"id":"pic2","type":"image","image":"b.png","place":[50,0,50,50],"parent":"root","z":2,"alpha":1}],
  "bindings": [{"param":"Gauge","prop":"tx","parts":["pic"],"scale":10}],
  "expressions": {"GO":{"levels":{"BIG":{"params":{"Gauge":1.0}}},
                        "timing":{"in_ms":100}}}
})";
}

/** 只引用 a.png 的合法主题描述（用于只需一张图的坏包构造）。 */
static std::string good_json_one() {
    return R"({
  "meta": {"engine":"rig/v3","version":3,"theme_id":"rigtest-host","name":"host","logic_size":[100,100]},
  "parameters": [{"name":"Gauge","min":0,"max":1,"neutral":0.5,"group":"g1","discrete":false}],
  "parts": [{"id":"root","type":"group","place":[0,0,100,100]},
            {"id":"pic","type":"image","image":"a.png","place":[0,0,50,50],"parent":"root","z":1,"alpha":1}],
  "bindings": [{"param":"Gauge","prop":"tx","parts":["pic"],"scale":10}],
  "expressions": {"GO":{"levels":{"BIG":{"params":{"Gauge":1.0}}},
                        "timing":{"in_ms":100}}}
})";
}

void setUp(void) {}
void tearDown(void) {}

static RigErr load_buf(const std::vector<uint8_t>& b, RigTheme** out, char* err, size_t errsz) {
    return rig_pack_load(b.data(), b.size(), out, err, errsz);
}

// AC-47：现场构造的合法包可解析，结构与主题描述一致。
static void test_synthetic_pack_loads(void) {
    auto b = make_pack({{"a.png", 16}, {"b.png", 16}}, good_json());
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_buf(b, &t, err, sizeof(err));
    printf("  synthetic → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT(RIG_OK, e);
    if (e != RIG_OK) return;
    TEST_ASSERT_EQUAL_STRING("rigtest-host", t->theme_id);
    TEST_ASSERT_EQUAL_INT(2, t->image_count);
    TEST_ASSERT_EQUAL_INT(3, t->part_count);
    TEST_ASSERT_EQUAL_INT(1, t->binding_count);
    TEST_ASSERT_EQUAL_INT(1, t->expr_count);
    TEST_ASSERT_EQUAL_INT(0, rig_render_unsupported_count(t));
    rig_theme_free(t);
}

// AC-48：每类坏包有独立且明确的拒绝原因。
static void test_bad_packs_rejected(void) {
    const std::vector<uint8_t> ok = make_pack({{"a.png", 16}}, good_json());
    struct Case { const char* name; std::vector<uint8_t> buf; RigErr expect; };
    std::vector<Case> cases;
    // 1) magic
    { auto b = ok; memcpy(&b[0], "BAD!", 4); cases.push_back({"magic", b, RIG_ERR_MAGIC}); }
    // 2) version
    cases.push_back({"version", make_pack({{"a.png", 16}}, good_json(), FLAG_CRC, 99), RIG_ERR_VERSION});
    // 3) CRC
    { auto b = ok; b[70] ^= 0xFF; cases.push_back({"crc", b, RIG_ERR_CRC}); }
    // 4) 截断
    cases.push_back({"truncated", std::vector<uint8_t>(ok.begin(), ok.end() - 100), RIG_ERR_TRUNCATED});
    // 5) entry 表越界（头部 entry_off 字段指向文件尾之外）
    { auto b = ok; wr_u32(b, 24, (uint32_t)ok.size() - 8); cases.push_back({"entry_off", b, RIG_ERR_TRUNCATED}); }
    // 6) size 超过展开上限（v3：size 为压缩后字节数，须 ≤ w*h*4）
    { auto b = make_pack({{"a.png", 16}}, good_json_one(), /*flags=*/0);
      const uint32_t entry_off = rd_u32(b.data() + 24);   // 从头部取 entry 表实际偏移
      wr_u32(b, entry_off + 0 * ENTRY + 12, 100);         // 100 > 4*4*4=64 → 格式校验（RIG_ERR_FORMAT）
      // 同步扩大 blob 段声明并补足文件长度，避开「段越界」先于格式校验触发
      const uint32_t blob_size = rd_u32(b.data() + 44);
      wr_u32(b, 44, blob_size + 100);
      b.resize(b.size() + 100, 0);
      cases.push_back({"entry_size", b, RIG_ERR_FORMAT}); }
    // 7) 像素格式不支持（关 CRC，否则先撞校验）
    { auto b = make_pack({{"a.png", 16}}, good_json_one(), /*flags=*/0);
      const uint32_t eo = rd_u32(b.data() + 24);
      b[eo + 0 * ENTRY + 20] = 3;
      cases.push_back({"format", b, RIG_ERR_FORMAT}); }
    // 8) 主题描述不是 JSON
    cases.push_back({"json", make_pack({{"a.png", 16}}, "not-json"), RIG_ERR_JSON});
    // 9) 主题描述缺 parts
    cases.push_back({"struct", make_pack({{"a.png", 16}},
        R"({"meta":{"engine":"rig/v3","version":3,"theme_id":"x","logic_size":[1,1]},"parameters":[{"name":"P","min":0,"max":1,"neutral":0}],"expressions":{"E":{"levels":{"A":{"params":{"P":1}}}}}})"),
        RIG_ERR_STRUCT});
    // 10) 包内素材未被主题引用（反向不一致）
    cases.push_back({"image", make_pack({{"a.png", 16}, {"b.png", 16}}, good_json_one()),
                     RIG_ERR_IMAGE});

    for (const Case& c : cases) {
        char err[192] = {0};
        RigTheme* t = nullptr;
        const RigErr e = load_buf(c.buf, &t, err, sizeof(err));
        printf("  %-10s → %s（%s）\n", c.name, rig_err_str(e), err);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.expect, e, c.name);
        TEST_ASSERT_NULL_MESSAGE(t, c.name);
    }
}

// AC-47.1：真实主题包可解析，且关键规模与主题描述一致（paopao：45 参数 / 89 部件 / 15 表情）。
static void test_real_theme_loads(void) {
    size_t size = 0;
    uint8_t* buf = read_all(DH_THEME_BIN, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, "找不到真实主题包（请先在工具工程跑 make_human_assets.py）");
    if (!buf) return;
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = rig_pack_load(buf, size, &t, err, sizeof(err));
    free(buf);
    TEST_ASSERT_EQUAL_INT(RIG_OK, e);
    if (e != RIG_OK) { printf("  加载失败：%s（%s）\n", rig_err_str(e), err); return; }
    TEST_ASSERT_EQUAL_STRING("paopao", t->theme_id);
    TEST_ASSERT_EQUAL_DOUBLE(360, t->logic_w);
    TEST_ASSERT_EQUAL_DOUBLE(360, t->logic_h);
    TEST_ASSERT_EQUAL_INT(45, t->param_count);
    TEST_ASSERT_EQUAL_INT(89, t->part_count);
    TEST_ASSERT_EQUAL_INT(15, t->expr_count);
    TEST_ASSERT_EQUAL_INT(106, t->image_count);
    TEST_ASSERT_EQUAL_INT(11, t->command_count);
    TEST_ASSERT_EQUAL_INT(2, t->behavior_count);  // blink + voice（20261025 移除 talk 序列，改为 voice 连续 RMS）
    TEST_ASSERT_EQUAL_INT(0, rig_render_unsupported_count(t));
    rig_theme_free(t);
}

// AC-47.2：包内主题描述原文与源 theme.json 逐字节相同（「原文」契约）。
static void test_json_section_is_verbatim(void) {
    size_t size = 0;
    uint8_t* buf = read_all(DH_THEME_BIN, &size);
    TEST_ASSERT_NOT_NULL(buf);
    if (!buf) return;
    const uint32_t json_off = rd_u32(buf + 16);
    const uint32_t json_size = rd_u32(buf + 20);
    FILE* f = fopen(DH_THEME_SRC, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "找不到主题源 theme.json");
    if (!f) { free(buf); return; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> src((size_t)n);
    TEST_ASSERT_EQUAL_INT((int)n, (int)fread(src.data(), 1, (size_t)n, f));
    fclose(f);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)n, json_size);
    TEST_ASSERT_EQUAL_INT(0, memcmp(buf + json_off, src.data(), (size_t)n));
    free(buf);
}

// 夹具合法包（由 make_rig_fixtures.py 生成）也应通过校验。
static void test_fixture_good_bins(void) {
    const char* files[] = {"min.bin", "alt.bin"};
    for (const char* fn : files) {
        std::string p(DH_FIXTURES_DIR);
        p += '/';
        p += fn;
        size_t size = 0;
        uint8_t* buf = read_all(p.c_str(), &size);
        TEST_ASSERT_NOT_NULL_MESSAGE(buf, fn);
        if (!buf) continue;
        char err[192] = {0};
        RigTheme* t = nullptr;
        const RigErr e = rig_pack_load(buf, size, &t, err, sizeof(err));
        free(buf);
        printf("  %-10s → %s\n", fn, rig_err_str(e));
        TEST_ASSERT_EQUAL_INT(RIG_OK, e);
        if (e == RIG_OK) rig_theme_free(t);
    }
}

// AC-47.3：旧 .dhpack 必须被明确拒绝（magic 不匹配），不能静默解析成空主题。
static void test_legacy_dhpack_rejected(void) {
    std::vector<uint8_t> legacy(64, 0);
    memcpy(legacy.data(), "DHPK", 4);
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_buf(legacy, &t, err, sizeof(err));
    printf("  DHPK(64B) → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT(RIG_ERR_MAGIC, e);
    TEST_ASSERT_NULL(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_synthetic_pack_loads);
    RUN_TEST(test_bad_packs_rejected);
    RUN_TEST(test_real_theme_loads);
    RUN_TEST(test_json_section_is_verbatim);
    RUN_TEST(test_fixture_good_bins);
    RUN_TEST(test_legacy_dhpack_rejected);
    return UNITY_END();
}
