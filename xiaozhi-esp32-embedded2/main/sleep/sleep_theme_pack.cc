// 睡眠主题包容器（SLTP v1）解析实现（sleep 组件 T-3；spec F-1 AC-12）。
//
// 判据与 data-model §5.1 一一对应；纯逻辑、零板级依赖，host 可单测。

#include "sleep_theme_pack.h"

#include <cstring>

#include "sleep_themes.h"  // Crc32 / ParseJpegInfo / ValidateSfxzHeader

namespace app {
namespace {

uint16_t ReadU16Le(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t ReadU32Le(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// 条目名是否合法（固定四类条目名之一；容器为单主题，名字不带 id 前缀）
bool IsKnownEntryName(const std::string& name) {
  return name == kSleepThemeEntryBg || name == kSleepThemeEntryFx ||
         name == kSleepThemeEntrySceneDef || name == kSleepThemeEntryMeta;
}

}  // namespace

bool SleepThemePack::Parse(const uint8_t* data, size_t size, std::string* err) {
  auto fail = [err](const char* reason) {
    if (err) *err = reason;
    return false;
  };

  entries_.clear();
  data_begin_ = 0;

  if (data == nullptr) return fail("空容器");
  if (size < kSleepThemePackHeaderSize + kSleepThemePackTailSize) return fail("长度不足");

  // ① magic
  if (std::memcmp(data, "SLTP", 4) != 0) return fail("magic 非法");
  // ② version（非 1 直接拒绝，不猜测解析）
  const uint16_t version = ReadU16Le(data + 4);
  if (version != kSleepThemePackVersion) return fail("版本不支持");
  // ③ entry_count
  const uint16_t count = ReadU16Le(data + 8);
  if (count < 1) return fail("条目数非法");
  // ④ total_size 与实际长度自洽
  const uint32_t total_size = ReadU32Le(data + 12);
  if (total_size != size) return fail("总长度不符");

  // ⑤ 索引区不越界
  const size_t index_bytes = static_cast<size_t>(count) * kSleepThemePackIndexItemSize;
  data_begin_ = kSleepThemePackHeaderSize + index_bytes;
  if (data_begin_ + kSleepThemePackTailSize > size) return fail("索引越界");

  // ⑥⑦ 条目范围与条目 CRC32
  std::vector<SleepThemePackEntry> parsed;
  parsed.reserve(count);
  for (uint16_t i = 0; i < count; ++i) {
    const uint8_t* item = data + kSleepThemePackHeaderSize +
                          static_cast<size_t>(i) * kSleepThemePackIndexItemSize;
    char name[25] = {0};
    std::memcpy(name, item, 24);
    SleepThemePackEntry e;
    e.name = name;
    e.kind = item[24];
    e.offset = ReadU32Le(item + 28);
    e.size = ReadU32Le(item + 32);
    e.crc32 = ReadU32Le(item + 36);

    if (!IsKnownEntryName(e.name)) return fail("条目名非法");
    if (e.offset < data_begin_) return fail("条目偏移非法");
    if (static_cast<size_t>(e.offset) + e.size > size - kSleepThemePackTailSize) {
      return fail("条目越界");
    }
    if (Crc32(data + e.offset, e.size) != e.crc32) return fail("条目校验失败");
    parsed.push_back(e);
  }
  entries_ = std::move(parsed);

  // ⑧ 必需条目 bg.jpg 齐备且 kind 正确
  const SleepThemePackEntry* bg = Find(kSleepThemeEntryBg);
  if (bg == nullptr) return fail("缺少底图条目");
  if (bg->kind != kSleepThemeKindBgJpeg) return fail("底图条目类型非法");

  // ⑪ 整包 CRC32（覆盖头 + 索引 + 数据区，不含尾部 4 字节）
  const size_t covered = size - kSleepThemePackTailSize;
  const uint32_t tail = ReadU32Le(data + covered);
  if (Crc32(data, covered) != tail) return fail("整包校验失败");

  return true;
}

const SleepThemePackEntry* SleepThemePack::Find(const std::string& name) const {
  for (const SleepThemePackEntry& e : entries_) {
    if (e.name == name) return &e;
  }
  return nullptr;
}

bool SleepThemePack::Extract(const uint8_t* data, size_t size, const std::string& name,
                              std::vector<uint8_t>* out) const {
  const SleepThemePackEntry* e = Find(name);
  if (e == nullptr || data == nullptr || out == nullptr) {
    return false;
  }
  if (static_cast<size_t>(e->offset) + e->size > size) {
    return false;
  }
  out->assign(data + e->offset, data + e->offset + e->size);
  return true;
}

bool ValidateBgJpeg(const uint8_t* data, size_t size, std::string* err) {
  auto fail = [err](const char* reason) {
    if (err) *err = reason;
    return false;
  };
  if (data == nullptr || size < 4) return fail("底图为空");
  JpegInfo info;
  if (!ParseJpegInfo(data, size, &info)) return fail("底图 JPEG 解析失败");
  if (info.width != 360 || info.height != 360) return fail("底图尺寸非 360×360");
  if (!info.is_444) return fail("底图色度采样非 4:4:4");
  return true;
}

bool ValidateFxRes(const uint8_t* data, size_t size, std::string* err) {
  auto fail = [err](const char* reason) {
    if (err) *err = reason;
    return false;
  };
  uint32_t raw_len = 0;
  if (!ValidateSfxzHeader(data, size, &raw_len)) return fail("动画资源 SFXZ 头非法");
  if (raw_len == 0) return fail("动画资源解压后长度为 0");
  return true;
}

}  // namespace app
