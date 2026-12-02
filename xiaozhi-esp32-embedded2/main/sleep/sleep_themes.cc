// 睡眠主题管理实现（sleep 组件，spec F-1）。
//
// 纯逻辑（清单解析 / 枚举 / CRC32 / .stpk 归档校验）零板级依赖，host 可单测；
// 下载与翻槽 IO 在 SLEEP_THEMES_HOST_BUILD 下屏蔽（后续任务接入 HTTP + assets + NVS）。

#include "sleep_themes.h"

#include "sleep_theme_pack.h"  // SleepThemePack（单文件容器解析，SLTP v1）

#include <cJSON.h>

#include <cctype>
#include <cstring>

namespace app {
namespace {

}  // namespace

// 主题标识合法性（与 sleep_config::ValidateTheme 同口径：非空、≤64、无空白与控制字符，
// 且仅限文件名安全字符 [A-Za-z0-9_-]）。
bool IsValidSceneId(const std::string& id) {
  if (id.empty() || id.size() > 64) return false;
  for (char c : id) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (uc < 0x20 || uc == 0x7f) return false;
    if (std::isspace(uc)) return false;
    const bool ok = (uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') ||
                    (uc >= '0' && uc <= '9') || uc == '_' || uc == '-';
    if (!ok) return false;
  }
  return true;
}


std::string SceneIdFromManifestUrl(const std::string& url) {
  const std::string marker = "/download/";
  const size_t pos = url.find(marker);
  if (pos == std::string::npos) {
    return std::string();  // 无法定位场景段：不可推导（由各调用方决定回落默认或拒绝）
  }
  const std::string rest = url.substr(pos + marker.size());
  size_t end = rest.size();
  const size_t slash = rest.find('/');
  if (slash != std::string::npos) {
    end = slash;
  }
  std::string id = rest.substr(0, end);
  // 兜底：形如 `.../rain/manifest.json`（无目录段）时取文件名去掉扩展名。
  if (!id.empty() && id.find('.') != std::string::npos) {
    id = id.substr(0, id.find('.'));
  }
  if (!IsValidSceneId(id)) {
    return std::string();  // 标识非法（空 / 超长 / 含不安全字符）：不可推导
  }
  return id;
}

uint32_t Crc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      const uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

SleepThemeRegistry& ThemeRegistry() {
  static SleepThemeRegistry instance;
  return instance;
}

bool SleepThemeRegistry::ParseList(const std::string& json, std::string* err) {
  cJSON* root = cJSON_Parse(json.c_str());
  if (root == nullptr) {
    if (err) *err = "清单 JSON 解析失败";
    return false;
  }
  const cJSON* data = cJSON_GetObjectItemCaseSensitive(root, "data");
  if (!cJSON_IsArray(data)) {
    cJSON_Delete(root);
    if (err) *err = "清单缺少 data 数组";
    return false;
  }

  std::vector<ThemeEntry> parsed;
  const cJSON* it = nullptr;
  cJSON_ArrayForEach(it, data) {
    const cJSON* id_item = cJSON_GetObjectItemCaseSensitive(it, "id");
    if (!cJSON_IsString(id_item)) continue;  // 缺 id 的条目跳过（不整体失败）
    ThemeEntry e;
    e.id = id_item->valuestring;
    const cJSON* name_item = cJSON_GetObjectItemCaseSensitive(it, "name");
    if (cJSON_IsString(name_item)) e.name = name_item->valuestring;
    const cJSON* path_item = cJSON_GetObjectItemCaseSensitive(it, "path");
    if (cJSON_IsString(path_item)) e.path = path_item->valuestring;
    const cJSON* cover_item = cJSON_GetObjectItemCaseSensitive(it, "cover");
    if (cJSON_IsString(cover_item)) e.cover = cover_item->valuestring;
    const cJSON* url_item = cJSON_GetObjectItemCaseSensitive(it, "theme_pack_url");
    if (cJSON_IsString(url_item)) e.pack_url = url_item->valuestring;
    parsed.push_back(e);
  }
  cJSON_Delete(root);

  entries_ = parsed;
  return true;
}

void SleepThemeRegistry::SetDownloaded(const std::vector<std::string>& ids) {
  downloaded_ = ids;
}

const std::string* SleepThemeRegistry::Find(const std::string& id) const {
  for (const std::string& d : downloaded_) {
    if (d == id) return &d;
  }
  return nullptr;
}

std::string SleepThemeRegistry::Next(const std::string& current, int step) const {
  if (downloaded_.empty()) return std::string();
  size_t idx = 0;
  bool found = false;
  for (size_t i = 0; i < downloaded_.size(); ++i) {
    if (downloaded_[i] == current) {
      idx = i;
      found = true;
      break;
    }
  }
  if (!found) return downloaded_.front();  // 未知当前 id → 首个

  const size_t n = downloaded_.size();
  if (step >= 0) {
    idx = (idx + static_cast<size_t>(step)) % n;
  } else {
    const size_t back = static_cast<size_t>(-step) % n;
    idx = (idx + n - back) % n;  // 正向取模避免下溢
  }
  return downloaded_[idx];
}

const ThemeEntry* SleepThemeRegistry::EntryById(const std::string& id) const {
  for (const ThemeEntry& e : entries_) {
    if (e.id == id) return &e;
  }
  return nullptr;
}

std::string SleepThemeRegistry::AssetPath(int slot, const std::string& id, const char* ext) {
  return std::string("/assets/sleep/") + std::to_string(slot) + "/sleep_" + id + "." + ext;
}

// ── 主题资源运行期下载：纯逻辑判定（host 可单测）──

int StandbySlot(int active_slot) {
  // 双槽 0/1 交替；非法活动槽值归一到槽 0，其对面为槽 1
  const int active = (active_slot == 1) ? 1 : 0;
  return 1 - active;
}

bool ParseJpegInfo(const uint8_t* data, size_t len, JpegInfo* out) {
  // JPEG 段扫描：SOI(FFD8) → 逐段前进，遇 SOF0(C0)/SOF2(C2) 取宽高与采样因子；
  // 只接受 baseline/progressive（其余 SOF 变体按不支持判失败）。
  if (data == nullptr || len < 4 || data[0] != 0xFF || data[1] != 0xD8) {
    return false;
  }
  size_t i = 2;
  while (i + 3 < len) {
    if (data[i] != 0xFF) {
      ++i;  // 填充字节：跳过
      continue;
    }
    const uint8_t marker = data[i + 1];
    if (marker == 0xFF) {
      ++i;  // 连续填充字节
      continue;
    }
    if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
      i += 2;  // 无负载段（SOI/SOI 家族/TEM/RST）
      continue;
    }
    if (marker == 0xD9) {
      break;  // EOI：未遇 SOF 即结束 → 失败
    }
    if (i + 4 > len) {
      return false;
    }
    const size_t seg_len = (static_cast<size_t>(data[i + 2]) << 8) | data[i + 3];
    if (seg_len < 2) {
      return false;
    }
    if (marker == 0xC0 || marker == 0xC2) {
      // SOF 段：精度(1) + 高(2) + 宽(2) + 分量数(1) + 分量(3×N)
      if (seg_len < 7 || i + 9 > len) {
        return false;
      }
      const int h = static_cast<int>((static_cast<size_t>(data[i + 5]) << 8) | data[i + 6]);
      const int w = static_cast<int>((static_cast<size_t>(data[i + 7]) << 8) | data[i + 8]);
      const int comps = data[i + 9];
      bool is_444 = comps > 0;
      for (int k = 0; k < comps; ++k) {
        const size_t off = i + 10 + 3 * static_cast<size_t>(k);
        if (off + 2 >= len) {
          return false;
        }
        const uint8_t sampling = data[off + 1];
        if ((sampling >> 4) != 1 || (sampling & 0x0F) != 1) {
          is_444 = false;  // 非 1×1 采样（如 4:2:0 的 1×2）→ 设备解码器不接受
        }
      }
      if (out != nullptr) {
        out->width = w;
        out->height = h;
        out->is_444 = is_444;
      }
      return true;
    }
    i += 2 + seg_len;  // 跳过本段负载
  }
  return false;
}

bool ParseJpegSize(const uint8_t* data, size_t len, int* width, int* height) {
  JpegInfo info;
  if (!ParseJpegInfo(data, len, &info)) {
    return false;
  }
  if (width != nullptr) {
    *width = info.width;
  }
  if (height != nullptr) {
    *height = info.height;
  }
  return true;
}

bool ValidateSfxzHeader(const uint8_t* data, size_t len, uint32_t* raw_len) {
  // SFXZ：magic(4) "SFXZ" + u32 LE 解压后长度 + zlib 流（data-model §5.2）
  if (data == nullptr || len < 8 || std::memcmp(data, "SFXZ", 4) != 0) {
    return false;
  }
  uint32_t raw = 0;
  for (int k = 0; k < 4; ++k) {
    raw |= static_cast<uint32_t>(data[4 + k]) << (8 * k);
  }
  if (raw_len != nullptr) {
    *raw_len = raw;
  }
  return true;
}

}  // namespace app
