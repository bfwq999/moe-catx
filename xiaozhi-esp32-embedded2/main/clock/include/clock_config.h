// 时钟表盘配置（20261126_clock-device-config）：设备端为配置唯一真源。
//
// 承载两类设备端持久化配置（对齐移动端「时钟表盘」页诉求：
// 「按星期切换 / 24 小时制」等配置存设备端、由设备上报，进配置页时主动拉取）：
//   · clock_package_id：最近一次**成功应用**的主题包 id（MCP 下发成功终态时写入，
//     是移动端恢复选中态的设备侧真源；空串 = 从未绑定过包）；
//   · use_24h：表盘时间制式（true=24 小时制；false=12 小时制 + 上午/下午前缀）。
//
// 分层纪律与 clock_timezone.h 一致：纯逻辑（校验 / 键面常量）进本头文件
// （header-only，host 可测）；NVS 读写（IDF 依赖）在 clock_config.cc。
// 下发通道：MCP user_only 工具 self.clock.get_config / self.clock.set_config
// （clock_app.cc RegisterMcpTools 注册，服务端经 MCP 直调，不进 tools/list）。

#ifndef APP_CLOCK_CLOCK_CONFIG_H_
#define APP_CLOCK_CLOCK_CONFIG_H_

#include <stddef.h>

#include <string>

namespace app {
namespace clock {

// NVS 键面（data-model §12 同款单点真源；门面固定 namespace "nvs"）
constexpr const char* kNvsClockPackageKey = "clock_package_id";
constexpr const char* kNvsClockUse24hKey = "clock_use_24h";

// use_24h 出厂默认：24 小时制（无键 / NVS 损坏时回落）
constexpr bool kUse24hDefault = true;

// —— NVS 读写（IDF 依赖实现在 clock_config.cc，设备侧专用）——

// 读时间制式：无键 / 损坏回落 kUse24hDefault
bool ClockConfigLoadUse24hFromNvs();
// 写时间制式（int8 0/1；写失败告警不回滚内存值）
void ClockConfigSaveUse24hToNvs(bool use_24h);
// 读当前主题包 id：无键 / 损坏 / 非法回落空串（未绑定语义）
std::string ClockConfigLoadPackageIdFromNvs();
// 写当前主题包 id（写入门禁：非法值拒绝落盘并告警）
void ClockConfigSavePackageIdToNvs(const std::string& package_id);

// package_id 长度上限（与 t_devices.current_clock_package_id VARCHAR(64) 同口径）
constexpr size_t kClockPackageIdMaxLen = 64;

// 包 id 字符集校验（纯逻辑，host 可测）：仅字母 / 数字 / 连字符 / 下划线，
// 非空且不超过 kClockPackageIdMaxLen。校验是「写入 NVS 与拼入 JSON 上行」的
// 统一门禁——非法值（含注入字符）一律拒绝，不落盘、不上行。
inline bool ClockPackageIdValid(const char* package_id) {
    if (package_id == nullptr || package_id[0] == '\0') {
        return false;
    }
    size_t len = 0;
    for (const char* p = package_id; *p != '\0'; ++p) {
        const char c = *p;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
        if (++len > kClockPackageIdMaxLen) {
            return false;
        }
    }
    return true;
}

// 24h 制式参数校验（纯逻辑，host 可测）：set_config 工具入参口径，
// 仅接受 0（12h）/ 1（24h）两个值。
inline bool ClockUse24hValueValid(int value) {
    return value == 0 || value == 1;
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_CONFIG_H_
