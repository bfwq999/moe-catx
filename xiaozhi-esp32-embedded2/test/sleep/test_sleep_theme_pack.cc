// test/sleep/test_sleep_theme_pack.cc — 睡眠主题包容器（SLTP v1）解析 host 单测（T-3 / T-7）。
//
// 覆盖 F-1 AC-12（主题包单文件容器原子替换：整包校验通过才落地，失败整包拒绝）：
//   · 合法容器解析通过（条目名/kind 齐备，可提取原字节）
//   · 结构判据逐条拒绝：magic / version / total_size / 条目偏移 / 条目 CRC /
//     整包 CRC / 缺 bg.jpg / 条目名非法
//   · 条目内容级判据：底图 360×360 + 4:4:4（4:2:0 拒绝）、SFXZ 头
// 判据真源：specs/specs/sleep/specify/data-model.md §5.1（与服务端打包工具同口径）。

#include <cstring>
#include <string>
#include <vector>

#include "sleep_theme_pack.h"
#include "sleep_themes.h"
#include "unity.h"

namespace {

using app::Crc32;
using app::SleepThemePack;
using app::ValidateBgJpeg;
using app::ValidateFxRes;

struct EntrySpec {
  std::string name;
  uint8_t kind;
  std::vector<uint8_t> data;
};

// 构造最小 JPEG 头：SOI + APP0(16B) + SOF0(17B)
std::vector<uint8_t> MakeJpegHeader(uint8_t sof_marker, int width, int height,
                                    uint8_t sampling = 0x11) {
  std::vector<uint8_t> d;
  d.push_back(0xFF);
  d.push_back(0xD8);  // SOI
  d.push_back(0xFF);
  d.push_back(0xE0);  // APP0
  d.push_back(0x00);
  d.push_back(0x10);
  for (int i = 0; i < 14; ++i) d.push_back(0x00);
  d.push_back(0xFF);
  d.push_back(sof_marker);
  d.push_back(0x00);
  d.push_back(0x11);
  d.push_back(0x08);
  d.push_back(static_cast<uint8_t>((height >> 8) & 0xFF));
  d.push_back(static_cast<uint8_t>(height & 0xFF));
  d.push_back(static_cast<uint8_t>((width >> 8) & 0xFF));
  d.push_back(static_cast<uint8_t>(width & 0xFF));
  d.push_back(0x03);
  for (int k = 0; k < 3; ++k) {
    d.push_back(static_cast<uint8_t>(k + 1));
    d.push_back(sampling);
    d.push_back(0x00);
  }
  return d;
}

// 构造最小 SFXZ 头：magic + u32 LE 原始长度 + 少量载荷
std::vector<uint8_t> MakeSfxz(uint32_t raw_len) {
  std::vector<uint8_t> d;
  const char* magic = "SFXZ";
  for (int i = 0; i < 4; ++i) d.push_back(static_cast<uint8_t>(magic[i]));
  for (int i = 0; i < 4; ++i) d.push_back(static_cast<uint8_t>((raw_len >> (8 * i)) & 0xFF));
  d.push_back(0x78);
  d.push_back(0x9C);
  return d;
}

// 构造 SLTP 容器（可注入各类畸形以命中拒绝分支）
std::vector<uint8_t> BuildPack(const std::vector<EntrySpec>& entries,
                               uint16_t version = 1,
                               bool bad_magic = false,
                               bool bad_total = false,
                               bool bad_entry_crc = false,
                               bool bad_tail = false,
                               bool shift_offset = false,
                               bool low_offset = false,
                               bool drop_bg = false,
                               bool bad_entry_name = false) {
  const uint16_t count = static_cast<uint16_t>(entries.size());
  const size_t header = 16;
  const size_t index_bytes = static_cast<size_t>(count) * 40;
  size_t data_size = 0;
  for (const EntrySpec& e : entries) data_size += e.data.size();
  const size_t total = header + index_bytes + data_size + 4;

  std::vector<uint8_t> buf(total, 0);
  std::memcpy(buf.data(), bad_magic ? "XLTP" : "SLTP", 4);
  buf[4] = static_cast<uint8_t>(version & 0xFF);
  buf[5] = static_cast<uint8_t>((version >> 8) & 0xFF);
  buf[6] = 0;  // flags
  buf[7] = 0;
  buf[8] = static_cast<uint8_t>(count & 0xFF);
  buf[9] = static_cast<uint8_t>((count >> 8) & 0xFF);
  buf[10] = 0;  // reserved
  buf[11] = 0;
  uint32_t total32 = static_cast<uint32_t>(total);
  if (bad_total) total32 += 1;
  for (int i = 0; i < 4; ++i) buf[12 + i] = static_cast<uint8_t>((total32 >> (8 * i)) & 0xFF);

  size_t off = header + index_bytes;
  for (size_t i = 0; i < entries.size(); ++i) {
    uint8_t* item = buf.data() + header + i * 40;
    const std::string name = (bad_entry_name && i == 0) ? "unknown.bin" : entries[i].name;
    std::memcpy(item, name.c_str(), std::min<size_t>(name.size(), 23));
    item[24] = entries[i].kind;
    uint32_t o = static_cast<uint32_t>(off);
    if (shift_offset && i == 0) o += 4096;   // 越界（超出数据区）
    if (low_offset && i == 0) o = 4;         // 落在索引区内（偏移非法）
    uint32_t sz = static_cast<uint32_t>(entries[i].data.size());
    uint32_t crc = Crc32(entries[i].data.data(), entries[i].data.size());
    if (bad_entry_crc && i == 0) crc ^= 0x1u;
    for (int k = 0; k < 4; ++k) {
      item[28 + k] = static_cast<uint8_t>((o >> (8 * k)) & 0xFF);
      item[32 + k] = static_cast<uint8_t>((sz >> (8 * k)) & 0xFF);
      item[36 + k] = static_cast<uint8_t>((crc >> (8 * k)) & 0xFF);
    }
    std::memcpy(buf.data() + off, entries[i].data.data(), entries[i].data.size());
    off += entries[i].data.size();
  }
  if (drop_bg) {
    // 首条目改名为 fx.fxz（模拟缺少 bg.jpg）
    uint8_t* item = buf.data() + header;
    std::memset(item, 0, 24);
    std::memcpy(item, "fx.fxz", 6);
    item[24] = 2;
  }

  const size_t covered = total - 4;
  uint32_t tail = Crc32(buf.data(), covered);
  if (bad_tail) tail ^= 0x1u;
  for (int k = 0; k < 4; ++k) {
    buf[covered + k] = static_cast<uint8_t>((tail >> (8 * k)) & 0xFF);
  }
  return buf;
}

std::vector<EntrySpec> RainEntries() {
  std::vector<EntrySpec> entries;
  entries.push_back({"bg.jpg", 1, MakeJpegHeader(0xC0, 360, 360, 0x11)});
  entries.push_back({"fx.fxz", 2, MakeSfxz(1024)});
  entries.push_back({"scene.json", 3, std::vector<uint8_t>{'{', '}'}});
  return entries;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// AC-12：合法容器解析通过，条目可提取
static void test_ac12_pack_valid(void) {
  const std::vector<uint8_t> pack = BuildPack(RainEntries());
  SleepThemePack parsed;
  std::string err;
  TEST_ASSERT_TRUE_MESSAGE(parsed.Parse(pack.data(), pack.size(), &err), err.c_str());
  TEST_ASSERT_EQUAL_UINT32(3, parsed.entries().size());
  TEST_ASSERT_TRUE(parsed.HasBg());
  TEST_ASSERT_TRUE(parsed.HasFx());
  TEST_ASSERT_TRUE(parsed.HasSceneDef());
  TEST_ASSERT_FALSE(parsed.Has("meta.json"));
  TEST_ASSERT_NOT_NULL(parsed.Find("bg.jpg"));
  TEST_ASSERT_EQUAL_UINT8(1, parsed.Find("bg.jpg")->kind);

  std::vector<uint8_t> bg;
  TEST_ASSERT_TRUE(parsed.Extract(pack.data(), pack.size(), "bg.jpg", &bg));
  TEST_ASSERT_EQUAL_UINT32(MakeJpegHeader(0xC0, 360, 360, 0x11).size(), bg.size());
  TEST_ASSERT_EQUAL_UINT8(0xFF, bg[0]);
  TEST_ASSERT_EQUAL_UINT8(0xD8, bg[1]);
}

// AC-12：结构判据逐条拒绝
static void test_ac12_pack_rejects(void) {
  std::string err;
  SleepThemePack parsed;

  std::vector<uint8_t> pack = BuildPack(RainEntries(), 1, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("magic 非法", err.c_str());

  pack = BuildPack(RainEntries(), 2);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("版本不支持", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("总长度不符", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("条目校验失败", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("整包校验失败", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("条目越界", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, false, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("条目偏移非法", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, false, false, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("缺少底图条目", err.c_str());

  pack = BuildPack(RainEntries(), 1, false, false, false, false, false, false, false, true);
  TEST_ASSERT_FALSE(parsed.Parse(pack.data(), pack.size(), &err));
  TEST_ASSERT_EQUAL_STRING("条目名非法", err.c_str());

  // 空包 / 长度不足
  const std::vector<uint8_t> tiny = {0x53, 0x4C, 0x54, 0x50};
  TEST_ASSERT_FALSE(parsed.Parse(tiny.data(), tiny.size(), &err));
  TEST_ASSERT_FALSE(parsed.Parse(nullptr, 0, &err));
}

// AC-12：条目内容级判据（底图 360×360 + 4:4:4；SFXZ 头）
static void test_ac12_entry_content_checks(void) {
  std::string err;
  const std::vector<uint8_t> ok_bg = MakeJpegHeader(0xC0, 360, 360, 0x11);
  TEST_ASSERT_TRUE(ValidateBgJpeg(ok_bg.data(), ok_bg.size(), &err));

  const std::vector<uint8_t> bad_size = MakeJpegHeader(0xC0, 320, 320, 0x11);
  TEST_ASSERT_FALSE(ValidateBgJpeg(bad_size.data(), bad_size.size(), &err));

  const std::vector<uint8_t> sub422 = MakeJpegHeader(0xC0, 360, 360, 0x12);
  TEST_ASSERT_FALSE(ValidateBgJpeg(sub422.data(), sub422.size(), &err));

  const std::vector<uint8_t> fx = MakeSfxz(1024);
  TEST_ASSERT_TRUE(ValidateFxRes(fx.data(), fx.size(), &err));

  const std::vector<uint8_t> bad_fx = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  TEST_ASSERT_FALSE(ValidateFxRes(bad_fx.data(), bad_fx.size(), &err));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_ac12_pack_valid);
  RUN_TEST(test_ac12_pack_rejects);
  RUN_TEST(test_ac12_entry_content_checks);
  return UNITY_END();
}
