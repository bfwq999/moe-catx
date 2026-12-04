from enum import Enum


class TextMessageType(Enum):
    """消息类型枚举"""
    HELLO = "hello"
    ABORT = "abort"
    LISTEN = "listen"
    IOT = "iot"
    MCP = "mcp"
    SERVER = "server"
    PING = "ping"
    # moecat-home（20261102_moecat-home）：设备事实上报两类报文（server 份 §1.1/§1.2）
    DEVICE_STATE = "device_state"
    DEVICE_EVENT = "device_event"
    # digital-human（20261106_dh-expr-pack-ui）：主题包下载进度上报（AC-93，F-16）
    XIAOZHI_THEME_PROGRESS = "xiaozhi_theme_progress"
    # digital-human（20261116_standard-emotion-set T38-7 / server-api §1.12 / DEC-5）：
    # 设备当前主题上报（AC-107/108/110）。命名沿 xiaozhi_theme_progress 先例；
    # SPEC 未钉死字面名，本实现即契约起点（疑点记提交说明待审核定名确认）
    XIAOZHI_THEME_STATE = "xiaozhi_theme_state"
    # 设备维护上行帧（20261202_device-info-align 第二轮；ota / device-reset 两组件帧契约）
    OTA_TRIGGER_RESULT = "ota_trigger_result"
    OTA_PROGRESS = "ota_progress"
    OTA_RESULT = "ota_result"
    FACTORY_RESET_RESULT = "factory_reset_result"
