set(FRAMEWORK_SRCS
    "app/app.cc"                # 应用入口基类：默认装配 + 可扩展（REQ-32）
    "event/event_bases.cc"      # 设备事件 base 唯一定义（REQ-14③）
    "event/event_names.cc"       # (base, id) → 真实事件名（调试日志，REQ-14① 可观测性）
    "event/esp_event_bus.cc"    # EspEventBus：IDF esp_event 封装
    "event/event_bus.cc"        # 全局唯一总线单例（EventBus::Instance()，REQ-30）
    "device/board.cc"           # CreateBoard() 弱兜底（声明与实现同处 device/）
    "device/audio_output.cc"     # 设备层：下行 PCM 投递到 codec 输出通路（抽离自 XiaozhiApp，便于 host 单测）
    "state/state_machine.cc"    # 主轴状态机（REQ-27：类化 + 默认迁移实现 + 状态变化广播）
    "state/provision.cc"        # 设备开通事实：是否已配网 / 是否绑定（REQ-40，NVS 读取）
    "state/wifi_state.cc"
    "state/charger_state.cc"
    "state/music_state.cc"
    "state/state_change.cc"     # 状态变化事件 base（REQ-25，机制并入 StateMachine）
    "ws/ws_service.cc"          # 框架级 WebSocket 传输层服务（websocket2，REQ-9）
    "auth/device_token.cc"      # 设备凭证单点：SetToken/GetToken/Clear（F-11，host 共用）
    "auth/nvs_token_backend.cc" # 设备凭证持久化后端：经统一存储门面写穿透 NVS（F-11，data-model §12）
    "auth/auth_http.cc"         # HTTP 鉴权装饰器：自动注入/显式让位/按请求关闭（F-11）
    "transport/websocket_transport.cc"  # 逻辑网络层：WS 传输适配器（屏蔽真实 WS，REQ-9 衍生）
    "transport/mqtt_transport.cc"       # 逻辑网络层：MQTT 传输适配器（屏蔽真实 MQTT，预留）
    "message/json_util.cc"              # 消息通道层：轻量 JSON 字段提取（JsonGetInt/JsonGetBool，AC-19③）
    "message/message_envelope.cc"       # 消息通道层：固定信封编解码纯逻辑（REQ-8/9/12）
    "message/message_channel.cc"        # 消息通道层：按 type 订阅分发 + 会话标识持有（REQ-8~11）
    "message/audio_route.cc"            # 消息通道层：下行语音帧路由解析纯逻辑（REQ-14/15）
    "mcp/mcp_tool.cc"                   # MCP 服务：工具模型（本 feature：固件侧 MCP Server）
    "mcp/mcp_server.cc"                 # MCP 服务：MCP Server 单例 + 对接 MessageChannel（本 feature）
    "task/task_decision.cc"             # 统一任务创建门面：放置域决策纯函数（host 单测 AC-76）
    "task/task_launcher.cc"             # 统一任务创建门面：Launch + 运行时注册表（F-9）
    "task/task_mon.cc"                  # 统一任务创建门面：常驻栈水位监控（F-9/AC-77）
    "mqtt/mqtt_service.cc"              # 真实网络层：MQTT 传输服务（预留，REQ-9 衍生）
    "provision/provision_service.cc"   # 框架级配网服务（wifi-provisioning REQ-11；REQ-47 上提）
    "storage/storage.cc"                # 统一存储门面（REQ-38）：Init() 幂等 + nvs()/file()
    "storage/nvs/nvs_backend.cc"        # nvs 后端（KV 整值）
    "storage/littlefs/file_backend.cc"  # file 后端（littlefs 真实文件读写）
    "display_font/display_font.cc"      # font-render：矢量 tiny_ttf 字体引擎（并入框架，REQ-7/8/9）
)

# include 各层（REQ-13 / REQ-16 / REQ-20 / REQ-21 / REQ-22 / REQ-32 / REQ-47）：
#   .             -> device/**（设备层；含 board_declare.h 板级公共 API）
#   event/include -> 事件层声明（**裸名**引用：event_bus.h / event_types.h / event_bases.h …）
#   state/include -> 状态层声明（**裸名**引用：main_state.h / device_context.h / state_machine.h …）
#   app/include   -> 入口层声明（**裸名**引用：app.h，应用入口基类）
#  storage/include / storage/nvs/include / storage/littlefs/include -> 统一存储层（REQ-38）
#  ws/include    -> WebSocket 传输层声明（**裸名**引用：ws_service.h / ws_config.h / ws_events.h）
#  provision/include -> 配网服务声明（**裸名**引用：provision_service.h，REQ-47）
set(FRAMEWORK_INCLUDE_DIRS
    "."
    "event/include"
    "state/include"
    "app/include"
    "storage/include"
    "storage/nvs/include"
    "storage/littlefs/include"
    "ws/include"
    "auth/include"          # 设备凭证与 HTTP 自动鉴权声明（device_token.h / auth_http.h / auth_network_interface.h，F-11）
    "transport/include"     # 逻辑网络层声明（Transport 抽象 + WS/MQTT 适配器）
    "message/include"       # 消息通道层声明（message_envelope.h / message_channel.h，REQ-8~12）
    "mcp/include"           # MCP 服务声明（mcp_server.h / mcp_tool.h，本 feature）
    "task/include"          # 统一任务创建门面声明（task_spec.h / task_launcher.h / task_mon.h，F-9）
    "mqtt/include"          # 真实网络层（MQTT 传输服务，预留）
    "provision/include"
    "display_font/include"   # font-render：字体光栅化引擎头（裸名 display_font.h，随框架传递给依赖方）
)

# 职责边界（REQ-13 / REQ-15 / REQ-22 / REQ-31 / REQ-32 / REQ-47）：本组件定义**设备、事件总线、
# 状态机机制与通用状态**，以及**应用入口基类**（`app/include/app.h`：装配编排 + 上下文 / 状态机 /
# 事件监听 / 板级四个扩展点，REQ-32）。
# 含：板级**输入语义事件**的设备域定义（`Board::EventId`：唤起 / 熄屏 / 关机 / 恢复出厂 + 故障，
# REQ-31 —— 由板级实现在其内部归一并经 protected `EmitInput()` 投递）。
# 含：框架级**服务**（REQ-47）—— 配网服务（`provision/`）：状态事件驱动的 entry / exit 动作 +
# 配置页；开热点仍只经 `NetworkDevice` 接口（板级无关、不触达无线栈），出口事件投框架级服务域
# （`kProvisionEventBase`），并由 `framework::App` 默认装配启用。
# 不含：应用业务状态（由主程序在 framework::MainState 的扩展区定义，框架不感知其语义）/
#       应用上下文字段（业务字段由主程序派生追加）/ 具体业务迁移表（由主程序以子类覆写
#       StateMachine::NextState 扩展）/ 应用**服务**语义事件（OTA / 绑定 / 云端会话 / 音乐 /
#       睡觉 … → main/ 的应用事件域 kAppEventBase）/ 板级实现（→ components/board_<board>/）。
#
# 板级无关（REQ-12）：本组件不含任何板级代码、板级目录与板型选项。
# 板级为独立组件（components/board_<board>/），由工程根 CMakeLists.txt 的单一变量 BOARD
# （可用 XIAOZHI_BOARD 覆盖）选中后经 FRAMEWORK_DECLARE_BOARD 提供唯一的
# CreateBoard() 强定义；未选中任何板型时，本组件的 device/board.cc 提供弱兜底（nullptr）。
#
# REQUIRES esp_event：事件层公开头 event/include/event_base.h 包含
# esp_event_base.h（esp_event_base_t 直接复用 IDF 类型），故 esp_event 是**接口依赖**
# ——声明在 REQUIRES（而非 PRIV_REQUIRES）后可传递给依赖框架的板级组件与应用组件。
# REQUIRES nvs_flash / littlefs（REQ-38）：统一存储层依赖 NVS 与 littlefs VFS 包装
# （joltwallet/littlefs，与 embedded 同款；组件依赖见本目录 idf_component.yml），
# 属框架接口依赖，随框架传递给依赖方。
# REQUIRES esp_netif：NetworkDevice::GetIp() 默认实现遍历 netif 取 IPv4 地址，
# 接口头 network.h 直接引用 esp_netif 类型，属框架接口依赖，随框架传递给依赖方。
# REQUIRES esp-ml307（websocket2）：框架级 WebSocket 传输层服务（ws/ws_service.cc）复用其
#   WebSocket / NetworkInterface / EspNetwork 传输栈；属框架接口依赖，随框架传递给依赖方（REQ-9）。
# REQUIRES esp_http_server（REQ-47）：框架级配网服务的配置页实现（provision/provision_service.cc）
#   依赖 esp_http_server，且其声明头 provision_service.h 直接引用 httpd_handle_t，属框架接口依赖，
#   随框架传递给依赖方（配网服务上提前该依赖挂在 main，本轮移到框架）。
idf_component_register(
    SRCS ${FRAMEWORK_SRCS}
    INCLUDE_DIRS ${FRAMEWORK_INCLUDE_DIRS}
    # font-render：矢量 tiny_ttf 须借 LVGL 8 字体引擎（lv_tiny_ttf_create_data/set_size），
    # 属框架接口依赖，随框架传递给依赖方（各板经 framework 获得 display_font.h 与 lvgl 头）。
    REQUIRES esp_event nvs_flash littlefs esp_netif esp-ml307 esp_http_server lvgl cjson
    PRIV_REQUIRES esp_app_format
)
