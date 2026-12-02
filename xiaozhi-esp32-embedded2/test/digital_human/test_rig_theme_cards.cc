// test_rig_theme_cards.cc — 主题表情卡（cards）解析 / 装载校验 / 别名查询原语
// （20261116_standard-emotion-set / T38-9）。
//
// 覆盖（测试名带 AC 号，grep 可定位）：
//   test_AC105_7_factory_bin_parses_cards       出厂包（paopao，20 卡）解析 + 抽查 symbol→expr 映射 + 卡名别名命中
//   test_AC105_8_card_expr_missing_rejected     卡 expr 指向不存在形象 → 整包拒绝
//                                               （补充同口径：symbol/name/desc 缺失或空串 → 拒；
//                                                正例对照：standard 可缺省放行、设备不校验）
//   test_AC105_9_card_symbol_duplicated_rejected symbol 主题内重复 → 整包拒绝（含非相邻位置）
//   test_AC105_10_no_cards_theme_loads          无 cards 的主题（夹具 min/alt + 合成无卡 / 空数组）放行，
//                                               card_count==0、cards==NULL（既有主题零影响）
//   test_AC111_0_alias_lookup_by_card_name      别名原语 rig_theme_find_card：卡名命中返回下标
//                                               （cards[idx].expr 即形象名），未命中 / 空参返回 -1
//
// 每条用例同时断言「rig 分配 / 释放计数平衡」（计数分配器经 rig_mem_set 注入，仅包装
// libc malloc/free、不改变行为）——装载成功与失败路径均零泄漏（rig_theme_free /
// rig_json_delete 同一套 hooks 配对口径）。

#define UNITY_INCLUDE_DOUBLE

#include "unity.h"

#include <zlib.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_types.h"

// 出厂主题包 / 夹具目录：编译期绝对路径（与 test_rig_pack.cc 同口径，ctest 工作目录是 build）。
#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif
#ifndef DH_FIXTURES_DIR
#define DH_FIXTURES_DIR "../../../xiaozhi-esp32-scripts/make_human_assets/tests/fixtures"
#endif

static const uint32_t HDR = 64, ENTRY = 32, FLAG_CRC = 1u;

// ── 计数分配器（校验零泄漏；仅计数，行为与默认 libc 一致）──────────────────
static long g_allocs = 0, g_frees = 0;
static void* counting_alloc(size_t n) {
    ++g_allocs;
    return malloc(n);
}
static void counting_free(void* p) {
    if (p) ++g_frees;
    free(p);
}
static long mem_balance(void) { return g_allocs - g_frees; }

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

/** 现场构造合法最小 v3 包（与 test_rig_pack.cc 的 make_pack 同构：2 张图 + 任意主题描述）。 */
static std::vector<uint8_t> make_pack(const std::vector<std::pair<std::string, int>>& imgs,
                                      const std::string& json,
                                      uint32_t flags = FLAG_CRC, uint32_t version = 3) {
    const size_t json_off = HDR;
    const size_t entry_off = json_off + ((json.size() + 3) / 4) * 4;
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
        const int px = imgs[i].second;
        wr_u32(b, entry_off + i * ENTRY + 0, ents[i][0]);
        wr_u32(b, entry_off + i * ENTRY + 4, ents[i][1]);
        wr_u32(b, entry_off + i * ENTRY + 8, ents[i][2]);
        wr_u32(b, entry_off + i * ENTRY + 12, ents[i][3]);
        b[entry_off + i * ENTRY + 16] = (uint8_t)(px == 16 ? 4 : 8);
        b[entry_off + i * ENTRY + 18] = (uint8_t)(px == 16 ? 4 : 2);
        b[entry_off + i * ENTRY + 20] = 1;  // RGB565A8
    }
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

/** 主题描述基底（两图两部件 + 一绑定 + 两形象 HAPPY / CUTE_ANGRY）。
 *  cards_json 为字面 cards 数组字符串（含方括号）；传空串则不含 cards 键。 */
static std::string cards_theme_json(const std::string& cards_json) {
    std::string s = R"({
  "meta": {"engine":"rig/v3","version":3,"theme_id":"rigtest-cards","name":"host","logic_size":[100,100]},
  "parameters": [{"name":"Gauge","min":0,"max":1,"neutral":0.5,"group":"g1","discrete":false}],
  "parts": [{"id":"root","type":"group","place":[0,0,100,100]},
            {"id":"pic","type":"image","image":"a.png","place":[0,0,50,50],"parent":"root","z":1,"alpha":1},
            {"id":"pic2","type":"image","image":"b.png","place":[50,0,50,50],"parent":"root","z":2,"alpha":1}],
  "bindings": [{"param":"Gauge","prop":"tx","parts":["pic"],"scale":10}],
  "expressions": {"HAPPY":{"levels":{"BIG":{"params":{"Gauge":1.0}}},"timing":{"in_ms":100}},
                   "CUTE_ANGRY":{"levels":{"BIG":{"params":{"Gauge":0.8}}}}})";
    if (!cards_json.empty()) s += ",\n  \"cards\": " + cards_json;
    s += "\n}";
    return s;
}

// 两张合法卡（与出厂包同字段口径：symbol/name/desc/expr/standard）
static const char* kTwoCards =
    "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"smile\",\"desc\":\"\xe5\xbf\x83\xe6\x83\x85\xe6\x84\x89\xe6\x82\xa6\",\"expr\":\"HAPPY\",\"standard\":\"joy\"},"
    "{\"symbol\":\"\xF0\x9F\x98\xA0\",\"name\":\"angry\",\"desc\":\"\xe7\x94\x9f\xe6\xb0\x94\xe4\xbd\x86\xe5\x8f\xaf\xe7\x88\xb1\",\"expr\":\"CUTE_ANGRY\",\"standard\":\"angry\"}]";
// expr 指向不存在的形象
static const char* kExprMissing =
    "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"smile\",\"desc\":\"d\",\"expr\":\"NO_SUCH_EXPR\"}]";
// symbol 重复（相邻两张）
static const char* kSymbolDup =
    "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"smile\",\"desc\":\"d\",\"expr\":\"HAPPY\"},"
    "{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"grin\",\"desc\":\"d\",\"expr\":\"CUTE_ANGRY\"}]";
// symbol 重复（第 1 与第 3 张，非相邻）
static const char* kSymbolDupNonAdjacent =
    "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"a\",\"desc\":\"d\",\"expr\":\"HAPPY\"},"
    "{\"symbol\":\"\xF0\x9F\x98\x86\",\"name\":\"b\",\"desc\":\"d\",\"expr\":\"HAPPY\"},"
    "{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"c\",\"desc\":\"d\",\"expr\":\"CUTE_ANGRY\"}]";
// standard 可缺省（正例对照：设备不校验 standard，缺省为空串仍放行）
static const char* kNoStandard =
    "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"smile\",\"desc\":\"d\",\"expr\":\"HAPPY\"},"
    "{\"symbol\":\"\xF0\x9F\x98\xA0\",\"name\":\"angry\",\"desc\":\"d\",\"expr\":\"CUTE_ANGRY\"}]";

static RigErr load_json(const std::string& json, RigTheme** out, char* err, size_t errsz) {
    auto b = make_pack({{"a.png", 16}, {"b.png", 16}}, json);
    return rig_pack_load(b.data(), b.size(), out, err, errsz);
}

void setUp(void) {
    g_allocs = 0;
    g_frees = 0;
}
void tearDown(void) {}

// AC-105.7：出厂包（paopao，T38-3 部署后含 20 卡）可解析，抽查卡映射与别名命中。
static void test_AC105_7_factory_bin_parses_cards(void) {
    size_t size = 0;
    uint8_t* buf = read_all(DH_THEME_BIN, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, "找不到出厂主题包 main/assets/xiaozhi/0/emote.bin");
    if (!buf) return;
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = rig_pack_load(buf, size, &t, err, sizeof(err));
    free(buf);
    printf("  factory emote.bin → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    if (e != RIG_OK) return;
    TEST_ASSERT_EQUAL_INT(20, t->card_count);
    TEST_ASSERT_NOT_NULL(t->cards);
    // 抽查：symbol "🙂" → expr "HAPPY"；symbol "😠" → expr "CUTE_ANGRY"
    int smile = -1, angry = -1;
    for (int i = 0; i < t->card_count; ++i) {
        if (strcmp(t->cards[i].symbol, "\xF0\x9F\x99\x82") == 0) smile = i;
        if (strcmp(t->cards[i].symbol, "\xF0\x9F\x98\xA0") == 0) angry = i;
    }
    TEST_ASSERT_TRUE_MESSAGE(smile >= 0, "缺 symbol 🙂 卡");
    TEST_ASSERT_EQUAL_STRING("HAPPY", t->cards[smile].expr);
    TEST_ASSERT_TRUE_MESSAGE(angry >= 0, "缺 symbol 😠 卡");
    TEST_ASSERT_EQUAL_STRING("CUTE_ANGRY", t->cards[angry].expr);
    // 卡名别名原语命中：find_card("smile") → expr "HAPPY"
    const int by_name = rig_theme_find_card(t, "smile");
    TEST_ASSERT_TRUE(by_name >= 0);
    TEST_ASSERT_EQUAL_STRING("HAPPY", t->cards[by_name].expr);
    rig_theme_free(t);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "装载→释放 分配/释放计数不平衡（泄漏）");
}

// AC-105.8：卡 expr 指向不存在的形象 → 整包拒绝；补 symbol/name/desc 缺失空串同口径拒、
// standard 缺省放行正例对照。
static void test_AC105_8_card_expr_missing_rejected(void) {
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_json(cards_theme_json(kExprMissing), &t, err, sizeof(err));
    printf("  expr_missing → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_ERR_STRUCT, e, err);
    TEST_ASSERT_NULL(t);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "拒包失败路径泄漏");

    // 同口径补充：必填字段缺失 / 空串 → 拒（AC-105 非法包口径）
    const struct { const char* label; const char* cards; } bad_fields[] = {
        {"symbol 缺失", "[{\"name\":\"smile\",\"desc\":\"d\",\"expr\":\"HAPPY\"}]"},
        {"symbol 空串", "[{\"symbol\":\"\",\"name\":\"smile\",\"desc\":\"d\",\"expr\":\"HAPPY\"}]"},
        {"name 空串", "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"\",\"desc\":\"d\",\"expr\":\"HAPPY\"}]"},
        {"desc 缺失", "[{\"symbol\":\"\xF0\x9F\x99\x82\",\"name\":\"smile\",\"expr\":\"HAPPY\"}]"},
    };
    for (const auto& bc : bad_fields) {
        char err2[192] = {0};
        RigTheme* t2 = nullptr;
        const RigErr e2 = load_json(cards_theme_json(bc.cards), &t2, err2, sizeof(err2));
        printf("  %-10s → %s（%s）\n", bc.label, rig_err_str(e2), err2);
        TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_ERR_STRUCT, e2, bc.label);
        TEST_ASSERT_NULL_MESSAGE(t2, bc.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), bc.label);
    }

    // 正例对照：standard 缺省 → 放行，且为空串（设备端不校验该字段）
    t = nullptr;
    const RigErr ok = load_json(cards_theme_json(kNoStandard), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, ok, err);
    if (ok == RIG_OK) {
        TEST_ASSERT_EQUAL_INT(2, t->card_count);
        TEST_ASSERT_EQUAL_STRING("", t->cards[0].standard);
        TEST_ASSERT_EQUAL_STRING("", t->cards[1].standard);
        rig_theme_free(t);
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "standard 缺省正例泄漏");
}

// AC-105.9：两卡 symbol 重复 → 整包拒绝（含非相邻位置）。
static void test_AC105_9_card_symbol_duplicated_rejected(void) {
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_json(cards_theme_json(kSymbolDup), &t, err, sizeof(err));
    printf("  symbol_dup → %s（%s）\n", rig_err_str(e), err);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_ERR_STRUCT, e, err);
    TEST_ASSERT_NULL(t);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "拒包失败路径泄漏");

    t = nullptr;
    const RigErr e2 = load_json(cards_theme_json(kSymbolDupNonAdjacent), &t, err, sizeof(err));
    printf("  symbol_dup(非相邻) → %s（%s）\n", rig_err_str(e2), err);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_ERR_STRUCT, e2, err);
    TEST_ASSERT_NULL(t);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "拒包失败路径泄漏");
}

// AC-105.10：无 cards 的主题（夹具 min/alt、合成无键 / 空数组）放行，card_count==0。
static void test_AC105_10_no_cards_theme_loads(void) {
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
        printf("  %-8s → %s\n", fn, rig_err_str(e));
        TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, fn);
        if (e != RIG_OK) continue;
        TEST_ASSERT_EQUAL_INT(0, t->card_count);
        TEST_ASSERT_NULL(t->cards);
        TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(t, "anything"));
        rig_theme_free(t);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), fn);
    }
    // 合成主题：无 cards 键 → 放行、0 卡
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_json(cards_theme_json(""), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    if (e == RIG_OK) {
        TEST_ASSERT_EQUAL_INT(0, t->card_count);
        TEST_ASSERT_NULL(t->cards);
        rig_theme_free(t);
    }
    // 空数组同样视同无卡
    t = nullptr;
    const RigErr e2 = load_json(cards_theme_json("[]"), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e2, err);
    if (e2 == RIG_OK) {
        TEST_ASSERT_EQUAL_INT(0, t->card_count);
        TEST_ASSERT_NULL(t->cards);
        rig_theme_free(t);
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "无卡主题路径泄漏");
}

// AC-111.0：别名查询原语 rig_theme_find_card——卡名命中返回下标（expr 即形象名），
// 未命中 / 空参返回 -1；出厂包同样命中。
static void test_AC111_0_alias_lookup_by_card_name(void) {
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = load_json(cards_theme_json(kTwoCards), &t, err, sizeof(err));
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    if (e != RIG_OK) return;
    const int smile = rig_theme_find_card(t, "smile");
    const int angry = rig_theme_find_card(t, "angry");
    TEST_ASSERT_TRUE(smile >= 0);
    TEST_ASSERT_TRUE(angry >= 0);
    TEST_ASSERT_EQUAL_STRING("HAPPY", t->cards[smile].expr);
    TEST_ASSERT_EQUAL_STRING("CUTE_ANGRY", t->cards[angry].expr);
    // 未命中 / 空参 / 空主题指针 → -1
    TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(t, "laugh"));
    TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(t, ""));
    TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(t, NULL));
    TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(NULL, "smile"));
    rig_theme_free(t);

    // 出厂包：卡名查找命中 / 未命中
    size_t size = 0;
    uint8_t* buf = read_all(DH_THEME_BIN, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, "找不到出厂主题包 main/assets/xiaozhi/0/emote.bin");
    if (buf) {
        RigTheme* f = nullptr;
        const RigErr fe = rig_pack_load(buf, size, &f, err, sizeof(err));
        free(buf);
        TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, fe, err);
        if (fe == RIG_OK) {
            const int idx = rig_theme_find_card(f, "smile");
            TEST_ASSERT_TRUE(idx >= 0);
            TEST_ASSERT_EQUAL_STRING("HAPPY", f->cards[idx].expr);
            TEST_ASSERT_EQUAL_INT(-1, rig_theme_find_card(f, "no_such_card"));
            rig_theme_free(f);
        }
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mem_balance(), "别名查询路径泄漏");
}

int main(void) {
    rig_mem_set(counting_alloc, counting_free);  // 计数分配器：断言全路径零泄漏
    UNITY_BEGIN();
    RUN_TEST(test_AC105_7_factory_bin_parses_cards);
    RUN_TEST(test_AC105_8_card_expr_missing_rejected);
    RUN_TEST(test_AC105_9_card_symbol_duplicated_rejected);
    RUN_TEST(test_AC105_10_no_cards_theme_loads);
    RUN_TEST(test_AC111_0_alias_lookup_by_card_name);
    return UNITY_END();
}
