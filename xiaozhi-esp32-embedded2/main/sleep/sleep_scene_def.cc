// 睡眠主题场景定义解析实现（sleep 组件 T-5；spec F-1 AC-13）。
//
// 场景定义来自主题包容器条目 scene.json（服务端托管，data-model §5.3）：
// 把 JSON 里的效果列表装配成引擎的 sfx_scene_t（场景 + effects + stars/keys 附属数组
// 一次性分配在同一内存块内），使服务端新增主题无需改设备代码。

#include "sleep_scene_def.h"

#include <cstring>

#include <cJSON.h>

namespace app {
namespace {

// 单个效果允许的附属表长度上限（防御异常包体）
constexpr int kMaxStarsPerEffect = 64;
constexpr int kMaxKeysPerEffect = 64;

// 从 JSON 数组读整数（缺项补 0；长度不足按 0 补齐）
int ReadIntAt(const cJSON* array, int index) {
  if (array == nullptr || !cJSON_IsArray(array)) {
    return 0;
  }
  int i = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, array) {
    if (i == index) {
      return cJSON_IsNumber(item) ? item->valueint : 0;
    }
    ++i;
  }
  return 0;
}

// 从对象成员读整数（非数字/缺失 → 缺省值）
int ReadNumberItem(const cJSON* object, const char* key, int fallback) {
  if (object == nullptr) {
    return fallback;
  }
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
  return cJSON_IsNumber(item) ? item->valueint : fallback;
}

int ArrayLength(const cJSON* array) {
  if (array == nullptr || !cJSON_IsArray(array)) {
    return 0;
  }
  int n = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, array) {
    ++n;
  }
  return n;
}

}  // namespace

SleepSceneDef::~SleepSceneDef() {
  Reset();
}

void SleepSceneDef::Reset() {
  scene_ = nullptr;
  block_.clear();
  block_.shrink_to_fit();
}

bool SleepSceneDef::LoadFromJson(const std::string& json, std::string* err) {
  auto fail = [err, this](const char* reason) {
    if (err) *err = reason;
    Reset();  // 失败不留半成品场景
    return false;
  };

  Reset();

  cJSON* root = cJSON_Parse(json.c_str());
  if (root == nullptr) {
    return fail("场景定义 JSON 解析失败");
  }

  const cJSON* effects = cJSON_GetObjectItemCaseSensitive(root, "effects");
  if (!cJSON_IsArray(effects)) {
    cJSON_Delete(root);
    return fail("场景定义缺少 effects 数组");
  }
  const int effect_count = ArrayLength(effects);
  if (effect_count <= 0) {
    cJSON_Delete(root);
    return fail("场景定义 effects 为空");
  }
  if (effect_count > SFX_MAX_EFFECTS) {
    cJSON_Delete(root);
    return fail("场景定义 effects 超出引擎上限");
  }

  // 先统计附属表长度（stars / keys），用于一次性分配内存块
  int stars_total = 0;
  int keys_total = 0;
  const cJSON* effect = nullptr;
  cJSON_ArrayForEach(effect, effects) {
    const int stars = ArrayLength(cJSON_GetObjectItemCaseSensitive(effect, "stars"));
    const int keys = ArrayLength(cJSON_GetObjectItemCaseSensitive(effect, "keys"));
    if (stars > kMaxStarsPerEffect || keys > kMaxKeysPerEffect) {
      cJSON_Delete(root);
      return fail("场景定义附属表超出上限");
    }
    stars_total += stars;
    keys_total += keys;
  }

  // 内存块布局：[sfx_scene_t][stars...][keys...][id 字符串]
  const cJSON* id_item = cJSON_GetObjectItemCaseSensitive(root, "id");
  const char* id_text = cJSON_IsString(id_item) ? id_item->valuestring : "";
  const size_t id_len = std::strlen(id_text) + 1;

  const size_t stars_bytes = sizeof(sfx_star_t) * static_cast<size_t>(stars_total);
  const size_t keys_bytes = sizeof(sfx_key_t) * static_cast<size_t>(keys_total);
  const size_t total_bytes = sizeof(sfx_scene_t) + stars_bytes + keys_bytes + id_len;

  block_.assign(total_bytes, 0);
  if (block_.empty()) {
    cJSON_Delete(root);
    return fail("场景描述内存分配失败");
  }

  sfx_scene_t* scene = reinterpret_cast<sfx_scene_t*>(block_.data());
  auto* stars_ptr = reinterpret_cast<sfx_star_t*>(block_.data() + sizeof(sfx_scene_t));
  auto* keys_ptr = reinterpret_cast<sfx_key_t*>(
      reinterpret_cast<uint8_t*>(stars_ptr) + stars_bytes);
  char* id_ptr = reinterpret_cast<char*>(
      reinterpret_cast<uint8_t*>(keys_ptr) + keys_bytes);

  std::memcpy(id_ptr, id_text, id_len);
  scene->id = id_ptr;
  scene->effect_count = effect_count;

  int stars_cursor = 0;
  int keys_cursor = 0;
  int index = 0;
  cJSON_ArrayForEach(effect, effects) {
    sfx_effect_t& e = scene->effects[index];
    e.type = static_cast<sfx_type_t>(ReadNumberItem(effect, "type", 0));
    const cJSON* rect = cJSON_GetObjectItemCaseSensitive(effect, "rect");
    e.rect.x0 = static_cast<int16_t>(ReadIntAt(rect, 0));
    e.rect.y0 = static_cast<int16_t>(ReadIntAt(rect, 1));
    e.rect.x1 = static_cast<int16_t>(ReadIntAt(rect, 2));
    e.rect.y1 = static_cast<int16_t>(ReadIntAt(rect, 3));

    const cJSON* p = cJSON_GetObjectItemCaseSensitive(effect, "p");
    for (int k = 0; k < 16; ++k) {
      e.p[k] = ReadIntAt(p, k);  // 缺项补 0（参数按类型解释，缺项即默认）
    }

    const cJSON* stars = cJSON_GetObjectItemCaseSensitive(effect, "stars");
    e.star_count = ArrayLength(stars);
    e.stars = (e.star_count > 0) ? (stars_ptr + stars_cursor) : nullptr;
    const cJSON* star = nullptr;
    int si = 0;
    cJSON_ArrayForEach(star, stars) {
      sfx_star_t& s = stars_ptr[stars_cursor + si];
      s.x = static_cast<int16_t>(ReadIntAt(star, 0));
      s.y = static_cast<int16_t>(ReadIntAt(star, 1));
      s.period_ms = static_cast<uint16_t>(ReadIntAt(star, 2));
      s.phase_ms = static_cast<uint16_t>(ReadIntAt(star, 3));
      s.peak = static_cast<uint8_t>(ReadIntAt(star, 4));
      ++si;
    }
    stars_cursor += e.star_count;

    const cJSON* keys = cJSON_GetObjectItemCaseSensitive(effect, "keys");
    e.key_count = ArrayLength(keys);
    e.keys = (e.key_count > 0) ? (keys_ptr + keys_cursor) : nullptr;
    const cJSON* key = nullptr;
    int ki = 0;
    cJSON_ArrayForEach(key, keys) {
      sfx_key_t& k = keys_ptr[keys_cursor + ki];
      k.t_ms = static_cast<uint32_t>(ReadIntAt(key, 0));
      k.eye = static_cast<uint8_t>(ReadIntAt(key, 1));
      k.mouth = static_cast<uint8_t>(ReadIntAt(key, 2));
      ++ki;
    }
    keys_cursor += e.key_count;

    ++index;
  }

  cJSON_Delete(root);
  scene_ = scene;
  return true;
}

}  // namespace app
