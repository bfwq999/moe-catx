#ifndef FRAMEWORK_STORAGE_NVS_NVS_BACKEND_H_
#define FRAMEWORK_STORAGE_NVS_NVS_BACKEND_H_

#include <cstddef>
#include <cstdint>
#include <esp_err.h>
#include "nvs.h"
#include "nvs_flash.h"

namespace framework {
namespace storage {

// 类型特征：把 C++ 整型映射到 NVS 类型化 set/get（REQ-39①，与底层 nvs.h 1:1 对齐）。
// 仅特化、不提供通用定义——非专化类型调用 SetInt<T>/GetInt<T> 会在链接期报错，杜绝误用。
template <typename T>
struct NvsTyped;

template <> struct NvsTyped<int8_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, int8_t v) { return nvs_set_i8(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, int8_t* v) { return nvs_get_i8(h, k, v); }
};
template <> struct NvsTyped<uint8_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, uint8_t v) { return nvs_set_u8(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, uint8_t* v) { return nvs_get_u8(h, k, v); }
};
template <> struct NvsTyped<int16_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, int16_t v) { return nvs_set_i16(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, int16_t* v) { return nvs_get_i16(h, k, v); }
};
template <> struct NvsTyped<uint16_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, uint16_t v) { return nvs_set_u16(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, uint16_t* v) { return nvs_get_u16(h, k, v); }
};
template <> struct NvsTyped<int32_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, int32_t v) { return nvs_set_i32(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, int32_t* v) { return nvs_get_i32(h, k, v); }
};
template <> struct NvsTyped<uint32_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, uint32_t v) { return nvs_set_u32(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, uint32_t* v) { return nvs_get_u32(h, k, v); }
};
template <> struct NvsTyped<int64_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, int64_t v) { return nvs_set_i64(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, int64_t* v) { return nvs_get_i64(h, k, v); }
};
template <> struct NvsTyped<uint64_t> {
    static esp_err_t Set(nvs_handle_t h, const char* k, uint64_t v) { return nvs_set_u64(h, k, v); }
    static esp_err_t Get(nvs_handle_t h, const char* k, uint64_t* v) { return nvs_get_u64(h, k, v); }
};

// NVS 后端（REQ-38① / REQ-39）：键值语义。
// ① 类型化整型：模板 SetInt<T>/GetInt<T>（i8..u64），经 NvsTyped 转发到底层 nvs_set_xx / nvs_get_xx；
// ② 字符串：SetStr / GetStr（对应 nvs_set_str / nvs_get_str）；
// ③ 二进制 blob：SetBlob / GetBlob（对应 nvs_set_blob / nvs_get_blob）；
// ④ 删除：Erase(key)（nvs_erase_key）/ EraseAll()（nvs_erase_all）；
// 所有 setter / erase 内部自动 nvs_commit，调用方无需显式 commit。
// 不支持流式 / 追加 / 随机偏移（与 NVS 本体能力一致）。
class NvsBackend {
public:
    NvsBackend() = default;
    ~NvsBackend();

    NvsBackend(const NvsBackend&) = delete;
    NvsBackend& operator=(const NvsBackend&) = delete;

    // 在固定 namespace "nvs" 上打开（NVS_READWRITE）。由 Storage::Init() 直接调用，
    // 无需外部 open；打开失败（无 nvs 盘）由调用方中断启动。
    esp_err_t Init();

    // 类型化整型 set/get（SetInt<T>/GetInt<T>，i8..u64），经 NvsTyped 特征转发（REQ-39①）。
    template <typename T>
    esp_err_t SetInt(const char* key, const T& value) {
        if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
        esp_err_t e = NvsTyped<T>::Set(handle_, key, value);
        if (e == ESP_OK) e = nvs_commit(handle_);
        return e;
    }
    template <typename T>
    esp_err_t GetInt(const char* key, T* out) {
        if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
        return NvsTyped<T>::Get(handle_, key, out);
    }

    // 字符串（对应 nvs_set_str / nvs_get_str）。
    esp_err_t SetStr(const char* key, const char* value);
    esp_err_t GetStr(const char* key, char* out, size_t* len);

    // 二进制 blob（对应 nvs_set_blob / nvs_get_blob）。
    esp_err_t SetBlob(const char* key, const void* data, size_t len);
    esp_err_t GetBlob(const char* key, void* out, size_t* len);

    // 删除单个 key（对应 nvs_erase_key）。
    esp_err_t Erase(const char* key);
    // 删除 namespace 内全部 key（对应 nvs_erase_all）。
    esp_err_t EraseAll();

    // 关闭 handle（不释放实例）。
    void Close();

private:
    nvs_handle_t handle_{};
};

}  // namespace storage
}  // namespace framework

#endif  // FRAMEWORK_STORAGE_NVS_NVS_BACKEND_H_
