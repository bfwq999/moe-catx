import os
import sys
import copy
import json
import re
import uuid
import time
import queue
import asyncio
import threading
import traceback
import subprocess
import websockets

from core.utils.util import (
    extract_json_from_string,
    check_vad_update,
    check_asr_update,
    filter_sensitive_info,
)
from typing import Dict, Any
from collections import deque
from core.handle.turn_taking import DEFAULT_PARAMS, TurnTakingArbiter, should_attach_eou
from core.utils.modules_initialize import (
    initialize_modules,
    initialize_tts,
    initialize_asr,
    initialize_s2s,
)
from core.handle.reportHandle import report, enqueue_tool_report
from core.providers.tts.default import DefaultTTS
from concurrent.futures import ThreadPoolExecutor
from core.utils.dialogue import Message, Dialogue
from core.providers.asr.dto.dto import InterfaceType
from core.handle.textHandle import handleTextMessage
from core.providers.tools.unified_tool_handler import UnifiedToolHandler
from plugins_func.loadplugins import auto_import_modules
from plugins_func.register import Action, ActionResponse
from core.auth import AuthenticationError
from config.config_loader import get_private_config_from_api
from core.providers.tts.dto.dto import ContentType, TTSMessageDTO, SentenceType
from config.logger import setup_logging, build_module_string, create_connection_logger
from config.manage_api_client import DeviceNotFoundException, DeviceBindException, generate_and_save_chat_title
from core.utils.prompt_manager import PromptManager
from core.utils.voiceprint_provider import (
    VoiceprintProvider,
    register_voiceprint_provider,
    unregister_voiceprint_provider,
)
from core.utils.util import get_system_error_response
from core.utils import textUtils
from core.utils.end_session import build_end_session_message


TAG = __name__

auto_import_modules("plugins_func.functions")


class TTSException(RuntimeError):
    pass

# direct_answer 虚拟工具定义
# 不是真实工具，是路由机制：将"调不调工具"的二选一变为"调哪个"的多选，防止小模型误触发真实工具
DIRECT_ANSWER_TOOL = {
    "type": "function",
    "function": {
        "name": "direct_answer",
        "description": "当用户的请求不匹配其他任何工具时，可用此选项直接回复。将回复内容写在response参数里。",
        "parameters": {
            "type": "object",
            "properties": {
                "response": {
                    "type": "string",
                    "description": "你回复用户的完整内容",
                },
            },
            "required": ["response"],
        },
    },
}


class ConnectionHandler:
    def __init__(
            self,
            config: Dict[str, Any],
            _vad,
            _asr,
            _llm,
            _memory,
            _intent,
            server=None,
            _eou=None,
    ):
        self.common_config = config
        self.config = copy.deepcopy(config)
        self.session_id = str(uuid.uuid4())
        self.logger = setup_logging()
        self.server = server  # 保存server实例的引用

        self.need_bind = False  # 是否需要绑定设备
        self.bind_completed_event = asyncio.Event()
        self.bind_code = None  # 绑定设备的验证码
        self.last_bind_prompt_time = 0  # 上次播放绑定提示的时间戳(秒)
        self.bind_prompt_interval = 60  # 绑定提示播放间隔(秒)

        self.read_config_from_api = self.config.get("read_config_from_api", False)

        self.websocket: websockets.ServerConnection | None = None
        self.headers = None
        self.device_id = None
        # 设备上报的当前主题标识（连接态内存属性，不落库；xiaozhi_theme_state
        # 上报受理写入，T38-7 / server-api §1.12；未上报保持 None 走用户回退）
        self.device_theme_id = None
        self.client_ip = None
        self.prompt = None
        self.welcome_msg = None
        self.max_output_size = 0
        self.chat_history_conf = 0
        self.audio_format = "opus"
        self.sample_rate = 24000  # 默认采样率，从客户端 hello 消息中动态更新

        # 客户端状态相关
        self.client_abort = False
        self.client_is_speaking = False
        # 本轮播报**是否已真正下发过音频帧**（2026-11-27 真机复盘）：
        # `client_is_speaking` 在 tts start（LLM 刚启动、尚未合成任何音频）时就置 True，
        # 若仅凭它做 barge-in，则思考期的一帧 VAD 误判就会把整轮回复 abort 掉
        # （真机日志：tts start + LLM_START → 1s 后 VAD 0.964 → abort → tts stop，
        #   TTS 队列本来就是空的，用户什么都没听到）。故另设本标志区分「真在出声」。
        self.client_audio_started = False
        self.client_listen_mode = "auto"

        # 线程任务相关
        self.loop = None  # 在 handle_connection 中获取运行中的事件循环
        self.stop_event = threading.Event()
        self.executor = ThreadPoolExecutor(max_workers=5)

        # 添加上报线程池
        self.report_queue = queue.Queue()
        self.report_thread = None
        # 未来可以通过修改此处，调节asr的上报和tts的上报，目前默认都开启
        self.report_asr_enable = self.read_config_from_api
        self.report_tts_enable = self.read_config_from_api

        # 依赖的组件
        self.vad = None
        self.asr = None
        self.tts = None
        self._asr = _asr
        self._vad = _vad
        self.llm = _llm
        self.memory = _memory
        self.intent = _intent
        # EOU 判停链路（20261113_asr-eot → 20261129）：provider 进程级共享（server 装配），
        # 状态机连接级（ASR provider 为文本源），未启用保持 None 走既有路径
        self._eou = _eou
        self.turn_taking = None

        # 为每个连接单独管理声纹识别
        self.voiceprint_provider = None

        # vad相关变量
        self.client_audio_buffer = bytearray()
        self.client_have_voice = False
        self.client_voice_window = deque(maxlen=5)
        self.first_activity_time = 0.0  # 记录首次活动的时间（毫秒）
        self.last_activity_time = 0.0  # 统一的活动时间戳（毫秒）
        # 心跳保活时间戳（毫秒）：仅用于阻止常驻连接被超时关闭，
        # 不代表用户有语音活动（REQ-10），故与 last_activity_time 解耦。
        self.last_keepalive_time = 0.0
        self.vad_last_voice_time = 0.0  # 记录用户最后一次说话的时间（毫秒）
        self.client_voice_stop = False
        self.last_is_voice = False

        # asr相关变量
        # 因为实际部署时可能会用到公共的本地ASR，不能把变量暴露给公共ASR
        # 所以涉及到ASR的变量，需要在这里定义，属于connection的私有变量
        self.asr_audio = []
        self.asr_audio_queue = queue.Queue()
        self.current_speaker = None  # 存储当前说话人

        # llm相关变量
        self.dialogue = Dialogue()
        # 生成序号（token）：每次 startToChat 发起新一轮自增，用于"在途 LLM 被打断/重发"时
        # 判定当前生效的是哪一代 chat 线程，避免新旧线程并发写脏历史（新需求：大模型未返回前
        # 用户再输入 → 打断在途 LLM + 以新消息重发重新生成）。
        self.chat_seq = 0
        self._gen_seq = 0

        # tts相关变量
        self.sentence_id = None
        # 处理TTS响应没有文本返回
        self.tts_MessageText = ""
        # S2S 实时语音到语音 provider（如实时同传；未配置为 None）
        self.s2s = None

        # iot相关变量
        self.iot_descriptors = {}
        self.func_handler = None

        self.cmd_exit = self.config["exit_commands"]

        # byebye 待收尾标志（REQ-12）：无交互超时后说告别语 + 设备转待命，
        # **不关闭连接**（旧字段 close_after_chat 的"关闭"语义已废弃）
        self.pending_byebye = False
        # 本轮空闲的 byebye 已收尾、设备已转待命（REQ-14）：为 True 时不再重复
        # 触发 byebye / 重复下发 listen stop，直到用户再次交互才由
        # mark_user_interaction() 清除。仅靠 last_activity_time 无法区分
        # "用户重新交互"与"服务端自己播报"（TTS 下行也会刷新该时间戳）。
        self.idle_byebye_done = False
        # 无交互多久触发 byebye 动作（秒，REQ-12）
        self.no_voice_byebye_time = int(self.config.get("no_voice_byebye_time", 120))
        self.load_function_plugin = False
        self.intent_type = "nointent"

        # 链路失活兜底（秒，REQ-13）：既无用户交互也无心跳超过该时长才关闭连接，
        # 与业务空闲阈值（no_voice_byebye_time）彻底解耦
        self.timeout_seconds = int(self.config.get("link_idle_timeout_seconds", 600))
        self.timeout_task = None
        self.byebye_task = None

        # {"mcp":true} 表示启用MCP功能
        self.features = None

        # 标记连接是否来自MQTT
        self.conn_from_mqtt_gateway = False

        # 设备上报的上次成功交互时间（F-12/F-13：仅作本次会话招呼上下文，不落库）
        self.last_interaction = None

        # 初始化提示词管理器
        self.prompt_manager = PromptManager(self.config, self.logger)

        # 初始化通话状态
        self.calling = False
        # 标记当前是否为来电接听模式
        self.incoming_call = None

    async def handle_connection(self, ws: websockets.ServerConnection):
        try:
            # 获取运行中的事件循环（必须在异步上下文中）
            self.loop = asyncio.get_running_loop()

            # 获取并验证headers
            self.headers = dict(ws.request.headers)
            real_ip = self.headers.get("x-real-ip") or self.headers.get(
                "x-forwarded-for"
            )
            if real_ip:
                self.client_ip = real_ip.split(",")[0].strip()
            else:
                self.client_ip = ws.remote_address[0]
            self.logger.bind(tag=TAG).info(
                f"{self.client_ip} conn - Headers: {self.headers}"
            )

            self.device_id = self.headers.get("device-id", None)

            # 认证通过,继续处理
            self.websocket = ws

            # 诊断埋点：包装 send，以 debug 级别记录下发给设备的消息，
            # 便于在 log_level=DEBUG 时观察收发全过程。
            # 仅记录 JSON 文本消息；二进制音频帧不记录，避免按帧刷屏。
            _original_ws_send = ws.send

            async def _debug_logged_send(message):
                if isinstance(message, str):
                    # 仅用于日志展示：将 JSON 中的 \uXXXX 转义还原为中文，
                    # 不影响实际下发给设备的字节内容（设备端解析 JSON 时会自动还原）
                    try:
                        log_msg = json.dumps(
                            json.loads(message), ensure_ascii=False
                        )
                    except (json.JSONDecodeError, TypeError, ValueError):
                        log_msg = message
                    self.logger.bind(tag=TAG).debug(f"[WS下行] {log_msg}")
                return await _original_ws_send(message)

            ws.send = _debug_logged_send

            # 注册到 server 的连接列表，用于广播
            if self.server:
                await self.server.register_connection(self)

            # 检查是否来自MQTT连接
            request_path = ws.request.path
            self.conn_from_mqtt_gateway = request_path.endswith("?from=mqtt_gateway")
            if self.conn_from_mqtt_gateway:
                self.logger.bind(tag=TAG).info("连接来自:MQTT网关")

            # 初始化活动时间戳
            self.first_activity_time = time.time() * 1000
            self.last_activity_time = time.time() * 1000

            # 诊断埋点（20261130 排查"wake 后服务端零帧"）：WS 层收到的二进制
            # 音频帧累计数，由 _check_idle_byebye 每 5s 随心跳打印增量。
            # 该心跳独立于帧消费线程，即使链路停摆也能打印，用于区分
            # "设备没推流"与"服务端收流/消费断"。
            self._ws_audio_frames = 0
            self._ws_audio_frames_hb = 0

            # 启动超时检查任务（链路失活兜底）与空闲 byebye 检查任务
            self.timeout_task = asyncio.create_task(self._check_timeout())
            self.byebye_task = asyncio.create_task(self._check_idle_byebye())

            self.welcome_msg = self.config["xiaozhi"]
            self.welcome_msg["session_id"] = self.session_id

            # 从配置中读取采样率
            self.sample_rate = self.welcome_msg["audio_params"]["sample_rate"]
            self.logger.bind(tag=TAG).info(f"配置输出音频采样率为: {self.sample_rate}")

            # 在后台初始化配置和组件（完全不阻塞主循环）
            asyncio.create_task(self._background_initialize())

            try:
                async for message in self.websocket:
                    # 诊断埋点：debug 级别记录设备上行消息；二进制音频帧不记录
                    if isinstance(message, str):
                        self.logger.bind(tag=TAG).debug(f"[WS上行] {message}")
                    await self._route_message(message)
            except websockets.exceptions.ConnectionClosed as e:
                # 诊断埋点：记录对端关闭帧的 code 与连接状态，确认是谁先发的关闭。
                self.logger.bind(tag=TAG).info(
                    f"[WS-DIAG] 客户端断开连接 code={getattr(e, 'code', None)} "
                    f"idle_byebye_done={self.idle_byebye_done} stop_event={self.stop_event.is_set()}"
                )

        except AuthenticationError as e:
            self.logger.bind(tag=TAG).error(f"Authentication failed: {str(e)}")
            return
        except Exception as e:
            stack_trace = traceback.format_exc()
            self.logger.bind(tag=TAG).error(f"Connection error: {str(e)}-{stack_trace}")
            return
        finally:
            # 从 server 的连接列表中注销
            if self.server:
                await self.server.unregister_connection(self)
            try:
                await self._save_and_close(ws)
            except Exception as final_error:
                self.logger.bind(tag=TAG).error(f"最终清理时出错: {final_error}")
                # 确保即使保存记忆失败，也要关闭连接
                try:
                    await self.close(ws)
                except Exception as close_error:
                    self.logger.bind(tag=TAG).error(
                        f"强制关闭连接时出错: {close_error}"
                    )

    async def _save_and_close(self, ws):
        """保存记忆并关闭连接"""
        try:
            # 守护线程1：独立生成标题（不依赖记忆模型）
            if self.session_id:
                def generate_title_task():
                    try:
                        loop = asyncio.new_event_loop()
                        asyncio.set_event_loop(loop)
                        loop.run_until_complete(
                            generate_and_save_chat_title(self.session_id)
                        )
                    except Exception as e:
                        self.logger.bind(tag=TAG).error(f"生成标题失败: {e}")
                    finally:
                        try:
                            loop.close()
                        except Exception:
                            pass

                threading.Thread(target=generate_title_task, daemon=True).start()

            # 守护线程2：走老流程记忆保存（仅记忆，不含标题）
            if self.memory:
                # 使用线程池异步保存记忆
                def save_memory_task():
                    try:
                        # 创建新事件循环（避免与主循环冲突）
                        loop = asyncio.new_event_loop()
                        asyncio.set_event_loop(loop)
                        loop.run_until_complete(
                            self.memory.save_memory(
                                self.dialogue.dialogue, self.session_id
                            )
                        )
                    except Exception as e:
                        self.logger.bind(tag=TAG).error(f"保存记忆失败: {e}")
                    finally:
                        try:
                            loop.close()
                        except Exception:
                            pass

                # 启动线程保存记忆，不等待完成
                threading.Thread(target=save_memory_task, daemon=True).start()
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"保存记忆失败: {e}")
        finally:
            # 立即关闭连接，不等待记忆保存完成
            try:
                await self.close(ws)
            except Exception as close_error:
                self.logger.bind(tag=TAG).error(
                    f"保存记忆后关闭连接失败: {close_error}"
                )

    async def _discard_message_with_bind_prompt(self):
        """丢弃消息并检查是否需要播放绑定提示"""
        current_time = time.time()
        # 检查是否需要播放绑定提示
        if current_time - self.last_bind_prompt_time >= self.bind_prompt_interval:
            self.last_bind_prompt_time = current_time
            # 复用现有的绑定提示逻辑
            from core.handle.receiveAudioHandle import check_bind_device

            asyncio.create_task(check_bind_device(self))

    async def _route_message(self, message):
        """消息路由"""
        # 检查是否已经获取到真实的绑定状态
        if not self.bind_completed_event.is_set():
            # 还没有获取到真实状态，等待直到获取到真实状态或超时
            try:
                await asyncio.wait_for(self.bind_completed_event.wait(), timeout=1)
            except asyncio.TimeoutError:
                # 超时仍未获取到真实状态，丢弃消息
                await self._discard_message_with_bind_prompt()
                return

        # 已经获取到真实状态，检查是否需要绑定
        if self.need_bind:
            # 需要绑定，丢弃消息
            await self._discard_message_with_bind_prompt()
            return

        # 不需要绑定，继续处理消息

        if isinstance(message, str):
            await handleTextMessage(self, message)
        elif isinstance(message, bytes):
            if self.vad is None or self.asr is None:
                return

            # 处理来自MQTT网关的音频包
            if self.conn_from_mqtt_gateway and len(message) >= 16:
                handled = await self._process_mqtt_audio_message(message)
                if handled:
                    return

            # 不需要头部处理或没有头部时，直接处理原始消息
            # 诊断埋点：统计 WS 层实际收到的音频帧（见 __init__ 注释）
            self._ws_audio_frames += 1
            self.asr_audio_queue.put(message)

    async def _process_mqtt_audio_message(self, message):
        """
        处理来自MQTT网关的音频消息，解析16字节头部并提取音频数据

        Args:
            message: 包含头部的音频消息

        Returns:
            bool: 是否成功处理了消息
        """
        try:
            # 提取头部信息
            timestamp = int.from_bytes(message[8:12], "big")
            audio_length = int.from_bytes(message[12:16], "big")

            # 提取音频数据
            if audio_length > 0 and len(message) >= 16 + audio_length:
                # 有指定长度，提取精确的音频数据
                audio_data = message[16 : 16 + audio_length]
                # 基于时间戳进行排序处理
                self._process_websocket_audio(audio_data, timestamp)
                return True
            elif len(message) > 16:
                # 没有指定长度或长度无效，去掉头部后处理剩余数据
                audio_data = message[16:]
                self.asr_audio_queue.put(audio_data)
                return True
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"解析WebSocket音频包失败: {e}")

        # 处理失败，返回False表示需要继续处理
        return False

    def _process_websocket_audio(self, audio_data, timestamp):
        """处理WebSocket格式的音频包"""
        # 初始化时间戳序列管理
        if not hasattr(self, "audio_timestamp_buffer"):
            self.audio_timestamp_buffer = {}
            self.last_processed_timestamp = 0
            self.max_timestamp_buffer_size = 20

        # 如果时间戳是递增的，直接处理
        if timestamp >= self.last_processed_timestamp:
            self.asr_audio_queue.put(audio_data)
            self.last_processed_timestamp = timestamp

            # 处理缓冲区中的后续包
            processed_any = True
            while processed_any:
                processed_any = False
                for ts in sorted(self.audio_timestamp_buffer.keys()):
                    if ts > self.last_processed_timestamp:
                        buffered_audio = self.audio_timestamp_buffer.pop(ts)
                        self.asr_audio_queue.put(buffered_audio)
                        self.last_processed_timestamp = ts
                        processed_any = True
                        break
        else:
            # 乱序包，暂存
            if len(self.audio_timestamp_buffer) < self.max_timestamp_buffer_size:
                self.audio_timestamp_buffer[timestamp] = audio_data
            else:
                self.asr_audio_queue.put(audio_data)

    async def handle_restart(self, message):
        """处理服务器重启请求"""
        try:

            self.logger.bind(tag=TAG).info("收到服务器重启指令，准备执行...")

            # 发送确认响应
            await self.websocket.send(
                json.dumps(
                    {
                        "type": "server",
                        "status": "success",
                        "message": "服务器重启中...",
                        "content": {"action": "restart"},
                    }
                )
            )

            # 异步执行重启操作
            def restart_server():
                """实际执行重启的方法"""
                time.sleep(1)
                self.logger.bind(tag=TAG).info("执行服务器重启...")
                subprocess.Popen(
                    [sys.executable, "app.py"],
                    stdin=sys.stdin,
                    stdout=sys.stdout,
                    stderr=sys.stderr,
                    start_new_session=True,
                )
                os._exit(0)

            # 使用线程执行重启避免阻塞事件循环
            threading.Thread(target=restart_server, daemon=True).start()

        except Exception as e:
            self.logger.bind(tag=TAG).error(f"重启失败: {str(e)}")
            await self.websocket.send(
                json.dumps(
                    {
                        "type": "server",
                        "status": "error",
                        "message": f"Restart failed: {str(e)}",
                        "content": {"action": "restart"},
                    }
                )
            )

    def _initialize_components(self):
        try:
            # 按 device_id 解析自定义角色（人设），覆盖全局/远程 prompt
            self._resolve_device_role()

            if self.tts is None:
                self.tts = self._initialize_tts()
            # 打开语音合成通道
            asyncio.run_coroutine_threadsafe(
                self.tts.open_audio_channels(self), self.loop
            )
            if self.need_bind:
                self.bind_completed_event.set()
                return
            self.selected_module_str = build_module_string(
                self.config.get("selected_module", {})
            )
            self.logger = create_connection_logger(self.selected_module_str)

            """初始化组件"""
            if self.config.get("prompt") is not None:
                user_prompt = self.config["prompt"]
                # 使用快速提示词进行初始化
                prompt = self.prompt_manager.get_quick_prompt(user_prompt)
                self.change_system_prompt(prompt)
                self.logger.bind(tag=TAG).info(
                    f"快速初始化组件: prompt成功 {prompt[:50]}..."
                )

            """初始化本地组件"""
            if self.vad is None:
                self.vad = self._vad
            if self.asr is None:
                self.asr = self._initialize_asr()
                # INIT：ASR 初始化结果（排查"ASR 未初始化/为 None"）
                self.logger.bind(tag="INIT").info(
                    f"ASR 初始化: asr={'OK' if self.asr else 'None'}, "
                    f"interface_type={getattr(self.asr, 'interface_type', 'N/A')}"
                )

            # EOU 判停链路装配（20261113_asr-eot → 20261129_single-asr-turn-end
            # → 20261129_nonstream-eou-fallback/AC-189 纠偏）：
            # 门禁＝ASR provider 是否具备 current_text() 流式文本源。具备才装配
            # 文本判停；非流式 provider（qwen3_asr_flash / sherpa_onnx_local 等）
            # 不装配、退化既有 VAD 静音阈值上传，零 EOU 介入、零 recognize 调用。
            # 不再装配增量识别器（CHK-3 删除）；EOU 加载失败保持 None 走既有路径。
            if self.turn_taking is None and self._eou is not None:
                text_source = getattr(self, "asr", None)
                if should_attach_eou(text_source):
                    self.turn_taking = TurnTakingArbiter(
                        provider=self._eou,
                        recognizer=text_source,
                        params=self._get_eou_params(),
                    )
                    self.logger.bind(tag=TAG).info("EOU 判停链路已启用（ASR 文本源）")
                else:
                    self.logger.bind(tag=TAG).info(
                        "EOU 判停未启用（非流式 ASR provider 无 current_text()，"
                        "退化既有静音阈值上传路径）"
                    )

            # 初始化声纹识别
            self._initialize_voiceprint()
            # 打开语音识别通道
            asyncio.run_coroutine_threadsafe(
                self.asr.open_audio_channels(self), self.loop
            )

            # 初始化 S2S 实时语音到语音（如实时同传）：配置 selected_module.S2S
            # 且非空才启用。连接级实例（内部含实时模型 WS 连接），启用后音频
            # 在 handleAudioMessage 处分流进 S2S，不再进入 VAD/ASR 链路。
            if self.s2s is None:
                try:
                    self.s2s = initialize_s2s(self.config)
                except Exception as e:
                    self.logger.bind(tag=TAG).error(f"S2S 初始化失败: {e}")
                if self.s2s is not None:
                    asyncio.run_coroutine_threadsafe(
                        self.s2s.open_audio_channels(self), self.loop
                    )

            """加载记忆"""
            self._initialize_memory()
            """加载意图识别"""
            self._initialize_intent()
            """初始化上报线程"""
            self._init_report_threads()
            """更新系统提示词"""
            self._init_prompt_enhancement()
            """注入工具调用few-shot示例（仅function_call模式）"""
            self._inject_tool_call_fewshot()

        except Exception as e:
            self.logger.bind(tag=TAG).error(f"实例化组件失败: {e}")

    def _init_prompt_enhancement(self):

        # 更新上下文信息
        self.prompt_manager.update_context_info(self, self.client_ip)
        # 数字人当前主题判定（T38-7 / server-api §1.12：设备上报为准 →
        # t_user_theme 回退 → 无主题渲染空段）；卡清单经 render_expression_list
        # 注入模板占位符，同一清单亦供下发解析使用（§1.11/§1.2，AC-107/AC-108）
        from core.utils import device_theme
        from core.utils.expression_catalog import render_expression_list

        current_theme_id = device_theme.get_current_theme_id(self)
        expression_list = ""
        if current_theme_id:
            expression_list = render_expression_list(
                device_theme.get_current_theme_cards(self)
            )
        enhanced_prompt = self.prompt_manager.build_enhanced_prompt(
            self.config["prompt"],
            self.device_id,
            self.client_ip,
            emoji_enabled=(self.features or {}).get("emoji", True),
            expression_list=expression_list,
            theme_id=current_theme_id or "",
            client_language=getattr(self, "client_language", None),
        )
        if enhanced_prompt:
            self.change_system_prompt(enhanced_prompt)
            self.logger.bind(tag=TAG).debug("系统提示词已增强更新")

    def _inject_tool_call_fewshot(self):
        """注入工具调用 few-shot 示例到对话历史。
        结构：正样本（工具调用示例）放在动态 system 之前，可命中前缀缓存；
        负样本（直接回答示例）放在动态 system 之后、紧挨真实用户消息，
        确保模型在处理用户消息前最后看到的是"不调工具"的行为模式。
        """
        if self.intent_type != "function_call":
            return
        if not hasattr(self, "func_handler") or self.func_handler is None:
            return

        tools = self.func_handler.get_functions()
        if not tools:
            return

        tool_names = {t.get("function", {}).get("name") for t in tools}

        # === few-shot 示例（is_temporary）===
        # 展示 direct_answer 携带 response 参数的用法，一次调用完成回复

        # 示例1：direct_answer（回复内容写在 response 参数里，无需递归）
        da_tc_id = "fewshot_da_001"
        self.dialogue.put(Message(role="user", content="给我讲个故事吧", is_temporary=True))
        self.dialogue.put(Message(
            role="assistant",
            tool_calls=[{
                "id": da_tc_id,
                "function": {"arguments": '{"response": "好呀，你想听什么类型的呀？童话、冒险还是搞笑的？选一个我给你开讲~"}', "name": "direct_answer"},
                "type": "function", "index": 0,
            }],
            is_temporary=True,
        ))
        self.dialogue.put(Message(
            role="tool", tool_call_id=da_tc_id,
            content="已直接回复", is_temporary=True,
        ))

        # 示例2：真实工具调用（handle_exit_intent）—— LLM 识别到告别语义后调用，设备回到 idle（保持连接）
        if "handle_exit_intent" in tool_names:
            tc_id = "fewshot_exit_001"
            self.dialogue.put(Message(role="user", content="拜拜", is_temporary=True))
            self.dialogue.put(Message(
                role="assistant",
                tool_calls=[{
                    "id": tc_id,
                    "function": {"arguments": '{"say_goodbye": "再见，下次再聊~"}', "name": "handle_exit_intent"},
                    "type": "function", "index": 0,
                }],
                is_temporary=True,
            ))
            self.dialogue.put(Message(
                role="tool", tool_call_id=tc_id,
                content="退出意图已处理，设备将切回 idle", is_temporary=True,
            ))
            self.dialogue.put(Message(
                role="assistant", content="再见，下次再聊~", is_temporary=True,
            ))

        self.logger.bind(tag=TAG).debug("已注入工具调用 few-shot 示例")

    def _init_report_threads(self):
        """初始化ASR和TTS上报线程"""
        if not self.read_config_from_api or self.need_bind:
            return
        if self.chat_history_conf == 0:
            return
        if self.report_thread is None or not self.report_thread.is_alive():
            self.report_thread = threading.Thread(
                target=self._report_worker, daemon=True
            )
            self.report_thread.start()
            self.logger.bind(tag=TAG).info("TTS上报线程已启动")

    def _initialize_tts(self):
        """初始化TTS"""
        tts = None
        if not self.need_bind:
            tts = initialize_tts(self._tts_config_for_role())

        if tts is None:
            tts = DefaultTTS(self.config, delete_audio_file=True)

        return tts

    def _tts_config_for_role(self):
        """按会话语言与设备绑定角色解析后的 TTS 配置。

        链路（server-api §1.12 + §1.17）：
        ① 20261128_tts-language-route：client_language → 语言路由配置 → TTS 配置名；
        ② 角色音色（F-20 AC-114/115）：role_id → roles.json（gender/age_tier）
           → 选中 provider 的 VOICE_MAP → resolve_voice 命中槽位 ⇒ 覆盖对应键。
        顺序为「先语言选 provider，再在选中 provider 内做角色音色覆盖」，两者正交。
        未上报/非法语言、映射缺失/失效名、未绑定角色 / 枚举缺位 / provider 无清单 /
        任一异常 ⇒ 回落既有配置（provider 默认音色，不抛错不断链）。
        音色只影响服务端合成，协议与设备侧零改动（AC-116、AC-181）。
        """
        from core.utils.tts_language_route import resolve_tts_config_name

        # ① 语言路由：会话级选一次；纯函数零副作用、失效自动回落
        try:
            select_tts_module = resolve_tts_config_name(
                self.config, getattr(self, "client_language", None)
            )
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"TTS 语言路由失败，使用默认配置: {e}")
            select_tts_module = self.config["selected_module"]["TTS"]

        # 选中配置名未变时保持原配置对象（AC-114 「无角色返回原 config」is 语义零回归）；
        # 仅语言路由真正改了配置名时才深拷贝并改写 selected_module.TTS。
        original_name = self.config["selected_module"]["TTS"]
        if select_tts_module == original_name:
            translated = self.config
        else:
            translated = copy.deepcopy(self.config)
            translated["selected_module"]["TTS"] = select_tts_module

        # ② 角色音色覆盖（在语言选中的 provider 内）
        try:
            if not self.device_id:
                return translated
            from core.user.database import get_session
            from core.user.models import Device
            from core.user.roles_file import find_role
            from core.utils.role_voice import resolve_voice

            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(Device.device_id == self.device_id)
                    .first()
                )
                if device is None or not device.role_id:
                    return translated
                # 文件模式：按 role_id 查 data/roles.json（悬空 id → 查不到 → 回退原配置）
                role_dict = find_role(device.role_id)
            if role_dict is None:
                return translated

            tts_conf = translated["TTS"][select_tts_module]
            tts_type = (
                select_tts_module
                if "type" not in tts_conf
                else tts_conf["type"]
            )
            # 选中 provider 的 VOICE_MAP（类属性，缺省 {}＝无按角色选音色能力）
            provider_cls = self._tts_provider_class(tts_type)
            if provider_cls is None:
                return translated

            override = resolve_voice(
                getattr(provider_cls, "VOICE_MAP", {}),
                role_dict.get("gender"),
                role_dict.get("age_tier"),
            )
            if not override:
                return translated

            merged = copy.deepcopy(translated)
            merged_conf = merged["TTS"][select_tts_module]
            for key, value in override.items():
                self.logger.bind(tag=TAG).info(
                    f"设备 {self.device_id} 按角色切换 TTS 音色: {key}={value}"
                    f"（角色 {role_dict.get('name')}，"
                    f"{role_dict.get('gender')}/{role_dict.get('age_tier')}）"
                )
                merged_conf[key] = value
            return merged
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"按角色解析 TTS 音色失败，使用默认音色: {e}")
            return translated

    def _tts_provider_class(self, tts_type: str):
        """按 type 取 TTS provider 类（用于读取其 VOICE_MAP 类属性）。

        映射机制与 core/utils/tts.py 的 create_instance 一致：
        类即 core.providers.tts.<tts_type> 模块内的 TTSProvider。
        仅 import 取类属性，不实例化（避免拉起网络/子进程等副作用）。
        """
        try:
            import importlib

            module = importlib.import_module(
                f"core.providers.tts.{tts_type}"
            )
            return getattr(module, "TTSProvider", None)
        except Exception:
            return None

    def _initialize_asr(self):
        """初始化ASR"""
        if (
                self._asr is not None
                and hasattr(self._asr, "interface_type")
                and self._asr.interface_type == InterfaceType.LOCAL
        ):
            # 如果公共ASR是本地服务，则直接返回
            # 因为本地一个实例ASR，可以被多个连接共享
            asr = self._asr
        else:
            # 如果公共ASR是远程服务，则初始化一个新实例
            # 因为远程ASR，涉及到websocket连接和接收线程，需要每个连接一个实例
            asr = initialize_asr(self.config)

        return asr

    def _initialize_voiceprint(self):
        """为当前连接初始化声纹识别"""
        try:
            voiceprint_config = self.config.get("voiceprint", {})
            if voiceprint_config:
                # 以设备唯一标识隔离各客户端的声纹库（device_id 缺失时回退 session_id）
                client_id = self.device_id or self.session_id
                voiceprint_provider = VoiceprintProvider(voiceprint_config, client_id=client_id)
                if voiceprint_provider is not None and voiceprint_provider.enabled:
                    self.voiceprint_provider = voiceprint_provider
                    # 注册到全局表，供 HTTP 运行时管理端点按客户端定位声纹库
                    register_voiceprint_provider(client_id, voiceprint_provider)
                    self.logger.bind(tag=TAG).info("声纹识别功能已在连接时动态启用")
                else:
                    self.logger.bind(tag=TAG).warning("声纹识别功能启用但配置不完整")
            else:
                self.logger.bind(tag=TAG).info("声纹识别功能未启用")
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"声纹识别初始化失败: {str(e)}")

    async def _background_initialize(self):
        """在后台初始化配置和组件（完全不阻塞主循环）"""
        try:
            # 异步获取差异化配置
            await self._initialize_private_config_async()
            # 在线程池中初始化组件
            self.executor.submit(self._initialize_components)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"后台初始化失败: {e}")

    async def _initialize_private_config_async(self):
        """从接口异步获取差异化配置（异步版本，不阻塞主循环）"""
        if not self.read_config_from_api:
            self.need_bind = False
            self.bind_completed_event.set()
            return
        try:
            begin_time = time.time()
            private_config = await get_private_config_from_api(
                self.config,
                self.headers.get("device-id"),
                self.headers.get("client-id", self.headers.get("device-id")),
            )
            private_config["delete_audio"] = bool(self.config.get("delete_audio", True))
            self.logger.bind(tag=TAG).info(
                f"{time.time() - begin_time} 秒，异步获取差异化配置成功: {json.dumps(filter_sensitive_info(private_config), ensure_ascii=False)}"
            )
            self.need_bind = False
            self.bind_completed_event.set()
        except DeviceNotFoundException as e:
            self.need_bind = True
            private_config = {}
        except DeviceBindException as e:
            self.need_bind = True
            self.bind_code = e.bind_code
            private_config = {}
        except Exception as e:
            self.need_bind = True
            self.logger.bind(tag=TAG).error(f"异步获取差异化配置失败: {e}")
            private_config = {}

        init_llm, init_tts, init_memory, init_intent = (
            False,
            False,
            False,
            False,
        )

        init_vad = check_vad_update(self.common_config, private_config)
        init_asr = check_asr_update(self.common_config, private_config)

        if init_vad:
            self.config["VAD"] = private_config["VAD"]
            self.config["selected_module"]["VAD"] = private_config["selected_module"][
                "VAD"
            ]
        if init_asr:
            self.config["ASR"] = private_config["ASR"]
            self.config["selected_module"]["ASR"] = private_config["selected_module"][
                "ASR"
            ]
        if private_config.get("TTS", None) is not None:
            init_tts = True
            self.config["TTS"] = private_config["TTS"]
            self.config["selected_module"]["TTS"] = private_config["selected_module"][
                "TTS"
            ]
        if private_config.get("LLM", None) is not None:
            init_llm = True
            self.config["LLM"] = private_config["LLM"]
            self.config["selected_module"]["LLM"] = private_config["selected_module"][
                "LLM"
            ]
        if private_config.get("VLLM", None) is not None:
            self.config["VLLM"] = private_config["VLLM"]
            self.config["selected_module"]["VLLM"] = private_config["selected_module"][
                "VLLM"
            ]
        if private_config.get("Memory", None) is not None:
            init_memory = True
            self.config["Memory"] = private_config["Memory"]
            self.config["selected_module"]["Memory"] = private_config[
                "selected_module"
            ]["Memory"]
        if private_config.get("Intent", None) is not None:
            init_intent = True
            self.config["Intent"] = private_config["Intent"]
            model_intent = private_config.get("selected_module", {}).get("Intent", {})
            self.config["selected_module"]["Intent"] = model_intent
            # 加载插件配置
            if model_intent != "Intent_nointent":
                plugin_from_server = private_config.get("plugins", {})
                for plugin, config_str in plugin_from_server.items():
                    plugin_from_server[plugin] = json.loads(config_str)
                self.config["plugins"] = plugin_from_server
                self.config["Intent"][self.config["selected_module"]["Intent"]][
                    "functions"
                ] = plugin_from_server.keys()
        if private_config.get("prompt", None) is not None:
            self.config["prompt"] = private_config["prompt"]
        # 获取声纹信息
        if private_config.get("voiceprint", None) is not None:
            self.config["voiceprint"] = private_config["voiceprint"]
        if private_config.get("summaryMemory", None) is not None:
            self.config["summaryMemory"] = private_config["summaryMemory"]
        if private_config.get("device_max_output_size", None) is not None:
            self.max_output_size = int(private_config["device_max_output_size"])
        if private_config.get("chat_history_conf", None) is not None:
            self.chat_history_conf = int(private_config["chat_history_conf"])
        if private_config.get("mcp_endpoint", None) is not None:
            self.config["mcp_endpoint"] = private_config["mcp_endpoint"]
        if private_config.get("context_providers", None) is not None:
            self.config["context_providers"] = private_config["context_providers"]

        # 注入替换词到 TTS 模块配置
        if private_config.get("correct_words", None) is not None:
            select_tts_module = self.config["selected_module"]["TTS"]
            self.config["TTS"][select_tts_module]["correct_words"] = private_config[
                "correct_words"
            ]

        # 使用 run_in_executor 在线程池中执行 initialize_modules，避免阻塞主循环
        try:
            modules = await self.loop.run_in_executor(
                None,  # 使用默认线程池
                initialize_modules,
                self.logger,
                private_config,
                init_vad,
                init_asr,
                init_llm,
                init_tts,
                init_memory,
                init_intent,
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"初始化组件失败: {e}")
            modules = {}
        if modules.get("tts", None) is not None:
            self.tts = modules["tts"]
        if modules.get("vad", None) is not None:
            self.vad = modules["vad"]
        if modules.get("asr", None) is not None:
            self.asr = modules["asr"]
        if modules.get("llm", None) is not None:
            self.llm = modules["llm"]
        if modules.get("intent", None) is not None:
            self.intent = modules["intent"]
        if modules.get("memory", None) is not None:
            self.memory = modules["memory"]

    def _initialize_memory(self):
        if self.memory is None:
            return
        """初始化记忆模块"""
        self.memory.init_memory(
            role_id=self.device_id,
            llm=self.llm,
            summary_memory=self.config.get("summaryMemory", None),
            save_to_file=not self.read_config_from_api,
        )

        # 获取记忆总结配置
        memory_config = self.config["Memory"]
        memory_type = self.config["Memory"][self.config["selected_module"]["Memory"]][
            "type"
        ]
        # 如果使用 nomen 或 mem_report_only，直接返回
        if memory_type == "nomem" or memory_type == "mem_report_only":
            return
        # 使用 mem_local_short 模式
        elif memory_type == "mem_local_short":
            memory_llm_name = memory_config[self.config["selected_module"]["Memory"]][
                "llm"
            ]
            if memory_llm_name and memory_llm_name in self.config["LLM"]:
                # 如果配置了专用LLM，则创建独立的LLM实例
                from core.utils import llm as llm_utils

                memory_llm_config = self.config["LLM"][memory_llm_name]
                memory_llm_type = memory_llm_config.get("type", memory_llm_name)
                memory_llm = llm_utils.create_instance(
                    memory_llm_type, memory_llm_config
                )
                self.logger.bind(tag=TAG).info(
                    f"为记忆总结创建了专用LLM: {memory_llm_name}, 类型: {memory_llm_type}"
                )
                self.memory.set_llm(memory_llm)
            else:
                # 否则使用主LLM
                self.memory.set_llm(self.llm)
                self.logger.bind(tag=TAG).info("使用主LLM作为意图识别模型")

    def _initialize_intent(self):
        if self.intent is None:
            return
        self.intent_type = self.config["Intent"][
            self.config["selected_module"]["Intent"]
        ]["type"]
        if self.intent_type == "function_call" or self.intent_type == "intent_llm":
            self.load_function_plugin = True
        """初始化意图识别模块"""
        # 获取意图识别配置
        intent_config = self.config["Intent"]
        intent_type = self.config["Intent"][self.config["selected_module"]["Intent"]][
            "type"
        ]

        # 如果使用 nointent，直接返回
        if intent_type == "nointent":
            return
        # 使用 intent_llm 模式
        elif intent_type == "intent_llm":
            intent_llm_name = intent_config[self.config["selected_module"]["Intent"]][
                "llm"
            ]

            if intent_llm_name and intent_llm_name in self.config["LLM"]:
                # 如果配置了专用LLM，则创建独立的LLM实例
                from core.utils import llm as llm_utils

                intent_llm_config = self.config["LLM"][intent_llm_name]
                intent_llm_type = intent_llm_config.get("type", intent_llm_name)
                intent_llm = llm_utils.create_instance(
                    intent_llm_type, intent_llm_config
                )
                self.logger.bind(tag=TAG).info(
                    f"为意图识别创建了专用LLM: {intent_llm_name}, 类型: {intent_llm_type}"
                )
                self.intent.set_llm(intent_llm)
            else:
                # 否则使用主LLM
                self.intent.set_llm(self.llm)
                self.logger.bind(tag=TAG).info("使用主LLM作为意图识别模型")

        """加载统一工具处理器"""
        self.func_handler = UnifiedToolHandler(self)

        # 异步初始化工具处理器
        if hasattr(self, "loop") and self.loop:
            asyncio.run_coroutine_threadsafe(self.func_handler._initialize(), self.loop)

    def change_system_prompt(self, prompt):
        self.prompt = prompt
        # 更新系统prompt至上下文
        self.dialogue.update_system_message(self.prompt)

    def _resolve_device_role(self):
        """按 device_id 从设备表读取角色（人设），覆盖全局/远程 prompt。

        三分支优先级（20261115_xiaozhi-role F-19/AC-108，契约冻结口径）：
        ① role_id（结构化角色 data/roles.json → role_persona 生成角色段，AC-117）
        ② role_description（既有自由文本角色，行为零回归）
        ③ 皆空 → 不动作（沿用全局/远程 prompt，AC-120）。
        结构化角色优先级最高（高于远程 manager-api 下发的 per-device prompt）。
        """
        if not self.device_id:
            return
        try:
            from core.user.role_service import resolve_device_persona

            persona = resolve_device_persona(self.device_id)
            if persona:
                self.config["prompt"] = persona
                self.logger.bind(tag=TAG).info(
                    f"设备 {self.device_id} 使用角色人设: {persona[:60]}..."
                )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"加载设备自定义角色失败: {e}")

    def apply_device_role(self, role_text: str):
        """热更新当前连接的角色（人设），无需重连。

        Args:
            role_text: 新人设文本；为空时使用全局默认 prompt。
        """
        # 失效该设备的提示词缓存，避免命中旧的增强提示词
        from core.utils.cache.manager import cache_manager, CacheType

        cache_manager.delete(
            CacheType.DEVICE_PROMPT, f"device_prompt:{self.device_id}"
        )
        # 更新配置并重渲染增强提示词（时间/天气/情绪等仍由模板注入）
        self.config["prompt"] = role_text if role_text else self.config.get("prompt")
        self._init_prompt_enhancement()
        self.logger.bind(tag=TAG).info(f"设备 {self.device_id} 角色(人设)已热更新")

    def chat(self, query, depth=0, gen_seq=None):
        # 生成序号（token）：每代 chat 捕获**局部** my_seq 判定自己是否被新一代取代。绝不可
        # 用连接级 self._gen_seq 判定——它会被新一代入口覆盖，导致旧代误判为"仍生效"而继续
        # 写脏历史（大模型未返回前用户再输入时新旧两代并发，正是本需求要根治的场景）。
        # 顶层(depth==0)由 startToChat 传入序号；递归(depth>0)沿用同一代，整轮（含工具回调）同属一代。
        my_seq = gen_seq if gen_seq is not None else self.chat_seq
        self._gen_seq = my_seq  # 仅供外部观测"当前代"，不参与本代打断判定
        if depth == 0 and self.chat_seq == my_seq:
            # 当前代生效：清除上一代遗留的打断标志，避免本代一启动即被旧标志打断
            self.client_abort = False
        # 保存当前任务的sentence_id到局部变量，避免被新任务覆盖
        current_sentence_id = None

        if query is not None:
            self.logger.bind(tag=TAG).info(f"大模型收到用户消息: {query}")

        # 为最顶层时新建会话ID和发送FIRST请求
        if depth == 0:
            current_sentence_id = str(uuid.uuid4().hex)
            self.sentence_id = current_sentence_id  # 更新共享属性
            # 聊天轮标记（20261113_refine-agent-expression）：轮末表情兜底仅对聊天轮生效
            self._emote_round_is_chat = True
            # 声纹识别出的说话人随本条 user 消息带给大模型（意图/记忆/送显链路
            # 仍用纯文本，不受前缀影响）
            user_content = query
            if query and getattr(self, "current_speaker", None):
                user_content = f"[当前说话人：{self.current_speaker}] {query}"
            self.dialogue.put(Message(role="user", content=user_content))
            self.tts.tts_text_queue.put(
                TTSMessageDTO(
                    sentence_id=current_sentence_id,
                    sentence_type=SentenceType.FIRST,
                    content_type=ContentType.ACTION,
                )
            )
        else:
            # 递归调用时，使用当前的sentence_id
            current_sentence_id = self.sentence_id

        # 设置最大递归深度，避免无限循环，可根据实际需求调整
        MAX_DEPTH = 5
        force_final_answer = False  # 标记是否强制最终回答

        if depth >= MAX_DEPTH:
            self.logger.bind(tag=TAG).debug(
                f"已达到最大工具调用深度 {MAX_DEPTH}，将强制基于现有信息回答"
            )
            force_final_answer = True
            # 添加系统指令，要求 LLM 基于现有信息回答
            self.dialogue.put(
                Message(
                    role="user",
                    content="[系统提示] 已达到最大工具调用次数限制，请你基于目前已经获取的所有信息，直接给出最终答案。不要再尝试调用任何工具。",
                )
            )

        # Define intent functions
        functions = None
        # 达到最大深度时，禁用工具调用，强制 LLM 直接回答
        if (
                self.intent_type == "function_call"
                and hasattr(self, "func_handler")
                and not force_final_answer
        ):
            functions = list(self.func_handler.get_functions())
            # 仅在第一层调用时注入 direct_answer 虚拟工具
            # 递归调用（depth>0）不注入，避免模型在生成文本回复时再次调 direct_answer 导致循环
            if functions is not None and depth == 0:
                functions.append(DIRECT_ANSWER_TOOL)
                # 自动登记声纹：本轮有识别结果（未知说话人 -> 新增登记；已识别为已知说话人
                # 且用户自称新名字 -> 更名既有记录）时注入 report_speaker_identity 工具，
                # 让大模型在回答的同时顺带上报身份（复用同一次 LLM 请求，不额外调用）；
                # 是否调用由大模型按「用户亮明身份」语义判断
                vp = getattr(self, "voiceprint_provider", None)
                if getattr(vp, "auto_enroll_enabled", False) and (
                    getattr(self, "_speaker_unknown", False)
                    or (getattr(self, "current_speaker", None)
                        and self.current_speaker != "未知说话人")
                ):
                    try:
                        from core.utils.voiceprint_auto_enroll import REPORT_SPEAKER_IDENTITY_TOOL

                        functions.append(REPORT_SPEAKER_IDENTITY_TOOL)
                    except Exception as e:
                        self.logger.bind(tag=TAG).warning(f"注入声纹身份工具失败: {e}")
                    # 一次性使用，避免污染后续轮次
                    self._speaker_unknown = False

        response_message = []

        try:
            # 使用带记忆的对话
            memory_str = None
            # 仅当query非空（代表用户询问）时查询记忆
            if self.memory is not None and query:
                memory_start = time.monotonic()
                future = asyncio.run_coroutine_threadsafe(
                    self.memory.query_memory(query), self.loop
                )
                memory_str = future.result()
                # 诊断埋点：记忆查询耗时（远程记忆 provider 可能耗秒级，是响应慢的常见来源）
                self.logger.bind(tag=TAG).debug(
                    f"[耗时诊断] 记忆查询: {time.monotonic() - memory_start:.3f}s"
                )

            # 诊断埋点：LLM 请求发起起点（流式接口的建连/请求在首次迭代时才真正发出）
            llm_call_start = time.monotonic()
            if self.intent_type == "function_call" and functions is not None:
                # 使用支持functions的streaming接口
                llm_responses = self.llm.response_with_functions(
                    self.session_id,
                    self.dialogue.get_llm_dialogue_with_memory(
                        memory_str, self.config.get("voiceprint", {})
                    ),
                    functions=functions,
                )
            else:
                llm_responses = self.llm.response(
                    self.session_id,
                    self.dialogue.get_llm_dialogue_with_memory(
                        memory_str, self.config.get("voiceprint", {})
                    ),
                )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"LLM 处理出错 {query}: {e}")
            return None

        # 处理流式响应
        tool_call_flag = False
        # 支持多个并行工具调用 - 使用列表存储
        tool_calls_list = []  # 格式: [{"id": "", "name": "", "arguments": ""}]
        content_arguments = ""
        interrupted = False
        # 诊断埋点：LLM 首个有效文本 delta 到达时刻（None=尚未到达）
        llm_first_token_at = None
        try:
            for response in llm_responses:
                # 打断条件：① 显式打断标志（旧 abort 链路，如设备主动 abort）；② 本代已被新代
                # 取代（token 不匹配，即"大模型未返回前用户又输入"触发的新一轮重发）。
                if self.client_abort or self.chat_seq != my_seq:
                    interrupted = True
                    break
                if self.intent_type == "function_call" and functions is not None:
                    content, tools_call = response
                    if "content" in response:
                        content = response["content"]
                        tools_call = None
                    if content is not None and len(content) > 0:
                        content_arguments += content

                    if not tool_call_flag and content_arguments.startswith("<tool_call>"):
                        # print("content_arguments", content_arguments)
                        tool_call_flag = True

                    if tools_call is not None and len(tools_call) > 0:
                        tool_call_flag = True
                        self._merge_tool_calls(tool_calls_list, tools_call)

                    # 流式提取 direct_answer 的 response 参数，实时送 TTS
                    # 使用安全缓冲区，防止 JSON 闭合符号泄漏到 TTS
                    _DA_STREAM_BUFFER = 5
                    for tc in tool_calls_list:
                        if tc["name"] == "direct_answer" and tc.get("arguments"):
                            da_text = self._extract_direct_answer_response(tc["arguments"])
                            sent_len = tc.get("_da_sent", 0)
                            if da_text and len(da_text) > sent_len:
                                safe_end = max(sent_len, len(da_text) - _DA_STREAM_BUFFER)
                                if safe_end > sent_len:
                                    new_part = da_text[sent_len:safe_end]
                                    # 清理 delta 中可能泄漏的 JSON 闭合垃圾
                                    new_part = self._clean_response_garbage(new_part)
                                    if new_part:
                                        tc["_da_sent"] = safe_end
                                        self.tts.tts_text_queue.put(
                                            TTSMessageDTO(
                                                sentence_id=current_sentence_id,
                                                sentence_type=SentenceType.MIDDLE,
                                                content_type=ContentType.TEXT,
                                                content_detail=new_part,
                                            )
                                        )
                else:
                    content = response

                if content is not None and len(content) > 0:
                    # 诊断锚点：LLM 首个有效文本 delta（首字延迟 = 建连+推理到首字的总时长）
                    if llm_first_token_at is None:
                        llm_first_token_at = time.monotonic()
                        self.logger.bind(tag=TAG).debug(
                            f"[耗时诊断] LLM 首字延迟(自请求发起): "
                            f"{llm_first_token_at - llm_call_start:.3f}s"
                        )
                        marks = getattr(self, "_diag_marks", None)
                        if marks is not None:
                            marks.setdefault("llm_first_token", llm_first_token_at)
                    if not tool_call_flag:
                        response_message.append(content)
                        self.tts.tts_text_queue.put(
                            TTSMessageDTO(
                                sentence_id=current_sentence_id,
                                sentence_type=SentenceType.MIDDLE,
                                content_type=ContentType.TEXT,
                                content_detail=content,
                            )
                        )
            # 诊断锚点：LLM 流式输出正常结束（打断/异常路径不记录）
            if llm_first_token_at is not None:
                llm_done = time.monotonic()
                self.logger.bind(tag=TAG).debug(
                    f"[耗时诊断] LLM 流式输出完成(自首字): {llm_done - llm_first_token_at:.3f}s"
                )
                marks = getattr(self, "_diag_marks", None)
                if marks is not None:
                    marks.setdefault("llm_done", llm_done)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"LLM stream processing error: {e}")
            self.tts.tts_text_queue.put(
                TTSMessageDTO(
                    sentence_id=current_sentence_id,
                    sentence_type=SentenceType.MIDDLE,
                    content_type=ContentType.TEXT,
                    content_detail=get_system_error_response(self.config),
                )
            )
            if depth == 0:
                self.tts.tts_text_queue.put(
                    TTSMessageDTO(
                        sentence_id=current_sentence_id,
                        sentence_type=SentenceType.LAST,
                        content_type=ContentType.ACTION,
                    )
                )
            return
        # 处理function call（被打断则不进入工具处理，避免基于半句内容误调用工具）
        if tool_call_flag and not interrupted:
            bHasError = False
            # 处理基于文本的工具调用格式
            if len(tool_calls_list) == 0 and content_arguments:
                a = extract_json_from_string(content_arguments)
                if a is not None:
                    try:
                        content_arguments_json = json.loads(a)
                        tool_calls_list.append(
                            {
                                "id": str(uuid.uuid4().hex),
                                "name": content_arguments_json["name"],
                                "arguments": json.dumps(
                                    content_arguments_json["arguments"],
                                    ensure_ascii=False,
                                ),
                            }
                        )
                    except Exception as e:
                        bHasError = True
                        response_message.append(a)
                else:
                    bHasError = True
                    response_message.append(content_arguments)
                if bHasError:
                    self.logger.bind(tag=TAG).error(
                        f"function call error: {content_arguments}"
                    )

            if not bHasError and len(tool_calls_list) > 0:
                # 处理自动登记声纹的身份上报工具（内部工具，不进 func_handler）
                identity_calls = [tc for tc in tool_calls_list if tc["name"] == "report_speaker_identity"]
                for tc in identity_calls:
                    try:
                        from core.utils.voiceprint_auto_enroll import handle_speaker_identity_report

                        handle_speaker_identity_report(self, tc)
                    except Exception as e:
                        self.logger.bind(tag=TAG).error(f"处理声纹身份上报失败: {e}")
                # 处理 direct_answer 虚拟工具
                direct_answer_calls = [tc for tc in tool_calls_list if tc["name"] == "direct_answer"]
                # 无条件过滤虚拟/内部工具（direct_answer、report_speaker_identity 不进工具执行链）：
                # 此前仅在伴随 direct_answer 时才回写过滤结果，导致 LLM 单独返回身份上报调用时
                # 误入统一工具执行链，播报"工具 report_speaker_identity 不存在"。
                tool_calls_list = self._filter_virtual_tool_calls(tool_calls_list)

                if direct_answer_calls:
                    self.logger.bind(tag=TAG).debug(
                        f"模型选择 direct_answer，流式已播报，写入对话历史"
                    )
                    for tc in direct_answer_calls:
                        da_response = self._extract_direct_answer_response(tc.get("arguments", "{}"))
                        if da_response:
                            # 刷新流式缓冲区中未发送的部分
                            sent_len = tc.get("_da_sent", 0)
                            remaining = da_response[sent_len:]
                            if remaining:
                                remaining = self._clean_response_garbage(remaining)
                                if remaining:
                                    self.tts.tts_text_queue.put(
                                        TTSMessageDTO(
                                            sentence_id=current_sentence_id,
                                            sentence_type=SentenceType.MIDDLE,
                                            content_type=ContentType.TEXT,
                                            content_detail=remaining,
                                        )
                                    )
                            # 写入对话历史（被打断则丢弃，避免脏历史）
                            if not interrupted:
                                da_response = self._clean_response_garbage(da_response)
                                self.tts.store_tts_text(current_sentence_id, da_response)
                                self.dialogue.put(Message(role="assistant", content=da_response))

                    if not tool_calls_list:
                        if depth == 0:
                            self.tts.tts_text_queue.put(
                                TTSMessageDTO(
                                    sentence_id=current_sentence_id,
                                    sentence_type=SentenceType.LAST,
                                    content_type=ContentType.ACTION,
                                )
                            )
                        return

            if not bHasError and len(tool_calls_list) > 0:
                self.logger.bind(tag=TAG).debug(
                    f"检测到 {len(tool_calls_list)} 个工具调用"
                )

                # LLM 流式阶段已播报过的文本
                streamed_text = ""
                if not interrupted and len(response_message) > 0:
                    streamed_text = "".join(response_message)
                    self.tts.store_tts_text(current_sentence_id, streamed_text)
                    self.dialogue.put(Message(role="assistant", content=streamed_text))
                response_message.clear()

                # 收集所有工具调用的 Future
                futures_with_data = []
                for tool_call_data in tool_calls_list:
                    self.logger.bind(tag=TAG).debug(
                        f"function_name={tool_call_data['name']}, function_id={tool_call_data['id']}, function_arguments={tool_call_data['arguments']}"
                    )

                    # 使用公共方法上报工具调用
                    tool_input = json.loads(tool_call_data.get("arguments") or "{}")
                    enqueue_tool_report(self, tool_call_data['name'], tool_input)

                    future = asyncio.run_coroutine_threadsafe(
                        self.func_handler.handle_llm_function_call(
                            self, tool_call_data
                        ),
                        self.loop,
                    )
                    futures_with_data.append((future, tool_call_data, tool_input))

                # 工具调用超时时间，可配置，默认30秒
                tool_call_timeout = int(self.config.get("tool_call_timeout", 30))
                # 等待协程结束（实际等待时长为最慢的那个）
                tool_results = []

                for future, tool_call_data, tool_input in futures_with_data:
                    try:
                        result = future.result(timeout=tool_call_timeout)
                        tool_results.append((result, tool_call_data))
                        # 使用公共方法上报工具调用结果
                        enqueue_tool_report(self, tool_call_data['name'], tool_input, str(result.result) if result.result else None, report_tool_call=False)

                    except Exception as e:
                        self.logger.bind(tag=TAG).error(
                            f"工具调用超时或异常: {tool_call_data['name']}, 错误: {e}"
                        )
                        # 超时时返回错误响应，避免整个流程卡死
                        tool_results.append((
                            ActionResponse(action=Action.ERROR, result="哎呀，网络遇到点问题，请稍后再试下！"),
                            tool_call_data
                        ))
                        # 上报工具调用错误
                        enqueue_tool_report(self, tool_call_data['name'], tool_input, str(e), report_tool_call=False)

                # 统一处理工具调用结果
                if tool_results:
                    self._handle_function_result(tool_results, depth=depth, streamed_text=streamed_text, gen_seq=my_seq)

        # 存储对话内容（仅当未被打断且本代仍生效：被打断/被取代则丢弃半句，避免脏历史）
        if not interrupted and self.chat_seq == my_seq and len(response_message) > 0:
            text_buff = "".join(response_message)
            self.tts.store_tts_text(current_sentence_id, text_buff)
            self.dialogue.put(Message(role="assistant", content=text_buff))

        if depth == 0 and not interrupted:
            self.tts.tts_text_queue.put(
                TTSMessageDTO(
                    sentence_id=current_sentence_id,
                    sentence_type=SentenceType.LAST,
                    content_type=ContentType.ACTION,
                )
            )
            # 使用lambda延迟计算，只有在DEBUG级别时才执行get_llm_dialogue()
            self.logger.bind(tag=TAG).debug(
                lambda: json.dumps(
                    self.dialogue.get_llm_dialogue(), indent=4, ensure_ascii=False
                )
            )

        return True

    def _send_end_session_command(self):
        """命中告别词后，通知设备结束会话并切回 idle（见 specs/wake）。

        通过既有 websocket 向设备下发 {type: listen, state: stop}，设备侧据此
        停止继续聆听并切回 idle（不关闭持久连接）。
        """
        try:
            if self.loop is not None:
                asyncio.run_coroutine_threadsafe(
                    self.websocket.send(json.dumps(build_end_session_message())),
                    self.loop,
                )
                self.logger.bind(tag=TAG).info("已下发结束会话指令(listen stop)，设备将切回 idle")
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"下发结束会话指令失败: {e}")

    def _handle_function_result(self, tool_results, depth, streamed_text="", gen_seq=None):
        # 本代已被打断/取代：丢弃工具结果写入与递归，避免脏历史（新需求在途中断）。
        # 用调用方传入的本代序号 gen_seq 判定，避免共享变量被新代覆盖导致旧代误判。
        if self.client_abort or self.chat_seq != gen_seq:
            return
        need_llm_tools = []
        record_tools = []

        for result, tool_call_data in tool_results:
            if result.action in [
                Action.RESPONSE,
                Action.NOTFOUND,
                Action.ERROR,
            ]:
                text = result.response if result.response else result.result
                if streamed_text and text in streamed_text:
                    self.logger.bind(tag=TAG).debug(
                        f"Skipping duplicate TTS for tool {tool_call_data['name']}, already streamed"
                    )
                else:
                    self.tts.tts_one_sentence(self, ContentType.TEXT, content_detail=text)
                    self.tts.store_tts_text(self.sentence_id, text)
                self.dialogue.put(Message(role="assistant", content=text))
            elif result.action == Action.REQLLM:
                need_llm_tools.append((result, tool_call_data))
            elif result.action == Action.RECORD:
                record_tools.append((result, tool_call_data))
            else:
                pass

        # Action.RECORD：写入完整工具调用链（assistant(tool_calls) → tool(result) → assistant(response)）
        # 模型从历史中学到工具调用模式，不额外调用LLM
        if record_tools:
            # 构造 assistant 消息（含 tool_calls），记录"模型调用了哪些工具"
            all_tool_calls = [
                {
                    "id": tool_call_data["id"],
                    "function": {
                        "arguments": (
                            "{}"
                            if tool_call_data["arguments"] == ""
                            else tool_call_data["arguments"]
                        ),
                        "name": tool_call_data["name"],
                    },
                    "type": "function",
                    "index": idx,
                }
                for idx, (_, tool_call_data) in enumerate(record_tools)
            ]
            self.dialogue.put(Message(role="assistant", tool_calls=all_tool_calls))

            # 写入每条工具的执行结果，记录"工具返回了什么"
            for result, tool_call_data in record_tools:
                text = result.result or ""
                self.dialogue.put(
                    Message(
                        role="tool",
                        tool_call_id=(
                            str(uuid.uuid4())
                            if tool_call_data["id"] is None
                            else tool_call_data["id"]
                        ),
                        content=text,
                    )
                )

            # 用固定文本作为最终回复，补全标准三段式，保证下一条消息是 user 而非接 tool
            response_parts = []
            for result, _ in record_tools:
                resp = result.response or result.result
                if resp:
                    response_parts.append(resp)
            if response_parts:
                self.dialogue.put(Message(role="assistant", content="，".join(response_parts)))

        if need_llm_tools:
            all_tool_calls = [
                {
                    "id": tool_call_data["id"],
                    "function": {
                        "arguments": (
                            "{}"
                            if tool_call_data["arguments"] == ""
                            else tool_call_data["arguments"]
                        ),
                        "name": tool_call_data["name"],
                    },
                    "type": "function",
                    "index": idx,
                }
                for idx, (_, tool_call_data) in enumerate(need_llm_tools)
            ]
            self.dialogue.put(Message(role="assistant", tool_calls=all_tool_calls))

            for result, tool_call_data in need_llm_tools:
                text = result.result
                if text is not None and len(text) > 0:
                    self.dialogue.put(
                        Message(
                            role="tool",
                            tool_call_id=(
                                str(uuid.uuid4())
                                if tool_call_data["id"] is None
                                else tool_call_data["id"]
                            ),
                            content=text,
                        )
                    )

            self.chat(None, depth=depth + 1, gen_seq=gen_seq)

    def _report_worker(self):
        """聊天记录上报工作线程"""
        while not self.stop_event.is_set():
            try:
                # 从队列获取数据，设置超时以便定期检查停止事件
                item = self.report_queue.get(timeout=1)
                if item is None:  # 检测毒丸对象
                    break
                try:
                    # 检查线程池状态
                    if self.executor is None:
                        continue
                    # 提交任务到线程池
                    self.executor.submit(self._process_report, *item)
                except Exception as e:
                    self.logger.bind(tag=TAG).error(f"聊天记录上报线程异常: {e}")
            except queue.Empty:
                continue
            except Exception as e:
                self.logger.bind(tag=TAG).error(f"聊天记录上报工作线程异常: {e}")

        self.logger.bind(tag=TAG).info("聊天记录上报线程已退出")

    def _process_report(self, type, text, audio_data, report_time):
        """处理上报任务"""
        try:
            # 执行异步上报（在事件循环中运行）
            asyncio.run(report(self, type, text, audio_data, report_time))
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"上报处理异常: {e}")
        finally:
            # 标记任务完成
            self.report_queue.task_done()

    def clearSpeakStatus(self):
        self.client_is_speaking = False
        self.client_audio_started = False   # 本轮播报结束：下次 start 重新按「未出声」计
        self.logger.bind(tag=TAG).debug(f"清除服务端讲话状态")

    async def close(self, ws=None):
        """资源清理方法"""
        # 诊断埋点：记录服务端主动关闭连接的调用来源（区分超时关闭/退出命令/
        # 保存记忆后关闭/被动收尾），仅观测，不改变关闭行为。
        import inspect as _diag_inspect
        _diag_callers = [
            f"{fr.filename.split('/')[-1]}:{fr.lineno}:{fr.function}"
            for fr in (_diag_inspect.stack()[1:4])
        ]
        self.logger.bind(tag=TAG).info(
            f"[WS-DIAG] 服务端主动 close() device_id={self.device_id} callers={' <- '.join(_diag_callers)}"
        )
        try:
            # 清理睡眠音乐泵与睡眠状态（specs/sleep REQ-9：断开后不滞留"播放中"）
            pump = getattr(self, "sleep_music_pump", None)
            if pump is not None:
                try:
                    await pump.stop()
                except Exception as pump_err:
                    self.logger.bind(tag=TAG).warning(f"清理睡眠音乐泵失败: {pump_err}")
                self.sleep_music_pump = None
            if getattr(self, "sleep_state", None):
                self.sleep_state = None

            # 清理聊天态音乐泵（music-playback server-api C-2 触发器 5，AC-13）：
            # 连接关闭兜底停泵，静默清理不下发停止信令（对端已失联）；形态对齐上方睡眠泵兜底。
            chat_pump = getattr(self, "chat_music_pump", None)
            if chat_pump is not None:
                try:
                    await chat_pump.close()
                except Exception as pump_err:
                    self.logger.bind(tag=TAG).warning(f"清理聊天音乐泵失败: {pump_err}")
                self.chat_music_pump = None

            # 注销声纹提供者（避免全局 registry 残留已断开客户端的条目）
            if getattr(self, "voiceprint_provider", None) is not None:
                client_id = self.device_id or self.session_id
                unregister_voiceprint_provider(client_id)

            # 清理 VAD 连接资源
            if (
                    hasattr(self, "vad")
                    and self.vad
                    and hasattr(self.vad, "release_conn_resources")
            ):
                self.vad.release_conn_resources(self)

            # 清理音频缓冲区
            if hasattr(self, "audio_buffer"):
                self.audio_buffer.clear()

            # 取消超时任务
            if self.timeout_task and not self.timeout_task.done():
                self.timeout_task.cancel()
                try:
                    await self.timeout_task
                except asyncio.CancelledError:
                    pass
                self.timeout_task = None

            # 取消空闲 byebye 检查任务
            if self.byebye_task and not self.byebye_task.done():
                self.byebye_task.cancel()
                try:
                    await self.byebye_task
                except asyncio.CancelledError:
                    pass
                self.byebye_task = None

            # 清理工具处理器资源
            if hasattr(self, "func_handler") and self.func_handler:
                try:
                    await self.func_handler.cleanup()
                except Exception as cleanup_error:
                    self.logger.bind(tag=TAG).error(
                        f"清理工具处理器时出错: {cleanup_error}"
                    )

            # 触发停止事件
            if self.stop_event:
                self.stop_event.set()

            # 清空任务队列
            self.clear_queues()

            # 关闭WebSocket连接
            try:
                if ws:
                    # 安全地检查WebSocket状态并关闭
                    try:
                        if hasattr(ws, "closed") and not ws.closed:
                            await ws.close()
                        elif hasattr(ws, "state") and ws.state.name != "CLOSED":
                            await ws.close()
                        else:
                            # 如果没有closed属性，直接尝试关闭
                            await ws.close()
                    except Exception:
                        # 如果关闭失败，忽略错误
                        pass
                elif self.websocket:
                    try:
                        if (
                                hasattr(self.websocket, "closed")
                                and not self.websocket.closed
                        ):
                            await self.websocket.close()
                        elif (
                                hasattr(self.websocket, "state")
                                and self.websocket.state.name != "CLOSED"
                        ):
                            await self.websocket.close()
                        else:
                            # 如果没有closed属性，直接尝试关闭
                            await self.websocket.close()
                    except Exception:
                        # 如果关闭失败，忽略错误
                        pass
            except Exception as ws_error:
                self.logger.bind(tag=TAG).error(f"关闭WebSocket连接时出错: {ws_error}")

            if self.tts:
                await self.tts.close()
            if self.asr:
                await self.asr.close()
            if self.s2s:
                await self.s2s.close()

            # 最后关闭线程池（避免阻塞）
            if self.executor:
                try:
                    self.executor.shutdown(wait=False)
                except Exception as executor_error:
                    self.logger.bind(tag=TAG).error(
                        f"关闭线程池时出错: {executor_error}"
                    )
                self.executor = None
            self.logger.bind(tag=TAG).info("连接资源已释放")
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"关闭连接时出错: {e}")
        finally:
            # 确保停止事件被设置
            if self.stop_event:
                self.stop_event.set()

    def clear_queues(self):
        """清空所有任务队列"""
        if self.tts:
            self.logger.bind(tag=TAG).debug(
                f"开始清理: TTS队列大小={self.tts.tts_text_queue.qsize()}, 音频队列大小={self.tts.tts_audio_queue.qsize()}"
            )

            # 使用非阻塞方式清空队列
            for q in [
                self.tts.tts_text_queue,
                self.tts.tts_audio_queue,
                self.report_queue,
            ]:
                if not q:
                    continue
                while True:
                    try:
                        q.get_nowait()
                    except queue.Empty:
                        break

            # 重置音频流控器（取消后台任务并清空队列）
            if hasattr(self, "audio_rate_controller") and self.audio_rate_controller:
                self.audio_rate_controller.reset()
                self.logger.bind(tag=TAG).debug("已重置音频流控器")

            self.logger.bind(tag=TAG).debug(
                f"清理结束: TTS队列大小={self.tts.tts_text_queue.qsize()}, 音频队列大小={self.tts.tts_audio_queue.qsize()}"
            )

    def _get_eou_params(self) -> dict:
        """EOU 判停参数（config EOU 段覆盖，缺省走 DEFAULT_PARAMS，DEC-3 默认值）。"""
        selected = (self.config.get("selected_module") or {}).get("EOU")
        section = (self.config.get("EOU") or {}).get(selected, {}) if selected else {}
        return {k: section[k] for k in DEFAULT_PARAMS if k in section}

    def reset_vad_judge_states(self):
        """仅复位设备侧 VAD 判停状态，不清上行音频缓冲。

        20261123_interrupt-audio-continuity（AC-158）：`listen start` 语义修订为
        「设备侧聆听状态声明」——打断期间已上行的用户语音保留在 asr_audio 中并
        参与随后的 ASR 提交；过期静音由无语音 10 帧预卷滚动淘汰，缓冲生命周期
        完全由音频驱动（音频流连续性：状态信号只改判定参数、永不销毁数据）。
        """
        self.client_audio_buffer.clear()
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_voice_window.clear()
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0
        self.logger.bind(tag=TAG).debug("VAD judge states reset (asr_audio kept).")

    def reset_audio_states(self):
        """
        重置所有音频相关状态(VAD + ASR)（含清空 asr_audio 上行缓冲）
        """
        # Reset VAD states
        self.client_audio_buffer.clear()
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_voice_window.clear()
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0

        # Clear ASR buffers
        self.asr_audio.clear()

        self.logger.bind(tag=TAG).debug("All audio states reset.")

    async def trigger_byebye(self):
        """触发 byebye 动作（REQ-12）：说告别语 + 设备转待命，**不关闭连接**。

        - `end_prompt.enable` 为真：让 LLM 说告别语，播完最后一句由
          `sendAudioHandle` 调 `finish_byebye()` 收尾；
        - 为假：静默，直接下发 listen stop。

        一次空闲只触发一次（pending_byebye 标志 + idle_byebye_done 收尾态）；
        用户重新交互（mark_user_interaction）后该状态自动解除。
        """
        if self.pending_byebye or self.idle_byebye_done:
            return
        self.pending_byebye = True
        self.logger.bind(tag=TAG).info(
            f"无交互超过 {self.no_voice_byebye_time}s，触发 byebye（保持连接）"
        )
        end_prompt = self.config.get("end_prompt", {}) or {}
        if end_prompt.get("enable", False):
            prompt = end_prompt.get("prompt") or (
                "请你以'时间过得真快'为开头，用富有感情、依依不舍的话来结束这场对话吧！"
            )
            # 局部导入，避免顶层循环依赖
            from core.handle.receiveAudioHandle import startToChat

            await startToChat(self, prompt)
        else:
            await self.finish_byebye()

    async def finish_byebye(self):
        """byebye 收尾：清标志 + 下发 listen stop 让设备转待命（不关闭连接）。

        REQ-14：收尾后置 `idle_byebye_done`，本轮空闲不再重复触发，直到用户
        再次交互（否则 5s 轮询会每轮重发 listen stop、日志刷屏）。
        """
        self.pending_byebye = False
        self.idle_byebye_done = True
        self.client_is_speaking = False
        self._send_end_session_command()
        self.logger.bind(tag=TAG).info("byebye 收尾：设备转待命，连接保持")

    def mark_user_interaction(self) -> None:
        """用户重新交互（语音/文本/打断）：刷新活动时间戳并解除 byebye 状态。

        REQ-14：这是唯一能清除 `idle_byebye_done` 的入口；心跳保活
        （REQ-10）不调用此方法，仍只刷新 `last_keepalive_time`。
        """
        self.last_activity_time = time.time() * 1000
        self.pending_byebye = False
        self.idle_byebye_done = False

    def _is_idle_for_byebye(self) -> bool:
        """是否应触发 byebye：无交互超时、非绑定流程、当前未在播报/通话中。"""
        if self.need_bind or self.pending_byebye or self.idle_byebye_done:
            return False
        if self.last_activity_time <= 0.0:
            return False
        if getattr(self, "client_is_speaking", False) or getattr(
            self, "calling", False
        ):
            return False
        idle_ms = time.time() * 1000 - self.last_activity_time
        return idle_ms > 1000 * self.no_voice_byebye_time

    async def _check_idle_byebye(self):
        """独立空闲轮询（REQ-13）：不依赖音频帧，设备停止推流后仍能触发 byebye。"""
        try:
            while not self.stop_event.is_set():
                if self._is_idle_for_byebye():
                    await self.trigger_byebye()
                # 诊断埋点（20261130）：每 5s 打印 WS 层音频帧增量——独立于帧
                # 消费线程，链路停摆也能打。增量恒 0 = 设备没推流（上行断供）；
                # 增量正常但无 VAD_HB = 服务端消费侧断。
                hb_frames = self._ws_audio_frames - self._ws_audio_frames_hb
                self._ws_audio_frames_hb = self._ws_audio_frames
                self.logger.bind(tag="WS-AUDIO-HB").info(
                    f"WS 音频帧 5s 增量={hb_frames} 累计={self._ws_audio_frames}"
                )
                await asyncio.sleep(5)
        except asyncio.CancelledError:
            raise
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"空闲检查任务出错: {e}")
        finally:
            self.logger.bind(tag=TAG).info("空闲检查任务已退出")

    def _effective_activity_time(self) -> float:
        """返回用于"连接超时判定"的有效活跃时间（毫秒）。

        与"用户语音活动"解耦（REQ-10）：心跳（ping/pong）只刷新
        last_keepalive_time，仅用于阻止常驻连接被超时关闭；它不计为
        用户语音活动，因此不会压制"无语音自动结束对话"
        （no_voice_byebye_time，见 receiveAudioHandle.no_voice_byebye_check）。
        """
        if self.need_bind:
            return self.first_activity_time
        return max(self.last_activity_time, self.last_keepalive_time)

    async def _check_timeout(self):
        """检查连接超时"""
        try:
            while not self.stop_event.is_set():
                last_activity_time = self._effective_activity_time()

                # 检查是否超时（只有在时间戳已初始化的情况下）
                if last_activity_time > 0.0:
                    current_time = time.time() * 1000
                    if current_time - last_activity_time > self.timeout_seconds * 1000:
                        if not self.stop_event.is_set():
                            self.logger.bind(tag=TAG).info("连接超时，准备关闭")
                            # 设置停止事件，防止重复处理
                            self.stop_event.set()
                            # 使用 try-except 包装关闭操作，确保不会因为异常而阻塞
                            try:
                                await self.close(self.websocket)
                            except Exception as close_error:
                                self.logger.bind(tag=TAG).error(
                                    f"超时关闭连接时出错: {close_error}"
                                )
                        break
                # 每10秒检查一次，避免过于频繁
                await asyncio.sleep(10)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"超时检查任务出错: {e}")
        finally:
            self.logger.bind(tag=TAG).info("超时检查任务已退出")

    @staticmethod
    def _filter_virtual_tool_calls(tool_calls_list):
        """过滤虚拟/内部工具（direct_answer、report_speaker_identity）。

        这两类是主对话 LLM 请求的内部约定工具：direct_answer 由 chat 就地消费流式文本，
        report_speaker_identity 由 chat 就地触发声纹登记，均不注册进 func_handler，
        不得进入统一工具执行链（否则会报"工具不存在"并误播报错误文本）。
        """
        return [
            tc
            for tc in tool_calls_list
            if tc["name"] != "direct_answer" and tc["name"] != "report_speaker_identity"
        ]

    @staticmethod
    def _extract_direct_answer_response(arguments_str):
        """从 direct_answer 的参数中提取 response 值。
        优先使用 json.loads 标准解析，流式阶段 fallback 到字符串提取。
        """
        if not arguments_str:
            return ""
        # 优先尝试标准 JSON 解析（适用于完整且格式正确的 JSON）
        try:
            data = json.loads(arguments_str)
            if isinstance(data, dict) and "response" in data:
                return data["response"]
        except (json.JSONDecodeError, TypeError):
            pass
        # Fallback：流式阶段 JSON 可能不完整，使用字符串提取
        marker = '"response": "'
        idx = arguments_str.find(marker)
        if idx < 0:
            marker = '"response":"'
            idx = arguments_str.find(marker)
        if idx < 0:
            return ""
        start = idx + len(marker)
        raw = arguments_str[start:]
        # 去掉末尾的 JSON 闭合符号（如果已完整）
        if raw.endswith('"}'):
            raw = raw[:-2]
        elif raw.endswith('"'):
            raw = raw[:-1]
        # 处理 JSON 转义
        raw = raw.replace('\\"', '"').replace('\\n', '\n').replace('\\\\', '\\')
        return raw

    @staticmethod
    def _clean_response_garbage(text):
        """清理 response 中可能泄漏的 JSON 闭合符号。
        模型有时会在 response 内容中生成 JSON 闭合字符（如 ）"}} 或 '})，
        这些不是故事内容的一部分，需要去除。
        """
        if not text:
            return text
        # 清理独立一行的 JSON 闭合垃圾（如 ）"}}  '}}  "}}  }}  } ）
        _garbage_chars = frozenset('")\'}）')
        lines = text.split('\n')
        cleaned = []
        for line in lines:
            stripped = line.strip()
            if stripped and len(stripped) <= 8 and all(c in _garbage_chars for c in stripped):
                continue
            cleaned.append(line)
        result = '\n'.join(cleaned)
        # 清理末尾残留的 JSON 闭合符号
        result = re.sub(r'["\'}\]]+$', '', result.rstrip()).rstrip()
        return result

    def _merge_tool_calls(self, tool_calls_list, tools_call):
        """合并工具调用列表

        Args:
            tool_calls_list: 已收集的工具调用列表
            tools_call: 新的工具调用
        """
        for tool_call in tools_call:
            tool_index = getattr(tool_call, "index", None)
            if tool_index is None:
                if tool_call.function.name:
                    # 有 function_name，说明是新的工具调用
                    tool_index = len(tool_calls_list)
                else:
                    tool_index = len(tool_calls_list) - 1 if tool_calls_list else 0

            # 确保列表有足够的位置
            if tool_index >= len(tool_calls_list):
                tool_calls_list.append({"id": "", "name": "", "arguments": ""})

            # 更新工具调用信息
            if tool_call.id:
                tool_calls_list[tool_index]["id"] = tool_call.id
            if tool_call.function.name:
                tool_calls_list[tool_index]["name"] = tool_call.function.name
            if tool_call.function.arguments:
                tool_calls_list[tool_index]["arguments"] += tool_call.function.arguments
