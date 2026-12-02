// 内置默认主题（CLKP 容器字节数组，编译进固件 rodata）声明。
//
// 口径见 specs/specs/clock-theme/specify/data-model.md §4.1：
//   · 内置默认主题**始终可用**、不依赖资源分区，与外部容器走同一套解析路径；
//   · 只作引导兜底——首次启动尚无任何服务端主题时保证有画面（AC-18），外部主题
//     缺失 / 损坏 / 版本不符 / 布局缺失时也回落到它（AC-4）；
//   · 服务端每次拉取成功即覆盖外部路径并替换呈现，内置主题不得反客为主。
//
// 字节数组本体在 clock_default_theme.cc（自动生成，生产者见
// xiaozhi-esp32-scripts/make_clock_assets/make_default_theme.py）。

#ifndef APP_CLOCK_CLOCK_DEFAULT_THEME_H_
#define APP_CLOCK_CLOCK_DEFAULT_THEME_H_

#include <stddef.h>
#include <stdint.h>

namespace app {
namespace clock {

extern const uint8_t kDefaultThemeBytes[];
extern const size_t kDefaultThemeSize;

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_DEFAULT_THEME_H_
