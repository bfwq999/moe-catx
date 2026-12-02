#ifndef FRAMEWORK_MCP_TOOL_H_
#define FRAMEWORK_MCP_TOOL_H_

// MCP 工具模型（固件侧 MCP Server 的本地工具描述）。
// 零 ESP 依赖：仅依赖 cJSON 与标准库，便于 host 纯逻辑单测。
// 说明：ESP-IDF 默认禁用 C++ 异常（-fno-exceptions），本模块不使用 throw/try-catch，
// 错误以返回值 / 静默忽略 / assert 表达（与嵌入式固件约束一致）。

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <cJSON.h>

namespace framework {
namespace mcp {

// 工具执行结果：布尔 / 整数 / 字符串 / 结构化 JSON / 图像。
class ImageContent;
using ReturnValue = std::variant<bool, int, std::string, cJSON*, ImageContent*>;

enum PropertyType {
    kPropertyTypeBoolean,
    kPropertyTypeInteger,
    kPropertyTypeString
};

// 单个输入参数定义。
class Property {
public:
    Property(const std::string& name, PropertyType type)
        : name_(name), type_(type), has_default_value_(false) {}

    template<typename T>
    Property(const std::string& name, PropertyType type, const T& default_value)
        : name_(name), type_(type), has_default_value_(true) {
        value_ = default_value;
    }

    Property(const std::string& name, PropertyType type, int min_value, int max_value)
        : name_(name), type_(type), has_default_value_(false),
          min_value_(min_value), max_value_(max_value) {
        // 范围仅对整数有意义；非整数类型静默忽略范围（固件禁用 C++ 异常）。
        if (type != kPropertyTypeInteger) {
            min_value_.reset();
            max_value_.reset();
        }
    }

    Property(const std::string& name, PropertyType type, int default_value,
            int min_value, int max_value)
        : name_(name), type_(type), has_default_value_(true),
          min_value_(min_value), max_value_(max_value) {
        if (type != kPropertyTypeInteger) {
            min_value_.reset();
            max_value_.reset();
        }
        if (min_value_.has_value() && (default_value < min_value_.value() || default_value > max_value_.value())) {
            // 越界：夹紧到范围内（不抛异常）。
            value_ = std::clamp(default_value, min_value_.value(), max_value_.value());
        } else {
            value_ = default_value;
        }
    }

    const std::string& name() const { return name_; }
    PropertyType type() const { return type_; }
    bool has_default_value() const { return has_default_value_; }
    bool has_range() const { return min_value_.has_value() && max_value_.has_value(); }
    int min_value() const { return min_value_.value_or(0); }
    int max_value() const { return max_value_.value_or(0); }

    template<typename T>
    T value() const { return std::get<T>(value_); }

    template<typename T>
    void set_value(const T& value) {
        // 固件禁用异常：范围越界时夹紧到最近边界（而非忽略），与「越界自动夹紧」语义一致。
        if constexpr (std::is_same_v<T, int>) {
            T v = value;
            if (min_value_.has_value() && v < min_value_.value()) v = min_value_.value();
            if (max_value_.has_value() && v > max_value_.value()) v = max_value_.value();
            value_ = v;
            return;
        }
        value_ = value;
    }

    std::string to_json() const;

private:
    std::string name_;
    PropertyType type_;
    std::variant<bool, int, std::string> value_;
    bool has_default_value_;
    std::optional<int> min_value_;
    std::optional<int> max_value_;
};

// 参数集合。
class PropertyList {
public:
    PropertyList() = default;
    PropertyList(const std::vector<Property>& properties) : properties_(properties) {}

    void AddProperty(const Property& property) { properties_.push_back(property); }

    // 按名查找（不抛异常，找不到返回 nullptr）。
    const Property* Find(const std::string& name) const {
        for (const auto& property : properties_) {
            if (property.name() == name) return &property;
        }
        return nullptr;
    }

    // 按名取属性（找不到触发 assert；固件禁用异常）。
    const Property& operator[](const std::string& name) const {
        const Property* p = Find(name);
        assert(p != nullptr && "Property not found");
        return *p;
    }

    std::vector<std::string> GetRequired() const {
        std::vector<std::string> required;
        for (const auto& property : properties_) {
            if (!property.has_default_value()) required.push_back(property.name());
        }
        return required;
    }

    const std::vector<Property>& properties() const { return properties_; }
    std::vector<Property>& properties() { return properties_; }

    std::string to_json() const;

private:
    std::vector<Property> properties_;
};

// 图像结果（工具返回图片，base64 编码）。
class ImageContent {
public:
    ImageContent(const std::string& mime_type, const std::string& data)
        : mime_type_(mime_type), encoded_data_(Base64Encode(data)) {}

    std::string to_json() const;

private:
    static std::string Base64Encode(const std::string& data);

    std::string mime_type_;
    std::string encoded_data_;
};

// 单个 MCP 工具：名称 / 描述 / 参数 / 处理函数。
class McpTool {
public:
    using Callback = std::function<ReturnValue(const PropertyList&)>;

    McpTool(const std::string& name, const std::string& description,
            const PropertyList& properties, Callback callback)
        : name_(name), description_(description),
          properties_(properties), callback_(std::move(callback)) {}

    void set_user_only(bool user_only) { user_only_ = user_only; }
    const std::string& name() const { return name_; }
    const std::string& description() const { return description_; }
    const PropertyList& properties() const { return properties_; }
    bool user_only() const { return user_only_; }

    std::string to_json() const;
    std::string Call(const PropertyList& properties);

    const Property& operator[](const std::string& name) const {
        const Property* p = properties_.Find(name);
        assert(p != nullptr && "Property not found");
        return *p;
    }

private:
    std::string name_;
    std::string description_;
    PropertyList properties_;
    Callback callback_;
    bool user_only_ = false;
};

}  // namespace mcp
}  // namespace framework

#endif  // FRAMEWORK_MCP_TOOL_H_
