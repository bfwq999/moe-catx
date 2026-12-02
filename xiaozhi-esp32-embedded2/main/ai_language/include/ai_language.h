#ifndef MAIN_AI_LANGUAGE_INCLUDE_AI_LANGUAGE_H_
#define MAIN_AI_LANGUAGE_INCLUDE_AI_LANGUAGE_H_

#include <string>

// 聊天输出语言（20261121_ai-settings-relocate，embedded2-api §1.25）：作为独立
// 设置项，套 sound_volume 同构——本模块只提供零 ESP / 零 FreeRTOS 依赖的纯逻辑
// （取值校验、启动恢复回落），以便 host 单测直接编译验证；真正的 NVS 读写由
// 装配点经 framework::storage 门面调用。语言值只存设备端 NVS（服务端零存储，
// 服务端经 hello 协商帧的 language 字段获取当前语言，用于渲染 agent-base-prompt
// 的 {{language}} 占位符约束大模型回答语种）。
namespace ai_language {

// 持久化键（NVS，与音量/亮度键同域；服务端零存储，设备端唯一真源）。
constexpr char kLanguageKey[] = "language";

// 默认语言：键缺失 / 非法时回落中文（与既有设备行为兼容）。
constexpr char kDefaultLanguage[] = "zh";

// 合法取值（本期清单：中文 / 英文两种，与服务端 data/ai_languages.json 的 id 集一致）。
constexpr char kZh[] = "zh";
constexpr char kEn[] = "en";

// 取值校验：仅 "zh" / "en" 合法；其余（含空串 / 大小写不一致）一律拒绝（不写键）。
bool IsValidLanguage(const std::string& value);

// 启动恢复解析：键缺失或非法时回落默认 "zh"；返回是否取到了有效存储值。
bool ResolveStoredLanguage(const std::string& stored, bool has_value, std::string* out_actual);

}  // namespace ai_language

#endif  // MAIN_AI_LANGUAGE_INCLUDE_AI_LANGUAGE_H_
