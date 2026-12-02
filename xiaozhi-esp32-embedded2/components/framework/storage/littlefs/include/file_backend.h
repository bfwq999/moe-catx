#ifndef FRAMEWORK_STORAGE_LITTLEFS_FILE_BACKEND_H_
#define FRAMEWORK_STORAGE_LITTLEFS_FILE_BACKEND_H_

#include <cstddef>
#include <cstdio>
#include <esp_err.h>

#include "storage_file_lock.h"  // framework_storage_file_lock/unlock（C 接口）

namespace framework {
namespace storage {

// 文件句柄（RAII，2026-10-25 新增）：持有**独立** FILE*，与 FileBackend 单例解耦。
//
// 修复的缺陷：FileBackend 原为进程单例且仅一个 fp_ 成员 —— 两个逻辑流交错
// Open/Read/Close 同一门面时，后一个 Open 直接覆盖 fp_（前一个句柄丢失、读到
// 别人的数据；若后一个 Open 失败，fp_ 被清空），一个流的 Close 还会提前 fclose
// 另一个流的 FILE*（use-after-free）。SleepDial::ReadAsset 与其他 file 门面
// 使用者并发即触发。现每次 Open 返回独立句柄，从结构上消除该竞态。
//
// 线程安全：各方法内部自持 littlefs 全局文件互斥（storage_file_lock.h），与裸
// stdio 路径（theme_loader / theme_updater）串行；句柄本身独立，
// 不同句柄的操作不会互相覆盖。
class FileHandle {
public:
    FileHandle() = default;
    explicit FileHandle(FILE* fp) : fp_(fp) {}
    ~FileHandle() { Close(); }

    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    FileHandle(FileHandle&& other) noexcept : fp_(other.fp_) { other.fp_ = nullptr; }
    FileHandle& operator=(FileHandle&& other) noexcept {
        if (this != &other) {
            Close();
            fp_ = other.fp_;
            other.fp_ = nullptr;
        }
        return *this;
    }

    // 句柄是否有效（Open 失败时返回空句柄）。
    bool valid() const { return fp_ != nullptr; }

    // 读取至多 len 字节；*read 写出实际读取字节数。
    esp_err_t Read(void* buf, size_t len, size_t* read);

    // 写入 len 字节。
    esp_err_t Write(const void* buf, size_t len);

    // 定位（whence 同 fseek：SEEK_SET / SEEK_CUR / SEEK_END）。
    esp_err_t Seek(long offset, int whence);

    // 关闭文件（幂等；析构自动调用）。
    esp_err_t Close();

private:
    FILE* fp_ = nullptr;
};

// RAII 守护：包住**不经 FileHandle 的裸 stdio 临界区**（fopen..fclose / remove /
// rename 整段），与 FileHandle 方法共用同一互斥。C++ 路径优先用本类而非手动
// 调 lock/unlock（异常/多 return 路径不会漏配）。
class ScopedFileLock {
public:
    ScopedFileLock() { framework_storage_file_lock(); }
    ~ScopedFileLock() { framework_storage_file_unlock(); }

    ScopedFileLock(const ScopedFileLock&) = delete;
    ScopedFileLock& operator=(const ScopedFileLock&) = delete;
};

// file 后端（REQ-38②）：基于 littlefs 的真实文件读写（路径相对 /assets 根，
// littlefs 已由 Storage::Init() 挂载进 VFS）。可读可写、流式。
//
// 本类无实例状态（句柄已移交 FileHandle），仅作门面；进程内经
// Storage::file() 取唯一实例（历史形态保留，调用点无需改动）。
class FileBackend {
public:
    FileBackend() = default;
    ~FileBackend();

    FileBackend(const FileBackend&) = delete;
    FileBackend& operator=(const FileBackend&) = delete;

    // 打开/创建文件（mode 同 fopen：如 "r"/"w"/"a"/"rb"...）。
    // 返回独立句柄；打开失败返回空句柄（valid() == false）。
    FileHandle Open(const char* path, const char* mode);

    // 删除路径（瞬时操作，内部自持互斥）。
    esp_err_t Remove(const char* path);

    // 判断路径是否存在，结果写入 *out（瞬时操作，内部自持互斥）。
    esp_err_t Exists(const char* path, bool* out);
};

}  // namespace storage
}  // namespace framework

#endif  // FRAMEWORK_STORAGE_LITTLEFS_FILE_BACKEND_H_
