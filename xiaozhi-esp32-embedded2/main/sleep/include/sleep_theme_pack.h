// 睡眠主题包容器（SLTP v1）解析与校验（sleep 组件，T-3；spec F-1 AC-12/AC-13）。
//
// 容器字节布局与判据唯一真源：specs/specs/sleep/specify/data-model.md §5.1。
//   头 16 B  = magic 'SLTP'(4) + version u16 + flags u16 + entry_count u16 + reserved u16 + total_size u32
//   索引 40 B = name[24] + kind u8 + 保留 3 B + offset u32 + size u32 + crc32 u32（每条）
//   数据区    = 各条目原始字节（原样存放，不二次压缩）
//   尾 4 B   = 整包 CRC32（覆盖 [0, total_size-4)）
//
// 纯逻辑、零板级依赖（仅复用 sleep_themes 的 CRC32 / JPEG / SFXZ 判定），
// host 可直接编译单测；容器内容解包与落地由 sleep_theme_download 负责。

#ifndef SLEEP_THEME_PACK_H_
#define SLEEP_THEME_PACK_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace app {

// 容器固定参数（与服务端打包工具 pack_sleep_theme.py 共用同一口径）
constexpr size_t kSleepThemePackHeaderSize = 16;
constexpr size_t kSleepThemePackIndexItemSize = 40;
constexpr size_t kSleepThemePackTailSize = 4;
constexpr uint16_t kSleepThemePackVersion = 1;

// 条目类型
enum SleepThemeEntryKind : uint8_t {
  kSleepThemeKindBgJpeg = 1,    // bg.jpg（必需）：360×360 baseline 4:4:4 底图
  kSleepThemeKindFxRes = 2,     // fx.fxz（可选）：SFXZ 动画像素资源
  kSleepThemeKindSceneDef = 3,  // scene.json（可选）：场景定义（数据驱动）
  kSleepThemeKindMetaJson = 4,  // meta.json（可选）：元数据
};

// 固定条目名（容器为单主题，条目名不带主题 id 前缀）
constexpr const char* kSleepThemeEntryBg = "bg.jpg";
constexpr const char* kSleepThemeEntryFx = "fx.fxz";
constexpr const char* kSleepThemeEntrySceneDef = "scene.json";
constexpr const char* kSleepThemeEntryMeta = "meta.json";

// 容器索引项
struct SleepThemePackEntry {
  std::string name;
  uint8_t kind = 0;
  uint32_t offset = 0;
  uint32_t size = 0;
  uint32_t crc32 = 0;
};

// 容器解析结果（Parse 通过后有效）
class SleepThemePack {
 public:
  // 结构级校验并解析（data-model §5.1 判据 ①~⑧ 与 ⑪）：
  //   magic / version / entry_count / total_size 自洽 / 索引不越界 /
  //   条目范围不越界 / 条目 CRC32 / 必需条目 bg.jpg 齐备 / 整包 CRC32。
  // 条目**内容级**校验（底图 360×360·4:4:4、SFXZ 头）由 ValidateBgJpeg /
  // ValidateFxRes 承担，下载流程串联执行（判据 ⑨⑩）。
  bool Parse(const uint8_t* data, size_t size, std::string* err);

  const std::vector<SleepThemePackEntry>& entries() const { return entries_; }

  // 按条目名查找（找不到返回 nullptr）
  const SleepThemePackEntry* Find(const std::string& name) const;

  // 是否有指定条目
  bool Has(const std::string& name) const { return Find(name) != nullptr; }
  bool HasBg() const { return Has(kSleepThemeEntryBg); }
  bool HasFx() const { return Has(kSleepThemeEntryFx); }
  bool HasSceneDef() const { return Has(kSleepThemeEntrySceneDef); }

  // 取出条目原始字节（Parse 通过后调用）；找不到或越界返回 false
  bool Extract(const uint8_t* data, size_t size, const std::string& name,
               std::vector<uint8_t>* out) const;

 private:
  std::vector<SleepThemePackEntry> entries_;
  size_t data_begin_ = 0;
};

// 条目内容级校验（判据 ⑨⑩）
// 底图：可解析的 baseline JPEG、严格 360×360、色度采样 4:4:4
// （设备解码器 esp_new_jpeg 只接受 4:4:4，4:2:0 会解析失败、宽高读出 0×0）。
bool ValidateBgJpeg(const uint8_t* data, size_t size, std::string* err);

// 动画资源：SFXZ 头（magic "SFXZ" + u32 LE 解压后长度）
bool ValidateFxRes(const uint8_t* data, size_t size, std::string* err);

}  // namespace app

#endif  // SLEEP_THEME_PACK_H_
