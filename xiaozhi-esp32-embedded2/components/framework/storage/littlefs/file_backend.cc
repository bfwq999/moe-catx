#include "file_backend.h"

#include <cstdio>
#include <mutex>
#include <sys/stat.h>

namespace framework {
namespace storage {

namespace {

// littlefs 单实例（esp_littlefs 每挂载点一个 lfs_t）无内置线程安全：本进程内所有
// 文件访问（FileHandle 各方法 与 裸 stdio 路径 theme_loader / theme_updater）
// 必须经此互斥串行化。缺锁的后果见 storage_file_lock.h 头注释
//（2026-10-25「睡眠播放 → lfs_mlist_remove LoadProhibited 重启」复盘）。
std::mutex& file_mutex() {
    static std::mutex m;
    return m;
}

}  // namespace

// 注：C 接口 framework_storage_file_lock/unlock 的实现见本文件末尾（必须定义在
// 全局作用域且显式 extern "C"，详见该处注释）。

FileHandle FileBackend::Open(const char* path, const char* mode) {
    std::lock_guard<std::mutex> lock(file_mutex());
    return FileHandle(fopen(path, mode));
}

esp_err_t FileHandle::Read(void* buf, size_t len, size_t* read) {
    if (fp_ == nullptr) {
        return ESP_FAIL;
    }
    std::lock_guard<std::mutex> lock(file_mutex());
    *read = fread(buf, 1, len, fp_);
    if (*read == 0 && ferror(fp_)) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t FileHandle::Write(const void* buf, size_t len) {
    if (fp_ == nullptr) {
        return ESP_FAIL;
    }
    std::lock_guard<std::mutex> lock(file_mutex());
    const size_t w = fwrite(buf, 1, len, fp_);
    if (w != len) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t FileHandle::Seek(long offset, int whence) {
    if (fp_ == nullptr) {
        return ESP_FAIL;
    }
    std::lock_guard<std::mutex> lock(file_mutex());
    if (fseek(fp_, offset, whence) != 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t FileHandle::Close() {
    if (fp_ == nullptr) {
        return ESP_OK;
    }
    std::lock_guard<std::mutex> lock(file_mutex());
    fclose(fp_);
    fp_ = nullptr;
    return ESP_OK;
}

FileBackend::~FileBackend() {
    // 无实例状态（句柄已移交 FileHandle）：保留析构以满足既有单例形态。
}

esp_err_t FileBackend::Remove(const char* path) {
    std::lock_guard<std::mutex> lock(file_mutex());
    return (remove(path) == 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t FileBackend::Exists(const char* path, bool* out) {
    std::lock_guard<std::mutex> lock(file_mutex());
    struct stat st {};
    *out = (stat(path, &st) == 0);
    return ESP_OK;
}

}  // namespace storage
}  // namespace framework

// C 接口实现（storage_file_lock.h）：供 C 源文件（theme_loader.c 等）与不经
// FileHandle 的裸 stdio 路径使用；与 FileHandle 方法、ScopedFileLock 共用同一互斥。
//
// 必须定义在**全局作用域**并显式 extern "C"：头文件（storage_file_lock.h）以 extern "C"
// 声明的是全局无修饰符号；若把定义写在 framework::storage 命名空间内，它会成为带命名空间
// 修饰的**另一实体**（C++ 链接），而 C 源文件 theme_loader.c 按无修饰名查找 ⇒ 链接期
// undefined reference to `framework_storage_file_lock'（2026-10-25 构建阻断）。
extern "C" void framework_storage_file_lock(void) {
    framework::storage::file_mutex().lock();
}

extern "C" void framework_storage_file_unlock(void) {
    framework::storage::file_mutex().unlock();
}
