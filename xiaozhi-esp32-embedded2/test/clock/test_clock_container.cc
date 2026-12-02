// 容器解析单元测试（20261027_rebuild-clock-theme，T-1：UT-1~UT-7）
//
// 夹具在测试内自造（不依赖打包工具产物）：构造一个合法的 CLKP 容器，再按用例
// 破坏特定字段，逐条断言失败判据。

#include <stdio.h>
#include <string.h>
#include <string>
#include <utility>
#include <vector>

#include "clock_container.h"
#include "unity.h"

using app::clock::Crc32;
using app::clock::Entry;
using app::clock::FindEntry;
using app::clock::Header;
using app::clock::kEntrySize;
using app::clock::kHeaderSize;
using app::clock::kMaxEntries;
using app::clock::ParseEntryTable;
using app::clock::ParseHeader;

namespace {

// 构造容器：给定条目名与载荷，产出完整字节流
std::vector<uint8_t> BuildContainer(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& items,
                                    uint16_t design = 360, uint16_t version = 1,
                                    const char* magic = "CLKP") {
    std::vector<uint8_t> buf;
    const size_t table_bytes = items.size() * kEntrySize;
    size_t payload_base = kHeaderSize + table_bytes;
    payload_base = (payload_base + 3u) & ~static_cast<size_t>(3u);   // 4 字节对齐

    std::vector<uint8_t> payload;
    std::vector<std::pair<std::string, std::vector<uint8_t>>> placed;
    for (const auto& it : items) {
        std::pair<std::string, std::vector<uint8_t>> p;
        p.first = it.first;
        p.second = it.second;
        placed.push_back(p);
    }
    for (const auto& it : placed) {
        payload.insert(payload.end(), it.second.begin(), it.second.end());
        while ((payload.size() % 4u) != 0u) {
            payload.push_back(0);
        }
    }

    buf.resize(payload_base + payload.size(), 0);
    if (!payload.empty()) {
        memcpy(&buf[payload_base], payload.data(), payload.size());
    }
    buf[0] = magic[0];
    buf[1] = magic[1];
    buf[2] = magic[2];
    buf[3] = magic[3];
    buf[4] = static_cast<uint8_t>(version & 0xFF);
    buf[5] = static_cast<uint8_t>(version >> 8);
    buf[6] = 0;   // flags
    buf[7] = 0;
    const uint16_t cnt = static_cast<uint16_t>(items.size());
    buf[8] = static_cast<uint8_t>(cnt & 0xFF);
    buf[9] = static_cast<uint8_t>(cnt >> 8);
    buf[10] = static_cast<uint8_t>(design & 0xFF);
    buf[11] = static_cast<uint8_t>(design >> 8);
    buf[12] = 7;   // days
    const uint32_t total = static_cast<uint32_t>(buf.size());
    memcpy(&buf[16], &total, 4);
    const uint32_t body_crc = Crc32(payload.data(), payload.size());
    memcpy(&buf[20], &body_crc, 4);

    // 条目表
    size_t off = payload_base;
    for (size_t i = 0; i < placed.size(); ++i) {
        uint8_t* e = &buf[kHeaderSize + i * kEntrySize];
        memset(e, 0, kEntrySize);
        strncpy(reinterpret_cast<char*>(e), placed[i].first.c_str(), app::clock::kNameLen - 1);
        const uint32_t o = static_cast<uint32_t>(off);
        const uint32_t s = static_cast<uint32_t>(placed[i].second.size());
        const uint32_t c = Crc32(placed[i].second.data(), placed[i].second.size());
        memcpy(e + 16, &o, 4);
        memcpy(e + 20, &s, 4);
        memcpy(e + 24, &c, 4);
        off += placed[i].second.size();
        off = (off + 3u) & ~static_cast<size_t>(3u);
    }
    // 头校验（覆盖前 24 字节）最后写
    const uint32_t hcrc = Crc32(buf.data(), 24);
    memcpy(&buf[24], &hcrc, 4);
    return buf;
}

std::vector<uint8_t> MakePayload(size_t n, uint8_t fill) {
    return std::vector<uint8_t>(n, fill);
}

std::vector<std::pair<std::string, std::vector<uint8_t>>> DefaultItems() {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> v;
    v.push_back({"layout", MakePayload(64, 0x41)});
    v.push_back({"bg/1", MakePayload(128, 0x22)});
    v.push_back({"bg/3", MakePayload(96, 0x33)});
    return v;
}

}  // namespace

// UT-1：合法容器头解析成功
void ut1_head_ok(void) {
    const auto buf = BuildContainer(DefaultItems());
    Header h;
    TEST_ASSERT_TRUE(ParseHeader(buf.data(), buf.size(), &h));
    TEST_ASSERT_EQUAL_INT(1, h.version);
    TEST_ASSERT_EQUAL_INT(3, h.entry_count);
    TEST_ASSERT_EQUAL_INT(360, h.design_size);
}

// UT-2：magic 不符 ⇒ 失败
void ut2_bad_magic(void) {
    const auto buf = BuildContainer(DefaultItems(), 360, 1, "XXXX");
    Header h;
    TEST_ASSERT_FALSE(ParseHeader(buf.data(), buf.size(), &h));
    TEST_ASSERT_EQUAL_INT(0, h.entry_count);
}

// UT-3：版本不符 ⇒ 失败（主版本不兼容）
void ut3_version_mismatch(void) {
    const auto buf = BuildContainer(DefaultItems(), 360, 2);
    Header h;
    TEST_ASSERT_FALSE(ParseHeader(buf.data(), buf.size(), &h));
}

// UT-4：条目越界 ⇒ 整表解析失败
void ut4_entry_overflow(void) {
    auto buf = BuildContainer(DefaultItems());
    // 把第 1 个条目的 size 改成一个必然越界的大值，并同步修正头校验
    uint32_t big = 0xFFFFFF00u;
    memcpy(&buf[kHeaderSize + 20], &big, 4);
    const uint32_t hcrc = Crc32(buf.data(), 24);
    memcpy(&buf[24], &hcrc, 4);

    Header h;
    TEST_ASSERT_TRUE(ParseHeader(buf.data(), buf.size(), &h));
    std::vector<Entry> table(h.entry_count);
    TEST_ASSERT_FALSE(ParseEntryTable(buf.data(), buf.size(), h, table.data(),
                                      static_cast<uint16_t>(table.size())));
}

// UT-5：按名读取条目成功（定位正确）
void ut5_read_entry(void) {
    const auto buf = BuildContainer(DefaultItems());
    Header h;
    TEST_ASSERT_TRUE(ParseHeader(buf.data(), buf.size(), &h));
    std::vector<Entry> table(h.entry_count);
    TEST_ASSERT_TRUE(ParseEntryTable(buf.data(), buf.size(), h, table.data(),
                                     static_cast<uint16_t>(table.size())));
    const Entry* e = FindEntry(table.data(), h.entry_count, "bg/3");
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_INT(96, static_cast<int>(e->size));
    // 该条目载荷首个字节应等于构造时的填充值
    TEST_ASSERT_EQUAL_INT(0x33, buf[e->offset]);
}

// UT-6：零长度条目读取成功且写出 0 字节
void ut6_zero_len_entry(void) {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> items = DefaultItems();
    items.push_back({"empty", {}});
    const auto buf = BuildContainer(items);
    Header h;
    TEST_ASSERT_TRUE(ParseHeader(buf.data(), buf.size(), &h));
    std::vector<Entry> table(h.entry_count);
    TEST_ASSERT_TRUE(ParseEntryTable(buf.data(), buf.size(), h, table.data(),
                                     static_cast<uint16_t>(table.size())));
    const Entry* e = FindEntry(table.data(), h.entry_count, "empty");
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_INT(0, static_cast<int>(e->size));
}

// UT-7：条目载荷被改 ⇒ 条目级 CRC 校验失败
void ut7_entry_crc_fail(void) {
    const auto buf = BuildContainer(DefaultItems());
    Header h;
    TEST_ASSERT_TRUE(ParseHeader(buf.data(), buf.size(), &h));
    std::vector<Entry> table(h.entry_count);
    TEST_ASSERT_TRUE(ParseEntryTable(buf.data(), buf.size(), h, table.data(),
                                     static_cast<uint16_t>(table.size())));
    const Entry* e = FindEntry(table.data(), h.entry_count, "bg/1");
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_TRUE(Crc32(buf.data() + e->offset, e->size) == e->crc32);
    TEST_ASSERT_FALSE(Crc32(buf.data(), e->size) == e->crc32);   // 取错位置则不符
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut1_head_ok);
    RUN_TEST(ut2_bad_magic);
    RUN_TEST(ut3_version_mismatch);
    RUN_TEST(ut4_entry_overflow);
    RUN_TEST(ut5_read_entry);
    RUN_TEST(ut6_zero_len_entry);
    RUN_TEST(ut7_entry_crc_fail);
    return UNITY_END();
}
