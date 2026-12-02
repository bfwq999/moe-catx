// host 单测桩（test/auth）：framework auth 子层经 78__esp-ml307 的 http.h 传递包含
// esp_err.h → esp_compiler.h → sdkconfig.h；host 侧无真实 sdkconfig，空桩即可
// （esp_compiler.h 仅取其中开关宏）。真实构建仍走 IDF 生成件，本文件不参与固件编译。
