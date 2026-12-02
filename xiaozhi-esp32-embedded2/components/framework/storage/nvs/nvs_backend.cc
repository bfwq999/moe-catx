#include "nvs_backend.h"

#include <cstdio>

namespace framework {
namespace storage {

NvsBackend::~NvsBackend() { Close(); }

esp_err_t NvsBackend::Init() {
    // 固定 namespace "nvs"（REQ 变更：不再暴露 open，init 时直接加载）。
    const esp_err_t err = nvs_open("nvs", NVS_READWRITE, &handle_);
    if (err != ESP_OK) {
        std::printf("nvs: open namespace 'nvs' failed: %s\n", esp_err_to_name(err));
    }
    return err;
}

esp_err_t NvsBackend::SetBlob(const char* key, const void* data, size_t len) {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    esp_err_t err = nvs_set_blob(handle_, key, data, len);
    if (err == ESP_OK) err = nvs_commit(handle_);
    return err;
}

esp_err_t NvsBackend::GetBlob(const char* key, void* out, size_t* len) {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    return nvs_get_blob(handle_, key, out, len);
}

esp_err_t NvsBackend::SetStr(const char* key, const char* value) {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    esp_err_t err = nvs_set_str(handle_, key, value);
    if (err == ESP_OK) err = nvs_commit(handle_);
    return err;
}

esp_err_t NvsBackend::GetStr(const char* key, char* out, size_t* len) {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    return nvs_get_str(handle_, key, out, len);
}

esp_err_t NvsBackend::Erase(const char* key) {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    esp_err_t err = nvs_erase_key(handle_, key);
    if (err == ESP_OK) err = nvs_commit(handle_);
    return err;
}

esp_err_t NvsBackend::EraseAll() {
    if (handle_ == 0) return ESP_ERR_NVS_NOT_FOUND;
    esp_err_t err = nvs_erase_all(handle_);
    if (err == ESP_OK) err = nvs_commit(handle_);
    return err;
}

void NvsBackend::Close() {
    if (handle_ != 0) {
        nvs_close(handle_);
        handle_ = 0;
    }
}

}  // namespace storage
}  // namespace framework
