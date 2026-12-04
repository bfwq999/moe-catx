import asyncio
import time
from aiohttp import web
from config.logger import setup_logging
from core.api.auth_middleware import create_auth_middleware
from core.api.ota_handler import OTAHandler
from core.api.vision_handler import VisionHandler
from core.api.emoji_handler import EmojiHandler
from core.api.xiaozhi_handler import XiaozhiThemeHandler
from core.api.ai_settings_handler import AiSettingsHandler
from core.api.clock_handler import ClockHandler
from core.api.sleep_handler import SleepHandler
from core.api.sleep_app_handler import SleepAppHandler
from core.api.alarm_handler import AlarmHandler
from core.api.remind_handler import RemindHandler
from core.api.timezone_handler import TimezoneHandler
from core.api.voiceprint_handler import VoiceprintHandler
from core.user.user_handler import UserHandler
from core.user.device_handler import DeviceHandler
from core.user.device_maintenance_handler import DeviceMaintenanceHandler
from core.api.wake_model_handler import WakeModelHandler
from core.user.role_handler import RoleHandler
from core.api.app_ws_handler import make_app_ws_handler
from core.user import init_db

TAG = __name__


class SimpleHttpServer:
    def __init__(self, config: dict, websocket_server=None):
        self.config = config
        self.logger = setup_logging()
        self.ota_handler = OTAHandler(config)
        self.wake_model_handler = WakeModelHandler(config)
        self.vision_handler = VisionHandler(config)
        self.emoji_handler = EmojiHandler(config, websocket_server)
        self.xiaozhi_handler = XiaozhiThemeHandler(config, websocket_server)
        self.clock_handler = ClockHandler(config, websocket_server)
        self.sleep_handler = SleepHandler(config, websocket_server)
        self.sleep_app_handler = SleepAppHandler(config, websocket_server)
        self.alarm_handler = AlarmHandler(config, websocket_server)
        self.remind_handler = RemindHandler(config, websocket_server)
        self.timezone_handler = TimezoneHandler(config, websocket_server)
        self.voiceprint_handler = VoiceprintHandler(config)
        self.user_handler = UserHandler(config)
        self.websocket_server = websocket_server
        self.device_handler = DeviceHandler(config, websocket_server)
        self.device_maintenance_handler = DeviceMaintenanceHandler(config, websocket_server)
        # 小智角色接口（20261115_xiaozhi-role §1.10/§1.11）
        self.role_handler = RoleHandler(config, websocket_server)
        self.ai_settings_handler = AiSettingsHandler(config, websocket_server)
        # 初始化用户数据库（创建表；SQLite 默认，可经 config/database.url 切换 MySQL）
        init_db(config)

    def _get_websocket_url(self, local_ip: str, port: int) -> str:
        """获取websocket地址

        Args:
            local_ip: 本地IP地址
            port: 端口号

        Returns:
            str: websocket地址
        """
        server_config = self.config["server"]
        websocket_config = server_config.get("websocket")

        if websocket_config and "你" not in websocket_config:
            return websocket_config
        else:
            return f"ws://{local_ip}:{port}/xiaozhi/v1/"

    async def start(self):
        try:
            server_config = self.config["server"]
            read_config_from_api = self.config.get("read_config_from_api", False)
            host = server_config.get("ip", "0.0.0.0")
            port = int(server_config.get("http_port", 8003))

            if port:
                
                # 统一鉴权中间件（moecat-auth DEC-5）：白名单端点放行，其余校验 JWT
                app = web.Application(middlewares=[create_auth_middleware(self.config)])

                if not read_config_from_api:
                    # 如果没有开启智控台，只是单模块运行，就需要再添加简单OTA接口，用于下发websocket接口
                    app.add_routes(
                        [
                            web.get("/xiaozhi/ota/", self.ota_handler.handle_get),
                            web.post("/xiaozhi/ota/", self.ota_handler.handle_post),
                            web.options(
                                "/xiaozhi/ota/", self.ota_handler.handle_options
                            ),
                            # 下载接口，仅提供 data/bin/*.bin 下载
                            web.get(
                                "/xiaozhi/ota/download/{filename}",
                                self.ota_handler.handle_download,
                            ),
                            web.options(
                                "/xiaozhi/ota/download/{filename}",
                                self.ota_handler.handle_options,
                            ),
                        ]
                    )
                # 添加路由
                app.add_routes(
                    [
                        web.get("/mcp/vision/explain", self.vision_handler.handle_get),
                        web.post(
                            "/mcp/vision/explain", self.vision_handler.handle_post
                        ),
                        web.options(
                            "/mcp/vision/explain", self.vision_handler.handle_options
                        ),
                        # 表情包下发接口: /xiaozhi/emoji/{emoji_id}
                        web.get(
                            "/xiaozhi/emoji/update/{emoji_id}",
                            self.emoji_handler.handle_update,
                        ),
                        web.options(
                            "/xiaozhi/emoji/update/{emoji_id}",
                            self.emoji_handler.handle_options,
                        ),
                        # 表情包下载接口: /xiaozhi/emoji/download/{emoji_id}
                        #   返回 manifest.json（无 filename 段）
                        web.get(
                            "/xiaozhi/emoji/download/{emoji_id}",
                            self.emoji_handler.handle_download,
                        ),
                        web.options(
                            "/xiaozhi/emoji/download/{emoji_id}",
                            self.emoji_handler.handle_options,
                        ),
                        # 表情包文件接口: /xiaozhi/emoji/download/{emoji_id}/{filename}
                        #   返回包内具体文件（manifest.json / font.bin / ...）
                        web.get(
                            "/xiaozhi/emoji/download/{emoji_id}/{filename}",
                            self.emoji_handler.handle_download,
                        ),
                        web.options(
                            "/xiaozhi/emoji/download/{emoji_id}/{filename}",
                            self.emoji_handler.handle_options,
                        ),
                        # 表情包预览接口：解析 bin 返回可渲染帧
                        web.get(
                            "/xiaozhi/emoji/preview/{emoji_id}",
                            self.emoji_handler.handle_preview,
                        ),
                        # 数字人主题包下载接口（V16，REQ-16.3）：设备 GET 拉取 .bin/.dhpack
                        web.get(
                            "/xiaozhi/xiaozhi/download/{filename}",
                            self.xiaozhi_handler.handle_download,
                        ),
                        web.get(
                            "/xiaozhi/xiaozhi/list",
                            self.xiaozhi_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/xiaozhi/list",
                            self.xiaozhi_handler.handle_options,
                        ),
                        # 数字人主题清单封面资源：/xiaozhi/xiaozhi/asset/{theme_id}/{rel_path}
                        web.get(
                            "/xiaozhi/xiaozhi/asset/{theme_id}/{rel_path:.*}",
                            self.xiaozhi_handler.handle_asset,
                        ),
                        web.options(
                            "/xiaozhi/xiaozhi/asset/{theme_id}/{rel_path:.*}",
                            self.xiaozhi_handler.handle_options,
                        ),
                        # 数字人主题切换（用户端）：/xiaozhi/xiaozhi/update/{theme_id}
                        web.get(
                            "/xiaozhi/xiaozhi/update/{theme_id}",
                            self.xiaozhi_handler.handle_update,
                        ),
                        # 数字人试看单表情（用户端，AC-88）：/xiaozhi/xiaozhi/preview/{theme_id}/{expr_id}
                        web.get(
                            "/xiaozhi/xiaozhi/preview/{theme_id}/{expr_id}",
                            self.xiaozhi_handler.handle_preview,
                        ),
                        web.options(
                            "/xiaozhi/xiaozhi/update/{theme_id}",
                            self.xiaozhi_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/emoji/preview/{emoji_id}",
                            self.emoji_handler.handle_options,
                        ),
                        # 表情包资源文件接口：直接读取 manifest 登记的图片等静态资源
                        web.get(
                            "/xiaozhi/emoji/asset/{emoji_id}/{rel_path:.*}",
                            self.emoji_handler.handle_asset,
                        ),
                        web.options(
                            "/xiaozhi/emoji/asset/{emoji_id}/{rel_path:.*}",
                            self.emoji_handler.handle_options,
                        ),
                        # 表情包清单接口: /xiaozhi/emoji/list
                        web.get(
                            "/xiaozhi/emoji/list",
                            self.emoji_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/emoji/list",
                            self.emoji_handler.handle_options,
                        ),
                        # 时钟主题下发接口: /xiaozhi/clock/{clock_id}
                        web.get(
                            "/xiaozhi/clock/update/{clock_id}",
                            self.clock_handler.handle_update,
                        ),
                        web.options(
                            "/xiaozhi/clock/update/{clock_id}",
                            self.clock_handler.handle_options,
                        ),
                        # 今日时钟主题查询接口: /xiaozhi/clock/today
                        #   设备每日零点询问"今天该用哪个主题"，判定权在服务端
                        web.get(
                            "/xiaozhi/clock/today",
                            self.clock_handler.handle_today,
                        ),
                        web.options(
                            "/xiaozhi/clock/today",
                            self.clock_handler.handle_options,
                        ),
                        # 时钟主题下载接口: /xiaozhi/clock/download/{clock_id}
                        #   返回 manifest.json（无 filename 段）
                        web.get(
                            "/xiaozhi/clock/download/{clock_id}",
                            self.clock_handler.handle_download,
                        ),
                        web.options(
                            "/xiaozhi/clock/download/{clock_id}",
                            self.clock_handler.handle_options,
                        ),
                        # 时钟主题文件接口: /xiaozhi/clock/download/{clock_id}/{filename}
                        #   返回包内具体文件（manifest.json / monday.bin / ...）
                        web.get(
                            "/xiaozhi/clock/download/{clock_id}/{filename}",
                            self.clock_handler.handle_download,
                        ),
                        web.options(
                            "/xiaozhi/clock/download/{clock_id}/{filename}",
                            self.clock_handler.handle_options,
                        ),
                        # 时钟主题资源文件接口：直接读取 manifest 登记的图片等静态资源
                        web.get(
                            "/xiaozhi/clock/asset/{clock_id}/{rel_path:.*}",
                            self.clock_handler.handle_asset,
                        ),
                        web.options(
                            "/xiaozhi/clock/asset/{clock_id}/{rel_path:.*}",
                            self.clock_handler.handle_options,
                        ),
                        # 时钟主题清单接口: /xiaozhi/clock/list
                        web.get(
                            "/xiaozhi/clock/list",
                            self.clock_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/clock/list",
                            self.clock_handler.handle_options,
                        ),
                        # 时钟主题异步下发进度查询接口: /xiaozhi/clock/progress?task_id=xxx
                        web.get(
                            "/xiaozhi/clock/progress",
                            self.clock_handler.handle_progress,
                        ),
                        web.options(
                            "/xiaozhi/clock/progress",
                            self.clock_handler.handle_options,
                        ),
                        # 表盘配置直调端点（20261126_clock-device-config）：设备端为
                        # 配置唯一真源——GET 读（降级镜像）/ POST 写（use_24h），
                        # 服务端仅经 MCP 直调透传，不落库不缓存。
                        web.get(
                            "/xiaozhi/clock/device-config",
                            self.clock_handler.handle_device_config_get,
                        ),
                        web.options(
                            "/xiaozhi/clock/device-config",
                            self.clock_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/clock/device-config",
                            self.clock_handler.handle_device_config_set,
                        ),
                        # 移动端睡眠语义端点（20261108_sleep-real-e2e）：五个 POST，统一响应体
                        web.post(
                            "/xiaozhi/app/sleep/timer",
                            self.sleep_app_handler.handle_app_timer,
                        ),
                        web.options(
                            "/xiaozhi/app/sleep/timer",
                            self.sleep_app_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/sleep/noise",
                            self.sleep_app_handler.handle_app_noise,
                        ),
                        web.options(
                            "/xiaozhi/app/sleep/noise",
                            self.sleep_app_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/sleep/theme",
                            self.sleep_app_handler.handle_app_theme,
                        ),
                        web.options(
                            "/xiaozhi/app/sleep/theme",
                            self.sleep_app_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/sleep/play",
                            self.sleep_app_handler.handle_app_play,
                        ),
                        web.options(
                            "/xiaozhi/app/sleep/play",
                            self.sleep_app_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/sleep/stop",
                            self.sleep_app_handler.handle_app_stop,
                        ),
                        web.options(
                            "/xiaozhi/app/sleep/stop",
                            self.sleep_app_handler.handle_options,
                        ),
                        # 睡眠场景接口（specs/sleep）: 清单/资源/播放/停止/状态
                        web.get(
                            "/xiaozhi/sleep/list",
                            self.sleep_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/sleep/list",
                            self.sleep_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/sleep/download/{scene_id}",
                            self.sleep_handler.handle_download,
                        ),
                        web.get(
                            "/xiaozhi/sleep/download/{scene_id}/{filename}",
                            self.sleep_handler.handle_download,
                        ),
                        web.options(
                            "/xiaozhi/sleep/download/{scene_id}",
                            self.sleep_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/sleep/download/{scene_id}/{filename}",
                            self.sleep_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/sleep/asset/{scene_id}/{rel_path:.*}",
                            self.sleep_handler.handle_asset,
                        ),
                        web.options(
                            "/xiaozhi/sleep/asset/{scene_id}/{rel_path:.*}",
                            self.sleep_handler.handle_options,
                        ),
                        # 睡眠主题包下发接口: /xiaozhi/sleep/theme/update/{scene_id}
                        web.get(
                            "/xiaozhi/sleep/theme/update/{scene_id}",
                            self.sleep_handler.handle_theme_update,
                        ),
                        web.options(
                            "/xiaozhi/sleep/theme/update/{scene_id}",
                            self.sleep_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/sleep/play/{scene_id}",
                            self.sleep_handler.handle_play,
                        ),
                        web.options(
                            "/xiaozhi/sleep/play/{scene_id}",
                            self.sleep_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/sleep/stop",
                            self.sleep_handler.handle_stop,
                        ),
                        web.options(
                            "/xiaozhi/sleep/stop",
                            self.sleep_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/sleep/status",
                            self.sleep_handler.handle_status,
                        ),
                        web.options(
                            "/xiaozhi/sleep/status",
                            self.sleep_handler.handle_options,
                        ),
                        # 声纹运行时管理接口（本地模式：注册/删除/列出，按客户端隔离）
                        web.post(
                            "/xiaozhi/voiceprint/enroll",
                            self.voiceprint_handler.handle_enroll,
                        ),
                        web.options(
                            "/xiaozhi/voiceprint/enroll",
                            self.voiceprint_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/voiceprint/delete",
                            self.voiceprint_handler.handle_delete,
                        ),
                        web.delete(
                            "/xiaozhi/voiceprint/{speaker_id}",
                            self.voiceprint_handler.handle_delete,
                        ),
                        web.options(
                            "/xiaozhi/voiceprint/delete",
                            self.voiceprint_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/voiceprint/{speaker_id}",
                            self.voiceprint_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/voiceprint/list",
                            self.voiceprint_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/voiceprint/list",
                            self.voiceprint_handler.handle_options,
                        ),
                        # 用户注册 / 登录接口
                        web.post(
                            "/xiaozhi/user/register",
                            self.user_handler.handle_register,
                        ),
                        web.options(
                            "/xiaozhi/user/register",
                            self.user_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/user/login",
                            self.user_handler.handle_login,
                        ),
                        web.options(
                            "/xiaozhi/user/login",
                            self.user_handler.handle_options,
                        ),
                        # 发送短信验证码（接口预留，本期零短信通道）
                        web.post(
                            "/xiaozhi/user/sms",
                            self.user_handler.handle_send_code,
                        ),
                        web.options(
                            "/xiaozhi/user/sms",
                            self.user_handler.handle_options,
                        ),
                        # app 推送通道 WebSocket（moecat-app server 份 §3.1 / §3.4）
                        web.get(
                            "/xiaozhi/app/ws",
                            make_app_ws_handler(self.config),
                        ),
                        # 设备绑定 / 列表 / 解绑接口
                        web.post(
                            "/xiaozhi/device/bind",
                            self.device_handler.handle_bind,
                        ),
                        web.options(
                            "/xiaozhi/device/bind",
                            self.device_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/device/list",
                        self.device_handler.handle_list,
                        ),
                        # 设备维护（20261202_device-info-align S-4.1~S-4.3）
                        web.get(
                            "/xiaozhi/device/firmware",
                        self.device_maintenance_handler.handle_firmware,
                        ),
                        web.options(
                            "/xiaozhi/device/firmware",
                        self.device_maintenance_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/device/upgrade",
                        self.device_maintenance_handler.handle_upgrade,
                        ),
                        web.options(
                            "/xiaozhi/device/upgrade",
                        self.device_maintenance_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/device/factory-reset",
                        self.device_maintenance_handler.handle_factory_reset,
                        ),
                        web.options(
                            "/xiaozhi/device/factory-reset",
                        self.device_maintenance_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/device/list",
                            self.device_handler.handle_options,
                        ),
                        # 修改设备信息（设备名 / 机器人称呼，20261117 设备编辑需求）
                        web.post(
                            "/xiaozhi/device/update",
                            self.device_handler.handle_update,
                        ),
                        web.options(
                            "/xiaozhi/device/update",
                            self.device_handler.handle_options,
                        ),
                        # 唤醒词清单与模型文件分发（20261118_wakenet-switch §1.14）
                        web.get(
                            "/xiaozhi/wake-words",
                            self.wake_model_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/wake-words",
                            self.wake_model_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/wake-model/{model_name}/manifest.json",
                            self.wake_model_handler.handle_manifest,
                        ),
                        web.get(
                            "/xiaozhi/wake-model/{model_name}/{filename}",
                            self.wake_model_handler.handle_file,
                        ),
                        web.delete(
                            "/xiaozhi/device/unbind/{device_id}",
                            self.device_handler.handle_unbind,
                        ),
                        web.options(
                            "/xiaozhi/device/unbind/{device_id}",
                            self.device_handler.handle_options,
                        ),
                        # 设置默认设备（切换当前设备）。契约路径为 /xiaozhi/device/set-default
                        # （20261107_device_manage F-CHA-02 冻结契约 / moecat-device 调用方）；
                        # /xiaozhi/device/default 为旧版 App（src/services/api.ts）遗留别名，双路同 handler
                        web.post(
                            "/xiaozhi/device/set-default",
                            self.device_handler.handle_set_default,
                        ),
                        web.options(
                            "/xiaozhi/device/set-default",
                            self.device_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/device/default",
                            self.device_handler.handle_set_default,
                        ),
                        web.options(
                            "/xiaozhi/device/default",
                            self.device_handler.handle_options,
                        ),
                        # 更新设备角色信息（角色名 / 角色描述）
                        web.post(
                            "/xiaozhi/device/role",
                            self.device_handler.handle_update_role,
                        ),
                        # 小智角色清单 / 设备绑定角色（20261115_xiaozhi-role §1.10/§1.11，
                        # 统一响应体 + JWT；契约真源 specs/specs/xiaozhi-service/specify/）
                        web.get(
                            "/xiaozhi/app/roles",
                            self.role_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/app/roles",
                            self.role_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/roles/bind",
                            self.role_handler.handle_bind,
                        ),
                        web.options(
                            "/xiaozhi/app/roles/bind",
                            self.role_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/device/role",
                            self.device_handler.handle_options,
                        ),
                        # 闹钟管理接口：创建 / 修改 / 删除 / 列表（并同步到默认设备）
                        web.post(
                            "/xiaozhi/alarm/add",
                            self.alarm_handler.handle_add,
                        ),
                        web.options(
                            "/xiaozhi/alarm/add",
                            self.alarm_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/alarm/update",
                            self.alarm_handler.handle_update,
                        ),
                        web.options(
                            "/xiaozhi/alarm/update",
                            self.alarm_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/alarm/delete",
                            self.alarm_handler.handle_delete,
                        ),
                        web.options(
                            "/xiaozhi/alarm/delete",
                            self.alarm_handler.handle_options,
                        ),
                        web.get(
                            "/xiaozhi/alarm/list",
                            self.alarm_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/alarm/list",
                            self.alarm_handler.handle_options,
                        ),
                        # 设备时区设置（20261114_device-timezone §1.5）：保存落库 + 在线下发
                        web.post(
                            "/xiaozhi/timezone",
                            self.timezone_handler.handle_save,
                        ),
                        web.options(
                            "/xiaozhi/timezone",
                            self.timezone_handler.handle_options,
                        ),
                        # 提醒设置语义端点（moecat-remind API-1~API-6）：统一响应体
                        # {ok,code,message,data}，读写单表 t_reminders（kind 路由）
                        web.get(
                            "/xiaozhi/app/remind/list",
                            self.remind_handler.handle_list,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/list",
                            self.remind_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/remind/alarm/save",
                            self.remind_handler.handle_alarm_save,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/alarm/save",
                            self.remind_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/remind/alarm/delete",
                            self.remind_handler.handle_alarm_delete,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/alarm/delete",
                            self.remind_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/remind/reminder/save",
                            self.remind_handler.handle_reminder_save,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/reminder/save",
                            self.remind_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/remind/reminder/delete",
                            self.remind_handler.handle_reminder_delete,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/reminder/delete",
                            self.remind_handler.handle_options,
                        ),
                        web.post(
                            "/xiaozhi/app/remind/pomodoro",
                            self.remind_handler.handle_pomodoro,
                        ),
                        web.options(
                            "/xiaozhi/app/remind/pomodoro",
                            self.remind_handler.handle_options,
                        ),
                        # AI 设置接口（specs/specs/moecat-ai API-1）：进屏聚合取值 +
                        # 各项设置下发；按需拉取 + 响应回填，服务端零存储纯转发。
                        # 20261121_ai-settings-relocate：方言端点删除（CHK-5），
                        # 新增语言清单与语言设置两路由（server-api §1.15）
                        web.get(
                            "/xiaozhi/ai/settings",
                            self.ai_settings_handler.handle_get_settings,
                        ),
                        web.post(
                            "/xiaozhi/ai/settings/volume",
                            self.ai_settings_handler.handle_set_volume,
                        ),
                        web.post(
                            "/xiaozhi/ai/settings/brightness",
                            self.ai_settings_handler.handle_set_brightness,
                        ),
                        web.post(
                            "/xiaozhi/ai/settings/rgb",
                            self.ai_settings_handler.handle_set_rgb,
                        ),
                        web.post(
                            "/xiaozhi/ai/settings/language",
                            self.ai_settings_handler.handle_set_language,
                        ),
                        web.get(
                            "/xiaozhi/ai/languages",
                            self.ai_settings_handler.handle_get_languages,
                        ),
                        web.options(
                            "/xiaozhi/ai/settings",
                            self.ai_settings_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/ai/settings/volume",
                            self.ai_settings_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/ai/settings/brightness",
                            self.ai_settings_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/ai/settings/rgb",
                            self.ai_settings_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/ai/settings/language",
                            self.ai_settings_handler.handle_options,
                        ),
                        web.options(
                            "/xiaozhi/ai/languages",
                            self.ai_settings_handler.handle_options,
                        ),
                    ]
                )

                # 运行服务
                runner = web.AppRunner(app)
                await runner.setup()
                site = web.TCPSite(runner, host, port)
                await site.start()

                # 保持服务运行
                while True:
                    await asyncio.sleep(3600)  # 每隔 1 小时检查一次
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"HTTP服务器启动失败: {e}")
            import traceback

            self.logger.bind(tag=TAG).error(f"错误堆栈: {traceback.format_exc()}")
            raise
