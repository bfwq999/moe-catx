#include "mcp_tool.h"

#include <cstdint>
#include <stdexcept>

namespace framework {
namespace mcp {

namespace {

// 本地 base64 编码（零依赖，替代 mbedtls，便于 host 编译）。
static const char kBase64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64EncodeImpl(const std::string& data) {
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        uint32_t n = (uint8_t)data[i] << 16 | (uint8_t)data[i + 1] << 8 | (uint8_t)data[i + 2];
        out.push_back(kBase64Alphabet[(n >> 18) & 0x3F]);
        out.push_back(kBase64Alphabet[(n >> 12) & 0x3F]);
        out.push_back(kBase64Alphabet[(n >> 6) & 0x3F]);
        out.push_back(kBase64Alphabet[n & 0x3F]);
        i += 3;
    }
    size_t rem = data.size() - i;
    if (rem == 1) {
        uint32_t n = (uint8_t)data[i] << 16;
        out.push_back(kBase64Alphabet[(n >> 18) & 0x3F]);
        out.push_back(kBase64Alphabet[(n >> 12) & 0x3F]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2) {
        uint32_t n = (uint8_t)data[i] << 16 | (uint8_t)data[i + 1] << 8;
        out.push_back(kBase64Alphabet[(n >> 18) & 0x3F]);
        out.push_back(kBase64Alphabet[(n >> 12) & 0x3F]);
        out.push_back(kBase64Alphabet[(n >> 6) & 0x3F]);
        out.push_back('=');
    }
    return out;
}

}  // namespace

std::string Property::to_json() const {
    cJSON* json = cJSON_CreateObject();
    if (type_ == kPropertyTypeBoolean) {
        cJSON_AddStringToObject(json, "type", "boolean");
        if (has_default_value_) cJSON_AddBoolToObject(json, "default", value<bool>());
    } else if (type_ == kPropertyTypeInteger) {
        cJSON_AddStringToObject(json, "type", "integer");
        if (has_default_value_) cJSON_AddNumberToObject(json, "default", value<int>());
        if (min_value_.has_value()) cJSON_AddNumberToObject(json, "minimum", min_value_.value());
        if (max_value_.has_value()) cJSON_AddNumberToObject(json, "maximum", max_value_.value());
    } else if (type_ == kPropertyTypeString) {
        cJSON_AddStringToObject(json, "type", "string");
        if (has_default_value_) cJSON_AddStringToObject(json, "default", value<std::string>().c_str());
    }
    char* json_str = cJSON_PrintUnformatted(json);
    std::string result(json_str);
    cJSON_free(json_str);
    cJSON_Delete(json);
    return result;
}

std::string PropertyList::to_json() const {
    cJSON* json = cJSON_CreateObject();
    for (const auto& property : properties_) {
        cJSON* prop_json = cJSON_Parse(property.to_json().c_str());
        cJSON_AddItemToObject(json, property.name().c_str(), prop_json);
    }
    char* json_str = cJSON_PrintUnformatted(json);
    std::string result(json_str);
    cJSON_free(json_str);
    cJSON_Delete(json);
    return result;
}

std::string ImageContent::to_json() const {
    cJSON* json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "type", "image");
    cJSON_AddStringToObject(json, "mimeType", mime_type_.c_str());
    cJSON_AddStringToObject(json, "data", encoded_data_.c_str());
    char* json_str = cJSON_PrintUnformatted(json);
    std::string result(json_str);
    cJSON_free(json_str);
    cJSON_Delete(json);
    return result;
}

std::string ImageContent::Base64Encode(const std::string& data) {
    return Base64EncodeImpl(data);
}

std::string McpTool::to_json() const {
    std::vector<std::string> required = properties_.GetRequired();
    cJSON* json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "name", name_.c_str());
    cJSON_AddStringToObject(json, "description", description_.c_str());

    cJSON* input_schema = cJSON_CreateObject();
    cJSON_AddStringToObject(input_schema, "type", "object");
    cJSON* properties = cJSON_Parse(properties_.to_json().c_str());
    cJSON_AddItemToObject(input_schema, "properties", properties);
    if (!required.empty()) {
        cJSON* required_array = cJSON_CreateArray();
        for (const auto& property : required) {
            cJSON_AddItemToArray(required_array, cJSON_CreateString(property.c_str()));
        }
        cJSON_AddItemToObject(input_schema, "required", required_array);
    }
    cJSON_AddItemToObject(json, "inputSchema", input_schema);

    if (user_only_) {
        cJSON* annotations = cJSON_CreateObject();
        cJSON* audience = cJSON_CreateArray();
        cJSON_AddItemToArray(audience, cJSON_CreateString("user"));
        cJSON_AddItemToObject(annotations, "audience", audience);
        cJSON_AddItemToObject(json, "annotations", annotations);
    }

    char* json_str = cJSON_PrintUnformatted(json);
    std::string result(json_str);
    cJSON_free(json_str);
    cJSON_Delete(json);
    return result;
}

std::string McpTool::Call(const PropertyList& properties) {
    ReturnValue return_value = callback_(properties);

    cJSON* result = cJSON_CreateObject();
    cJSON* content = cJSON_CreateArray();

    if (std::holds_alternative<ImageContent*>(return_value)) {
        auto* image_content = std::get<ImageContent*>(return_value);
        cJSON* image = cJSON_CreateObject();
        cJSON_AddStringToObject(image, "type", "image");
        cJSON_AddStringToObject(image, "image", image_content->to_json().c_str());
        cJSON_AddItemToArray(content, image);
        delete image_content;
    } else {
        cJSON* text = cJSON_CreateObject();
        cJSON_AddStringToObject(text, "type", "text");
        if (std::holds_alternative<std::string>(return_value)) {
            cJSON_AddStringToObject(text, "text", std::get<std::string>(return_value).c_str());
        } else if (std::holds_alternative<bool>(return_value)) {
            cJSON_AddStringToObject(text, "text", std::get<bool>(return_value) ? "true" : "false");
        } else if (std::holds_alternative<int>(return_value)) {
            cJSON_AddStringToObject(text, "text", std::to_string(std::get<int>(return_value)).c_str());
        } else if (std::holds_alternative<cJSON*>(return_value)) {
            cJSON* json = std::get<cJSON*>(return_value);
            char* json_str = cJSON_PrintUnformatted(json);
            cJSON_AddStringToObject(text, "text", json_str);
            cJSON_free(json_str);
            cJSON_Delete(json);
        }
        cJSON_AddItemToArray(content, text);
    }
    cJSON_AddItemToObject(result, "content", content);
    cJSON_AddBoolToObject(result, "isError", false);

    char* json_str = cJSON_PrintUnformatted(result);
    std::string result_str(json_str);
    cJSON_free(json_str);
    cJSON_Delete(result);
    return result_str;
}

}  // namespace mcp
}  // namespace framework
