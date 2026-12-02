#ifndef FRAMEWORK_MESSAGE_JSON_UTIL_H_
#define FRAMEWORK_MESSAGE_JSON_UTIL_H_

#include <cstddef>
#include <string>

namespace framework {
namespace message {

// 轻量 JSON 字段提取工具（零 ESP 依赖，可在宿主机编译并纳入 host 自动化测试）。
// 不引第三方 JSON 库：仅做最小字段扫描，与 main/ota 取舍一致。

// 跳过 JSON 中的空白字符。
size_t JsonSkipSpaces(const std::string& s, size_t pos);

// 从起始引号处读取字符串值（处理 \" \\ \/ \n \t \r 等基本转义）。
std::string JsonReadQuoted(const std::string& s, size_t qpos);

// 字符串字段提取：定位 "key" 后的字符串值；缺失返回空串。
std::string JsonGetString(const std::string& json, const std::string& key);

// 整数字段提取：缺失或非法（含布尔字面量 true/false）时返回 def。
int JsonGetInt(const std::string& json, const std::string& key, int def);

// 布尔字段提取：支持 "true"/"false" 字面量与 0/非0 数字；缺失/非法返回 def。
// 关键：服务端 hello 响应中 audio_route 为布尔字面量 true，JsonGetInt 仅认数字会漏判为 0，
// 导致帧格式协商始终 kRaw、v3 帧头被当音频解码出咔咔声（design §5.8）。
bool JsonGetBool(const std::string& json, const std::string& key, bool def);

}  // namespace message
}  // namespace framework

#endif  // FRAMEWORK_MESSAGE_JSON_UTIL_H_
