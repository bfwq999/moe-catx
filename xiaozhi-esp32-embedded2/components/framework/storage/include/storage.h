#ifndef FRAMEWORK_STORAGE_STORAGE_H_
#define FRAMEWORK_STORAGE_STORAGE_H_

#include <esp_err.h>

#include "nvs_backend.h"    // framework::storage::NvsBackend
#include "file_backend.h"   // framework::storage::FileBackend

namespace framework {
namespace storage {

// 统一存储门面（REQ-38）：暴露两种语义明确不同的后端 ——
//   nvs  ：键值存储，整值 blob（Get/Set/Erase），不支持流式/追加/随机偏移；
//   file ：基于 littlefs（joltwallet/littlefs）的真实文件读写（Open/Read/Write/Seek/Close/...），
//          挂载于 /assets，标准 stdio 访问；挂载失败降级不阻断启动。
// 两者经本门面取用，调用方不感知底层分区/挂载细节。
//
// 初始化：Init() 幂等，负责初始化 nvs_flash（硬依赖：无 nvs 盘直接 abort 中断启动）
// 与挂载 littlefs 分区（/assets，仅一次）；须在使用 nvs()/file() 之前调用。
// 本类为纯静态门面，不可实例化。
class Storage {
public:
    Storage() = delete;

    // 幂等初始化：首次调用初始化 nvs_flash + 打开固定 namespace "nvs" + 挂载 littlefs
    // （base /assets）；重复调用直接返回 ESP_OK。NVS 为硬依赖，失败直接 abort；
    // littlefs 挂载失败仅记日志、不阻断（降级）。
    static esp_err_t Init();

    // 恢复出厂（20261202_device-info-align，device-reset）：格式化 littlefs 分区并重新挂载。
    // 只清用户数据分区 "assets"，不触碰 OTA / 系统分区；失败返回错误码，由调用方回报 failed。
    static esp_err_t Format();

    // 取后端实例（进程内唯一）。须在 Init() 之后使用。
    static NvsBackend& nvs();
    static FileBackend& file();

private:
    static bool inited_;
    static NvsBackend nvs_instance_;
    static FileBackend file_instance_;
};

}  // namespace storage
}  // namespace framework

#endif  // FRAMEWORK_STORAGE_STORAGE_H_
