// host 编译用最小 sdkconfig.h（test/storage）。
// esp_err.h → esp_compiler.h 会 include "sdkconfig.h"；host 纯逻辑 UT 不依赖任何
// Kconfig 项（未定义宏在预处理期按 0 计），给空桩即可。
#pragma once
