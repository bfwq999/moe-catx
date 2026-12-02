# 共享唤醒词检测组件（板级无关，依赖 esp-sr）。
#
# 仅承载 WakeNet 检测算法（EspWakeWord）：加载 assets 分区模型 + 喂单声道 16k PCM + 命中回调。
# 框架组件 framework 保持板级无关、不依赖 esp-sr；esp-sr 由本组件承担（REQ-6）。
idf_component_register(
    SRCS "src/wake_net.cc"
    INCLUDE_DIRS "include"
    REQUIRES esp-sr
)
