#include "ai_language.h"

namespace ai_language {

bool IsValidLanguage(const std::string& value) {
    // 仅清单两值合法；不做大小写归一——服务端清单与移动端均以小写 id 收口，
    // 宽松匹配会造成"看起来设置成功但 hello 上报与服务端校验不一致"的漂移。
    return value == kZh || value == kEn;
}

bool ResolveStoredLanguage(const std::string& stored, bool has_value, std::string* out_actual) {
    if (out_actual == nullptr) return false;
    if (has_value && IsValidLanguage(stored)) {
        *out_actual = stored;
        return true;
    }
    *out_actual = kDefaultLanguage;
    return false;
}

}  // namespace ai_language
