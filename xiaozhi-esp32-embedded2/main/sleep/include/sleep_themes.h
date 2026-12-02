// 睡眠主题管理（sleep 组件，spec F-1 AC-9~AC-13）：动态发现 + 本地枚举 + 资源路径。
//
// 纯逻辑部分（清单解析 / 已下载枚举 / CRC32 / JPEG 与 SFXZ 判定 / 离线兜底判定）
// 零板级依赖，host 可直接编译单测（定义 SLEEP_THEMES_HOST_BUILD 屏蔽下载与翻槽 IO）。
// 主题包**容器**格式与判据见 data-model.md §5.1（解析实现见 sleep_theme_pack.h/.cc）。
//
// 设计要点：主题**不预制不硬编码**——集合由服务端清单发现 + 运行期下载后动态构成，
// 枚举以「已下载」为准；无任何已下载主题时由调用方走纯时钟呈现（AC-11）。

#ifndef SLEEP_THEMES_H_
#define SLEEP_THEMES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace app {

// 服务端清单条目（/xiaozhi/sleep/list 的 data[] 项）
struct ThemeEntry {
  std::string id;
  std::string name;
  std::string path;
  std::string cover;
  std::string pack_url;  // theme_pack_url：主题包（.stpk）下载地址
};

// 默认场景标识（F-5 AC-2 回落口径：无法从 manifest 地址推导主题 id 时使用）
constexpr const char* kDefaultSceneId = "rain";

// 场景标识推导（F-5 AC-2，纯逻辑 / host 可单测：test/sleep/test_sleep_scene_map.cc）：
// 服务端下发的 manifest 地址形如 `<base>/xiaozhi/sleep/download/<scene_id>/manifest.json`
// （亦可为 `.../download/<scene_id>/`），取 download 后的**首段路径**作为主题标识；
// 取不到或标识非法（空 / 超长 / 含 URL 不安全字符）时返回**空串**（由各调用方决定回落默认场景或拒绝）。
std::string SceneIdFromManifestUrl(const std::string& url);

// CRC32（IEEE 802.3，多项式 0xEDB88320）：容器与条目校验用
uint32_t Crc32(const uint8_t* data, size_t len);

// 主题标识合法性（非空、≤64、无空白与控制字符，且仅限文件名安全字符
// [A-Za-z0-9_-]）；与 sleep_config::ValidateTheme 同口径。
bool IsValidSceneId(const std::string& id);

// 主题注册表（清单缓存 + 已下载枚举）
class SleepThemeRegistry {
 public:
  // 解析服务端清单 JSON（{"data":[{...}]}）；失败返回 false 并置 err
  bool ParseList(const std::string& json, std::string* err);

  // 设置「已下载」主题 id 列表（本地槽内的实际可用主题，枚举以此为准）
  void SetDownloaded(const std::vector<std::string>& ids);
  const std::vector<std::string>& Downloaded() const { return downloaded_; }

  // 是否有任何已下载主题（false → 调用方走纯时钟呈现，AC-11）
  bool HasAny() const { return !downloaded_.empty(); }

  // 查找 id 是否在已下载集合内（不在则返回 nullptr）
  const std::string* Find(const std::string& id) const;

  // 循环枚举下一个（step 为 ±1；未知当前 id 时返回首个）
  std::string Next(const std::string& current, int step) const;

  // 服务端清单（发现结果）
  const std::vector<ThemeEntry>& Entries() const { return entries_; }

  // 按 id 取清单条目（用于取 pack_url 发起下载）
  const ThemeEntry* EntryById(const std::string& id) const;

  // 活动槽资源路径（/assets/sleep/<slot>/<scene>.jpg|.fxz）
  static std::string AssetPath(int slot, const std::string& id, const char* ext);

 private:
  std::vector<ThemeEntry> entries_;
  std::vector<std::string> downloaded_;
};

// 设备端运行时**清单缓存单例**（T-9）：睡眠态进入或首次下载前拉取服务端
// /xiaozhi/sleep/list 并解析入内，供下载器取**权威下载地址**（清单 theme_pack_url）。
SleepThemeRegistry& ThemeRegistry();

// ── 主题资源运行期下载（设备端落地；下列判定为纯逻辑，host 可单测）──

// NVS 活动槽键（data-model §4）：值 0/1，指向承载当前可用主题资源的槽。
// SLEEP-CHA-1（2026-11-09）键名防回归：ESP-IDF NVS 键名上限 15 字符
// （NVS_KEY_NAME_MAX_SIZE-1），旧键 "sleep_theme_slot"（16 字符）在真实 NVS 上
// 读写必败——翻槽静默不持久（重启回槽 0），host 桩存储不校验键长故单测未拦截；
// 改用 10 字符键 "sleep_slot" 并静态断言防回归。旧键从未成功写入，零数据迁移。
constexpr const char* kSleepThemeSlotKey = "sleep_slot";
static_assert(sizeof(kSleepThemeSlotKey) - 1 <= 15, "NVS key must be <= 15 chars (NVS_KEY_NAME_MAX_SIZE - 1)");

// 备用槽（写入目标）：双槽 0/1 交替，活动槽的对面即为备用槽（data-model §1）
int StandbySlot(int active_slot);

// JPEG 尺寸解析（扫描 SOF0/SOF2 段）：用于下载后校验底图严格 360×360
// （data-model §5.2）；解析失败或非 baseline/progressive 均判失败。
bool ParseJpegSize(const uint8_t* data, size_t len, int* width, int* height);

// JPEG 结构信息（解析结果）：宽高 + 色度采样是否为 4:4:4。
// 设备端解码器（esp_new_jpeg）只接受 4:4:4 采样（实测 4:2:0 底图解析失败、
// 宽高读出 0×0），故下载校验须一并核对采样方式，避免「下载成功但呈现不出图」。
struct JpegInfo {
  int width = 0;
  int height = 0;
  bool is_444 = false;   // 各分量采样因子均为 1×1
};

// 解析 JPEG 头（宽高 + 4:4:4 判定）；失败返回 false。
bool ParseJpegInfo(const uint8_t* data, size_t len, JpegInfo* out);

// SFXZ 资源头校验（data-model §5.2）：magic "SFXZ" + u32 LE 解压后长度；
// 通过时经 raw_len 回传解压后长度（nullptr 表示不关心）。
bool ValidateSfxzHeader(const uint8_t* data, size_t len, uint32_t* raw_len);

}  // namespace app

#endif  // SLEEP_THEMES_H_
